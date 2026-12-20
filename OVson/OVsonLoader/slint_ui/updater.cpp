// See updater.h for the design overview.

#include "updater.h"
#include "../version.h"

#include <Windows.h>
#include <ShlObj.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "Shell32.lib")

namespace Updater {

const char *kBuildVersion = OVSON_LOADER_VERSION;

const char *kRepoOwner    = "alperenproo";
const char *kRepoName     = "ovson";
const char *kAssetName    = "OVsonLoader.exe";

namespace {
constexpr int kDownloadAttempts = 3;
constexpr long long kMaxExeBytes = 256LL * 1024 * 1024;

std::atomic<State>   s_state{State::Idle};
std::atomic<int>     s_downloadPct{0};
std::mutex           s_infoMutex;
Info                 s_info;
std::string          s_lastError;
std::atomic<bool>    s_stopping{false};
std::mutex           s_workerMutex;
std::vector<std::thread> s_workers;
std::atomic<bool>    s_installStarted{false};
bool                 s_rolledBack = false;
std::string          s_rolledBackVersion;

template <typename Fn> void startWorker(Fn &&fn) {
  if (s_stopping.load()) return;
  std::lock_guard<std::mutex> lock(s_workerMutex);
  if (!s_stopping.load())
    s_workers.emplace_back(std::forward<Fn>(fn));
}

void setError(const std::string &msg) {
  {
    std::lock_guard<std::mutex> lk(s_infoMutex);
    s_lastError = msg;
  }
  s_state.store(State::Failed);
}

std::wstring widen(const std::string &s) {
  if (s.empty()) return L"";
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

std::wstring exePath() {
  wchar_t path[MAX_PATH];
  DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
  return std::wstring(path, n);
}

std::wstring exeDir() {
  std::wstring p = exePath();
  size_t slash = p.find_last_of(L"\\/");
  return slash == std::wstring::npos ? L".\\" : p.substr(0, slash + 1);
}

std::wstring updateDir() {
  wchar_t buf[MAX_PATH] = L"";
  if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, buf)))
    return exeDir();
  std::wstring dir = std::wstring(buf) + L"\\OVson";
  CreateDirectoryW(dir.c_str(), nullptr);
  dir += L"\\update";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir + L"\\";
}

std::wstring markerPath() { return updateDir() + L"started.ok"; }


struct HttpResult {
  bool ok = false;           // request went through and status was 200
  DWORD status = 0;
  std::string error;
};

template <typename Sink>
HttpResult httpGet(const std::string &url, Sink &&sink, long long *expectedLength = nullptr) {
  HttpResult r;
  std::wstring wurl = widen(url);
  URL_COMPONENTS uc{};
  uc.dwStructSize = sizeof(uc);
  wchar_t host[256] = L"", path[2048] = L"";
  uc.lpszHostName = host;  uc.dwHostNameLength = 256;
  uc.lpszUrlPath = path;   uc.dwUrlPathLength = 2048;
  wchar_t extra[2048] = L"";
  uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 2048;
  if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) {
    r.error = "not an https address: " + url;
    return r;
  }
  std::wstring fullPath = std::wstring(path) + extra;

  HINTERNET session = WinHttpOpen(L"OVsonLoader-Updater/2.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session)
    session = WinHttpOpen(L"OVsonLoader-Updater/2.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                          WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!session) { r.error = "could not start an HTTP session"; return r; }
  WinHttpSetTimeouts(session, 10000, 10000, 15000, 30000);

  HINTERNET connect = WinHttpConnect(session, host, uc.nPort, 0);
  HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", fullPath.c_str(), nullptr,
                                                   WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                   WINHTTP_FLAG_SECURE) : nullptr;
  auto close = [&]() {
    if (request) WinHttpCloseHandle(request);
    if (connect) WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
  };
  if (!request) { r.error = "could not connect"; close(); return r; }

  WinHttpAddRequestHeaders(request, L"Accept: application/vnd.github+json, application/octet-stream\r\n",
                           (DWORD)-1L, WINHTTP_ADDREQ_FLAG_ADD);
  if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(request, nullptr)) {
    r.error = "no answer from " + std::string(host, host + wcslen(host)) +
              " (error " + std::to_string(GetLastError()) + ")";
    close();
    return r;
  }

  DWORD status = 0, sz = sizeof(status);
  WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
  r.status = status;
  if (status != 200) {
    r.error = status == 403 ? "GitHub refused the request (rate limit), try again later"
                            : "server answered HTTP " + std::to_string(status);
    close();
    return r;
  }
  if (expectedLength) {
    wchar_t lenBuf[32] = L"";
    DWORD lenSz = sizeof(lenBuf);
    *expectedLength = -1;
    if (WinHttpQueryHeaders(request, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                            lenBuf, &lenSz, WINHTTP_NO_HEADER_INDEX))
      *expectedLength = _wtoi64(lenBuf);
  }

  std::vector<char> buf(64 * 1024);
  for (;;) {
    if (s_stopping.load()) { r.error = "stopped"; close(); return r; }
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(request, &avail)) {
      r.error = "connection lost while downloading";
      close();
      return r;
    }
    if (avail == 0) break;  // done
    if (avail > buf.size()) buf.resize(avail);
    DWORD read = 0;
    if (!WinHttpReadData(request, buf.data(), avail, &read)) {
      r.error = "connection lost while downloading";
      close();
      return r;
    }
    if (read == 0) break;
    if (!sink(buf.data(), read)) { r.error = "download aborted"; close(); return r; }
  }
  close();
  r.ok = true;
  return r;
}

