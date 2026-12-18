#pragma once

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <ShlObj.h>
#include <shellapi.h>
#include <jni.h>

#include "../Config/Config.h"
#include "../Java.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#pragma comment(lib, "Shell32.lib")

// disabled
#ifndef OVSON_LOBBY_DEBUG
#define OVSON_LOBBY_DEBUG 0
#endif

#include "Remap.h"
inline bool lobbyDebugOn() { return OVSON_LOBBY_DEBUG || Remap::active(); }

namespace OVson {
namespace LobbyDebug {

struct KeyState {
  std::string lastSig;
  std::string lastMessage;
  std::string tag;
  ULONGLONG lastWriteTick = 0;
  unsigned long long repeatCount = 0;
  unsigned long long changeCount = 0;
};

struct DiagnosticsCounters {
  std::atomic<unsigned long long> pollCalls{0};
  std::atomic<unsigned long long> pollBlockedUninit{0};
  std::atomic<unsigned long long> pollBlockedException{0};
  std::atomic<unsigned long long> tabEnqueued{0};
  std::atomic<unsigned long long> tabExecuted{0};
  std::atomic<unsigned long long> tabSkippedTabDisabled{0};
  std::atomic<unsigned long long> preGameEnqueued{0};
  std::atomic<unsigned long long> preGameExecuted{0};
};

struct InternalState {
  std::mutex mtx;
  HANDLE hFile = INVALID_HANDLE_VALUE;
  bool initialized = false;
  std::string logPathUtf8;
  std::wstring logPathWide;
  std::map<std::string, KeyState> keys;
  DiagnosticsCounters counters;
};

inline InternalState &state() {
  static InternalState s;
  return s;
}

inline DiagnosticsCounters &counters() { return state().counters; }

inline std::string wideToUtf8(const std::wstring &w) {
  if (w.empty())
    return "";
  int needed = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(),
                                   nullptr, 0, nullptr, nullptr);
  if (needed <= 0)
    return "";
  std::string out((size_t)needed, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], needed,
                      nullptr, nullptr);
  return out;
}

inline std::string escape(const std::string &s, size_t maxLen = 1600) {
  std::string out;
  out.reserve((s.size() < maxLen ? s.size() : maxLen) + 32);
  size_t limit = s.size() < maxLen ? s.size() : maxLen;
  for (size_t i = 0; i < limit; ++i) {
    unsigned char c = (unsigned char)s[i];
    if (c == '\n') {
      out += "\\n";
    } else if (c == '\r') {
      out += "\\r";
    } else if (c == '\t') {
      out += "\\t";
    } else if (c == 0xC2 && i + 1 < limit &&
               (unsigned char)s[i + 1] == 0xA7) {
      out += "\xC2\xA7";
      ++i;
    } else if (c == 0xA7) {
      out += "\xC2\xA7";
    } else if (c < 0x20 || c == 0x7F) {
      char hex[8];
      sprintf_s(hex, "\\x%02X", (unsigned int)c);
      out += hex;
    } else {
      out += (char)c;
    }
  }
  if (s.size() > maxLen) {
    char tail[64];
    sprintf_s(tail, "...(truncated, total=%zu)", s.size());
    out += tail;
  }
  return out;
}

inline std::string maskSensitiveCmdLine(const std::string &cmd) {
  std::string res = cmd;
  const char *sensitiveFlags[] = {"--accessToken", "--session", "--password",
                                  "accessToken"};
  for (const char *flag : sensitiveFlags) {
    size_t pos = 0;
    size_t flagLen = strlen(flag);
    while ((pos = res.find(flag, pos)) != std::string::npos) {
      size_t valStart = pos + flagLen;
      while (valStart < res.size() &&
             (res[valStart] == ' ' || res[valStart] == '=' ||
              res[valStart] == '"')) {
        ++valStart;
      }
      size_t valEnd = valStart;
      while (valEnd < res.size() && res[valEnd] != ' ' && res[valEnd] != '"') {
        ++valEnd;
      }
      if (valEnd > valStart) {
        res.replace(valStart, valEnd - valStart, "[MASKED]");
      }
      pos = valStart + 8;
    }
  }
  return res;
}

inline void rawWriteLocked(InternalState &st, const char *data, int len,
                           bool flushNow) {
  if (st.hFile == INVALID_HANDLE_VALUE || !data || len <= 0)
    return;
  DWORD written = 0;
  WriteFile(st.hFile, data, (DWORD)len, &written, nullptr);
  if (flushNow) {
    FlushFileBuffers(st.hFile);
  }
}

