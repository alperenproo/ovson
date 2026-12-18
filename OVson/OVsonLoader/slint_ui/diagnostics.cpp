#include "diagnostics.h"
#include "plugins.h"

#include <ShlObj.h>
#include <cstdio>
#include <fstream>

#pragma comment(lib, "Shell32.lib")

namespace Diagnostics {
namespace {

std::wstring ovsonDir() {
  wchar_t ad[MAX_PATH] = L"";
  if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, ad))) return L"";
  return std::wstring(ad) + L"\\OVson";
}

std::string utf8(const std::wstring &w) {
  if (w.empty()) return "";
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

std::string mb(size_t bytes) {
  char buf[32];
  sprintf_s(buf, "%.1f MB", bytes / (1024.0 * 1024.0));
  return buf;
}

bool fileExists(const std::wstring &p) {
  DWORD a = GetFileAttributesW(p.c_str());
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

int processBits(DWORD pid) {
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!h) return 0;
  int bits = 0;
  using Fn = BOOL(WINAPI *)(HANDLE, USHORT *, USHORT *);
  auto isWow64Process2 = (Fn)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process2");
  USHORT proc = 0, native = 0;
  if (isWow64Process2 && isWow64Process2(h, &proc, &native)) {
    bits = proc == IMAGE_FILE_MACHINE_UNKNOWN ? 64 : 32;
  } else {
    BOOL wow = FALSE;
    if (IsWow64Process(h, &wow)) bits = wow ? 32 : 64;
  }
  CloseHandle(h);
  return bits;
}

void logErrors(DWORD pid, int &count, std::string &last, bool &found) {
  count = 0;
  found = false;
  std::ifstream in(ovsonDir() + L"\\logs\\OVson_" + std::to_wstring(pid) + L".log", std::ios::binary);
  if (!in) return;
  found = true;
  std::string line;
  while (std::getline(in, line)) {
    if (line.find("[ERROR]") != std::string::npos) {
      ++count;
      if (!line.empty() && line.back() == '\r') line.pop_back();
      size_t at = line.find("[ERROR]");
      last = line.substr(at + 7);
      while (!last.empty() && last[0] == ' ') last.erase(0, 1);
      if (last.size() > 140) last = last.substr(0, 137) + "...";
    }
  }
}

int countFiles(const std::wstring &pattern) {
  int n = 0;
  WIN32_FIND_DATAW fd{};
  HANDLE find = FindFirstFileW(pattern.c_str(), &fd);
  if (find == INVALID_HANDLE_VALUE) return 0;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) ++n;
  } while (FindNextFileW(find, &fd));
  FindClose(find);
  return n;
}

} // namespace

