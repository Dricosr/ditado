#pragma once

namespace opencode_bridge {
// Child-process mode used by the OpenCode Desktop plugin. JSON Lines on
// stdin/stdout; no tray, global hotkey, pending replay or SendInput.
int Run();
}  // namespace opencode_bridge