HttpResult httpGetString(const std::string &url, std::string &out, size_t limit = 4 * 1024 * 1024) {
  out.clear();
  return httpGet(url, [&](const char *p, DWORD n) {
    if (out.size() + n > limit) return false;
    out.append(p, n);
    return true;
  });
}


std::string jsonString(const std::string &body, const std::string &key, size_t from = 0, size_t to = std::string::npos) {
  std::string needle = "\"" + key + "\"";
  size_t p = body.find(needle, from);
  if (p == std::string::npos || p >= to) return "";
  p = body.find(':', p);
  if (p == std::string::npos) return "";
  while (++p < body.size() && (body[p] == ' ' || body[p] == '\t' || body[p] == '\n' || body[p] == '\r')) {}
  if (p >= body.size() || body[p] != '"') return "";
  ++p;
  std::string out;
  while (p < body.size() && body[p] != '"') {
    if (body[p] == '\\' && p + 1 < body.size()) {
      char c = body[p + 1];
      switch (c) {
        case 'n': out += '\n'; break;
        case 'r': break;
        case 't': out += '\t'; break;
        case 'u':
          if (p + 5 < body.size()) {
            unsigned cp = (unsigned)strtoul(body.substr(p + 2, 4).c_str(), nullptr, 16);
            if (cp < 0x80) out += (char)cp;
            else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
            else { out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
            p += 6;
            continue;
          }
          break;
        default: out += c; break;
      }
      p += 2;
    } else {
      out += body[p++];
    }
  }
  return out;
}

long long jsonNumber(const std::string &body, const std::string &key, size_t from, size_t to) {
  std::string needle = "\"" + key + "\"";
  size_t p = body.find(needle, from);
  if (p == std::string::npos || p >= to) return 0;
  p = body.find(':', p);
  if (p == std::string::npos) return 0;
  return _atoi64(body.c_str() + p + 1);
}

bool findAsset(const std::string &body, const std::string &name, std::string &url, long long &size) {
  std::string needle = "\"name\":\"" + name + "\"";
  size_t at = body.find(needle);
  if (at == std::string::npos) {
    needle = "\"name\": \"" + name + "\"";
    at = body.find(needle);
  }
  if (at == std::string::npos) return false;
  size_t urlKey = body.find("\"browser_download_url\"", at);
  if (urlKey == std::string::npos) return false;
  url = jsonString(body, "browser_download_url", at);
  size = jsonNumber(body, "size", at, urlKey);
  return !url.empty();
}

int compareVersions(const std::string &a, const std::string &b) {
  auto strip = [](const std::string &s) {
    return (!s.empty() && (s[0] == 'v' || s[0] == 'V')) ? s.substr(1) : s;
  };
  auto split = [](const std::string &s) {
    std::vector<int> parts;
    size_t pos = 0;
    while (pos < s.size()) {
      size_t dot = s.find('.', pos);
      if (dot == std::string::npos) dot = s.size();
      parts.push_back(atoi(s.substr(pos, dot - pos).c_str()));
      pos = dot + 1;
    }
    return parts;
  };
  auto pa = split(strip(a));
  auto pb = split(strip(b));
  size_t n = pa.size() > pb.size() ? pa.size() : pb.size();
  for (size_t i = 0; i < n; i++) {
    int x = i < pa.size() ? pa[i] : 0;
    int y = i < pb.size() ? pb[i] : 0;
    if (x != y) return x < y ? -1 : 1;
  }
  return 0;
}


std::string sha256File(const std::wstring &path) {
  BCRYPT_ALG_HANDLE alg = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  std::string hex;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return "";
  if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
      std::vector<unsigned char> buf(1 << 20);
      DWORD rd = 0;
      bool good = true;
      while (ReadFile(f, buf.data(), (DWORD)buf.size(), &rd, nullptr) && rd > 0) {
        if (BCryptHashData(hash, buf.data(), rd, 0) != 0) { good = false; break; }
      }
      CloseHandle(f);
      unsigned char digest[32];
      if (good && BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0) {
        static const char *hx = "0123456789abcdef";
        for (unsigned char b : digest) { hex += hx[b >> 4]; hex += hx[b & 15]; }
      }
    }
    BCryptDestroyHash(hash);
  }
  BCryptCloseAlgorithmProvider(alg, 0);
  return hex;
}

