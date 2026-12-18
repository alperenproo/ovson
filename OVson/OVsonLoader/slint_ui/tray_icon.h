#pragma once
#include <Windows.h>
#include <functional>

namespace Tray {

void install(HWND owner,
             std::function<void()> onShow,
             std::function<void()> onQuit,
             std::function<void()> onMenu = {});

void notify(const wchar_t *title, const wchar_t *body);

void beginShutdown();
void uninstall();

} // namespace Tray