std::vector<Check> run(const Input &in) {
  std::vector<Check> out;

  // the selected game
  if (in.gamePid == 0) {
    out.push_back({Level::Info, "No Minecraft window", "Start the game to check it as well."});
  } else {
    int bits = processBits(in.gamePid);
    if (bits == 32)
      out.push_back({Level::Bad, "32-bit Java", in.gameName + " runs on 32-bit Java; OVson needs 64-bit Java."});
    else if (bits == 64)
      out.push_back({Level::Ok, "64-bit Java", in.gameName + " (PID " + std::to_string(in.gamePid) + ")"});
    else
      out.push_back({Level::Warn, "Game process not readable",
                     "The loader cannot open PID " + std::to_string(in.gamePid) +
                         ". Run the loader as the same user as the game."});

    if (in.gameInjected) {
      int errors = 0;
      std::string last;
      bool found = false;
      logErrors(in.gamePid, errors, last, found);
      if (!found)
        out.push_back({Level::Warn, "No OVson log for this game", "The game counts as injected but OVson wrote no log for it."});
      else if (errors == 0)
        out.push_back({Level::Ok, "OVson running cleanly", "No errors in OVson_" + std::to_string(in.gamePid) + ".log."});
      else
        out.push_back({Level::Warn, std::to_string(errors) + (errors == 1 ? " error" : " errors") + " in the OVson log",
                       "Last: " + last});
    } else {
      out.push_back({Level::Info, "Not injected yet", "Inject to check OVson inside the game too."});
    }
  }

  // the payload
  if (in.payloadBytes == 0)
    out.push_back({Level::Bad, "Bundled OVson.dll missing", "Reinstall the loader."});
  else
    out.push_back({in.payloadHasUninject ? Level::Ok : Level::Warn, "Bundled OVson.dll",
                   mb(in.payloadBytes) + (in.payloadHasUninject ? ", supports uninject"
                                                                : ", old build without uninject")});

  // writing the payload: %TEMP%
  {
    wchar_t tempDir[MAX_PATH] = L"";
    GetTempPathW(MAX_PATH, tempDir);
    std::wstring probe = std::wstring(tempDir) + L"ovson_write_test.tmp";
    HANDLE f = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
      CloseHandle(f);
      ULARGE_INTEGER freeBytes{};
      GetDiskFreeSpaceExW(tempDir, &freeBytes, nullptr, nullptr);
      out.push_back({freeBytes.QuadPart < 64ULL * 1024 * 1024 ? Level::Warn : Level::Ok, "Temp folder writable",
                     mb((size_t)freeBytes.QuadPart) + " free"});
    } else {
      out.push_back({Level::Bad, "Temp folder not writable",
                     "The loader writes OVson.dll there before injecting; check %TEMP% and your antivirus."});
    }
  }

  {
    std::wstring dir = ovsonDir();
    bool api = fileExists(dir + L"\\OVsonAPI.jar");
    auto plugins = Plugins::scan();
    int problems = 0, off = 0;
    for (const auto &p : plugins) {
      if (!p.problem.empty()) ++problems;
      if (!p.enabled) ++off;
    }
    std::string detail = std::to_string(plugins.size()) + " installed, " + std::to_string(off) + " off";
    if (problems) detail += ", " + std::to_string(problems) + " failed to load (see Plugins)";
    if (!api) detail += "; plugin API appears after the first inject";
    out.push_back({problems ? Level::Warn : Level::Ok, "Plugins", detail});
  }

  {
    int dumps = countFiles(ovsonDir() + L"\\dumps\\OVson_*.dmp");
    if (dumps == 0)
      out.push_back({Level::Ok, "No crash dumps", "Nothing crashed recently."});
    else
      out.push_back({Level::Warn, std::to_string(dumps) + (dumps == 1 ? " crash dump" : " crash dumps"),
                     "From earlier sessions; report them from the banner on Home."});
  }

  out.push_back({in.slintRuntimePath.empty() ? Level::Info : Level::Ok, "Interface library",
                 in.slintRuntimePath.empty() ? "loaded from the loader's folder" : utf8(in.slintRuntimePath)});
  switch (in.updateSummary) {
    case 1: out.push_back({Level::Ok, "Loader up to date", "v" + in.loaderVersion}); break;
    case 2: out.push_back({Level::Warn, "Loader update available",
                           "v" + in.loaderVersion + " installed, " + in.latestVersion + " available"}); break;
    case 3: out.push_back({Level::Warn, "Update check failed", "v" + in.loaderVersion + "; see the banner on Home"}); break;
    default: out.push_back({Level::Info, "Loader version", "v" + in.loaderVersion + " (not checked yet)"}); break;
  }
  return out;
}

std::string report(const Input &in, const std::vector<Check> &checks) {
  std::string s = "OVson Loader v" + in.loaderVersion + " diagnostics\r\n";
  for (const auto &c : checks) {
    const char *tag = c.level == Level::Ok ? "OK  " : c.level == Level::Warn ? "WARN" : c.level == Level::Bad ? "FAIL" : "INFO";
    s += std::string("[") + tag + "] " + c.title + ": " + c.detail + "\r\n";
  }
  return s;
}

} // namespace Diagnostics
