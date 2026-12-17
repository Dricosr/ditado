#include "opencode_bridge.h"

#include "audio.h"
#include "config.h"
#include "gate.h"
#include "history.h"
#include "log.h"
#include "opencode_protocol.h"
#include "version.h"

#include <windows.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {
using json = nlohmann::json;

std::mutex g_outputMutex;

std::string Utf8(const std::wstring& value) {
  if (value.empty()) return {};
  const int size = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0,
                                       nullptr, nullptr);
  std::string out(size, '\0');
  if (size)
    WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), out.data(), size, nullptr, nullptr);
  return out;
}

void Emit(const json& event) {
  const std::string line = event.dump() + "\n";
  std::lock_guard lock(g_outputMutex);
  const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
  size_t offset = 0;
  while (offset < line.size()) {
    DWORD written = 0;
    const DWORD chunk = static_cast<DWORD>((std::min)(line.size() - offset, static_cast<size_t>(1024 * 1024)));
    if (!WriteFile(output, line.data() + offset, chunk, &written, nullptr) || written == 0) {
      lg::Error("opencode bridge: falha ao escrever no stdout");
      return;
    }
    offset += written;
  }
}

void EmitError(const std::string& requestId, const std::string& code, const std::string& message,
               bool retryable = true) {
  Emit({{"type", "error"},
        {"requestId", requestId},
        {"code", code},
        {"message", message},
        {"retryable", retryable}});
}

std::wstring Wide(const std::string& value) {
  if (value.empty()) return {};
  const int size = MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
  std::wstring out(size, L'\0');
  if (size) MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), out.data(), size);
  return out;
}

enum class Phase { Idle, Recording, Transcribing };
struct SharedState {
  std::mutex mutex;
  Phase phase = Phase::Idle;
  std::string activeId;
  Config activeCfg;
  bool workerDone = true;
};

}  // namespace

