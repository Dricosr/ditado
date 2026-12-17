#include "opencode_protocol.h"

#include <nlohmann/json.hpp>

namespace opencode_protocol {
bool ParseCommand(const std::string& line, Command& command, std::string& error) {
  command = {};
  error.clear();
  if (line.size() > 1024 * 1024) {
    error = "line_too_large";
    return false;
  }

  const auto j = nlohmann::json::parse(line, nullptr, false);
  if (!j.is_object()) {
    error = "invalid_json";
    return false;
  }
  if (j.contains("requestId") && j["requestId"].is_string())
    command.requestId = j["requestId"].get<std::string>();
  if (!j.contains("type") || !j["type"].is_string()) {
    error = "missing_type";
    return false;
  }
  command.type = j["type"].get<std::string>();

  if (command.type == "shutdown" || command.type == "status") return true;
  if (command.type != "start" && command.type != "stop" && command.type != "cancel") {
    error = "unknown_type";
    return false;
  }
  if (command.requestId.empty() || command.requestId.size() > 128) {
    error = "invalid_request_id";
    return false;
  }
  if (command.type == "start" && j.contains("language")) {
    if (!j["language"].is_string()) {
      error = "invalid_language";
      return false;
    }
    command.language = j["language"].get<std::string>();
    if (command.language.size() > 32) {
      error = "invalid_language";
      return false;
    }
  }
  return true;
}
}  // namespace opencode_protocol
