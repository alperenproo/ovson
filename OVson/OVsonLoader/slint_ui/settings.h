#pragma once
#include <string>
namespace Settings {

struct Values {
    bool        autoInject       = false;
    bool        startWithWindows = false;
    bool        minimizeToTray   = true;
    bool        autoCheckUpdates = true;
    int         dllSlot          = 0;
    int         theme            = 0;  // 0 = follow Windows, 1 = light, 2 = dark
    std::wstring customDllPath;
    std::wstring lunarLogPath;
    std::wstring badlionLogPath;
    std::wstring legacyBadlionLogPath;
};

Values load();

void save(const Values &v);

void applyStartWithWindows(bool enable);

bool systemUsesDarkTheme();

} // namespace Settings
