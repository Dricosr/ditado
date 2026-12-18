#include "settings.h"
#include "log.h"
#include "ui.h"
#include "version.h"
#include <windows.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys.h>
#include <propsys.h>
#include <string>
#include <vector>

namespace {
constexpr int ID_URL = 101, ID_TECLA = 102, ID_MODELO = 103, ID_AUTOSTART = 104, ID_DISPOSITIVO = 105, ID_LOG = 106;
constexpr int LARGURA = 560, MARGEM = 24, PAD = 20, CAMPO_H = 34;

std::vector<std::wstring> g_devIds;  // ids dos dispositivos listados (itemdata = índice)
HWND g_aberta = nullptr;             // uma janela de opções por vez

// O que a janela pinta por conta própria: cartões e textos (os controles são filhos).
struct Rotulo {
  RECT r;
  std::wstring texto;
  ui::Fonte fonte;
  COLORREF cor;
};
std::vector<RECT> g_cartoes;
std::vector<Rotulo> g_rotulos;

std::wstring U2W(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
std::string W2U(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, 0);
  if (n) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}
std::wstring Txt(HWND h) {
  wchar_t b[512];
  GetWindowTextW(h, b, 500);
  return b;
}
RECT R(int x, int y, int cx, int cy) { return RECT{ui::S(x), ui::S(y), ui::S(x + cx), ui::S(y + cy)}; }
void Rot(int x, int y, int cx, int cy, const wchar_t* t, ui::Fonte f, COLORREF c) {
  g_rotulos.push_back({R(x, y, cx, cy), t, f, c});
}

// Capturas ativas com nome amigável; itemdata = índice em g_devIds. Seleciona a configurada ou a padrão.
void PreencherDispositivos(HWND combo, const Config& cfg) {
  g_devIds.clear();
  g_devIds.reserve(32);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  IMMDeviceEnumerator* en = nullptr;
  IMMDeviceCollection* coll = nullptr;
  std::wstring def;
  IMMDevice* dd = nullptr;
  if (SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                 __uuidof(IMMDeviceEnumerator), (void**)&en))) {
    if (SUCCEEDED(en->GetDefaultAudioEndpoint(eCapture, eConsole, &dd)) && dd) {
      wchar_t* di = nullptr;
      dd->GetId(&di);
      def = di ? di : L"";
      CoTaskMemFree(di);
      dd->Release();
    }
    if (SUCCEEDED(en->EnumAudioEndpoints(eCapture, 1 /*DEVICE_ACTIVE*/, &coll))) {
      UINT n = 0;
      coll->GetCount(&n);
      for (UINT i = 0; i < n; i++) {
        IMMDevice* d = nullptr;
        if (FAILED(coll->Item(i, &d))) continue;
        wchar_t* id = nullptr;
        d->GetId(&id);
        std::wstring nm;
        IPropertyStore* ps = nullptr;
        if (SUCCEEDED(d->OpenPropertyStore(STGM_READ, &ps))) {
          PROPVARIANT pv;
          PropVariantInit(&pv);
          if (SUCCEEDED(ps->GetValue(PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR) nm = pv.pwszVal;
          PropVariantClear(&pv);
          if (nm.empty()) {  // alguns endpoints só têm a descrição
            PropVariantInit(&pv);
            if (SUCCEEDED(ps->GetValue(PKEY_Device_DeviceDesc, &pv)) && pv.vt == VT_LPWSTR) nm = pv.pwszVal;
            PropVariantClear(&pv);
          }
          ps->Release();
        }
        if (nm.empty()) nm = L"Dispositivo de captura";
        g_devIds.push_back(std::wstring(id ? id : L""));
        int idx = (int)SendMessageW(combo, CB_ADDSTRING, 0, (LPARAM)nm.c_str());
        SendMessageW(combo, CB_SETITEMDATA, idx, (LPARAM)idx);
        CoTaskMemFree(id);
        d->Release();
      }
      coll->Release();
    }
  }
  int sel = -1;
  if (!cfg.dispositivo.empty())
    for (size_t i = 0; i < g_devIds.size(); i++)
      if (g_devIds[i] == U2W(cfg.dispositivo)) { sel = (int)i; break; }
  if (sel < 0)
    for (size_t i = 0; i < g_devIds.size(); i++)
      if (g_devIds[i] == def) { sel = (int)i; break; }
  if (sel < 0 && !g_devIds.empty()) sel = 0;
  if (sel >= 0) SendMessageW(combo, CB_SETCURSEL, sel, 0);
  if (en) en->Release();
}

// Monta a janela de cima para baixo e devolve a altura usada (em pixels de 96 dpi).
int Montar(HWND h, const Config& cfg, HWND& url, HWND& tecla, HWND& modelo, HWND& dispositivo, HWND& autostart, HWND& log) {
  using namespace ui;
  g_cartoes.clear();
  g_rotulos.clear();
  const int cartaoX = MARGEM, cartaoW = LARGURA - 2 * MARGEM;
  const int x = cartaoX + PAD, w = cartaoW - 2 * PAD;
  const int meio = (w - 20) / 2;

  Rot(MARGEM, 20, 300, 28, L"Opções", Fonte::Titulo, cor::Texto);
  Rot(MARGEM, 50, cartaoW, 18, L"Ditado por voz  ·  versão " DITADO_VERSION_W, Fonte::Pequena, cor::Suave);
  int y = 84;

  // --- Transcrição ---
  int topo = y;
  y += 16;
  Rot(x, y, w, 16, L"TRANSCRIÇÃO", Fonte::Pequena, cor::Destaque);
  y += 26;
  Rot(x, y, w, 18, L"Endereço do gate", Fonte::Corpo, cor::Suave);
  y += 22;
  url = AddEdit(h, ID_URL, R(x, y, w, CAMPO_H), cor::Cartao);
  y += CAMPO_H + 14;
  Rot(x, y, meio, 18, L"Modelo", Fonte::Corpo, cor::Suave);
  Rot(x + meio + 20, y, meio, 18, L"Tecla de atalho", Fonte::Corpo, cor::Suave);
  y += 22;
  modelo = AddCombo(h, ID_MODELO, R(x, y, meio, CAMPO_H), cor::Cartao);
  tecla = AddEdit(h, ID_TECLA, R(x + meio + 20, y, meio, CAMPO_H), cor::Cartao);
  y += CAMPO_H + 6;
  Rot(x + meio + 20, y, meio, 16, L"Segure para falar, solte para transcrever.", Fonte::Pequena, cor::Suave);
  y += 16 + PAD - 4;
  g_cartoes.push_back(R(cartaoX, topo, cartaoW, y - topo));
  y += 12;

  // --- Microfone ---
  topo = y;
  y += 16;
  Rot(x, y, w, 16, L"MICROFONE", Fonte::Pequena, cor::Destaque);
  y += 26;
  Rot(x, y, w, 18, L"Dispositivo de captura", Fonte::Corpo, cor::Suave);
  y += 22;
  dispositivo = AddCombo(h, ID_DISPOSITIVO, R(x, y, w, CAMPO_H), cor::Cartao);
  y += CAMPO_H + PAD;
  g_cartoes.push_back(R(cartaoX, topo, cartaoW, y - topo));
  y += 12;

  // --- Sistema ---
  topo = y;
  y += 16;
  Rot(x, y, w, 16, L"SISTEMA", Fonte::Pequena, cor::Destaque);
  y += 24;
  autostart = AddToggle(h, ID_AUTOSTART, L"Iniciar com o Windows", R(x, y, w, 28), cor::Cartao);
  y += 34;
  log = AddToggle(h, ID_LOG, L"Gravar log local (diagnóstico)", R(x, y, w, 28), cor::Cartao);
  y += 28 + PAD - 4;
  g_cartoes.push_back(R(cartaoX, topo, cartaoW, y - topo));
  y += 16;

  // --- Rodapé ---
  const int bw = 108, bh = 34;
  AddButton(h, IDCANCEL, L"Cancelar", R(LARGURA - MARGEM - 2 * bw - 10, y, bw, bh), Botao::Secundario, cor::Fundo);
  AddButton(h, IDOK, L"Salvar", R(LARGURA - MARGEM - bw, y, bw, bh), Botao::Primario, cor::Fundo);
  y += bh + MARGEM;

  PreencherDispositivos(dispositivo, cfg);
  for (auto* m : {L"small", L"turbo", L"large-v3"}) SendMessageW(modelo, CB_ADDSTRING, 0, (LPARAM)m);
  SetWindowTextW(url, cfg.url.c_str());
  SetWindowTextW(tecla, U2W(cfg.tecla).c_str());
  if (SendMessageW(modelo, CB_SELECTSTRING, (WPARAM)-1, (LPARAM)U2W(cfg.modelo).c_str()) == CB_ERR) {
    // modelo fora da lista padrão continua selecionável em vez de ser trocado em silêncio
    const int i = (int)SendMessageW(modelo, CB_ADDSTRING, 0, (LPARAM)U2W(cfg.modelo).c_str());
    SendMessageW(modelo, CB_SETCURSEL, i, 0);
  }
  SetChecked(autostart, cfg.autostart);
  SetChecked(log, cfg.log_local);
  return y;
}

LRESULT CALLBACK Wnd(HWND h, UINT m, WPARAM w, LPARAM l) {
  static Config* cfg = nullptr;
  static HWND eUrl, eTecla, cModelo, cDisp, tAuto, tLog;
  LRESULT res = 0;
  switch (m) {
    case WM_CREATE: {
      cfg = (Config*)((CREATESTRUCTW*)l)->lpCreateParams;
      const int altura = Montar(h, *cfg, eUrl, eTecla, cModelo, cDisp, tAuto, tLog);
      // a janela nasce com altura provisória; ajusta a área cliente ao conteúdo, mantendo o centro
      RECT wr, cr;
      GetWindowRect(h, &wr);
      GetClientRect(h, &cr);
      const int dif = ui::S(altura) - cr.bottom;
      SetWindowPos(h, nullptr, wr.left, wr.top - dif / 2, wr.right - wr.left, wr.bottom - wr.top + dif,
                   SWP_NOZORDER | SWP_NOACTIVATE);
      SetFocus(eUrl);
      SendMessageW(eUrl, EM_SETSEL, (WPARAM)-1, -1);  // cursor no fim, sem seleção gritante
      return 0;
    }
    case WM_PAINT:
      ui::Paint(h, ui::cor::Fundo, [](ui::Canvas& c) {
        for (const RECT& r : g_cartoes) ui::RoundRect(c.dc, r, ui::S(10), ui::cor::Cartao, ui::cor::Borda);
        for (const Rotulo& r : g_rotulos)
          ui::Text(c.dc, r.texto, r.r, r.fonte, r.cor, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
      });
      return 0;
    case WM_COMMAND:
      ui::HandleMessage(h, m, w, l, &res);
      if (HIWORD(w) == BN_CLICKED) {
        if (LOWORD(w) == IDOK) {
          cfg->url = Txt(eUrl);
          cfg->tecla = W2U(Txt(eTecla));
          const LRESULT ms = SendMessageW(cModelo, CB_GETCURSEL, 0, 0);
          if (ms != CB_ERR) {
            wchar_t b[128]{};
            if (SendMessageW(cModelo, CB_GETLBTEXTLEN, ms, 0) < 127) {
              SendMessageW(cModelo, CB_GETLBTEXT, ms, (LPARAM)b);
              cfg->modelo = W2U(b);
            }
          }
          cfg->autostart = ui::Checked(tAuto);
          cfg->log_local = ui::Checked(tLog);
          {
            int sel = (int)SendMessageW(cDisp, CB_GETCURSEL, 0, 0);
            INT_PTR it = (INT_PTR)SendMessageW(cDisp, CB_GETITEMDATA, sel, 0);
            cfg->dispositivo = (sel >= 0 && it >= 0 && it < (INT_PTR)g_devIds.size()) ? W2U(g_devIds[it]) : std::string();
          }
          DestroyWindow(h);  // fecha; quem chamou compara o cfg e salva
          return 0;
        }
        if (LOWORD(w) == IDCANCEL) { DestroyWindow(h); return 0; }
      }
      return 0;
    case WM_CLOSE:
      DestroyWindow(h);
      return 0;
    case WM_NCDESTROY:
      g_aberta = nullptr;
      ui::WakeModal();
      break;
    default:
      if (ui::HandleMessage(h, m, w, l, &res)) return res;
  }
  return DefWindowProcW(h, m, w, l);
}
}  // namespace

namespace settings {
void Show(HWND owner, Config& cfg) {
  if (g_aberta) {  // já aberta: só traz para frente
    SetForegroundWindow(g_aberta);
    return;
  }
  ui::InitProcess();
  static bool once = false;
  if (!once) {
    HINSTANCE hi = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{.cbSize = sizeof(wc), .lpfnWndProc = Wnd, .hInstance = hi,
                   .hIcon = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(101), IMAGE_ICON, 0, 0, LR_SHARED),
                   .hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512) /*IDC_ARROW*/),
                   .lpszClassName = L"ditado.opcoes",
                   .hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, 0)};
    RegisterClassExW(&wc);
    once = true;
  }
  HWND h = ui::CreateDarkWindow(L"ditado.opcoes", L"ditado - opções", LARGURA, 560, owner, &cfg);
  if (!h) {
    lg::Error("janela de opções falhou: " + std::to_string((int)GetLastError()));
    return;
  }
  g_aberta = h;
  ui::RunModal(h);
  // Salvar já escreveu em cfg (ponteiro via lpCreateParams); Cancelar não.
}
}  // namespace settings
