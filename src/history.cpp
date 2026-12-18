#include "history.h"
#include "config.h"
#include "inject.h"
#include "log.h"
#include "ui.h"
#include <windows.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

using json = nlohmann::json;

namespace {
std::mutex g_mu;

constexpr int ID_LIST = 301, ID_COPY = 302, ID_CLOSE = 303, ID_PREV = 305, ID_NEXT = 306;
constexpr int LARGURA = 760, ALTURA = 566, MARGEM = 24;
constexpr int COL_HORA = 78, MAX_LINHAS = 4;

std::string U(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, 0);
  if (n) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}
std::wstring W(const std::string& s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, 0);
  if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

std::wstring Day() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  wchar_t b[16];
  wsprintfW(b, L"%04u%02u%02u", t.wYear, t.wMonth, t.wDay);
  return b;
}
std::wstring Dir() {
  std::wstring d = Config::Dir() + L"\\history";
  CreateDirectoryW(d.c_str(), nullptr);
  return d;
}

struct Item {
  std::wstring quando;
  std::wstring texto;
  std::string jobId;
  std::wstring modelo;
};

// Estado da janela (uma por vez).
HWND g_aberta = nullptr;
std::vector<Item> g_itens;       // do dia mostrado, do mais antigo para o mais novo
std::vector<std::wstring> g_dias;  // dias com arquivo, em ordem crescente (sempre inclui hoje)
size_t g_dia = 0;
std::wstring g_status;
RECT g_cartao{}, g_rStatus{}, g_rSub{};

std::vector<Item> LoadDay(const std::wstring& day) {
  std::vector<Item> out;
  std::lock_guard lk(g_mu);
  std::ifstream f(Dir() + L"\\" + day + L".jsonl", std::ios::binary);
  std::string line;
  while (std::getline(f, line)) {
    if (line.empty()) continue;
    json j = json::parse(line, nullptr, false);
    if (j.is_discarded() || !j.contains("texto") || !j["texto"].is_string()) continue;
    Item it;
    it.texto = W(j["texto"].get<std::string>());
    if (it.texto.empty()) continue;
    it.quando = j.contains("quando") && j["quando"].is_string() ? W(j["quando"].get<std::string>()) : L"";
    it.jobId = j.contains("jobId") && j["jobId"].is_string() ? j["jobId"].get<std::string>() : "";
    it.modelo = j.contains("modelo") && j["modelo"].is_string() ? W(j["modelo"].get<std::string>()) : L"";
    out.push_back(std::move(it));
  }
  return out;
}

std::vector<std::wstring> ListDays() {
  std::vector<std::wstring> dias;
  WIN32_FIND_DATAW fd;
  HANDLE q = FindFirstFileW((Dir() + L"\\*.jsonl").c_str(), &fd);
  if (q != INVALID_HANDLE_VALUE) {
    do {
      std::wstring n = fd.cFileName;
      if (n.size() == 14 && std::all_of(n.begin(), n.begin() + 8, [](wchar_t c) { return c >= L'0' && c <= L'9'; }))
        dias.push_back(n.substr(0, 8));
    } while (FindNextFileW(q, &fd));
    FindClose(q);
  }
  const std::wstring hoje = Day();
  if (std::find(dias.begin(), dias.end(), hoje) == dias.end()) dias.push_back(hoje);
  std::sort(dias.begin(), dias.end());
  return dias;
}

std::wstring DataPorExtenso(const std::wstring& d) {
  SYSTEMTIME st{};
  st.wYear = (WORD)_wtoi(d.substr(0, 4).c_str());
  st.wMonth = (WORD)_wtoi(d.substr(4, 2).c_str());
  st.wDay = (WORD)_wtoi(d.substr(6, 2).c_str());
  wchar_t b[96]{};
  if (!GetDateFormatEx(L"pt-BR", 0, &st, L"dddd, d 'de' MMMM 'de' yyyy", b, 96, nullptr))
    return d.substr(6, 2) + L"/" + d.substr(4, 2) + L"/" + d.substr(0, 4);
  return b;
}

