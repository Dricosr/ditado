#include "gate.h"
#include "log.h"
#include "version.h"
#include <windows.h>
#include <bcrypt.h>
#include <dpapi.h>
#include <wininet.h>
#include <fstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace {
std::wstring U8(const std::string& s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, 0);
  if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
std::string W8(const std::wstring& w) {
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, 0);
  if (n) WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

struct Http {
  int status = 0;     // 0 = não conectou / sem resposta
  std::string body;
  std::string erro;   // detalhe de rede quando status == 0
};

// Uma chamada HTTP(S) com WinInet. connectMs curto no endereço local: se a EP2 não está
// na rede (fora de casa), o app desiste rápido e vai para o Gate.
// Os handles ficam com o Abort: quem interrompe (Fire) e quem termina (Release) fecham os
// mesmos handles uma única vez, sob o mesmo mutex.
Http Call(const wchar_t* method, const std::wstring& url, const std::wstring& headers, const std::string& body,
          DWORD connectMs, DWORD receiveMs, gate::Abort* abort = nullptr) {
  Http out;
  gate::Abort local;
  gate::Abort& ab = abort ? *abort : local;
  const std::wstring ua = U8(std::string("Ditado/") + DITADO_VERSION + " (Windows 11)");
  HINTERNET s = InternetOpenW(ua.c_str(), INTERNET_OPEN_TYPE_PRECONFIG, nullptr, nullptr, 0);
  if (!s) { out.erro = "InternetOpen " + std::to_string(GetLastError()); return out; }
  if (!ab.Hold(0, s)) { out.erro = "cancelado"; return out; }
  InternetSetOptionW(s, INTERNET_OPTION_CONNECT_TIMEOUT, &connectMs, 4);
  InternetSetOptionW(s, INTERNET_OPTION_RECEIVE_TIMEOUT, &receiveMs, 4);
  InternetSetOptionW(s, INTERNET_OPTION_SEND_TIMEOUT, &receiveMs, 4);
  URL_COMPONENTSW u{}; u.dwStructSize = sizeof(u);
  wchar_t host[256], path[2048];
  u.lpszHostName = host; u.dwHostNameLength = 255;
  u.lpszUrlPath = path; u.dwUrlPathLength = 2047;
  if (!InternetCrackUrlW(url.c_str(), (DWORD)url.size(), 0, &u)) {
    out.erro = "url inválida: " + W8(url);
    ab.Release();
    return out;
  }
  const bool https = u.nScheme == INTERNET_SCHEME_HTTPS;
  HINTERNET c = InternetConnectW(s, u.lpszHostName, u.nPort, nullptr, nullptr, INTERNET_SERVICE_HTTP, 0, 0);
  if (c && !ab.Hold(1, c)) c = nullptr;
  DWORD flags = INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_RELOAD | INTERNET_FLAG_KEEP_CONNECTION | (https ? INTERNET_FLAG_SECURE : 0);
  HINTERNET req = c ? HttpOpenRequestW(c, method, u.lpszUrlPath, nullptr, nullptr, nullptr, flags, 0) : nullptr;
  if (req && !ab.Hold(2, req)) req = nullptr;
  if (req && HttpSendRequestW(req, headers.empty() ? nullptr : headers.c_str(), (DWORD)headers.size(),
                              body.empty() ? nullptr : (void*)body.data(), (DWORD)body.size())) {
    DWORD code = 0, len = sizeof(code);
    HttpQueryInfoW(req, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &len, nullptr);
    out.status = (int)code;
    char b[4096];
    DWORD got = 0;
    while (InternetReadFile(req, b, sizeof b, &got) && got) out.body.append(b, got);
  } else {
    out.erro = "rede: " + std::to_string(GetLastError());
  }
  ab.Release();
  if (ab.Fired()) {  // interrompido no meio: o que chegou não vale como resposta
    out = Http{};
    out.erro = "cancelado";
  }
  return out;
}

std::wstring KeyPath() { return Config::Dir() + L"\\gate.key"; }

std::string LoadKey() {
  std::ifstream f(KeyPath(), std::ios::binary);
  if (!f) return {};
  std::string blob((std::istreambuf_iterator<char>(f)), {});
  DATA_BLOB in{(DWORD)blob.size(), (BYTE*)blob.data()}, out{};
  if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
  std::string key((char*)out.pbData, out.cbData);
  SecureZeroMemory(out.pbData, out.cbData);
  LocalFree(out.pbData);
  return key;
}

