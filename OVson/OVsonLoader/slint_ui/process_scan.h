#pragma once
#include <Windows.h>
#include <string>
#include <vector>
enum class McLauncher {
  Unknown,
  Vanilla,
  Lunar,
  Badlion,
  Forge,
  Optifine,
  PolyMC,
  OneClient,
};

struct MinecraftProcess {
  DWORD pid = 0;
  std::wstring windowTitle;
  std::wstring exeName;
  bool injected = false;

  McLauncher  launcher = McLauncher::Unknown;
  std::wstring exePath;
  std::wstring mcVersion;
  std::wstring modLoader;
  bool         supported = true;
  std::wstring unsupportedReason;
  uint64_t     privateMemBytes = 0;   // GetProcessMemoryInfo.PrivateUsage
  uint32_t     uptimeSeconds  = 0;    // since process creation
};

std::vector<MinecraftProcess> findMinecraftProcesses();
bool isAlreadyInjected(DWORD pid);
bool hasStaleOldDll(DWORD pid);

const char *launcherLabel(McLauncher l);

uint32_t launcherColor(McLauncher l);
