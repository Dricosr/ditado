#include "ui.h"
#include <objidl.h>
#include <gdiplus.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <unordered_map>
#include <vector>

// Controles nativos na versão 6 (temas): sem isso o tema escuro de listas e rolagens não existe.
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
enum class Tipo { Botao, Toggle, Edit, Combo, Lista };
struct Ctl {
  Tipo tipo{};
  ui::Botao estilo{};
  COLORREF atras = ui::cor::Fundo;
  bool hover = false;
  bool marcado = false;
  RECT caixa{};  // Edit: caixa externa, em coordenadas do pai
};
std::unordered_map<HWND, Ctl> g_ctl;
std::unordered_map<COLORREF, HBRUSH> g_brush;
HFONT g_font[4]{};
int g_dpi = 96;
bool g_init = false;
bool(WINAPI* g_allowDark)(HWND, bool) = nullptr;

struct Buf {
  HDC real = nullptr, mem = nullptr;
  HBITMAP bmp = nullptr;
  HGDIOBJ old = nullptr;
  RECT rc{};
} g_buf;

// Buffer pequeno para controles desenhados pelo app: evita piscar.
struct MemDC {
  HDC alvo, dc;
  HBITMAP bmp;
  HGDIOBJ old;
  RECT rc;
  MemDC(HDC a, RECT r) : alvo(a), rc(r) {
    dc = CreateCompatibleDC(a);
    bmp = CreateCompatibleBitmap(a, r.right - r.left, r.bottom - r.top);
    old = SelectObject(dc, bmp);
    SetViewportOrgEx(dc, -r.left, -r.top, nullptr);
    SetBkMode(dc, TRANSPARENT);
  }
  ~MemDC() {
    SetViewportOrgEx(dc, 0, 0, nullptr);
    BitBlt(alvo, rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
  }
};

Gdiplus::Color G(COLORREF c) { return Gdiplus::Color(255, GetRValue(c), GetGValue(c), GetBValue(c)); }

void DarkScroll(HWND h) {
  if (g_allowDark) g_allowDark(h, true);
  SetWindowTheme(h, L"DarkMode_Explorer", nullptr);
}

void Chevron(HDC dc, int cx, int cy, COLORREF c) {
  Gdiplus::Graphics g(dc);
  g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
  Gdiplus::Pen pen(G(c), (Gdiplus::REAL)ui::S(3) / 2.0f);
  pen.SetStartCap(Gdiplus::LineCapRound);
  pen.SetEndCap(Gdiplus::LineCapRound);
  pen.SetLineJoin(Gdiplus::LineJoinRound);
  const Gdiplus::REAL a = (Gdiplus::REAL)ui::S(4), b = (Gdiplus::REAL)ui::S(2);
  const Gdiplus::REAL x = (Gdiplus::REAL)cx, y = (Gdiplus::REAL)cy;
  Gdiplus::PointF pts[3] = {{x - a, y - b}, {x, y + b}, {x + a, y - b}};
  g.DrawLines(&pen, pts, 3);
}

void CheckMark(HDC dc, int cx, int cy, COLORREF c) {
  Gdiplus::Graphics g(dc);
  g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
  Gdiplus::Pen pen(G(c), (Gdiplus::REAL)ui::S(2));
  pen.SetStartCap(Gdiplus::LineCapRound);
  pen.SetEndCap(Gdiplus::LineCapRound);
  pen.SetLineJoin(Gdiplus::LineJoinRound);
  const Gdiplus::REAL u = (Gdiplus::REAL)ui::S(1);
  const Gdiplus::REAL x = (Gdiplus::REAL)cx, y = (Gdiplus::REAL)cy;
  Gdiplus::PointF pts[3] = {{x - 5 * u, y}, {x - 1.5f * u, y + 3.5f * u}, {x + 5 * u, y - 4 * u}};
  g.DrawLines(&pen, pts, 3);
}

std::wstring WindowText(HWND h) {
  int n = GetWindowTextLengthW(h);
  std::wstring t((size_t)n, L'\0');
  if (n) GetWindowTextW(h, t.data(), n + 1);
  return t;
}

void DrawButton(const DRAWITEMSTRUCT* d, const Ctl& c) {
  MemDC m(d->hDC, d->rcItem);
  FillRect(m.dc, &d->rcItem, ui::Brush(c.atras));
  const bool press = (d->itemState & ODS_SELECTED) != 0;
  const bool foco = (d->itemState & ODS_FOCUS) != 0 && (d->itemState & ODS_NOFOCUSRECT) == 0;
  const bool off = (d->itemState & ODS_DISABLED) != 0;
  COLORREF fill, borda, texto;
  if (c.estilo == ui::Botao::Primario) {
    fill = press ? RGB(104, 111, 232) : c.hover ? ui::cor::DestaqueHover : ui::cor::Destaque;
    borda = foco ? RGB(255, 255, 255) : fill;
    texto = ui::cor::DestaqueTexto;
  } else {
    fill = press ? ui::cor::Borda : c.hover ? ui::cor::CampoHover : ui::cor::Campo;
    borda = foco ? ui::cor::Destaque : ui::cor::Borda;
    texto = ui::cor::Texto;
  }
  if (off) { fill = ui::cor::Campo; borda = ui::cor::Borda; texto = ui::cor::Suave; }
  ui::RoundRect(m.dc, d->rcItem, ui::S(6), fill, borda);
  ui::Text(m.dc, WindowText(d->hwndItem), d->rcItem,
           c.estilo == ui::Botao::Primario ? ui::Fonte::Negrito : ui::Fonte::Corpo, texto,
           DT_CENTER | DT_SINGLELINE | DT_VCENTER);
}

void DrawToggle(const DRAWITEMSTRUCT* d, const Ctl& c) {
  MemDC m(d->hDC, d->rcItem);
  FillRect(m.dc, &d->rcItem, ui::Brush(c.atras));
  const bool foco = (d->itemState & ODS_FOCUS) != 0 && (d->itemState & ODS_NOFOCUSRECT) == 0;
  const int tw = ui::S(36), th = ui::S(20);
  const int top = (d->rcItem.top + d->rcItem.bottom - th) / 2;
  RECT trilho{d->rcItem.left + 1, top, d->rcItem.left + 1 + tw, top + th};
  const COLORREF fill = c.marcado ? (c.hover ? ui::cor::DestaqueHover : ui::cor::Destaque)
                                  : (c.hover ? ui::cor::CampoHover : ui::cor::Campo);
  ui::RoundRect(m.dc, trilho, th / 2, fill, foco ? RGB(255, 255, 255) : c.marcado ? fill : ui::cor::Borda);
  const int k = th - ui::S(8);
  const int kx = c.marcado ? trilho.right - ui::S(4) - k : trilho.left + ui::S(4);
  RECT knob{kx, top + ui::S(4), kx + k, top + ui::S(4) + k};
  const COLORREF kc = c.marcado ? ui::cor::DestaqueTexto : ui::cor::Suave;
  ui::RoundRect(m.dc, knob, k / 2, kc, kc, false);
  RECT tr{trilho.right + ui::S(12), d->rcItem.top, d->rcItem.right, d->rcItem.bottom};
  ui::Text(m.dc, WindowText(d->hwndItem), tr, ui::Fonte::Corpo, ui::cor::Texto);
}

void DrawComboItem(const DRAWITEMSTRUCT* d) {
  const bool campo = (d->itemState & ODS_COMBOBOXEDIT) != 0;
  const bool sel = (d->itemState & ODS_SELECTED) != 0 && !campo;
  FillRect(d->hDC, &d->rcItem, ui::Brush(sel ? ui::cor::Selecao : ui::cor::Campo));
  if (d->itemID == (UINT)-1) return;
  const LRESULT n = SendMessageW(d->hwndItem, CB_GETLBTEXTLEN, d->itemID, 0);
  if (n == CB_ERR) return;
  std::wstring t((size_t)n, L'\0');
  SendMessageW(d->hwndItem, CB_GETLBTEXT, d->itemID, (LPARAM)t.data());
  RECT r = d->rcItem;
  r.left += campo ? ui::S(4) : ui::S(10);
  r.right -= ui::S(6);
  SetBkMode(d->hDC, TRANSPARENT);
  ui::Text(d->hDC, t, r, ui::Fonte::Corpo, ui::cor::Texto,
           DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
}

int MenuLargura(HWND owner, const ui::MenuItem& it) {
  HDC dc = GetDC(owner);
  HGDIOBJ old = SelectObject(dc, ui::Font(it.titulo ? ui::Fonte::Pequena : ui::Fonte::Corpo));
  SIZE s{};
  GetTextExtentPoint32W(dc, it.texto.c_str(), (int)it.texto.size(), &s);
  SelectObject(dc, old);
  ReleaseDC(owner, dc);
  return s.cx + ui::S(36) + ui::S(28);
}

void DrawMenuItem(const DRAWITEMSTRUCT* d) {
  const auto* it = (const ui::MenuItem*)d->itemData;
  if (!it) return;
  MemDC m(d->hDC, d->rcItem);
  FillRect(m.dc, &d->rcItem, ui::Brush(ui::cor::Cartao));
  RECT r = d->rcItem;
  if (it->id == 0 && !it->titulo) {
    RECT l{r.left + ui::S(10), (r.top + r.bottom) / 2, r.right - ui::S(10), (r.top + r.bottom) / 2 + 1};
    FillRect(m.dc, &l, ui::Brush(ui::cor::Borda));
    return;
  }
  if (it->titulo) {
    RECT t{r.left + ui::S(14), r.top, r.right - ui::S(10), r.bottom};
    ui::Text(m.dc, it->texto, t, ui::Fonte::Pequena, ui::cor::Suave);
    return;
  }
  const bool sel = (d->itemState & ODS_SELECTED) != 0 && !it->desabilitado;
  if (sel) {
    RECT h{r.left + ui::S(4), r.top + ui::S(2), r.right - ui::S(4), r.bottom - ui::S(2)};
    ui::RoundRect(m.dc, h, ui::S(5), ui::cor::Selecao, ui::cor::Selecao, false);
  }
  if (it->marcado) CheckMark(m.dc, r.left + ui::S(19), (r.top + r.bottom) / 2, ui::cor::Destaque);
  RECT t{r.left + ui::S(36), r.top, r.right - ui::S(12), r.bottom};
  ui::Text(m.dc, it->texto, t, ui::Fonte::Corpo, it->desabilitado ? ui::cor::Suave : ui::cor::Texto,
           DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
}

void PaintCombo(HWND h, const Ctl& c) {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(h, &ps);
  RECT rc;
  GetClientRect(h, &rc);
  {
    MemDC m(dc, rc);
    FillRect(m.dc, &rc, ui::Brush(c.atras));
    const bool foco = GetFocus() == h;
    ui::RoundRect(m.dc, rc, ui::S(6), c.hover ? ui::cor::CampoHover : ui::cor::Campo,
                  foco ? ui::cor::Destaque : ui::cor::Borda);
    const LRESULT sel = SendMessageW(h, CB_GETCURSEL, 0, 0);
    if (sel != CB_ERR) {
      const LRESULT n = SendMessageW(h, CB_GETLBTEXTLEN, sel, 0);
      if (n != CB_ERR) {
        std::wstring t((size_t)n, L'\0');
        SendMessageW(h, CB_GETLBTEXT, sel, (LPARAM)t.data());
        RECT tr{rc.left + ui::S(10), rc.top, rc.right - ui::S(30), rc.bottom};
        ui::Text(m.dc, t, tr, ui::Fonte::Corpo, ui::cor::Texto,
                 DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
      }
    }
    Chevron(m.dc, rc.right - ui::S(17), (rc.top + rc.bottom) / 2, ui::cor::Suave);
  }
  EndPaint(h, &ps);
}

LRESULT CALLBACK Sub(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
  auto it = g_ctl.find(h);
  if (it != g_ctl.end()) {
    Ctl& c = it->second;
    switch (m) {
      case WM_MOUSEMOVE:
        if (!c.hover && c.tipo != Tipo::Edit && c.tipo != Tipo::Lista) {
          c.hover = true;
          TRACKMOUSEEVENT t{sizeof(t), TME_LEAVE, h, 0};
          TrackMouseEvent(&t);
          InvalidateRect(h, nullptr, FALSE);
        }
        break;
      case WM_MOUSELEAVE:
        c.hover = false;
        InvalidateRect(h, nullptr, FALSE);
        break;
      case WM_LBUTTONDBLCLK:
        if (c.tipo == Tipo::Botao || c.tipo == Tipo::Toggle) m = WM_LBUTTONDOWN;  // clique rápido não se perde
        break;
      case WM_ERASEBKGND:
        if (c.tipo == Tipo::Botao || c.tipo == Tipo::Toggle || c.tipo == Tipo::Combo) return 1;
        break;
      case WM_PAINT:
        if (c.tipo == Tipo::Combo) { PaintCombo(h, c); return 0; }
        break;
      case WM_SETFOCUS:
      case WM_KILLFOCUS:
        if (c.tipo == Tipo::Combo) InvalidateRect(h, nullptr, FALSE);
        break;
    }
  }
  if (m == WM_NCDESTROY) {
    g_ctl.erase(h);
    RemoveWindowSubclass(h, Sub, id);
  }
  return DefSubclassProc(h, m, w, l);
}

HWND Register(HWND h, Ctl c) {
  if (!h) return h;
  g_ctl[h] = c;
  SetWindowSubclass(h, Sub, 1, 0);
  SendMessageW(h, WM_SETFONT, (WPARAM)ui::Font(ui::Fonte::Corpo), TRUE);
  return h;
}

// Moldura dos campos de texto: o EDIT fica sem borda dentro de uma caixa arredondada do pai.
void DrawFrames(HWND parent, HDC dc) {
  for (auto& [h, c] : g_ctl) {
    if (c.tipo != Tipo::Edit || GetParent(h) != parent) continue;
    ui::RoundRect(dc, c.caixa, ui::S(6), ui::cor::Campo, GetFocus() == h ? ui::cor::Destaque : ui::cor::Borda);
  }
}
}  // namespace

namespace ui {
void InitProcess() {
  if (g_init) return;
  g_init = true;
  if (HMODULE u32 = GetModuleHandleW(L"user32.dll")) {
    using Fn = BOOL(WINAPI*)(HANDLE);
    if (auto f = (Fn)GetProcAddress(u32, "SetProcessDpiAwarenessContext")) f((HANDLE)-2);  // SYSTEM_AWARE
    else SetProcessDPIAware();
  }
  HDC dc = GetDC(nullptr);
  g_dpi = GetDeviceCaps(dc, LOGPIXELSY);
  ReleaseDC(nullptr, dc);
  if (g_dpi < 96) g_dpi = 96;

  INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&icc);
  static ULONG_PTR token = 0;
  Gdiplus::GdiplusStartupInput in;
  Gdiplus::GdiplusStartup(&token, &in, nullptr);

  // Modo escuro dos controles nativos (rolagens, listas suspensas, moldura dos menus).
  // São exports por ordinal do uxtheme, os mesmos que o Explorer usa; se faltarem, segue sem.
  if (HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
    auto setMode = (int(WINAPI*)(int))GetProcAddress(ux, MAKEINTRESOURCEA(135));
    auto flush = (void(WINAPI*)())GetProcAddress(ux, MAKEINTRESOURCEA(136));
    g_allowDark = (bool(WINAPI*)(HWND, bool))GetProcAddress(ux, MAKEINTRESOURCEA(133));
    if (setMode) setMode(2);  // ForceDark
    if (flush) flush();
  }
}

int Dpi() { return g_dpi; }
int S(int px) { return MulDiv(px, g_dpi, 96); }

HFONT Font(Fonte f) {
  const int i = (int)f;
  if (!g_font[i]) {
    int px = 14, peso = FW_NORMAL;
    switch (f) {
      case Fonte::Corpo: break;
      case Fonte::Negrito: peso = FW_SEMIBOLD; break;
      case Fonte::Titulo: px = 20; peso = FW_SEMIBOLD; break;
      case Fonte::Pequena: px = 12; break;
    }
    g_font[i] = CreateFontW(-S(px), 0, 0, 0, peso, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                            CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
  }
  return g_font[i];
}

HBRUSH Brush(COLORREF c) {
  auto it = g_brush.find(c);
  if (it != g_brush.end()) return it->second;
  HBRUSH b = CreateSolidBrush(c);
  g_brush[c] = b;
  return b;
}

HWND CreateDarkWindow(const wchar_t* classe, const wchar_t* titulo, int cx, int cy, HWND owner, void* param) {
  const DWORD estilo = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;
  RECT r{0, 0, S(cx), S(cy)};
  AdjustWindowRectEx(&r, estilo, FALSE, 0);
  const int w = r.right - r.left, hgt = r.bottom - r.top;
  POINT p;
  GetCursorPos(&p);
  MONITORINFO mi{sizeof(mi)};
  GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
  const int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2;
  const int y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - hgt) / 2;
  HWND h = CreateWindowExW(0, classe, titulo, estilo, x, y, w, hgt, owner, nullptr, GetModuleHandleW(nullptr), param);
  if (!h) return nullptr;
  BOOL escuro = TRUE;
  DwmSetWindowAttribute(h, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &escuro, sizeof(escuro));
  COLORREF barra = cor::Fundo, borda = cor::Borda;
  DwmSetWindowAttribute(h, 35 /*DWMWA_CAPTION_COLOR*/, &barra, sizeof(barra));
  DwmSetWindowAttribute(h, 34 /*DWMWA_BORDER_COLOR*/, &borda, sizeof(borda));
  ShowWindow(h, SW_SHOW);
  SetForegroundWindow(h);
  UpdateWindow(h);
  return h;
}

void RunModal(HWND h) {
  MSG m;
  while (IsWindow(h)) {
    const BOOL r = GetMessageW(&m, nullptr, 0, 0);
    if (r <= 0) {  // o app está encerrando com a janela aberta: fecha e repassa o WM_QUIT
      if (IsWindow(h)) DestroyWindow(h);
      if (r == 0) PostQuitMessage((int)m.wParam);
      return;
    }
    if (!IsDialogMessageW(h, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }
}

void WakeModal() { PostThreadMessageW(GetCurrentThreadId(), WM_NULL, 0, 0); }

void RoundRect(HDC dc, const RECT& r, int raio, COLORREF fill, COLORREF borda, bool comBorda) {
  Gdiplus::Graphics g(dc);
  g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
  g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
  const Gdiplus::REAL x = (Gdiplus::REAL)r.left + 0.5f, y = (Gdiplus::REAL)r.top + 0.5f;
  const Gdiplus::REAL w = (Gdiplus::REAL)(r.right - r.left) - 1.0f, h = (Gdiplus::REAL)(r.bottom - r.top) - 1.0f;
  Gdiplus::REAL d = (Gdiplus::REAL)raio * 2.0f;
  if (d > w) d = w;
  if (d > h) d = h;
  Gdiplus::GraphicsPath p;
  if (d < 1.0f) {
    p.AddRectangle(Gdiplus::RectF(x, y, w, h));
  } else {
    p.AddArc(x, y, d, d, 180, 90);
    p.AddArc(x + w - d, y, d, d, 270, 90);
    p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    p.AddArc(x, y + h - d, d, d, 90, 90);
    p.CloseFigure();
  }
  Gdiplus::SolidBrush b(G(fill));
  g.FillPath(&b, &p);
  if (comBorda) {
    Gdiplus::Pen pen(G(borda), 1.0f);
    g.DrawPath(&pen, &p);
  }
}

void Text(HDC dc, const std::wstring& t, RECT r, Fonte f, COLORREF c, UINT fmt) {
  HGDIOBJ old = SelectObject(dc, Font(f));
  SetBkMode(dc, TRANSPARENT);
  SetTextColor(dc, c);
  DrawTextW(dc, t.c_str(), (int)t.size(), &r, fmt);
  SelectObject(dc, old);
}

int TextHeight(HDC dc, const std::wstring& t, int largura, Fonte f, UINT fmt) {
  HGDIOBJ old = SelectObject(dc, Font(f));
  RECT r{0, 0, largura, 0};
  DrawTextW(dc, t.c_str(), (int)t.size(), &r, fmt | DT_CALCRECT);
  SelectObject(dc, old);
  return r.bottom;
}

HWND AddButton(HWND parent, int id, const wchar_t* t, RECT r, Botao estilo, COLORREF atras) {
  HWND h = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                           r.left, r.top, r.right - r.left, r.bottom - r.top, parent, (HMENU)(INT_PTR)id, nullptr, nullptr);
  Ctl c;
  c.tipo = Tipo::Botao;
  c.estilo = estilo;
  c.atras = atras;
  return Register(h, c);
}

HWND AddToggle(HWND parent, int id, const wchar_t* t, RECT r, COLORREF atras) {
  HWND h = CreateWindowExW(0, L"BUTTON", t, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                           r.left, r.top, r.right - r.left, r.bottom - r.top, parent, (HMENU)(INT_PTR)id, nullptr, nullptr);
  Ctl c;
  c.tipo = Tipo::Toggle;
  c.atras = atras;
  return Register(h, c);
}

HWND AddEdit(HWND parent, int id, RECT r, COLORREF atras) {
  HDC dc = GetDC(parent);
  HGDIOBJ old = SelectObject(dc, Font(Fonte::Corpo));
  TEXTMETRICW tm{};
  GetTextMetricsW(dc, &tm);
  SelectObject(dc, old);
  ReleaseDC(parent, dc);
  const int th = tm.tmHeight;
  const int y = r.top + (r.bottom - r.top - th) / 2;
  HWND h = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                           r.left + S(10), y, r.right - r.left - S(20), th, parent, (HMENU)(INT_PTR)id, nullptr, nullptr);
  Ctl c;
  c.tipo = Tipo::Edit;
  c.atras = atras;
  c.caixa = r;
  return Register(h, c);
}

HWND AddCombo(HWND parent, int id, RECT r, COLORREF atras) {
  HWND h = CreateWindowExW(0, L"COMBOBOX", L"",
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                           r.left, r.top, r.right - r.left, S(320), parent, (HMENU)(INT_PTR)id, nullptr, nullptr);
  if (!h) return h;
  // a altura do campo vem da altura do item -1; ajusta até bater com a caixa pedida
  const int alvo = r.bottom - r.top;
  int item = alvo - 6;
  for (int i = 0; i < 3; ++i) {
    SendMessageW(h, CB_SETITEMHEIGHT, (WPARAM)-1, item);
    RECT wr;
    GetWindowRect(h, &wr);
    const int dif = alvo - (wr.bottom - wr.top);
    if (dif == 0) break;
    item += dif;
  }
  SendMessageW(h, CB_SETITEMHEIGHT, 0, S(30));
  COMBOBOXINFO ci{sizeof(ci)};
  if (GetComboBoxInfo(h, &ci) && ci.hwndList) DarkScroll(ci.hwndList);
  Ctl c;
  c.tipo = Tipo::Combo;
  c.atras = atras;
  return Register(h, c);
}

HWND AddList(HWND parent, int id, RECT r, COLORREF atras, DWORD estiloExtra) {
  HWND h = CreateWindowExW(0, L"LISTBOX", L"",
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY | estiloExtra,
                           r.left, r.top, r.right - r.left, r.bottom - r.top, parent, (HMENU)(INT_PTR)id, nullptr, nullptr);
  if (!h) return h;
  DarkScroll(h);
  Ctl c;
  c.tipo = Tipo::Lista;
  c.atras = atras;
  return Register(h, c);
}

bool Checked(HWND toggle) {
  auto it = g_ctl.find(toggle);
  return it != g_ctl.end() && it->second.marcado;
}

void SetChecked(HWND toggle, bool on) {
  auto it = g_ctl.find(toggle);
  if (it == g_ctl.end()) return;
  it->second.marcado = on;
  InvalidateRect(toggle, nullptr, FALSE);
}

bool HandleMessage(HWND h, UINT m, WPARAM w, LPARAM l, LRESULT* res) {
  switch (m) {
    case WM_ERASEBKGND:
      *res = 1;
      return true;
    case WM_CTLCOLOREDIT: {
      SetTextColor((HDC)w, cor::Texto);
      SetBkColor((HDC)w, cor::Campo);
      *res = (LRESULT)Brush(cor::Campo);
      return true;
    }
    case WM_CTLCOLORLISTBOX: {
      COLORREF bg = cor::Campo;
      auto it = g_ctl.find((HWND)l);
      if (it != g_ctl.end() && it->second.tipo == Tipo::Lista) bg = it->second.atras;
      SetTextColor((HDC)w, cor::Texto);
      SetBkColor((HDC)w, bg);
      *res = (LRESULT)Brush(bg);
      return true;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN: {
      SetTextColor((HDC)w, cor::Texto);
      SetBkMode((HDC)w, TRANSPARENT);
      *res = (LRESULT)Brush(cor::Fundo);
      return true;
    }
    case WM_MEASUREITEM: {
      auto* mi = (MEASUREITEMSTRUCT*)l;
      if (mi->CtlType == ODT_COMBOBOX) {
        if (mi->itemID != (UINT)-1) mi->itemHeight = (UINT)S(30);
        *res = TRUE;
        return true;
      }
      if (mi->CtlType == ODT_MENU) {
        const auto* it = (const MenuItem*)mi->itemData;
        if (!it) return false;
        if (it->id == 0 && !it->titulo) { mi->itemWidth = (UINT)S(40); mi->itemHeight = (UINT)S(9); }
        else { mi->itemWidth = (UINT)MenuLargura(h, *it); mi->itemHeight = (UINT)S(it->titulo ? 28 : 32); }
        *res = TRUE;
        return true;
      }
      return false;
    }
    case WM_DRAWITEM: {
      const auto* d = (const DRAWITEMSTRUCT*)l;
      if (d->CtlType == ODT_MENU) { DrawMenuItem(d); *res = TRUE; return true; }
      if (d->CtlType == ODT_COMBOBOX) { DrawComboItem(d); *res = TRUE; return true; }
      if (d->CtlType == ODT_BUTTON) {
        auto it = g_ctl.find(d->hwndItem);
        if (it == g_ctl.end()) return false;
        if (it->second.tipo == Tipo::Toggle) DrawToggle(d, it->second);
        else DrawButton(d, it->second);
        *res = TRUE;
        return true;
      }
      return false;
    }
    case WM_COMMAND: {
      auto it = g_ctl.find((HWND)l);
      if (it == g_ctl.end()) return false;
      Ctl& c = it->second;
      const WORD cod = HIWORD(w);
      if (c.tipo == Tipo::Toggle && cod == BN_CLICKED) {
        c.marcado = !c.marcado;
        InvalidateRect((HWND)l, nullptr, FALSE);
      } else if (c.tipo == Tipo::Edit && (cod == EN_SETFOCUS || cod == EN_KILLFOCUS)) {
        InvalidateRect(h, &c.caixa, FALSE);
      } else if (c.tipo == Tipo::Combo) {
        InvalidateRect((HWND)l, nullptr, FALSE);
      }
      return false;  // o dono ainda recebe o comando
    }
  }
  return false;
}

UINT PopupMenu(HWND owner, POINT p, const MenuItem* itens, int n) {
  HMENU menu = CreatePopupMenu();
  for (int i = 0; i < n; ++i) {
    const MenuItem& it = itens[i];
    UINT flags = MF_OWNERDRAW;
    if (it.id == 0 && !it.titulo) flags |= MF_SEPARATOR;
    if (it.titulo || it.desabilitado) flags |= MF_DISABLED;
    AppendMenuW(menu, flags, it.id, (LPCWSTR)&it);
  }
  MENUINFO info{sizeof(info)};
  info.fMask = MIM_BACKGROUND | MIM_APPLYTOSUBMENUS;
  info.hbrBack = Brush(cor::Cartao);
  SetMenuInfo(menu, &info);
  SetForegroundWindow(owner);
  const UINT id = (UINT)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, owner, nullptr);
  DestroyMenu(menu);
  PostMessageW(owner, WM_NULL, 0, 0);
  return id;
}

namespace detail {
HDC BeginBuffered(HWND h, PAINTSTRUCT& ps, COLORREF fundo, RECT& client) {
  g_buf.real = BeginPaint(h, &ps);
  GetClientRect(h, &client);
  g_buf.rc = client;
  g_buf.mem = CreateCompatibleDC(g_buf.real);
  g_buf.bmp = CreateCompatibleBitmap(g_buf.real, client.right, client.bottom);
  g_buf.old = SelectObject(g_buf.mem, g_buf.bmp);
  FillRect(g_buf.mem, &client, Brush(fundo));
  SetBkMode(g_buf.mem, TRANSPARENT);
  return g_buf.mem;
}

void EndBuffered(HWND h, PAINTSTRUCT& ps) {
  DrawFrames(h, g_buf.mem);
  BitBlt(g_buf.real, 0, 0, g_buf.rc.right, g_buf.rc.bottom, g_buf.mem, 0, 0, SRCCOPY);
  SelectObject(g_buf.mem, g_buf.old);
  DeleteObject(g_buf.bmp);
  DeleteDC(g_buf.mem);
  EndPaint(h, &ps);
}
}  // namespace detail
}  // namespace ui
