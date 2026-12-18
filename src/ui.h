#pragma once
#include <windows.h>
#include <string>

// Kit de UI escura compartilhado pelas janelas do ditado (opções, histórico, menu da bandeja).
// Os controles são Win32 nativos, desenhados pelo próprio app para ter o mesmo visual em tudo.
namespace ui {
namespace cor {
constexpr COLORREF Fundo = RGB(24, 24, 27);
constexpr COLORREF Cartao = RGB(32, 32, 37);
constexpr COLORREF Campo = RGB(42, 42, 49);
constexpr COLORREF CampoHover = RGB(50, 50, 58);
constexpr COLORREF Borda = RGB(58, 58, 68);
constexpr COLORREF Texto = RGB(236, 236, 241);
constexpr COLORREF Suave = RGB(154, 154, 168);
constexpr COLORREF Destaque = RGB(124, 131, 255);
constexpr COLORREF DestaqueHover = RGB(146, 152, 255);
constexpr COLORREF DestaqueTexto = RGB(16, 16, 24);
constexpr COLORREF Selecao = RGB(46, 48, 72);
}  // namespace cor

enum class Fonte { Corpo, Negrito, Titulo, Pequena };
enum class Botao { Primario, Secundario };

// Uma vez por processo: DPI, tema escuro dos controles nativos e dos menus, GDI+.
void InitProcess();

int Dpi();
int S(int px);  // escala um valor de 96 dpi para o dpi do sistema
HFONT Font(Fonte f);
HBRUSH Brush(COLORREF c);

// Cria a janela já centralizada na tela do cursor, com barra de título escura.
// cx/cy são o tamanho da área cliente em pixels de 96 dpi.
HWND CreateDarkWindow(const wchar_t* classe, const wchar_t* titulo, int cx, int cy, HWND owner, void* param);
// Laço modal: retorna quando a janela é destruída (ou o app está encerrando).
void RunModal(HWND h);
// Chamar em WM_NCDESTROY da janela modal para acordar o RunModal.
void WakeModal();

// Pintura da janela: fundo, cartões e textos são desenhados pelo dono em um buffer.
struct Canvas {
  HDC dc;
  RECT client;
};
void RoundRect(HDC dc, const RECT& r, int raio, COLORREF fill, COLORREF borda, bool comBorda = true);
void Text(HDC dc, const std::wstring& t, RECT r, Fonte f, COLORREF c, UINT fmt = DT_LEFT | DT_SINGLELINE | DT_VCENTER);
int TextHeight(HDC dc, const std::wstring& t, int largura, Fonte f, UINT fmt);
// Pinta com buffer duplo: chama draw(canvas) e copia para a tela.
template <class F> void Paint(HWND h, COLORREF fundo, F draw);

// Controles. Todos recebem a cor do que está atrás deles (fundo ou cartão).
HWND AddButton(HWND parent, int id, const wchar_t* t, RECT r, Botao estilo, COLORREF atras);
HWND AddToggle(HWND parent, int id, const wchar_t* t, RECT r, COLORREF atras);
HWND AddEdit(HWND parent, int id, RECT r, COLORREF atras);   // r é a caixa externa (com borda)
HWND AddCombo(HWND parent, int id, RECT r, COLORREF atras);  // r é a caixa externa
// Lista com rolagem escura; quem cria desenha os itens (use LBS_OWNERDRAW* em estiloExtra).
HWND AddList(HWND parent, int id, RECT r, COLORREF atras, DWORD estiloExtra);
bool Checked(HWND toggle);
void SetChecked(HWND toggle, bool on);

// Encaminhe estas mensagens da janela dona; retorna true se tratou (resultado em *res).
bool HandleMessage(HWND h, UINT m, WPARAM w, LPARAM l, LRESULT* res);

// Menu de contexto escuro, desenhado pelo app.
struct MenuItem {
  UINT id = 0;               // 0 = separador
  std::wstring texto;
  bool marcado = false;
  bool desabilitado = false;
  bool titulo = false;       // linha de cabeçalho, não clicável
};
UINT PopupMenu(HWND owner, POINT p, const MenuItem* itens, int n);

namespace detail {
HDC BeginBuffered(HWND h, PAINTSTRUCT& ps, COLORREF fundo, RECT& client);
void EndBuffered(HWND h, PAINTSTRUCT& ps);
}  // namespace detail

template <class F> void Paint(HWND h, COLORREF fundo, F draw) {
  PAINTSTRUCT ps;
  Canvas c{};
  c.dc = detail::BeginBuffered(h, ps, fundo, c.client);
  draw(c);
  detail::EndBuffered(h, ps);
}
}  // namespace ui
