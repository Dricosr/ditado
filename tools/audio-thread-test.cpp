#include "audio.h"

#include <chrono>
#include <iostream>
#include <thread>

int main() {
  audio::Prepare(L"");
  if (!audio::Start(L"")) {
    std::cerr << "FAIL first Start busy=" << audio::LastStartBusy() << "\n";
    return 1;
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  std::thread([] { audio::Stop(); }).join();
  const auto first = audio::Flush();
  if (first.empty()) {
    std::cerr << "FAIL first capture is empty\n";
    return 1;
  }

  // A second start proves that Stop called from another thread did not leave
  // the named capture mutex owned by the caller or by the process.
  if (!audio::Start(L"")) {
    std::cerr << "FAIL second Start busy=" << audio::LastStartBusy() << "\n";
    return 1;
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(150));
  std::thread([] { audio::Stop(); }).join();
  const auto second = audio::Flush();
  if (second.empty()) {
    std::cerr << "FAIL second capture is empty\n";
    return 1;
  }

  std::cout << "PASS audio Start/Stop across threads; samples=" << first.size() << "," << second.size() << "\n";
  return 0;
}