bool looksLikeX64Exe(const std::wstring &path, std::string &why) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) { why = "cannot read the download"; return false; }
  unsigned char head[4096];
  DWORD rd = 0;
  ReadFile(f, head, sizeof(head), &rd, nullptr);
  CloseHandle(f);
  if (rd < 0x200 || head[0] != 'M' || head[1] != 'Z') { why = "the download is not a program"; return false; }
  DWORD peOff = *(DWORD *)(head + 0x3C);
  if (peOff + 6 > rd || memcmp(head + peOff, "PE\0\0", 4) != 0) { why = "the download is not a Windows program"; return false; }
  WORD machine = *(WORD *)(head + peOff + 4);
  if (machine != IMAGE_FILE_MACHINE_AMD64) { why = "the download is not a 64-bit program"; return false; }
  return true;
}

std::string lowerHex(const std::string &s) {
  std::string out;
  for (char c : s) {
    char l = (char)tolower((unsigned char)c);
    if ((l >= '0' && l <= '9') || (l >= 'a' && l <= 'f')) out += l;
    else if (!out.empty()) break;
  }
  return out;
}

bool downloadOnce(const Info &inf, std::string &why) {
  const std::wstring part = exePath() + L".new.part";
  const std::wstring staged = exePath() + L".new";
  DeleteFileW(part.c_str());

  HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) {
    why = "cannot write next to OVsonLoader.exe (is the folder read-only?)";
    return false;
  }
  long long got = 0, expected = -1;
  const long long total = inf.sizeBytes > 0 ? inf.sizeBytes : 0;
  bool writeOk = true;
  HttpResult r = httpGet(inf.downloadUrl, [&](const char *p, DWORD n) {
    DWORD wr = 0;
    if (!WriteFile(f, p, n, &wr, nullptr) || wr != n) { writeOk = false; return false; }
    got += n;
    if (got > kMaxExeBytes) return false;
    long long t = total > 0 ? total : expected;
    if (t > 0) s_downloadPct.store((int)(got * 99 / t));
    return true;
  }, &expected);
  FlushFileBuffers(f);
  CloseHandle(f);

  if (!r.ok || !writeOk) {
    why = !writeOk ? "the disk refused the download (full?)" : r.error;
    DeleteFileW(part.c_str());
    return false;
  }
  if ((expected > 0 && got != expected) || (inf.sizeBytes > 0 && got != inf.sizeBytes)) {
    why = "the download is incomplete (" + std::to_string(got) + " of " +
          std::to_string(inf.sizeBytes > 0 ? inf.sizeBytes : expected) + " bytes)";
    DeleteFileW(part.c_str());
    return false;
  }
  if (!looksLikeX64Exe(part, why)) {
    DeleteFileW(part.c_str());
    return false;
  }
  if (!inf.sha256Url.empty()) {
    std::string text;
    HttpResult hr = httpGetString(inf.sha256Url, text, 4096);
    std::string want = lowerHex(text);
    if (!hr.ok || want.size() != 64) {
      why = "could not read the release checksum";
      DeleteFileW(part.c_str());
      return false;
    }
    if (sha256File(part) != want) {
      why = "the download does not match the release checksum";
      DeleteFileW(part.c_str());
      return false;
    }
  }
  if (!MoveFileExW(part.c_str(), staged.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    why = "could not stage the download";
    DeleteFileW(part.c_str());
    return false;
  }
  return true;
}

} // namespace


State currentState() { return s_state.load(); }
int downloadPct()    { return s_downloadPct.load(); }

Info info() {
  std::lock_guard<std::mutex> lk(s_infoMutex);
  return s_info;
}
std::string lastError() {
  std::lock_guard<std::mutex> lk(s_infoMutex);
  return s_lastError;
}

