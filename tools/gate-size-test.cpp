// Envia um WAV de N MB pelo mesmo caminho do app (gate::Transcrever) a um servidor local.
// Uso: gate-size-test.exe <url> <MB | arquivo.wav> [url_reserva]. Sem o terceiro, a reserva fica desligada: nada sai da maquina.
#include "gate.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  const std::string url = argv[1];
  Config cfg;
  cfg.url = std::wstring(url.begin(), url.end());
  cfg.reserva = argc > 3;
  if (argc > 3) { const std::string r = argv[3]; cfg.url_reserva = std::wstring(r.begin(), r.end()); }
  cfg.log_local = false;
  std::string wav((size_t)std::atoi(argv[2]) * 1024 * 1024, '\x01');
  if (std::ifstream file{argv[2], std::ios::binary}) wav.assign(std::istreambuf_iterator<char>(file), {});
  const gate::Result r = gate::Transcrever(cfg, wav);
  printf("ok=%d status=%d via=%s erro=%s detail=%s texto=%ls\n", r.ok, r.status, r.via.c_str(), r.erro.c_str(), r.detail.c_str(), r.texto.c_str());
  return r.ok ? 0 : 1;
}
