#pragma once

#include <windows.h>

#include <set>
#include <string>
#include <vector>

// Keyboard shortcuts via RegisterHotKey: while registered, no other program gets these keys (App
// therefore registers them only while the game has the focus, unless set otherwise). WM_HOTKEY is posted to the
// thread's message queue with wParam = id.
class HotkeyManager {
 public:
  ~HotkeyManager() { UnregisterAll(); }
  bool Register(int id, const std::string& spec);
  void UnregisterAll();
  static bool Parse(const std::string& spec, UINT& modifiers, UINT& vk);
  static std::string KeyName(UINT vk);                // "" if the key is not supported
  static std::string Format(UINT modifiers, UINT vk);  // e.g. "Ctrl+Alt+Numpad5"

 private:
  std::vector<int> ids_;
  std::set<std::string> reported_;  // failures already logged (hotkeys are registered again and again)
};
