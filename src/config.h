#pragma once
#include <string>

struct Config {
  std::wstring url = L"http://192.168.18.131:3060";                // local: EP2 direto (rede de casa)
  std::wstring url_reserva = L"http://127.0.0.1:4802/api/gate";   // reserva: o Gate (Hub), pelo login da máquina
  std::string idioma = "pt", modelo = "small", prompt, app = "ditado", label = "ditado";
  float threshold = 0.5f;
  int min_silence_ms = 300, speech_pad_ms = 100, beam = 1, timeout_ms = 120000;
  float max_speech_s = 30.f;
  bool palavras = false, mostrar_sem_fala = false, autostart = true;
  bool reserva = true;    // local falhou -> tenta o Gate
  bool log_local = true;  // fase de dev: grava entradas, áudio, enviado e recebido (desativável na UI)
  std::string tecla = "ctrl+shift+space", dispositivo, metodo_insercao = "unicode";
  static Config Load();
  void Save() const;
  std::string Dump() const;     // todas as opções (também vai para o log local)
  std::string ToQuery() const;
  static std::wstring Dir();
};
