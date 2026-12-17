#include "opencode_protocol.h"

#include <iostream>
#include <string>

namespace {
int failures = 0;

void Check(bool condition, const char* name) {
  if (condition) {
    std::cout << "PASS " << name << "\n";
  } else {
    std::cerr << "FAIL " << name << "\n";
    ++failures;
  }
}

opencode_protocol::Command Parse(const std::string& line, bool expected, const std::string& expectedError = "") {
  opencode_protocol::Command command;
  std::string error;
  const bool actual = opencode_protocol::ParseCommand(line, command, error);
  Check(actual == expected, line.c_str());
  Check(expected || error == expectedError, ("erro: " + expectedError).c_str());
  return command;
}
}  // namespace

int main() {
  const auto start = Parse(R"({"type":"start","requestId":"req-1","language":"pt"})", true);
  Check(start.type == "start" && start.requestId == "req-1" && start.language == "pt", "start fields");

  const auto stop = Parse(R"({"type":"stop","requestId":"req-2"})", true);
  Check(stop.type == "stop" && stop.requestId == "req-2", "stop fields");

  Parse(R"({"type":"cancel","requestId":"req-3"})", true);
  Parse(R"({"type":"shutdown"})", true);
  Parse(R"({"type":"status"})", true);
  Parse("not json", false, "invalid_json");
  Parse(R"([])", false, "invalid_json");
  Parse(R"({"requestId":"req-4"})", false, "missing_type");
  Parse(R"({"type":"other","requestId":"req-5"})", false, "unknown_type");
  Parse(R"({"type":"start"})", false, "invalid_request_id");
  Parse(R"({"type":"stop","requestId":""})", false, "invalid_request_id");
  Parse(R"({"type":"start","requestId":"req-6","language":1})", false, "invalid_language");

  const auto invalid = Parse(R"({"type":"start","requestId":"req-7","language":false})", false,
                             "invalid_language");
  Check(invalid.requestId == "req-7", "request id preserved on error");
  Parse(std::string(1024 * 1024 + 1, 'x'), false, "line_too_large");

  if (failures) {
    std::cerr << failures << " test(s) failed\n";
    return 1;
  }
  std::cout << "All protocol tests passed\n";
  return 0;
}
