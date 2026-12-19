#include "tray.h"
#include "log.h"
#include "ui.h"
#include "version.h"
#include <shellapi.h>
#include <mutex>

namespace {
const UINT WM_TRAY = WM_APP + 1;
const UINT_PTR TIMER_ADD = 1, TIMER_PROMOVER = 2;
std::mutex g_tray_mu;
NOTIFYICONDATAW g_n{};
tray::Actions g_a;
UINT g_taskbarCreated = 0;  // o Explorer avisa quando a barra de tarefas (re)nasce
bool g_adicionado = false;
int g_tentativas = 0;

// (Re)cria o ícone. Falha quando o shell ainda não subiu (boot) ou o Explorer reiniciou.
bool Adicionar() {
  std::lock_guard lk(g_tray_mu);
  g_n.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
  bool ok = Shell_NotifyIconW(NIM_ADD, &g_n) != FALSE;
  if (!ok) {  // sobra de um ícone antigo com o mesmo id: remove e tenta de novo
    Shell_NotifyIconW(NIM_DELETE, &g_n);
    ok = Shell_NotifyIconW(NIM_ADD, &g_n) != FALSE;
  }
  g_adicionado = ok;
  return ok;
}

// No Windows 11 todo ícone novo nasce escondido no menu "^". Enquanto o usuário não escolheu
// (valor IsPromoted ausente), marca o do ditado como visível. Uma escolha feita em
// Configurações > Barra de tarefas grava o valor e passa a ser respeitada.
bool PromoverIcone() {
  wchar_t exe[MAX_PATH]{};
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  HKEY raiz;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\NotifyIconSettings", 0, KEY_READ, &raiz)) return false;
  bool mudou = false;
  wchar_t nome[128];
  for (DWORD i = 0;; ++i) {
    DWORD n = 128;
    if (RegEnumKeyExW(raiz, i, nome, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
    HKEY k;
    if (RegOpenKeyExW(raiz, nome, 0, KEY_READ | KEY_SET_VALUE, &k)) continue;
    wchar_t caminho[MAX_PATH * 2]{};
    DWORD cb = sizeof(caminho) - sizeof(wchar_t), tipo = 0;
    if (RegQueryValueExW(k, L"ExecutablePath", nullptr, &tipo, (BYTE*)caminho, &cb) == ERROR_SUCCESS &&
        tipo == REG_SZ && lstrcmpiW(caminho, exe) == 0 &&
        RegQueryValueExW(k, L"IsPromoted", nullptr, nullptr, nullptr, nullptr) == ERROR_FILE_NOT_FOUND) {
      DWORD um = 1;
      mudou = RegSetValueExW(k, L"IsPromoted", 0, REG_DWORD, (BYTE*)&um, sizeof(um)) == ERROR_SUCCESS || mudou;
    }
    RegCloseKey(k);
  }
  RegCloseKey(raiz);
  return mudou;
}

void Menu(HWND h) {
  POINT p;
  GetCursorPos(&p);
  const ui::MenuItem itens[] = {
      {.texto = L"ditado " DITADO_VERSION_W, .titulo = true},
      {.id = 1, .texto = L"Opções…"},
      {.id = 3, .texto = L"Histórico…"},
      {.id = 2, .texto = L"Testar microfone"},
      {},
      {.id = 6, .texto = L"Parear com o Gate…", .marcado = g_a.Pareado && g_a.Pareado()},
      {.id = 4, .texto = L"Iniciar com o Windows", .marcado = g_a.AutostartOn && g_a.AutostartOn()},
      {},
      {.id = 5, .texto = L"Sair"},
  };
  switch (ui::PopupMenu(h, p, itens, (int)(sizeof(itens) / sizeof(itens[0])))) {
    case 1: if (g_a.OpenSettings) g_a.OpenSettings(); break;
    case 2: if (g_a.TestarMic) g_a.TestarMic(); break;
    case 3: if (g_a.Historico) g_a.Historico(); break;
    case 4: if (g_a.ToggleAutostart) g_a.ToggleAutostart(); break;
    case 5: if (g_a.Quit) g_a.Quit(); break;
    case 6: if (g_a.Parear) g_a.Parear(); break;
  }
}

LRESULT CALLBACK Wnd(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_TRAY && (l == WM_LBUTTONUP || l == WM_LBUTTONDBLCLK)) {
    if (g_a.OpenSettings) g_a.OpenSettings();
    return 0;
  }
  if (m == WM_TRAY && (l == WM_RBUTTONUP || l == WM_CONTEXTMENU)) {
    Menu(h);
    return 0;
  }
  if (m == tray::WM_ABRIR_OPCOES) {  // segunda instância: o usuário abriu o atalho com o app já rodando
    if (g_a.OpenSettings) g_a.OpenSettings();
    return 0;
  }
  if (g_taskbarCreated && m == g_taskbarCreated) {
    lg::Info("barra de tarefas recriada: recolocando o ícone");
    if (!Adicionar()) SetTimer(h, TIMER_ADD, 2000, nullptr);
    return 0;
  }
  if (m == WM_TIMER && w == TIMER_ADD) {
    if (Adicionar()) {
      KillTimer(h, TIMER_ADD);
      lg::Info("ícone da bandeja criado após " + std::to_string(g_tentativas) + " nova(s) tentativa(s)");
      SetTimer(h, TIMER_PROMOVER, 1500, nullptr);
    } else if (++g_tentativas == 150) {  // 5 minutos; o aviso TaskbarCreated ainda pode recolocar
      KillTimer(h, TIMER_ADD);
      lg::Error("ícone da bandeja não pôde ser criado: " + std::to_string(GetLastError()));
    }
    return 0;
  }
  if (m == WM_TIMER && w == TIMER_PROMOVER) {
    KillTimer(h, TIMER_PROMOVER);
    if (PromoverIcone()) {  // o Explorer só relê a escolha quando o ícone é recriado
      {
        std::lock_guard lk(g_tray_mu);
        Shell_NotifyIconW(NIM_DELETE, &g_n);
      }
      Adicionar();
      lg::Info("ícone marcado como visível na barra de tarefas");
    }
    return 0;
  }
  if (m == WM_MEASUREITEM || m == WM_DRAWITEM) {
    LRESULT res = 0;
    if (ui::HandleMessage(h, m, w, l, &res)) return res;
  }
  if (m == WM_DESTROY) {
    Shell_NotifyIconW(NIM_DELETE, &g_n);
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProcW(h, m, w, l);
}
}  // namespace

namespace tray {
bool Init(HINSTANCE hi, const Actions& actions) {
  g_a = actions;
  ui::InitProcess();
  WNDCLASSEXW wc{.cbSize = sizeof(wc), .lpfnWndProc = Wnd, .hInstance = hi,
                 .lpszClassName = L"ditado.wnd"};
  static bool once = false;
  if (!once) {
    RegisterClassExW(&wc);
    g_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    once = true;
  }
  // janela oculta de nível superior (não HWND_MESSAGE): só assim recebe o broadcast TaskbarCreated
  HWND h = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"ditado", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, hi, nullptr);
  if (!h) return false;

  g_n.cbSize = sizeof(g_n);
  g_n.uCallbackMessage = WM_TRAY;
  g_n.hWnd = h;
  g_n.uID = 1;
  g_n.hIcon = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(101), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);  // IDI_DITADO=101 (app.rc)
  wsprintfW(g_n.szTip, L"ditado");
  if (Adicionar()) {
    SetTimer(h, TIMER_PROMOVER, 1500, nullptr);
  } else {
    // no boot o app pode subir antes do shell: continua tentando em vez de ficar sem ícone
    lg::Error("Shell_NotifyIcon(NIM_ADD) falhou: " + std::to_string(GetLastError()) + " - tentando de novo a cada 2 s");
    SetTimer(h, TIMER_ADD, 2000, nullptr);
  }
  return true;
}

void SetTooltip(const std::wstring& t) {
  std::lock_guard lk(g_tray_mu);
  lstrcpynW(g_n.szTip, (L"ditado - " + t).c_str(), 128);
  if (!g_adicionado) return;  // o texto fica guardado e entra quando o ícone for criado
  g_n.uFlags = NIF_TIP;
  Shell_NotifyIconW(NIM_MODIFY, &g_n);
}

void Balloon(const std::wstring& title, const std::wstring& msg) {
  std::lock_guard lk(g_tray_mu);
  if (!g_adicionado) return;
  lstrcpynW(g_n.szInfoTitle, title.c_str(), 64);
  lstrcpynW(g_n.szInfo, msg.c_str(), 256);
  g_n.uFlags = NIF_INFO;
  g_n.dwInfoFlags = NIIF_INFO;
  Shell_NotifyIconW(NIM_MODIFY, &g_n);
}
}  // namespace tray