void startCheck() {
  if (s_stopping.load()) return;
  State st = s_state.load();
  if (st != State::Idle && st != State::UpToDate && st != State::Failed) return;
  if (!s_state.compare_exchange_strong(st, State::Checking)) return;
  startWorker([]() {
    std::string path = std::string("https://api.github.com/repos/") + kRepoOwner + "/" + kRepoName + "/releases/latest";
    std::string body;
    HttpResult r = httpGetString(path, body);
    if (!r.ok) { setError("Update check failed: " + r.error); return; }

    std::string tag = jsonString(body, "tag_name");
    if (tag.empty()) { setError("Update check failed: no version in the release"); return; }
    Info inf;
    inf.remoteVersion = tag;
    inf.releaseNotes = jsonString(body, "body");
    findAsset(body, kAssetName, inf.downloadUrl, inf.sizeBytes);
    long long ignored = 0;
    findAsset(body, std::string(kAssetName) + ".sha256", inf.sha256Url, ignored);

    const bool newer = compareVersions(kBuildVersion, tag) < 0;
    {
      std::lock_guard<std::mutex> lk(s_infoMutex);
      s_info = inf;
    }
    if (newer && inf.downloadUrl.empty()) {
      setError("Version " + tag + " has no " + kAssetName + " to download");
      return;
    }
    s_state.store(newer ? State::UpdateAvailable : State::UpToDate);
  });
}

void startDownload() {
  if (s_stopping.load()) return;
  State st = s_state.load();
  bool retry = st == State::Failed && !info().downloadUrl.empty() &&
               compareVersions(kBuildVersion, info().remoteVersion) < 0;
  if (st != State::UpdateAvailable && !retry) return;
  if (!s_state.compare_exchange_strong(st, State::Downloading)) return;
  s_downloadPct.store(0);
  startWorker([]() {
    Info inf = info();
    std::string why;
    for (int attempt = 1; attempt <= kDownloadAttempts && !s_stopping.load(); ++attempt) {
      if (downloadOnce(inf, why)) {
        s_downloadPct.store(100);
        s_state.store(State::Ready);
        return;
      }
      if (s_stopping.load()) return;
      Sleep(1500 * attempt);
      s_downloadPct.store(0);
    }
    setError("Update download failed: " + why);
  });
}

void shutdown() {
  s_stopping.store(true);
  std::vector<std::thread> workers;
  {
    std::lock_guard<std::mutex> lock(s_workerMutex);
    workers.swap(s_workers);
  }
  for (auto &worker : workers) {
    if (worker.joinable()) worker.join();
  }
}

void onStartup(bool postUpdate) {
  const std::wstring dir = updateDir();
  const std::wstring rb = markerPath() + L".rollback";
  FILE *f = nullptr;
  if (_wfopen_s(&f, rb.c_str(), L"rb") == 0 && f) {
    char buf[64] = {};
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    std::string v(buf, n);
    while (!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == ' ')) v.pop_back();
    s_rolledBack = true;
    s_rolledBackVersion = v;
    DeleteFileW(rb.c_str());
  }
  if (!postUpdate) {
    DeleteFileW((exePath() + L".old").c_str());
    DeleteFileW((exePath() + L".new.part").c_str());
    DeleteFileW(markerPath().c_str());
  }
}

bool lastUpdateRolledBack() { return s_rolledBack; }
std::string rolledBackVersion() { return s_rolledBackVersion; }