std::wstring Subtitulo() {
  const std::wstring& d = g_dias[g_dia];
  std::wstring s = (d == Day() ? L"Hoje  ·  " : L"") + DataPorExtenso(d) + L"  ·  ";
  if (g_itens.empty()) return s + L"nenhum texto";
  return s + std::to_wstring(g_itens.size()) + (g_itens.size() == 1 ? L" texto" : L" textos");
}

int LarguraTexto(HWND list) {
  RECT r;
  GetWindowRect(list, &r);
  return (r.right - r.left) - ui::S(COL_HORA) - ui::S(28) - GetSystemMetrics(SM_CXVSCROLL);
}

void SetStatus(HWND h, const std::wstring& s) {
  g_status = s;
  InvalidateRect(h, &g_rStatus, FALSE);
}

void Copiar(HWND h, HWND list) {
  int sel = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
  if (sel < 0) { SetStatus(h, L"Selecione um texto para copiar."); return; }
  INT_PTR idx = (INT_PTR)SendMessageW(list, LB_GETITEMDATA, sel, 0);
  if (idx < 0 || idx >= (INT_PTR)g_itens.size()) return;
  SetStatus(h, inject::Copiar(g_itens[(size_t)idx].texto) ? L"Copiado para a área de transferência."
                                                         : L"Não consegui copiar.");
}

void Carregar(HWND h, HWND list) {
  g_itens = LoadDay(g_dias[g_dia]);
  SendMessageW(list, WM_SETREDRAW, FALSE, 0);
  SendMessageW(list, LB_RESETCONTENT, 0, 0);
  for (int i = (int)g_itens.size() - 1; i >= 0; --i)  // do mais novo para o mais antigo
    SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)i);   // sem LBS_HASSTRINGS: o valor é o itemdata
  SendMessageW(list, WM_SETREDRAW, TRUE, 0);
  ShowWindow(list, g_itens.empty() ? SW_HIDE : SW_SHOW);
  if (!g_itens.empty()) {
    SendMessageW(list, LB_SETCURSEL, 0, 0);
    SetFocus(list);
  }
  EnableWindow(GetDlgItem(h, ID_PREV), g_dia > 0);
  EnableWindow(GetDlgItem(h, ID_NEXT), g_dia + 1 < g_dias.size());
  EnableWindow(GetDlgItem(h, ID_COPY), !g_itens.empty());
  g_status = g_itens.empty() ? L"" : L"Enter, Ctrl+C ou duplo clique copiam o texto selecionado.";
  InvalidateRect(h, nullptr, FALSE);
}

