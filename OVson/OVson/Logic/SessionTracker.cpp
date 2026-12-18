#define WIN32_LEAN_AND_MEAN
#include "SessionTracker.h"
#include "StatsTracker.internal.h"

#include "../Config/Config.h"
#include "../Services/KeylessStats.h"
#include "../Services/Hypixel.h"
#include "../Utils/Logger.h"
#include "../Utils/SafeGuard.h"
#include "../Utils/ThreadTracker.h"

#include <Windows.h>
#include <ShlObj.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <deque>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#pragma comment(lib, "Shell32.lib")

namespace Logic {
namespace {

struct Stats {
  int games = 0, wins = 0, losses = 0;
  int kills = 0, deaths = 0, finalKills = 0, finalDeaths = 0;
  int bedsBroken = 0, bedsLost = 0;
  int winstreak = 0, bestStreak = 0;
};

std::mutex g_mtx;
bool g_loaded = false;
bool g_written = false;
std::wstring g_path;
std::string g_player;
std::string g_rank;
std::string g_uuid;
std::string g_profileFor;
bool g_profileBusy = false;
long long g_started = 0;
Stats g_s;

// current game
bool g_inGame = false;
bool g_eliminated = false;
bool g_bedGone = false;
bool g_left = false;
bool g_prevInHypixelGame = false;
bool g_resolved = false;
bool g_lastWasLoss = false;
int g_streakBeforeLoss = 0;
ULONGLONG g_resolvedAt = 0;
std::deque<std::string> g_recent;

long long fileTimeToUnix(const FILETIME &ft) {
  ULARGE_INTEGER u;
  u.LowPart = ft.dwLowDateTime;
  u.HighPart = ft.dwHighDateTime;
  return (long long)(u.QuadPart / 10000000ULL) - 11644473600LL;
}

std::wstring sessionsDir() {
  wchar_t ad[MAX_PATH] = L"";
  if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, ad)))
    return L"";
  std::wstring dir = std::wstring(ad) + L"\\OVson";
  CreateDirectoryW(dir.c_str(), nullptr);
  dir += L"\\sessions";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

std::string stripColours(const std::string &s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    unsigned char c = (unsigned char)s[i];
    if (c == 0xC2 && i + 2 < s.size() && (unsigned char)s[i + 1] == 0xA7) { i += 2; continue; }
    if (c == 0xA7 && i + 1 < s.size()) { i += 1; continue; }
    out += (char)c;
  }
  size_t a = out.find_first_not_of(" \t\r\n");
  size_t b = out.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? std::string() : out.substr(a, b - a + 1);
}

