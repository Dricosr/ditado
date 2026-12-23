cmake_minimum_required(VERSION 3.28)
project(ditado VERSION 0.5.1 LANGUAGES CXX RC)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
configure_file(src/version.h.in ${CMAKE_BINARY_DIR}/gen/version.h @ONLY)

add_executable(ditado WIN32
  src/main.cpp
  src/log.cpp
  src/config.cpp
  src/tray.cpp
  src/ui.cpp
  src/hotkey.cpp
  src/settings.cpp
  src/audio.cpp
  src/gate.cpp
  src/inject.cpp
  src/history.cpp
  src/som.cpp
  src/opencode_protocol.cpp
  src/opencode_bridge.cpp
  src/app.rc
)
target_include_directories(ditado PRIVATE src ${CMAKE_BINARY_DIR}/gen third_party)
target_link_libraries(ditado PRIVATE
  comdlg32 ole32 shell32 user32 gdi32 wininet advapi32 winmm
  comctl32 dwmapi uxtheme gdiplus crypt32 bcrypt)
target_compile_features(ditado PRIVATE cxx_std_20)
target_compile_options(ditado PRIVATE /utf-8 /W4 /EHsc /permissive-)

include(CTest)
if(BUILD_TESTING)
  add_executable(opencode-protocol-test
    tools/opencode-protocol-test.cpp
    src/opencode_protocol.cpp
  )
  target_include_directories(opencode-protocol-test PRIVATE src third_party)
  target_compile_features(opencode-protocol-test PRIVATE cxx_std_20)
  target_compile_options(opencode-protocol-test PRIVATE /utf-8 /W4 /EHsc /permissive-)
  add_test(NAME opencode-protocol COMMAND opencode-protocol-test)

  add_executable(audio-thread-test
    tools/audio-thread-test.cpp
    src/audio.cpp
    src/log.cpp
  )
  target_include_directories(audio-thread-test PRIVATE src third_party)
  target_link_libraries(audio-thread-test PRIVATE ole32 user32)
  target_compile_features(audio-thread-test PRIVATE cxx_std_20)
  target_compile_options(audio-thread-test PRIVATE /utf-8 /W4 /EHsc /permissive-)

  # Envia um WAV maior que o antigo corte de 64 MB a um servidor local (tools/gate-size-test.cjs).
  add_executable(gate-size-test
    tools/gate-size-test.cpp
    src/gate.cpp
    src/config.cpp
    src/log.cpp
  )
  target_include_directories(gate-size-test PRIVATE src ${CMAKE_BINARY_DIR}/gen third_party)
  target_link_libraries(gate-size-test PRIVATE wininet advapi32 crypt32 bcrypt shell32 user32 ole32)
  target_compile_features(gate-size-test PRIVATE cxx_std_20)
  target_compile_options(gate-size-test PRIVATE /utf-8 /W4 /EHsc /permissive-)
endif()
