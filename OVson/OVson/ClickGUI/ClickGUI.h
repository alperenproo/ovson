#pragma once
#include <Windows.h>
#include <string>

namespace Render {
class ClickGUI {
public:
  static void init();
  static void render(HDC hdc);
  static void shutdown();
  static bool isOpen();
  static void toggle();
  static void setOpen(bool open);
  static void updateInput(HWND hwnd);
  static bool isTextFocused();
  static void handleMessage(UINT msg, WPARAM wParam, LPARAM lParam);
  static void handleScrollB(float mx, float my, int delta);
  static std::string getKeyName(int vk);
  static void resetLayoutB();
};
} // namespace Render