inline void ensureInitializedLocked(InternalState &st) {
  if (st.initialized)
    return;
  st.initialized = true;

  wchar_t baseDir[MAX_PATH] = L"";
  wchar_t targetPath[MAX_PATH] = L"";
  bool gotLocalAppData = SUCCEEDED(SHGetFolderPathW(
      nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, baseDir));

  if (gotLocalAppData && wcslen(baseDir) > 0) {
    wchar_t ovDir[MAX_PATH];
    swprintf_s(ovDir, L"%s\\OVson", baseDir);
    CreateDirectoryW(ovDir, nullptr);
    wchar_t logsDir[MAX_PATH];
    swprintf_s(logsDir, L"%s\\OVson\\logs", baseDir);
    CreateDirectoryW(logsDir, nullptr);
    swprintf_s(targetPath, L"%s\\lobby_detection_debug.log", logsDir);
  } else {
    wchar_t tmpDir[MAX_PATH] = L"";
    if (GetTempPathW(MAX_PATH, tmpDir) > 0) {
      swprintf_s(targetPath, L"%slobby_detection_debug.log", tmpDir);
    } else {
      wcscpy_s(targetPath, L"lobby_detection_debug.log");
    }
  }

  st.logPathWide = targetPath;
  st.logPathUtf8 = wideToUtf8(st.logPathWide);

  DWORD creationDisp = OPEN_ALWAYS;
  WIN32_FILE_ATTRIBUTE_DATA fad{};
  if (GetFileAttributesExW(targetPath, GetFileExInfoStandard, &fad)) {
    ULONGLONG sz = ((ULONGLONG)fad.nFileSizeHigh << 32) | fad.nFileSizeLow;
    if (sz > 5ULL * 1024ULL * 1024ULL) {
      creationDisp = CREATE_ALWAYS;
    }
  }

  st.hFile = CreateFileW(targetPath, GENERIC_WRITE,
                         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                         nullptr, creationDisp, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (st.hFile == INVALID_HANDLE_VALUE) {
    wchar_t tmpDir[MAX_PATH] = L"";
    if (GetTempPathW(MAX_PATH, tmpDir) > 0) {
      swprintf_s(targetPath, L"%slobby_detection_debug.log", tmpDir);
      st.logPathWide = targetPath;
      st.logPathUtf8 = wideToUtf8(st.logPathWide);
      st.hFile =
          CreateFileW(targetPath, GENERIC_WRITE,
                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                      nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
  }

  if (st.hFile != INVALID_HANDLE_VALUE && creationDisp == OPEN_ALWAYS) {
    SetFilePointer(st.hFile, 0, nullptr, FILE_END);
  }

  SYSTEMTIME sysTime;
  GetLocalTime(&sysTime);

  wchar_t exePathW[MAX_PATH] = L"";
  GetModuleFileNameW(nullptr, exePathW, MAX_PATH);
  std::string exePath = wideToUtf8(exePathW);

  const wchar_t *cmdW = GetCommandLineW();
  std::string cmdUtf8 =
      maskSensitiveCmdLine(cmdW ? wideToUtf8(cmdW) : std::string("<null>"));

  char header[8192];
  int n = sprintf_s(
      header,
      "\n======================================================================"
      "==========\n"
      "[%04d-%02d-%02d %02d:%02d:%02d.%03d] OVSON LOBBY DETECTION DEBUG "
      "SESSION START\n"
      "  PID=%lu | InitTID=%lu\n"
      "  LogPath=%s\n"
      "  ExePath=%s\n"
      "  CmdLine=%s\n"
      "  ForgeEnv=%d | lc=%p | lc->vm=%p | lc->jvmti=%p\n"
      "  Config: TabStats=%d | BetterTab=%d | PreGameChatStats=%d | Tags=%d | "
      "TeamReport=%d | OverlayMode='%s' | SpoofIP='%s' | GlobalDebug=%d | "
      "Debugging=%d\n"
      "========================================================================"
      "========\n",
      sysTime.wYear, sysTime.wMonth, sysTime.wDay, sysTime.wHour,
      sysTime.wMinute, sysTime.wSecond, sysTime.wMilliseconds,
      (unsigned long)GetCurrentProcessId(),
      (unsigned long)GetCurrentThreadId(), st.logPathUtf8.c_str(),
      exePath.c_str(), escape(cmdUtf8, 2500).c_str(),
      Config::isForgeEnvironment() ? 1 : 0, (void *)lc,
      (void *)(lc ? lc->vm : nullptr), (void *)(lc ? lc->jvmti : nullptr),
      Config::isTabEnabled() ? 1 : 0, Config::isBetterTabModeEnabled() ? 1 : 0,
      Config::isPreGameChatStatsEnabled() ? 1 : 0,
      Config::isTagsEnabled() ? 1 : 0, Config::isTeamReportEnabled() ? 1 : 0,
      Config::getOverlayMode().c_str(), Config::getSpoofIp().c_str(),
      Config::isGlobalDebugEnabled() ? 1 : 0, Config::isDebugging() ? 1 : 0);
  if (n > 0) {
    rawWriteLocked(st, header, n, true);
  }
}

inline std::string getLogPath() {
  InternalState &st = state();
  std::lock_guard<std::mutex> lock(st.mtx);
  ensureInitializedLocked(st);
  return st.logPathUtf8;
}

inline bool openLogInExplorer() {
  std::wstring widePath;
  {
    InternalState &st = state();
    std::lock_guard<std::mutex> lock(st.mtx);
    ensureInitializedLocked(st);
    if (st.hFile != INVALID_HANDLE_VALUE) {
      FlushFileBuffers(st.hFile);
    }
    widePath = st.logPathWide;
  }
  if (widePath.empty())
    return false;
  std::wstring params = L"/select,\"" + widePath + L"\"";
  HINSTANCE h = ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(),
                              nullptr, SW_SHOWNORMAL);
  return ((INT_PTR)h > 32);
}

inline void event(const char *tag, const char *fmt, ...) {
  if (!lobbyDebugOn()) return;
  if (!fmt)
    return;
  char body[6144];
  va_list args;
  va_start(args, fmt);
  vsnprintf(body, sizeof(body), fmt, args);
  va_end(args);
  body[sizeof(body) - 1] = '\0';

  SYSTEMTIME sysTime;
  GetLocalTime(&sysTime);

  char line[7168];
  int n = sprintf_s(
      line, "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [T:%lu] [EVENT:%s] %s\n",
      sysTime.wYear, sysTime.wMonth, sysTime.wDay, sysTime.wHour,
      sysTime.wMinute, sysTime.wSecond, sysTime.wMilliseconds,
      (unsigned long)GetCurrentThreadId(), tag ? tag : "INFO", body);
  if (n <= 0)
    return;

  InternalState &st = state();
  std::lock_guard<std::mutex> lock(st.mtx);
  ensureInitializedLocked(st);
  rawWriteLocked(st, line, n, true);
}

inline void stateChangeOrPeriodic(const char *key,
                                  const std::string &diffSignature,
                                  ULONGLONG heartbeatMs, const char *tag,
                                  const char *fmt, ...) {
  if (!lobbyDebugOn()) return;
  if (!key || !fmt)
    return;
  char body[6144];
  va_list args;
  va_start(args, fmt);
  vsnprintf(body, sizeof(body), fmt, args);
  va_end(args);
  body[sizeof(body) - 1] = '\0';

  ULONGLONG now = GetTickCount64();

  InternalState &st = state();
  std::lock_guard<std::mutex> lock(st.mtx);
  ensureInitializedLocked(st);

  KeyState &ks = st.keys[key];
  ks.tag = tag ? tag : key;
  ks.lastMessage = body;

  bool isFirst = (ks.changeCount == 0 && ks.repeatCount == 0);
  bool changed = isFirst || (ks.lastSig != diffSignature);

  if (changed) {
    unsigned long long prevRepeats = ks.repeatCount;
    ks.lastSig = diffSignature;
    ks.repeatCount = 1;
    ks.changeCount++;
    ks.lastWriteTick = now;

    SYSTEMTIME sysTime;
    GetLocalTime(&sysTime);

    char line[7168];
    int n = 0;
    if (isFirst) {
      n = sprintf_s(
          line, "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [T:%lu] [INIT:%s] %s\n",
          sysTime.wYear, sysTime.wMonth, sysTime.wDay, sysTime.wHour,
          sysTime.wMinute, sysTime.wSecond, sysTime.wMilliseconds,
          (unsigned long)GetCurrentThreadId(), tag ? tag : key, body);
    } else {
      n = sprintf_s(line,
                    "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [T:%lu] [DIFF:%s "
                    "#%llu (prev_repeats=%llu)] %s\n",
                    sysTime.wYear, sysTime.wMonth, sysTime.wDay, sysTime.wHour,
                    sysTime.wMinute, sysTime.wSecond, sysTime.wMilliseconds,
                    (unsigned long)GetCurrentThreadId(), tag ? tag : key,
                    ks.changeCount, prevRepeats, body);
    }
    if (n > 0) {
      rawWriteLocked(st, line, n, true);
    }
    return;
  }

  ks.repeatCount++;
  if (heartbeatMs > 0 && (now - ks.lastWriteTick >= heartbeatMs)) {
    ks.lastWriteTick = now;
    SYSTEMTIME sysTime;
    GetLocalTime(&sysTime);
    char line[7168];
    int n = sprintf_s(line,
                      "[%04d-%02d-%02d %02d:%02d:%02d.%03d] [T:%lu] [HB:%s "
                      "x%llu] %s\n",
                      sysTime.wYear, sysTime.wMonth, sysTime.wDay,
                      sysTime.wHour, sysTime.wMinute, sysTime.wSecond,
                      sysTime.wMilliseconds,
                      (unsigned long)GetCurrentThreadId(), tag ? tag : key,
                      ks.repeatCount, body);
    if (n > 0) {
      rawWriteLocked(st, line, n, false);
    }
  }
}

inline void periodicDiff(const char *key, ULONGLONG heartbeatMs,
                         const char *tag, const char *fmt, ...) {
  if (!lobbyDebugOn()) return;
  if (!key || !fmt)
    return;
  char body[6144];
  va_list args;
  va_start(args, fmt);
  vsnprintf(body, sizeof(body), fmt, args);
  va_end(args);
  body[sizeof(body) - 1] = '\0';

  stateChangeOrPeriodic(key, std::string(body), heartbeatMs, tag, "%s", body);
}

inline void dumpClassFields(const char *label, jclass cls) {
  if (!lobbyDebugOn()) return;
  if (!lc || !lc->jvmti || !cls) {
    event("JVMTI_FIELDS", "Cannot dump fields for %s: lc=%p jvmti=%p cls=%p",
          label ? label : "?", (void *)lc,
          (void *)(lc ? lc->jvmti : nullptr), (void *)cls);
    return;
  }
  jint fCount = 0;
  jfieldID *pF = nullptr;
  jvmtiError err = lc->jvmti->GetClassFields(cls, &fCount, &pF);
  if (err != JVMTI_ERROR_NONE || !pF) {
    event("JVMTI_FIELDS",
          "GetClassFields failed for %s: jvmtiError=%d count=%d",
          label ? label : "?", (int)err, (int)fCount);
    return;
  }
  std::string acc;
  acc.reserve(1024);
  for (int i = 0; i < fCount; ++i) {
    char *n = nullptr;
    char *s = nullptr;
    if (lc->jvmti->GetFieldName(cls, pF[i], &n, &s, nullptr) ==
        JVMTI_ERROR_NONE) {
      char item[256];
      sprintf_s(item, "[%d]%s:%s ", i, n ? n : "?", s ? s : "?");
      acc += item;
    }
    if (n)
      lc->jvmti->Deallocate((unsigned char *)n);
    if (s)
      lc->jvmti->Deallocate((unsigned char *)s);
  }
  lc->jvmti->Deallocate((unsigned char *)pF);
  event("JVMTI_FIELDS", "%s (count=%d): %s", label ? label : "?", (int)fCount,
        acc.c_str());
}

inline void dumpClassMethods(const char *label, jclass cls) {
  if (!lobbyDebugOn()) return;
  if (!lc || !lc->jvmti || !cls) {
    event("JVMTI_METHODS", "Cannot dump methods for %s: lc=%p jvmti=%p cls=%p",
          label ? label : "?", (void *)lc,
          (void *)(lc ? lc->jvmti : nullptr), (void *)cls);
    return;
  }
  jint mCount = 0;
  jmethodID *pM = nullptr;
  jvmtiError err = lc->jvmti->GetClassMethods(cls, &mCount, &pM);
  if (err != JVMTI_ERROR_NONE || !pM) {
    event("JVMTI_METHODS",
          "GetClassMethods failed for %s: jvmtiError=%d count=%d",
          label ? label : "?", (int)err, (int)mCount);
    return;
  }
  std::string acc;
  acc.reserve(2048);
  for (int i = 0; i < mCount; ++i) {
    char *n = nullptr;
    char *s = nullptr;
    if (lc->jvmti->GetMethodName(pM[i], &n, &s, nullptr) == JVMTI_ERROR_NONE) {
      char item[256];
      sprintf_s(item, "[%d]%s%s ", i, n ? n : "?", s ? s : "?");
      acc += item;
      if (acc.size() > 4500) {
        event("JVMTI_METHODS", "%s (part, total=%d): %s", label ? label : "?",
              (int)mCount, acc.c_str());
        acc.clear();
      }
    }
    if (n)
      lc->jvmti->Deallocate((unsigned char *)n);
    if (s)
      lc->jvmti->Deallocate((unsigned char *)s);
  }
  lc->jvmti->Deallocate((unsigned char *)pM);
  if (!acc.empty()) {
    event("JVMTI_METHODS", "%s (total=%d): %s", label ? label : "?",
          (int)mCount, acc.c_str());
  }
}

inline void dumpManualSnapshot(const char *reason, bool inHypixelGame,
                               bool inPreGameLobby, bool inReplay,
                               int lobbyGraceTicks, bool explicitLobbySignal,
                               bool trackerInitialized,
                               const std::string &localName,
                               const std::string &realName,
                               const std::string &localTeam) {
  if (!lobbyDebugOn()) return;
  InternalState &st = state();
  std::lock_guard<std::mutex> lock(st.mtx);
  ensureInitializedLocked(st);

  SYSTEMTIME sysTime;
  GetLocalTime(&sysTime);

  char buf[8192];
  int n = sprintf_s(
      buf,
      "\n---------------- MANUAL SNAPSHOT (%s) [%04d-%02d-%02d "
      "%02d:%02d:%02d.%03d] ----------------\n"
      "  States: g_inHypixelGame=%d | g_inPreGameLobby=%d | g_inReplay=%d | "
      "g_lobbyGraceTicks=%d | g_explicitLobbySignal=%d | g_initialized=%d\n"
      "  Identity: localName='%s' | realUsername='%s' | localTeam='%s'\n"
      "  Config: TabStats=%d | BetterTab=%d | PreGameChatStats=%d | "
      "ForgeEnv=%d | OverlayMode='%s' | SpoofIP='%s'\n"
      "  Counters: pollCalls=%llu (uninit=%llu, exc=%llu) | "
      "tabEnqueued=%llu / tabExecuted=%llu (skippedTabOff=%llu) | "
      "preGameEnqueued=%llu / preGameExecuted=%llu\n",
      reason ? reason : "manual", sysTime.wYear, sysTime.wMonth, sysTime.wDay,
      sysTime.wHour, sysTime.wMinute, sysTime.wSecond, sysTime.wMilliseconds,
      inHypixelGame ? 1 : 0, inPreGameLobby ? 1 : 0, inReplay ? 1 : 0,
      lobbyGraceTicks, explicitLobbySignal ? 1 : 0,
      trackerInitialized ? 1 : 0, escape(localName, 64).c_str(),
      escape(realName, 64).c_str(), escape(localTeam, 32).c_str(),
      Config::isTabEnabled() ? 1 : 0, Config::isBetterTabModeEnabled() ? 1 : 0,
      Config::isPreGameChatStatsEnabled() ? 1 : 0,
      Config::isForgeEnvironment() ? 1 : 0, Config::getOverlayMode().c_str(),
      escape(Config::getSpoofIp(), 64).c_str(),
      st.counters.pollCalls.load(), st.counters.pollBlockedUninit.load(),
      st.counters.pollBlockedException.load(), st.counters.tabEnqueued.load(),
      st.counters.tabExecuted.load(), st.counters.tabSkippedTabDisabled.load(),
      st.counters.preGameEnqueued.load(), st.counters.preGameExecuted.load());
  if (n > 0) {
    rawWriteLocked(st, buf, n, false);
  }

  for (const auto &kv : st.keys) {
    char kline[7168];
    int kn = sprintf_s(
        kline, "  [LAST %s (%s) changes=%llu repeats=%llu]: %s\n",
        kv.first.c_str(), kv.second.tag.c_str(), kv.second.changeCount,
        kv.second.repeatCount, kv.second.lastMessage.c_str());
    if (kn > 0) {
      rawWriteLocked(st, kline, kn, false);
    }
  }

  const char *footer =
      "------------------------------------------------------------------------"
      "--------\n";
  rawWriteLocked(st, footer, (int)strlen(footer), true);
}

} // namespace LobbyDebug
} // namespace OVson