namespace opencode_bridge {
int Run() {
  Config cfg = Config::Load();
  lg::Init(Config::Dir());
  lg::Verbose(cfg.log_local);
  cfg.label = "ditado-opencode";
  wchar_t gateOverride[2048];
  const DWORD gateOverrideSize = GetEnvironmentVariableW(L"DITADO_GATE_URL", gateOverride,
                                                         static_cast<DWORD>(std::size(gateOverride)));
  if (gateOverrideSize > 0 && gateOverrideSize < std::size(gateOverride)) cfg.url = gateOverride;
  audio::Prepare(Wide(cfg.dispositivo));

  Emit({{"type", "hello"},
        {"protocol", 1},
        {"appVersion", DITADO_VERSION},
        {"gateUrl", Utf8(cfg.url)},
        {"device", cfg.dispositivo},
        {"ready", true}});

  auto state = std::make_shared<SharedState>();
  std::thread transcription;
  auto finishAndJoin = [&] {
    {
      std::lock_guard lock(state->mutex);
      if (state->phase == Phase::Recording) {
        audio::Stop();
        (void)audio::Flush();
      }
      state->activeId.clear();
      state->phase = Phase::Idle;
    }
    if (transcription.joinable()) transcription.join();
  };
  const HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
  std::string buffered;
  char chunk[4096];

  while (true) {
    DWORD count = 0;
    if (!ReadFile(input, chunk, sizeof(chunk), &count, nullptr) || count == 0) {
      finishAndJoin();
      return 0;
    }
    buffered.append(chunk, count);
    if (buffered.size() > 1024 * 1024 && buffered.find('\n') == std::string::npos) {
      EmitError("", "line_too_large", "Comando excede 1 MiB", false);
      finishAndJoin();
      return 2;
    }

    size_t newline = 0;
    while ((newline = buffered.find('\n')) != std::string::npos) {
      std::string line = buffered.substr(0, newline);
      buffered.erase(0, newline + 1);
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (line.empty()) continue;

      opencode_protocol::Command command;
      std::string parseError;
      if (!opencode_protocol::ParseCommand(line, command, parseError)) {
        EmitError(command.requestId, parseError, "Comando inválido: " + parseError, false);
        finishAndJoin();
        return 2;
      }

      if (command.type == "shutdown") {
        finishAndJoin();
        return 0;
      }

      if (command.type == "status") {
        std::lock_guard lock(state->mutex);
        Emit({{"type", "status"},
              {"requestId", state->activeId},
              {"phase", state->phase == Phase::Recording   ? "recording"
                            : state->phase == Phase::Transcribing ? "transcribing"
                                                             : "idle"}});
        continue;
      }

      if (command.type == "cancel") {
        std::lock_guard lock(state->mutex);
        if (state->activeId != command.requestId || state->phase == Phase::Idle) {
          EmitError(command.requestId, "invalid_state", "Não há ditado ativo para cancelar", false);
          continue;
        }
        if (state->phase == Phase::Recording) {
          audio::Stop();
          (void)audio::Flush();
        }
        state->activeId.clear();
        state->phase = Phase::Idle;
        Emit({{"type", "cancelled"}, {"requestId", command.requestId}});
        continue;
      }

      if (command.type == "start") {
        if (transcription.joinable()) {
          {
            std::lock_guard lock(state->mutex);
            if (!state->workerDone) {
              EmitError(command.requestId, "busy", "A transcrição anterior ainda está finalizando");
              continue;
            }
          }
          transcription.join();
        }
        {
          std::lock_guard lock(state->mutex);
          if (state->phase != Phase::Idle) {
            EmitError(command.requestId, "busy", "Já existe um ditado em andamento");
            continue;
          }
          state->phase = Phase::Recording;
          state->activeId = command.requestId;
        }

        Config jobCfg = cfg;
        if (!command.language.empty()) jobCfg.idioma = command.language;
        {
          std::lock_guard lock(state->mutex);
          state->activeCfg = jobCfg;
        }
        audio::Prepare(Wide(jobCfg.dispositivo));
        if (!audio::Start(Wide(jobCfg.dispositivo))) {
          {
            std::lock_guard lock(state->mutex);
            state->phase = Phase::Idle;
            state->activeId.clear();
          }
          EmitError(command.requestId, audio::LastStartBusy() ? "microphone_busy" : "microphone_unavailable",
                    audio::LastStartBusy() ? "Outro Ditado está usando o microfone" : "Microfone indisponível");
          continue;
        }
        Emit({{"type", "recording"}, {"requestId", command.requestId}});
        continue;
      }

      if (command.type == "stop") {
        Config jobCfg;
        std::vector<int16_t> pcm;
        {
          std::lock_guard lock(state->mutex);
          if (state->phase != Phase::Recording || state->activeId != command.requestId) {
            EmitError(command.requestId, "invalid_state", "Não há gravação ativa para encerrar", false);
            continue;
          }
          audio::Stop();
          pcm = audio::Flush();
          if (pcm.empty()) {
            state->phase = Phase::Idle;
            state->activeId.clear();
            EmitError(command.requestId, "empty_recording", "Nenhum áudio foi capturado");
            continue;
          }
          jobCfg = state->activeCfg;
          state->workerDone = false;
          state->phase = Phase::Transcribing;
        }
        Emit({{"type", "transcribing"}, {"requestId", command.requestId}});

        const std::string requestId = command.requestId;
        try {
          transcription = std::thread([requestId, jobCfg, pcm = std::move(pcm), state]() mutable {
            try {
              const std::string wav = audio::ToWav(pcm);
              lg::Audio(wav);
              const auto result = gate::Transcrever(jobCfg, wav);
              {
                std::lock_guard lock(state->mutex);
                state->workerDone = true;
                if (state->activeId != requestId || state->phase != Phase::Transcribing) return;
                state->phase = Phase::Idle;
                state->activeId.clear();
              }
              if (!result.ok) {
                EmitError(requestId, result.erro.empty() ? "gate_error" : result.erro,
                          result.detail.empty() ? result.erro : result.detail);
                return;
              }
              Emit({{"type", "result"},
                    {"requestId", requestId},
                    {"text", Utf8(result.texto)},
                    {"semFala", result.semFala},
                    {"jobId", result.jobId},
                    {"durationSeconds", static_cast<double>(pcm.size()) / 16000.0}});
              if (!result.semFala && !result.texto.empty())
                history::Add(result.texto, result.jobId, jobCfg.modelo, static_cast<double>(pcm.size()) / 16000.0,
                             "opencode");
            } catch (const std::exception& e) {
              std::lock_guard lock(state->mutex);
              state->workerDone = true;
              if (state->activeId != requestId || state->phase != Phase::Transcribing) return;
              state->phase = Phase::Idle;
              state->activeId.clear();
              EmitError(requestId, "internal_error", e.what());
            } catch (...) {
              std::lock_guard lock(state->mutex);
              state->workerDone = true;
              if (state->activeId != requestId || state->phase != Phase::Transcribing) return;
              state->phase = Phase::Idle;
              state->activeId.clear();
              EmitError(requestId, "internal_error", "Falha desconhecida na transcrição");
            }
          });
        } catch (const std::exception& e) {
          std::lock_guard lock(state->mutex);
          state->workerDone = true;
          state->phase = Phase::Idle;
          state->activeId.clear();
          EmitError(requestId, "internal_error", e.what());
        }
        continue;
      }
    }
  }
}
}  // namespace opencode_bridge