void MedirItem(HWND list, MEASUREITEMSTRUCT* mi) {
  const size_t i = (size_t)mi->itemData;
  int alt = ui::S(48);
  if (i < g_itens.size()) {
    HDC dc = GetDC(list);
    const int linha = ui::TextHeight(dc, L"Ag", 1000, ui::Fonte::Corpo, DT_SINGLELINE);
    int th = ui::TextHeight(dc, g_itens[i].texto, LarguraTexto(list), ui::Fonte::Corpo,
                            DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
    ReleaseDC(list, dc);
    th = (std::min)(th, linha * MAX_LINHAS);
    alt = (std::max)(ui::S(48), th + ui::S(24));
  }
  mi->itemHeight = (UINT)(std::min)(alt, 255);  // limite do LISTBOX
}

void DesenharItem(const DRAWITEMSTRUCT* d) {
  FillRect(d->hDC, &d->rcItem, ui::Brush(ui::cor::Cartao));
  const size_t i = (size_t)d->itemData;
  if (d->itemID == (UINT)-1 || i >= g_itens.size()) return;
  const Item& it = g_itens[i];
  const bool sel = (d->itemState & ODS_SELECTED) != 0;
  RECT r = d->rcItem;
  if (sel) {
    RECT s{r.left + ui::S(2), r.top + ui::S(2), r.right - ui::S(4), r.bottom - ui::S(2)};
    ui::RoundRect(d->hDC, s, ui::S(7), ui::cor::Selecao, ui::cor::Selecao, false);
    RECT barra{s.left + ui::S(4), s.top + ui::S(10), s.left + ui::S(7), s.bottom - ui::S(10)};
    ui::RoundRect(d->hDC, barra, ui::S(2), ui::cor::Destaque, ui::cor::Destaque, false);
  } else {
    RECT l{r.left + ui::S(14), r.bottom - 1, r.right - ui::S(14), r.bottom};
    FillRect(d->hDC, &l, ui::Brush(ui::cor::Borda));
  }
  RECT hora{r.left + ui::S(18), r.top + ui::S(11), r.left + ui::S(COL_HORA + 10), r.top + ui::S(30)};
  ui::Text(d->hDC, it.quando, hora, ui::Fonte::Negrito, sel ? ui::cor::Texto : ui::cor::Suave,
           DT_LEFT | DT_SINGLELINE | DT_NOPREFIX);
  RECT mod{hora.left, hora.bottom - ui::S(1), hora.right, hora.bottom + ui::S(15)};
  ui::Text(d->hDC, it.modelo, mod, ui::Fonte::Pequena, ui::cor::Suave, DT_LEFT | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
  RECT t{r.left + ui::S(COL_HORA + 14), r.top + ui::S(11), r.right - ui::S(14), r.bottom - ui::S(11)};
  ui::Text(d->hDC, it.texto, t, ui::Fonte::Corpo, ui::cor::Texto,
           DT_LEFT | DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS | DT_NOPREFIX);
}

RECT R(int x, int y, int cx, int cy) { return RECT{ui::S(x), ui::S(y), ui::S(x + cx), ui::S(y + cy)}; }

LRESULT CALLBACK Wnd(HWND h, UINT m, WPARAM w, LPARAM l) {
  static HWND list = nullptr;
  LRESULT res = 0;
  switch (m) {
    case WM_CREATE: {
      using namespace ui;
      const int w0 = LARGURA - 2 * MARGEM;
      g_rSub = R(MARGEM, 50, w0 - 220, 18);
      AddButton(h, ID_PREV, L"Dia anterior", R(LARGURA - MARGEM - 2 * 104 - 8, 26, 104, 32), Botao::Secundario, cor::Fundo);
      AddButton(h, ID_NEXT, L"Dia seguinte", R(LARGURA - MARGEM - 104, 26, 104, 32), Botao::Secundario, cor::Fundo);
      g_cartao = R(MARGEM, 84, w0, 402);
      RECT lr{g_cartao.left + S(6), g_cartao.top + S(6), g_cartao.right - S(4), g_cartao.bottom - S(6)};
      list = AddList(h, ID_LIST, lr, cor::Cartao, LBS_OWNERDRAWVARIABLE | LBS_WANTKEYBOARDINPUT);
      const int by = 84 + 402 + 22;
      g_rStatus = R(MARGEM, by, w0 - 250, 34);
      AddButton(h, ID_CLOSE, L"Fechar", R(LARGURA - MARGEM - 2 * 108 - 10, by, 108, 34), Botao::Secundario, cor::Fundo);
      AddButton(h, ID_COPY, L"Copiar", R(LARGURA - MARGEM - 108, by, 108, 34), Botao::Primario, cor::Fundo);
      g_dias = ListDays();
      g_dia = g_dias.size() - 1;
      for (size_t i = 0; i < g_dias.size(); ++i)
        if (g_dias[i] == Day()) g_dia = i;
      Carregar(h, list);
      return 0;
    }
    case WM_PAINT:
      ui::Paint(h, ui::cor::Fundo, [](ui::Canvas& c) {
        ui::Text(c.dc, L"Histórico", R(MARGEM, 20, 300, 28), ui::Fonte::Titulo, ui::cor::Texto);
        ui::Text(c.dc, Subtitulo(), g_rSub, ui::Fonte::Pequena, ui::cor::Suave,
                 DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
        ui::RoundRect(c.dc, g_cartao, ui::S(10), ui::cor::Cartao, ui::cor::Borda);
        if (g_itens.empty()) {
          RECT a = g_cartao, b = g_cartao;
          a.bottom = (g_cartao.top + g_cartao.bottom) / 2;
          b.top = a.bottom + ui::S(4);
          ui::Text(c.dc, L"Nenhum texto transcrito neste dia", a, ui::Fonte::Negrito, ui::cor::Texto,
                   DT_CENTER | DT_SINGLELINE | DT_BOTTOM);
          ui::Text(c.dc, L"Os ditados concluídos aparecem aqui para copiar depois.", b, ui::Fonte::Pequena,
                   ui::cor::Suave, DT_CENTER | DT_SINGLELINE | DT_TOP);
        }
        ui::Text(c.dc, g_status, g_rStatus, ui::Fonte::Pequena, ui::cor::Suave,
                 DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
      });
      return 0;
    case WM_MEASUREITEM:
      if (((MEASUREITEMSTRUCT*)l)->CtlType == ODT_LISTBOX) {
        MedirItem(GetDlgItem(h, ID_LIST), (MEASUREITEMSTRUCT*)l);
        return TRUE;
      }
      break;
    case WM_DRAWITEM:
      if (((DRAWITEMSTRUCT*)l)->CtlType == ODT_LISTBOX) {
        DesenharItem((DRAWITEMSTRUCT*)l);
        return TRUE;
      }
      break;
    case WM_VKEYTOITEM:
      if (LOWORD(w) == 'C' && GetKeyState(VK_CONTROL) < 0) {
        Copiar(h, list);
        return -2;
      }
      return -1;
    case WM_COMMAND: {
      ui::HandleMessage(h, m, w, l, &res);
      const int id = LOWORD(w), cod = HIWORD(w);
      if (id == ID_LIST) {
        if (cod == LBN_DBLCLK) Copiar(h, list);
        return 0;
      }
      if (cod != BN_CLICKED) return 0;
      if (id == ID_COPY || id == IDOK) Copiar(h, list);
      else if (id == ID_CLOSE || id == IDCANCEL) DestroyWindow(h);
      else if (id == ID_PREV && g_dia > 0) { --g_dia; Carregar(h, list); }
      else if (id == ID_NEXT && g_dia + 1 < g_dias.size()) { ++g_dia; Carregar(h, list); }
      return 0;
    }
    case WM_CLOSE:
      DestroyWindow(h);
      return 0;
    case WM_NCDESTROY:
      g_aberta = nullptr;
      list = nullptr;
      ui::WakeModal();
      break;
  }
  if (ui::HandleMessage(h, m, w, l, &res)) return res;
  return DefWindowProcW(h, m, w, l);
}
}  // namespace

namespace history {
void Add(const std::wstring& texto, const std::string& jobId, const std::string& modelo, double duracaoS,
         const std::string& origem) {
  if (texto.empty()) return;
  SYSTEMTIME t;
  GetLocalTime(&t);
  wchar_t day[16], hora[16];
  wsprintfW(day, L"%04u%02u%02u", t.wYear, t.wMonth, t.wDay);
  wsprintfW(hora, L"%02u:%02u:%02u", t.wHour, t.wMinute, t.wSecond);
  json j;
  j["quando"] = U(hora);
  j["texto"] = U(texto);
  j["jobId"] = jobId;
  j["modelo"] = modelo;
  j["duracaoS"] = duracaoS;
  j["origem"] = origem;
  std::lock_guard lk(g_mu);
  const std::wstring path = Dir() + L"\\" + std::wstring(day) + L".jsonl";
  const std::string line = j.dump() + "\n";
  HANDLE mutex = CreateMutexW(nullptr, FALSE, L"Local\\ditado.history");
  if (!mutex) return;
  const DWORD waited = WaitForSingleObject(mutex, 5000);
  if (waited == WAIT_OBJECT_0 || waited == WAIT_ABANDONED) {
    HANDLE file = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
      DWORD written = 0;
      WriteFile(file, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
      FlushFileBuffers(file);
      CloseHandle(file);
    }
    ReleaseMutex(mutex);
  }
  CloseHandle(mutex);
}

void Show() {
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
                   .lpszClassName = L"ditado.historico",
                   .hIconSm = (HICON)LoadImageW(hi, MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, 0)};
    RegisterClassExW(&wc);
    once = true;
  }
  HWND h = ui::CreateDarkWindow(L"ditado.historico", L"ditado - histórico", LARGURA, ALTURA, nullptr, nullptr);
  if (!h) {
    lg::Error("janela de histórico falhou: " + std::to_string((int)GetLastError()));
    return;
  }
  g_aberta = h;
  ui::RunModal(h);
}
}  // namespace history
