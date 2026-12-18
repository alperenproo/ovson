#include "plugins.h"

#include <Windows.h>
#include <ShlObj.h>
#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>

#pragma comment(lib, "Shell32.lib")

namespace Plugins {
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

std::wstring wide(const std::string &s) {
  if (s.empty()) return L"";
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

std::string trim(std::string s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.pop_back();
  size_t i = 0;
  while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
  return s.substr(i);
}

std::wstring settingsFile() { return ovsonDir() + L"\\plugin_settings\\_plugins.properties"; }


std::string unescapeKey(const std::string &k) {
  std::string out;
  for (size_t i = 0; i < k.size(); ++i) {
    if (k[i] == '\\' && i + 1 < k.size()) {
      char c = k[++i];
      if (c == 'u' && i + 4 < k.size()) {
        unsigned cp = (unsigned)strtoul(k.substr(i + 1, 4).c_str(), nullptr, 16);
        std::wstring w(1, (wchar_t)cp);
        out += utf8(w);
        i += 4;
      } else if (c == 't') out += '\t';
      else if (c == 'n') out += '\n';
      else out += c;
    } else {
      out += k[i];
    }
  }
  return out;
}

std::string escapeKey(const std::string &k) {
  std::string out;
  std::wstring w = wide(k);
  for (wchar_t c : w) {
    if (c == L' ' || c == L':' || c == L'=' || c == L'#' || c == L'!' || c == L'\\') {
      out += '\\';
      out += (char)c;
    } else if (c < 0x20 || c > 0x7E) {
      char buf[8];
      sprintf_s(buf, "\\u%04X", (unsigned)c);
      out += buf;
    } else {
      out += (char)c;
    }
  }
  return out;
}

bool splitLine(const std::string &line, std::string &key, std::string &value) {
  std::string t = trim(line);
  if (t.empty() || t[0] == '#' || t[0] == '!') return false;
  for (size_t i = 0; i < t.size(); ++i) {
    if (t[i] == '\\') { ++i; continue; }
    if (t[i] == '=' || t[i] == ':') {
      key = unescapeKey(trim(t.substr(0, i)));
      value = trim(t.substr(i + 1));
      return true;
    }
  }
  return false;
}

std::map<std::string, bool> readStates() {
  std::map<std::string, bool> out;
  std::ifstream in(settingsFile(), std::ios::binary);
  std::string line, k, v;
  while (std::getline(in, line)) {
    if (splitLine(line, k, v)) out[k] = (v == "true");
  }
  return out;
}

struct LogEntry { std::string name, version, author, problem; bool loaded = false; };

std::map<std::wstring, LogEntry> readLog() {
  std::map<std::wstring, LogEntry> out;
  std::ifstream in(folder() + L"\\plugin_debug.log", std::ios::binary);
  std::string line;
  std::wstring current;
  while (std::getline(in, line)) {
    std::string t = trim(line);
    if (t.rfind("Jar: ", 0) == 0) {
      current = wide(t.substr(5));
      out[current];
      continue;
    }
    if (current.empty()) continue;
    LogEntry &e = out[current];
    if (t.rfind("Loaded ", 0) == 0) {
      std::string rest = t.substr(7);
      const std::string off = " (off, as you left it)";
      if (rest.size() > off.size() && rest.compare(rest.size() - off.size(), off.size(), off) == 0)
        rest.erase(rest.size() - off.size());
      size_t by = rest.rfind(" by ");
      std::string head = by == std::string::npos ? rest : rest.substr(0, by);
      e.author = by == std::string::npos ? "" : rest.substr(by + 4);
      size_t sp = head.rfind(' ');
      e.name = sp == std::string::npos ? head : head.substr(0, sp);
      e.version = sp == std::string::npos ? "" : head.substr(sp + 1);
      e.loaded = true;
    } else if (t.rfind("ERROR: ", 0) == 0 && e.problem.empty()) {
      e.problem = t.substr(7);
    } else if (t.rfind("===", 0) == 0) {
      current.clear();
    }
  }
  return out;
}

} // namespace

std::wstring folder() {
  std::wstring dir = ovsonDir();
  if (dir.empty()) return L"";
  CreateDirectoryW(dir.c_str(), nullptr);
  dir += L"\\plugins";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

std::vector<Plugin> scan() {
  std::vector<Plugin> out;
  const std::wstring dir = folder();
  if (dir.empty()) return out;
  const auto log = readLog();
  const auto states = readStates();

  WIN32_FIND_DATAW fd{};
  HANDLE find = FindFirstFileW((dir + L"\\*.jar").c_str(), &fd);
  if (find == INVALID_HANDLE_VALUE) return out;
  do {
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
    Plugin p;
    p.file = fd.cFileName;
    auto it = log.find(p.file);
    if (it != log.end()) {
      p.name = it->second.name;
      p.version = it->second.version;
      p.author = it->second.author;
      p.loaded = it->second.loaded;
      p.problem = it->second.problem;
    }
    if (!p.name.empty()) {
      auto st = states.find(p.name);
      p.enabled = st == states.end() ? true : st->second;
    }
    out.push_back(std::move(p));
  } while (FindNextFileW(find, &fd));
  FindClose(find);
  std::sort(out.begin(), out.end(), [](const Plugin &a, const Plugin &b) {
    return _wcsicmp(a.file.c_str(), b.file.c_str()) < 0;
  });
  return out;
}

bool setEnabled(const std::string &name, bool enabled) {
  if (name.empty()) return false;
  const std::wstring path = settingsFile();
  CreateDirectoryW((ovsonDir() + L"\\plugin_settings").c_str(), nullptr);

  std::vector<std::string> lines;
  {
    std::ifstream in(path, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      lines.push_back(line);
    }
  }
  const std::string entry = escapeKey(name) + "=" + (enabled ? "true" : "false");
  bool replaced = false;
  for (auto &line : lines) {
    std::string k, v;
    if (splitLine(line, k, v) && k == name) {
      line = entry;
      replaced = true;
    }
  }
  if (!replaced) {
    if (lines.empty()) lines.push_back("#OVson plugin on/off states (saved automatically)");
    lines.push_back(entry);
  }

  const std::wstring tmp = path + L".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    for (const auto &line : lines) out << line << "\n";
    if (!out) return false;
  }
  if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
    DeleteFileW(tmp.c_str());
    return false;
  }
  return true;
}

bool addJar(const std::wstring &path, std::wstring *error) {
  const std::wstring dir = folder();
  size_t slash = path.find_last_of(L"\\/");
  std::wstring name = slash == std::wstring::npos ? path : path.substr(slash + 1);
  if (dir.empty() || name.size() < 5 || _wcsicmp(name.c_str() + name.size() - 4, L".jar") != 0) {
    if (error) *error = L"Pick a .jar file.";
    return false;
  }
  if (!CopyFileW(path.c_str(), (dir + L"\\" + name).c_str(), FALSE)) {
    if (error) *error = L"Could not copy the jar (is the game using the old one?).";
    return false;
  }
  return true;
}

} // namespace Plugins
