#pragma once
#include "config.h"
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace gate {
// Deixa outra thread interromper um Transcrever em andamento. Fire fecha os handles da
// chamada HTTP: a chamada bloqueada volta na hora e nenhuma outra tentativa começa.
class Abort {
 public:
  Abort() = default;
  Abort(const Abort&) = delete;
  Abort& operator=(const Abort&) = delete;
  void Fire();
  bool Fired() const;
  // Uso interno da chamada HTTP. Hold entrega um handle (false = já interrompido, handle fechado);
  // Release fecha o que ainda estiver aberto.
  bool Hold(int slot, void* handle);
  void Release();

 private:
  void CloseAll();
  mutable std::mutex mu_;
  bool fired_ = false;
  void* handles_[3] = {};  // sessão, conexão, requisição
};

struct Result {
  bool ok = false;
  std::wstring texto;   // o que o app digita
  bool semFala = false;
  std::string erro, detail, jobId;  // como a doc do gate nomeia
  int status = 0;                   // HTTP; 0 = sem resposta
  std::string via;                  // "local" (EP2 direto) ou "gate" (Hub)
};
// POST /v1/transcricao — corpo é o WAV cru, params vêm da config.
// Tenta primeiro o endereço local (cfg.url, EP2 na rede de casa). Se ele não responde
// ou responde 5xx, manda o mesmo áudio ao Gate (cfg.url_reserva, Hub) com a chave pareada.
// Com abort, outra thread pode interromper a espera: o Result volta com erro "cancelado".
Result Transcrever(const Config& cfg, const std::string& wavBytes, Abort* abort = nullptr);

// Chave do Gate (app "ditado"), guardada com DPAPI em %APPDATA%\ditado\gate.key.
bool Pareado();
// Pede pareamento ao Hub e espera um admin aprovar em /gate. Chama mostrarCodigo com o
// código assim que o pedido existe. Bloqueia (rode numa thread). Devolve "" ou o erro.
std::string Parear(const Config& cfg, const std::function<void(const std::wstring& codigo)>& mostrarCodigo);
}  // namespace gate
