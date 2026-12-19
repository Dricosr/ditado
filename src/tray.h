#pragma once
#include <windows.h>
#include <functional>
#include <string>

namespace tray {
// Enviada à janela "ditado.wnd" por uma segunda instância para abrir as opções na que já roda.
constexpr UINT WM_ABRIR_OPCOES = WM_APP + 2;

struct Actions {
  std::function<void()> OpenSettings;
  std::function<void()> TestarMic;
  std::function<void()> ToggleAutostart;
  std::function<bool()> AutostartOn;  // estado atual, para a marca no menu
  std::function<void()> Historico;
  std::function<void()> Parear;      // pede a chave do Gate (reserva fora de casa)
  std::function<bool()> Pareado;
  std::function<void()> Quit;
};
// Cria o ícone da bandeja. Se o shell ainda não estiver pronto (boot), segue tentando sozinho.
bool Init(HINSTANCE hi, const Actions& actions);
void SetTooltip(const std::wstring& tooltip);
void Balloon(const std::wstring& title, const std::wstring& msg);
}  // namespace tray
