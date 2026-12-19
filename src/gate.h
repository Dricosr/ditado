#pragma once
#include "config.h"
#include <functional>
#include <string>
#include <vector>

namespace gate {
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
Result Transcrever(const Config& cfg, const std::string& wavBytes);

// Chave do Gate (app "ditado"), guardada com DPAPI em %APPDATA%\ditado\gate.key.
bool Pareado();
// Pede pareamento ao Hub e espera um admin aprovar em /gate. Chama mostrarCodigo com o
// código assim que o pedido existe. Bloqueia (rode numa thread). Devolve "" ou o erro.
std::string Parear(const Config& cfg, const std::function<void(const std::wstring& codigo)>& mostrarCodigo);
}  // namespace gate
