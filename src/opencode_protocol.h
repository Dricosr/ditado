#pragma once

#include <string>

namespace opencode_protocol {
struct Command {
  std::string type;
  std::string requestId;
  std::string language;
};

// Parse one UTF-8 JSON command. The request id is preserved when available,
// even if another field is invalid, so the caller can route the error.
bool ParseCommand(const std::string& line, Command& command, std::string& error);
}  // namespace opencode_protocol