void markStartedOk() {
  FILE *f = nullptr;
  if (_wfopen_s(&f, markerPath().c_str(), L"wb") == 0 && f) {
    fputs("ok", f);
    fclose(f);
  } else {
    return;
  }
  startWorker([]() {
    const std::wstring old = exePath() + L".old";
    for (int i = 1; i <= 150 && !s_stopping.load(); ++i) {
      Sleep(100);
      if (i >= 30 && i % 10 == 0 &&
          (DeleteFileW(old.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND))
        return;
    }
  });
}

bool installAndRelaunch(bool relaunch) {
  if (s_state.load() != State::Ready) return false;
  if (s_installStarted.exchange(true)) return false;
  const std::wstring exe = exePath();
  const std::wstring staged = exe + L".new";
  if (GetFileAttributesW(staged.c_str()) == INVALID_FILE_ATTRIBUTES) {
    s_installStarted.store(false);
    setError("The downloaded update is gone; download it again");
    return false;
  }
  const std::wstring cmdPath = updateDir() + L"ovson_update.cmd";

  std::string s;
  s += "@echo off\r\n";
  s += "setlocal EnableExtensions\r\n";
  s += "set \"PID=%~1\"\r\nset \"TARGET=%~2\"\r\nset \"STAGED=%~3\"\r\nset \"OLD=%~4\"\r\n";
  s += "set \"MARKER=%~5\"\r\nset \"RELAUNCH=%~6\"\r\nset \"VERSION=%~7\"\r\n";
  s += "set /a N=0\r\n";
  s += ":wait\r\n";
  s += "tasklist /FI \"PID eq %PID%\" 2>NUL | find \"%PID%\" >NUL\r\n";
  s += "if errorlevel 1 goto exited\r\n";
  s += "set /a N+=1\r\n";
  s += "if %N% GEQ 60 goto cleanup\r\n";
  s += "ping -n 2 127.0.0.1 >NUL\r\n";
  s += "goto wait\r\n";
  s += ":exited\r\n";
  s += "if not exist \"%STAGED%\" goto cleanup\r\n";
  s += "if exist \"%OLD%\" del /f /q \"%OLD%\" >NUL 2>&1\r\n";
  s += "set /a N=0\r\n";
  s += ":swapold\r\n";
  s += "move /y \"%TARGET%\" \"%OLD%\" >NUL 2>&1\r\n";
  s += "if not errorlevel 1 goto swapnew\r\n";
  s += "set /a N+=1\r\n";
  s += "if %N% GEQ 15 goto cleanup\r\n";
  s += "ping -n 2 127.0.0.1 >NUL\r\n";
  s += "goto swapold\r\n";
  s += ":swapnew\r\n";
  s += "move /y \"%STAGED%\" \"%TARGET%\" >NUL 2>&1\r\n";
  s += "if errorlevel 1 goto restore\r\n";
  s += "if not \"%RELAUNCH%\"==\"1\" goto cleanup\r\n";
  s += "del /f /q \"%MARKER%\" >NUL 2>&1\r\n";
  s += "start \"\" /D \"%~dp2\" \"%TARGET%\" --post-update\r\n";
  s += "set /a N=0\r\n";
  s += ":verify\r\n";
  s += "if exist \"%MARKER%\" goto cleanup\r\n";
  s += "set /a N+=1\r\n";
  s += "if %N% GEQ 25 goto rollback\r\n";
  s += "ping -n 2 127.0.0.1 >NUL\r\n";
  s += "goto verify\r\n";
  s += ":rollback\r\n";
  s += "taskkill /F /IM \"%~nx2\" >NUL 2>&1\r\n";
  s += "ping -n 2 127.0.0.1 >NUL\r\n";
  s += ":restore\r\n";
  s += "move /y \"%OLD%\" \"%TARGET%\" >NUL 2>&1\r\n";
  s += "(echo %VERSION%)> \"%MARKER%.rollback\"\r\n";
  s += "if \"%RELAUNCH%\"==\"1\" start \"\" /D \"%~dp2\" \"%TARGET%\"\r\n";
  s += ":cleanup\r\n";
  s += "(goto) 2>nul & del \"%~f0\"\r\n";

  HANDLE h = CreateFileW(cmdPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    s_installStarted.store(false);
    setError("Cannot write the update script");
    return false;
  }
  DWORD wr = 0;
  BOOL wrote = WriteFile(h, s.data(), (DWORD)s.size(), &wr, nullptr);
  CloseHandle(h);
  if (!wrote || wr != s.size()) {
    s_installStarted.store(false);
    setError("Cannot write the update script");
    return false;
  }

  wchar_t pidBuf[16];
  swprintf_s(pidBuf, L"%lu", GetCurrentProcessId());
  std::wstring version = widen(info().remoteVersion);
  std::wstring cmdLine = L"cmd.exe /c \"\"" + cmdPath + L"\" " + pidBuf + L" \"" + exe + L"\" \"" + staged +
                         L"\" \"" + exe + L".old\" \"" + markerPath() + L"\" " + (relaunch ? L"1" : L"0") +
                         L" \"" + version + L"\"\"";

  STARTUPINFOW si{sizeof(si)};
  si.dwFlags = STARTF_USESHOWWINDOW;
  si.wShowWindow = SW_HIDE;
  PROCESS_INFORMATION pi{};
  std::vector<wchar_t> cmdLineMut(cmdLine.begin(), cmdLine.end());
  cmdLineMut.push_back(0);
  if (!CreateProcessW(nullptr, cmdLineMut.data(), nullptr, nullptr, FALSE,
                      CREATE_NO_WINDOW, nullptr, exeDir().c_str(), &si, &pi)) {
    s_installStarted.store(false);
    setError("Cannot start the update script");
    return false;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}

} // namespace Updater
