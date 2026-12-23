// Envia um WAV de N MB pelo mesmo caminho do app (gate::Transcrever) a um servidor local.
// Uso: gate-size-test.exe <url> <MB>. A reserva (Hub) fica desligada: nada sai da maquina.
#include "gate.h"
#include <cstdio>
#include <cstdlib>
#include <string>

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  const std::string url = argv[1];
  Config cfg;
  cfg.url = std::wstring(url.begin(), url.end());
  cfg.reserva = false;
  cfg.log_local = false;
  const std::string wav((size_t)std::atoi(argv[2]) * 1024 * 1024, '\x01');
  const gate::Result r = gate::Transcrever(cfg, wav);
  printf("ok=%d status=%d erro=%s detail=%s\n", r.ok, r.status, r.erro.c_str(), r.detail.c_str());
  return r.ok ? 0 : 1;
}