bool isNameChar(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

bool containsWord(const std::string &line, const std::string &word, size_t from = 0) {
  if (word.empty()) return false;
  for (size_t p = line.find(word, from); p != std::string::npos; p = line.find(word, p + 1)) {
    bool left = p == 0 || !isNameChar(line[p - 1]);
    bool right = p + word.size() >= line.size() || !isNameChar(line[p + word.size()]);
    if (left && right) return true;
  }
  return false;
}

bool startsWith(const std::string &s, const char *p) { return s.rfind(p, 0) == 0; }
bool endsWith(const std::string &s, const char *p) {
  size_t n = strlen(p);
  return s.size() >= n && s.compare(s.size() - n, n, p) == 0;
}

std::string firstName(const std::string &line, size_t &end) {
  size_t i = 0;
  if (!line.empty() && line[0] == '[') {
    size_t close = line.find(']');
    if (close == std::string::npos) return "";
    i = close + 1;
    while (i < line.size() && line[i] == ' ') ++i;
  }
  size_t j = i;
  while (j < line.size() && isNameChar(line[j])) ++j;
  end = j;
  return line.substr(i, j - i);
}

std::vector<std::string> myNames() {
  std::vector<std::string> names;
  auto add = [&](const std::string &n) {
    if (n.size() >= 3 && std::find(names.begin(), names.end(), n) == names.end()) names.push_back(n);
  };
  add(OVson::getRealLocalUsername());
  add(OVson::g_localName);
  if (OVson::g_isNicked) add(OVson::g_activeNick);
  return names;
}

bool isMe(const std::string &name, const std::vector<std::string> &names) {
  for (auto &n : names)
    if (_stricmp(n.c_str(), name.c_str()) == 0) return true;
  return false;
}

bool mentionsMe(const std::string &line, size_t from, const std::vector<std::string> &names) {
  for (auto &n : names)
    if (containsWord(line, n, from)) return true;
  return false;
}

std::string jsonEscape(const std::string &s) {
  std::string out;
  for (char c : s) {
    if (c == '"' || c == '\\') { out += '\\'; out += c; }
    else if ((unsigned char)c < 0x20) out += ' ';
    else out += c;
  }
  return out;
}

int readInt(const std::string &json, const char *key) {
  std::string k = std::string("\"") + key + "\":";
  size_t p = json.find(k);
  if (p == std::string::npos) return 0;
  return atoi(json.c_str() + p + k.size());
}

std::string readStr(const std::string &json, const char *key) {
  std::string k = std::string("\"") + key + "\": \"";
  size_t p = json.find(k);
  if (p == std::string::npos) return "";
  std::string out;
  for (size_t i = p + k.size(); i < json.size() && json[i] != '"'; ++i) {
    if (json[i] == '\\' && i + 1 < json.size()) ++i;
    out += json[i];
  }
  return out;
}


void save() {
  if (g_path.empty()) return;
  std::ostringstream o;
  o << "{\n"
    << "  \"version\": 1,\n"
    << "  \"pid\": " << GetCurrentProcessId() << ",\n"
    << "  \"player\": \"" << jsonEscape(g_player) << "\",\n"
    << "  \"rank\": \"" << jsonEscape(g_rank) << "\",\n"
    << "  \"uuid\": \"" << jsonEscape(g_uuid) << "\",\n"
    << "  \"started\": " << g_started << ",\n"
    << "  \"updated\": " << (long long)time(nullptr) << ",\n"
    << "  \"inGame\": " << (g_inGame ? 1 : 0) << ",\n"
    << "  \"eliminated\": " << (g_eliminated ? 1 : 0) << ",\n"
    << "  \"bedGone\": " << (g_bedGone ? 1 : 0) << ",\n"
    << "  \"left\": " << (g_left ? 1 : 0) << ",\n"
    << "  \"resolved\": " << (g_resolved ? 1 : 0) << ",\n"
    << "  \"games\": " << g_s.games << ",\n"
    << "  \"wins\": " << g_s.wins << ",\n"
    << "  \"losses\": " << g_s.losses << ",\n"
    << "  \"kills\": " << g_s.kills << ",\n"
    << "  \"deaths\": " << g_s.deaths << ",\n"
    << "  \"finalKills\": " << g_s.finalKills << ",\n"
    << "  \"finalDeaths\": " << g_s.finalDeaths << ",\n"
    << "  \"bedsBroken\": " << g_s.bedsBroken << ",\n"
    << "  \"bedsLost\": " << g_s.bedsLost << ",\n"
    << "  \"winstreak\": " << g_s.winstreak << ",\n"
    << "  \"bestStreak\": " << g_s.bestStreak << "\n"
    << "}\n";
  const std::string text = o.str();
  const std::wstring tmp = g_path + L".tmp";
  {
    std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
    if (!f) return;
    f.write(text.data(), (std::streamsize)text.size());
    if (!f) return;
  }
  MoveFileExW(tmp.c_str(), g_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

void prune(const std::wstring &dir) {
  std::vector<std::wstring> files;
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((dir + L"\\*.json").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) files.push_back(fd.cFileName);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  if (files.size() <= 200) return;
  std::sort(files.begin(), files.end());
  for (size_t i = 0; i + 200 < files.size(); ++i) DeleteFileW((dir + L"\\" + files[i]).c_str());
}

void ensureLoaded() {
  if (g_loaded) return;
  g_loaded = true;
  const std::wstring dir = sessionsDir();
  if (dir.empty()) return;

  FILETIME created{}, exited{}, kernel{}, user{};
  GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
  g_started = fileTimeToUnix(created);
  if (g_started <= 0) g_started = (long long)time(nullptr);

  const DWORD pid = GetCurrentProcessId();
  const std::wstring suffix = L"_" + std::to_wstring(pid) + L".json";
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((dir + L"\\*" + suffix).c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    std::wstring found = dir + L"\\" + fd.cFileName;
    FindClose(h);
    std::ifstream in(found, std::ios::binary);
    std::string json((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (std::llabs((long long)readInt(json, "started") - g_started) < 5) {
      g_path = found;
      g_s.games = readInt(json, "games");
      g_s.wins = readInt(json, "wins");
      g_s.losses = readInt(json, "losses");
      g_s.kills = readInt(json, "kills");
      g_s.deaths = readInt(json, "deaths");
      g_s.finalKills = readInt(json, "finalKills");
      g_s.finalDeaths = readInt(json, "finalDeaths");
      g_s.bedsBroken = readInt(json, "bedsBroken");
      g_s.bedsLost = readInt(json, "bedsLost");
      g_s.winstreak = readInt(json, "winstreak");
      g_s.bestStreak = readInt(json, "bestStreak");
      g_player = readStr(json, "player");
      g_rank = readStr(json, "rank");
      g_uuid = readStr(json, "uuid");
      if ((long long)time(nullptr) - (long long)readInt(json, "updated") < 180) {
        g_inGame = readInt(json, "inGame") != 0;
        g_eliminated = readInt(json, "eliminated") != 0;
        g_bedGone = readInt(json, "bedGone") != 0;
        g_left = readInt(json, "left") != 0;
        g_resolved = readInt(json, "resolved") != 0;
      }
      Logger::info("SessionTracker: continuing %ls (inGame=%d eliminated=%d bedGone=%d)", fd.cFileName,
                   g_inGame ? 1 : 0, g_eliminated ? 1 : 0, g_bedGone ? 1 : 0);
      return;
    }
  }

  time_t t = (time_t)g_started;
  tm lt{};
  localtime_s(&lt, &t);
  wchar_t name[64];
  swprintf_s(name, L"%04d%02d%02d-%02d%02d%02d", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday,
             lt.tm_hour, lt.tm_min, lt.tm_sec);
  g_path = dir + L"\\" + name + suffix;
  prune(dir);
  Logger::info("SessionTracker: new session %ls", g_path.c_str());
}


void recordWin() {
  if (g_resolved) {
    if (!g_lastWasLoss || GetTickCount64() - g_resolvedAt > 30000) return;
    g_s.losses--;
    g_s.wins++;
    g_s.winstreak = g_streakBeforeLoss + 1;
  } else {
    g_s.games++;
    g_s.wins++;
    g_s.winstreak++;
  }
  g_s.bestStreak = (std::max)(g_s.bestStreak, g_s.winstreak);
  g_resolved = true;
  g_lastWasLoss = false;
  g_resolvedAt = GetTickCount64();
  g_inGame = false;
}

void recordLoss() {
  if (g_resolved) return;
  g_s.games++;
  g_s.losses++;
  g_streakBeforeLoss = g_s.winstreak;
  g_s.winstreak = 0;
  g_resolved = true;
  g_lastWasLoss = true;
  g_resolvedAt = GetTickCount64();
  g_inGame = false;
}

bool isTeamWinnerLine(const std::string &line) {
  static const char *teams[] = {"Red - ", "Blue - ", "Green - ", "Yellow - ",
                                "Aqua - ", "White - ", "Pink - ", "Gray - ", "Winner - ",
                                "Winners - "};
  for (const char *t : teams)
    if (startsWith(line, t)) return true;
  return false;
}

std::string rankPrefix(const Hypixel::PlayerStats &s) {
  const std::string S = "\xC2\xA7";
  auto plus = [&](const std::string &c) -> std::string {
    static const std::pair<const char *, const char *> map[] = {
        {"RED", "c"},          {"GOLD", "6"},      {"GREEN", "a"},      {"YELLOW", "e"},
        {"LIGHT_PURPLE", "d"}, {"WHITE", "f"},     {"BLUE", "9"},       {"DARK_GREEN", "2"},
        {"DARK_RED", "4"},     {"DARK_AQUA", "3"}, {"DARK_PURPLE", "5"}, {"DARK_GRAY", "8"},
        {"BLACK", "0"},        {"DARK_BLUE", "1"}};
    for (auto &m : map)
      if (c == m.first) return S + m.second;
    return S + "c";
  };
  const std::string pkg = s.newPackageRank.empty() ? s.packageRank : s.newPackageRank;
  if (!s.prefix.empty()) return s.prefix;
  if (!s.rank.empty() && s.rank != "NORMAL") {
    if (s.rank == "ADMIN") return S + "c[ADMIN]";
    if (s.rank == "YOUTUBER") return S + "c[" + S + "fYOUTUBE" + S + "c]";
    if (s.rank == "MOD") return S + "2[MOD]";
    if (s.rank == "HELPER") return S + "9[HELPER]";
    return S + "7[" + s.rank + "]";
  }
  if (s.monthlyPackageRank == "SUPERSTAR")
    return S + "6[MVP" + plus(s.rankPlusColor) + "++" + S + "6]";
  if (pkg == "MVP_PLUS") return S + "b[MVP" + plus(s.rankPlusColor) + "+" + S + "b]";
  if (pkg == "MVP") return S + "b[MVP]";
  if (pkg == "VIP_PLUS") return S + "a[VIP" + S + "6+" + S + "a]";
  if (pkg == "VIP") return S + "a[VIP]";
  return "";
}

void fetchProfile(const std::string &name) {
  if (name.empty() || name == g_profileFor || g_profileBusy) return;
  static ULONGLONG s_lastTry = 0;
  if (s_lastTry && GetTickCount64() - s_lastTry < 60000) return;
  s_lastTry = GetTickCount64();
  g_profileBusy = true;
  ThreadTracker::spawn("SessionTracker::profile", [name]() {
    SafeGuard::installSehTranslator();
    std::string rank, uuid;
    bool ok = false;
    SafeGuard::run("SessionTracker::profile", [&]() {
      auto id = Hypixel::getUuidByName(name);
      if (!id) return;
      uuid = *id;
      const std::string key = Config::getApiKey();
      const bool hasKey = !key.empty() && key != "None";
      std::optional<Hypixel::PlayerStats> st;
      if (hasKey && !Config::isKeylessModeEnabled()) st = Hypixel::getPlayerStats(key, uuid);
      if (!st) st = KeylessStats::get(uuid);
      if (!st && hasKey) st = Hypixel::getPlayerStats(key, uuid);
      if (!st) return;
      rank = rankPrefix(*st);
      ok = true;
    });
    std::lock_guard<std::mutex> lk(g_mtx);
    g_profileBusy = false;
    if (!uuid.empty()) g_uuid = uuid;
    if (ok) {
      g_profileFor = name;
      g_rank = rank;
    }
    save();
    Logger::info("SessionTracker: profile %s: uuid=%s rank=%s", name.c_str(),
                 uuid.empty() ? "?" : "ok", ok ? (rank.empty() ? "none" : "ok") : "not fetched");
  });
}

bool process(const std::string &line) {
  const auto names = myNames();
  if (names.empty()) return false;
  std::string real = OVson::getRealLocalUsername();
  if (OVson::g_isNicked && !OVson::g_activeNick.empty() &&
      _stricmp(real.c_str(), OVson::g_activeNick.c_str()) == 0)
    real.clear();
  if (!real.empty() && real != g_player) g_player = real;
  if (!g_player.empty()) fetchProfile(g_player);

  if (line.find("Protect your bed and destroy the enemy beds") != std::string::npos) {
    if (g_inGame && !g_resolved) {
      if (g_eliminated) {
        recordLoss();
      } else if (g_left) {
        g_s.finalDeaths++;
        recordLoss();
      }
    }
    g_inGame = true;
    g_eliminated = false;
    g_bedGone = false;
    g_left = false;
    g_resolved = false;
    g_lastWasLoss = false;
    return true;
  }

  if (startsWith(line, "+") && line.find("(Win)") != std::string::npos) {
    if (g_inGame || g_resolved) { recordWin(); return true; }
    return false;
  }

  if (!g_inGame) return false;

  if (line.find("1st Killer") != std::string::npos) {
    bool won = false;
    for (auto &r : g_recent)
      if (isTeamWinnerLine(r) && mentionsMe(r, 0, names)) won = true;
    if (won) recordWin();
    else recordLoss();
    return true;
  }

  if (line == "You have been eliminated!") {
    if (g_eliminated) return false;
    g_s.finalDeaths++;
    g_eliminated = true;
    return true;
  }

  if (startsWith(line, "BED DESTRUCTION >")) {
    if (line.find("Your Bed") != std::string::npos) {
      g_s.bedsLost++;
      g_bedGone = true;
      return true;
    }
    if (mentionsMe(line, 17, names)) { g_s.bedsBroken++; return true; }
    return false;
  }

  if (line.find(": ") != std::string::npos) return false; // player chat
  const bool final = endsWith(line, "FINAL KILL!");
  if (!final && !endsWith(line, ".")) return false;
  if (line.find(" was ") == std::string::npos && line.find(" by ") == std::string::npos &&
      line.find(" died") == std::string::npos && line.find(" fell") == std::string::npos &&
      line.find("void") == std::string::npos)
    return false;
  size_t afterVictim = 0;
  const std::string victim = firstName(line, afterVictim);
  if (victim.size() < 3 || victim.size() > 16) return false;
  if (isMe(victim, names)) {
    if (final) { g_s.finalDeaths++; g_eliminated = true; }
    else g_s.deaths++;
    return true;
  }
  if (mentionsMe(line, afterVictim, names)) {
    if (final) g_s.finalKills++;
    else g_s.kills++;
    return true;
  }
  return false;
}

} // namespace

void SessionTracker::tick() {
  const bool now = OVson::g_inHypixelGame;
  std::lock_guard<std::mutex> lk(g_mtx);
  ensureLoaded();
  static ULONGLONG s_outSince = 0;
  const bool wasIn = g_prevInHypixelGame;
  g_prevInHypixelGame = now;
  if (now) {
    s_outSince = 0;
    if (!g_inGame && !g_resolved) {
      g_inGame = true;
      save();
      Logger::info("SessionTracker: joined a running game");
    }
    return;
  }
  if (wasIn) s_outSince = GetTickCount64();
  if (!s_outSince || GetTickCount64() - s_outSince < 3000) return;
  s_outSince = 0;
  if (!g_inGame || g_resolved || g_left) return;
  g_left = true;
  save();
  if (g_bedGone && !g_eliminated) {
    g_s.finalDeaths++;
    g_eliminated = true;
    recordLoss();
    ensureLoaded();
    save();
    Logger::info("SessionTracker: left the game without a bed, counted final death + loss");
  }
}

void SessionTracker::handleChat(const std::string &chat) {
  const std::string line = stripColours(chat);
  if (line.empty()) return;
  std::lock_guard<std::mutex> lk(g_mtx);
  ensureLoaded();
  bool changed = false;
  try {
    changed = process(line);
  } catch (...) {
    changed = false;
  }
  g_recent.push_back(line);
  if (g_recent.size() > 16) g_recent.pop_front();
  if (changed || (!g_written && !g_player.empty())) {
    save();
    g_written = true;
  }
}

} // namespace Logic
