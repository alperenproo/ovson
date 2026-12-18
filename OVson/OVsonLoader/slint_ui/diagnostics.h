#pragma once
#include <Windows.h>
#include <string>
#include <vector>

namespace Diagnostics {

enum class Level { Ok = 0, Warn = 1, Bad = 2, Info = 3 };

struct Check {
  Level level;
  std::string title;
  std::string detail;
};

struct Input {
  DWORD gamePid = 0;               // the selected game, 0 if none
  std::string gameName;            // "Lunar 1.8.9"
  bool gameInjected = false;
  size_t payloadBytes = 0;         // embedded OVson.dll
  bool payloadHasUninject = false;
  std::wstring slintRuntimePath;
  std::string loaderVersion;
  int updateSummary = 0;           // as MainWindow.update-summary
  std::string latestVersion;
};

std::vector<Check> run(const Input &in);
std::string report(const Input &in, const std::vector<Check> &checks);

} // namespace Diagnostics