bool SaveKey(const std::string& key) {
  DATA_BLOB in{(DWORD)key.size(), (BYTE*)key.data()}, out{};
  if (!CryptProtectData(&in, L"ditado gate", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return false;
  const std::wstring p = KeyPath(), tmp = p + L".tmp";
  {
    std::ofstream f(tmp, std::ios::binary);
    f.write((const char*)out.pbData, out.cbData);
  }
  LocalFree(out.pbData);
  return MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

std::string RandomHex(size_t bytes) {
  std::string raw(bytes, '\0');
  BCryptGenRandom(nullptr, (PUCHAR)raw.data(), (ULONG)bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
  static const char* h = "0123456789abcdef";
  std::string out;
  for (unsigned char c : raw) { out += h[c >> 4]; out += h[c & 15]; }
  return out;
}

std::string NewCode() {
  static const char* alfabeto = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  unsigned char raw[6];
  BCryptGenRandom(nullptr, raw, sizeof raw, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
  std::string c;
  for (int i = 0; i < 6; i++) { if (i == 3) c += '-'; c += alfabeto[raw[i] % 32]; }
  return c;
}

std::wstring Trim(std::wstring s) {
  while (!s.empty() && (s.back() == L'/' || s.back() == L' ')) s.pop_back();
  return s;
}

// Uma tentativa num endereço: devolve o Result do contrato do gate.
gate::Result Tentar(const Config& cfg, const std::wstring& base, const std::string& key, const std::string& wav,
                    DWORD connectMs, const char* via, gate::Abort* abort) {
  gate::Result r;
  r.via = via;
  const std::wstring url = Trim(base) + L"/v1/transcricao?" + U8(cfg.ToQuery());  // query é ascii puro
  std::wstring hdr = L"Content-Type: audio/wav\r\nX-Gate-App: " + U8(cfg.app) + L"\r\n";
  if (!key.empty()) hdr += L"X-Agent-Key: " + U8(key) + L"\r\n";
  if (lg::Verbose())
    lg::Info(std::string("→ enviado (") + via + "): POST " + W8(url) + " corpo=" + std::to_string(wav.size()) + " bytes");
  const Http h = Call(L"POST", url, hdr, wav, connectMs, (DWORD)cfg.timeout_ms + 5000, abort);
  r.status = h.status;
  if (abort && abort->Fired()) {
    r.erro = "cancelado";
    r.detail = "transcrição interrompida";
    if (lg::Verbose()) lg::Info(std::string("interrompido (") + via + "): pedido abandonado antes da resposta");
    return r;
  }
  if (h.status == 0) {
    r.erro = "conexao";
    r.detail = h.erro + " url=" + W8(Trim(base));
    return r;
  }
  if (lg::Verbose()) lg::Info(std::string("← recebido (") + via + "): HTTP " + std::to_string(h.status) + " " + (h.body.size() > 2000 ? h.body.substr(0, 2000) + "…" : h.body));
  json j = json::parse(h.body, nullptr, false);
  if (j.is_discarded() || !j.is_object()) j = json::object();
  if (j.contains("error") && j["error"].is_string()) r.erro = j["error"].get<std::string>();
  if (j.contains("detail") && j["detail"].is_string()) r.detail = j["detail"].get<std::string>();
  if (j.contains("jobId") && j["jobId"].is_string()) r.jobId = j["jobId"].get<std::string>();
  r.ok = h.status < 300 && j.contains("texto") && j["texto"].is_string();
  if (r.ok) {
    r.texto = U8(j["texto"].get<std::string>());
    r.semFala = j.value("semFala", false);
    lg::Info(std::string("transcrito ok via ") + via + " jobId=" + r.jobId);
  } else if (r.erro.empty()) {
    r.erro = h.status >= 500 ? "engine_error" : "resposta_inesperada";
    r.detail = "HTTP " + std::to_string(h.status);
  }
  return r;
}

// Vale a pena tentar o Gate? Só quando o local não respondeu ou quebrou do lado dele.
bool Reserva(const gate::Result& r) {
  if (r.ok) return false;
  return r.status == 0 || r.status >= 500;
}
}  // namespace

namespace gate {
void Abort::CloseAll() {
  // Da requisição para a sessão: fechar a requisição é o que solta a chamada bloqueada.
  for (int i = 2; i >= 0; i--) {
    if (handles_[i]) InternetCloseHandle((HINTERNET)handles_[i]);
    handles_[i] = nullptr;
  }
}

void Abort::Fire() {
  std::lock_guard lock(mu_);
  fired_ = true;
  CloseAll();
}

bool Abort::Fired() const {
  std::lock_guard lock(mu_);
  return fired_;
}

bool Abort::Hold(int slot, void* handle) {
  std::lock_guard lock(mu_);
  if (fired_) {
    InternetCloseHandle((HINTERNET)handle);
    CloseAll();
    return false;
  }
  handles_[slot] = handle;
  return true;
}

void Abort::Release() {
  std::lock_guard lock(mu_);
  CloseAll();
}

Result Transcrever(const Config& cfg, const std::string& wav, Abort* abort) {
  Result local = Tentar(cfg, cfg.url, {}, wav, 1500, "local", abort);
  if (abort && abort->Fired()) return local;  // interrompido: não vai para a reserva
  if (!Reserva(local) || !cfg.reserva || cfg.url_reserva.empty()) return local;
  const std::string key = LoadKey();
  if (key.empty()) {
    lg::Info("local falhou (" + local.erro + ") e o Gate não está pareado: sem reserva");
    local.detail += " · pareie com o Gate (menu da bandeja) para ter reserva";
    return local;
  }
  lg::Info("local falhou (" + local.erro + " " + local.detail + "): tentando o Gate");
  Result viaGate = Tentar(cfg, cfg.url_reserva, key, wav, 8000, "gate", abort);
  if (!viaGate.ok && viaGate.status == 0) viaGate.detail = "local: " + local.erro + " · gate: " + viaGate.detail;
  return viaGate;
}

bool Pareado() { return !LoadKey().empty(); }

std::string Parear(const Config& cfg, const std::function<void(const std::wstring&)>& mostrarCodigo) {
  const std::wstring base = Trim(cfg.url_reserva);
  if (base.empty()) return "endereço do Gate vazio (url_reserva)";
  wchar_t pc[MAX_COMPUTERNAME_LENGTH + 1];
  DWORD pcLen = MAX_COMPUTERNAME_LENGTH + 1;
  GetComputerNameW(pc, &pcLen);
  const std::string code = NewCode(), secret = RandomHex(32);
  const json pedido = {{"client", "gate-app"}, {"id", cfg.app}, {"code", code}, {"secret", secret},
                       {"hostname", W8(pc)}, {"version", DITADO_VERSION}};
  Http h = Call(L"POST", base + L"/pair", L"Content-Type: application/json\r\n", pedido.dump(), 8000, 15000);
  if (h.status != 200 && h.status != 201 && h.status != 202) return "Hub recusou o pedido (HTTP " + std::to_string(h.status) + ") " + h.erro;
  json j = json::parse(h.body, nullptr, false);
  std::string id;
  if (!j.is_discarded() && j.contains("data") && j["data"].contains("pairingId")) id = j["data"]["pairingId"].get<std::string>();
  if (id.empty()) return "Hub não devolveu o pedido";
  lg::Info("pareamento pedido: aprove 'gate-app · " + cfg.app + "' no /gate, código " + code);
  mostrarCodigo(U8(code));
  const std::wstring hdr = L"X-Pair-Secret: " + U8(secret) + L"\r\n";
  for (int i = 0; i < 180; i++) {  // 15 min, como o Hub
    Sleep(5000);
    Http s = Call(L"GET", base + L"/pair/" + U8(id), hdr, {}, 8000, 15000);
    if (s.status == 404) return "o pedido expirou";
    if (s.status != 200) continue;
    json e = json::parse(s.body, nullptr, false);
    if (e.is_discarded() || !e.contains("data")) continue;
    const std::string estado = e["data"].value("state", "");
    if (estado == "approved" && e["data"].contains("key") && e["data"]["key"].is_string()) {
      std::string key = e["data"]["key"].get<std::string>();
      const bool ok = SaveKey(key);
      SecureZeroMemory(key.data(), key.size());
      lg::Info(ok ? "pareado com o Gate" : "pareado, mas não consegui gravar a chave");
      return ok ? "" : "não consegui gravar a chave";
    }
    if (estado == "rejected") return "o pedido foi recusado no /gate";
    if (estado == "expired") return "o pedido expirou";
  }
  return "o pedido expirou";
}
}  // namespace gate
