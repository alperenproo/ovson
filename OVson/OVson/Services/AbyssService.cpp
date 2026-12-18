#include "AbyssService.h"
#include "../Net/Http.h"
#include "../Utils/Logger.h"
#include "HypixelPlayerJson.h"
#include <Windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <string>

static std::mutex g_abyssDbgMutex;
static std::ofstream g_abyssDbg;

static std::string resolveAbyssLogPath() {
  char buf[MAX_PATH];
  DWORD n = GetEnvironmentVariableA("TEMP", buf, MAX_PATH);
  if (n > 0 && n < MAX_PATH)
    return std::string(buf) + "\\abyss_debug.log";
  n = GetEnvironmentVariableA("USERPROFILE", buf, MAX_PATH);
  if (n > 0 && n < MAX_PATH)
    return std::string(buf) + "\\abyss_debug.log";
  return "abyss_debug.log";
}

static void abyssDbg(const char *fmt, ...) {
  std::lock_guard<std::mutex> lk(g_abyssDbgMutex);
  if (!g_abyssDbg.is_open()) {
    g_abyssDbg.open(resolveAbyssLogPath(), std::ios::app);
    if (g_abyssDbg.is_open()) {
      SYSTEMTIME st;
      GetLocalTime(&st);
      g_abyssDbg << "\n[" << st.wYear << "-" << st.wMonth << "-" << st.wDay
                 << " " << st.wHour << ":" << st.wMinute << ":" << st.wSecond
                 << "] ===== AbyssService session start (pid="
                 << GetCurrentProcessId() << ") =====\n";
    }
  }
  if (!g_abyssDbg.is_open())
    return;
  SYSTEMTIME st;
  GetLocalTime(&st);
  char prefix[48];
  sprintf_s(prefix, "[%02d:%02d:%02d.%03d] ", st.wHour, st.wMinute,
            st.wSecond, st.wMilliseconds);
  char body[1024];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(body, sizeof(body), fmt, ap);
  va_end(ap);
  g_abyssDbg << prefix << body << "\n";
  g_abyssDbg.flush();
}


static thread_local AbyssService::LastError t_lastError =
    AbyssService::LastError::None;

AbyssService::LastError AbyssService::lastError() { return t_lastError; }

static bool looksLikeRealMojangUuid(const std::string &uuid) {
  char ver = 0;
  if (uuid.size() == 36 && uuid[8] == '-' && uuid[13] == '-' &&
      uuid[18] == '-' && uuid[23] == '-') {
    ver = uuid[14];
  } else if (uuid.size() == 32) {
    ver = uuid[12];
  } else {
    return false; // unknown shape
  }
  return ver == '4';
}

std::optional<Hypixel::PlayerStats>
AbyssService::getPlayerStats(const std::string &uuid) {
  t_lastError = LastError::None;

  if (!looksLikeRealMojangUuid(uuid)) {
    t_lastError = LastError::NoPlayerData;
    abyssDbg("SKIP uuid=%s (not a v4 Mojang UUID — nicked/offline)",
             uuid.c_str());
    return std::nullopt;
  }

  std::string body;
  std::string url = "http://api.abyssoverlay.com/player?uuid=" + uuid;
  std::string userAgent = "node-ao/2.0.3";

  abyssDbg("REQ uuid=%s", uuid.c_str());

  if (!Http::get(url, body, "", "", userAgent)) {
    Logger::error("AbyssService: Failed to fetch stats for %s", uuid.c_str());
    t_lastError = LastError::HttpFailure;
    abyssDbg("HTTP FAIL uuid=%s (Http::get returned false)", uuid.c_str());
    return std::nullopt;
  }

  std::string preview = body.substr(0, 120);
  for (char &c : preview) if (c == '\n' || c == '\r') c = ' ';
  abyssDbg("HTTP OK uuid=%s body_len=%zu preview='%s%s'", uuid.c_str(),
           body.size(), preview.c_str(),
           body.size() > 120 ? "..." : "");

  const auto doc = Json::parse(body);
  const Json::Value *root = Json::root(doc);
  const Json::Value *playerMember = Json::member(root, "player");
  if (playerMember && playerMember->is_null()) {
    t_lastError = LastError::NoPlayerData;
    abyssDbg("NoPlayerData uuid=%s (player is null)", uuid.c_str());
    return std::nullopt;
  }

  const Json::Value *player = HypixelJson::playerObject(root);
  if (!player) {
    t_lastError = LastError::NoPlayerData;
    const char *hint = "no_player_block";
    if (!root)
      hint = body.size() < 32 ? "tiny_body" : "invalid_json";
    else if (Json::find(root, "throttle") || body.find("\"rate") != std::string::npos)
      hint = "rate_limited";
    else if (Json::find(root, "error") || Json::find(root, "cause"))
      hint = "error_field_set";
    else if (body.size() < 32)
      hint = "tiny_body";
    abyssDbg("NoPlayerData uuid=%s hint=%s", uuid.c_str(), hint);
    return std::nullopt;
  }

  Hypixel::PlayerStats ps;
  ps.uuid = uuid;

  if (!HypixelJson::readIdentity(player, ps)) {
    t_lastError = LastError::NoPlayerData;
    abyssDbg("NoPlayerData uuid=%s (no displayname)", uuid.c_str());
    return std::nullopt;
  }
  ps.isFetched = true;

  HypixelJson::readNetwork(player, root, ps);

  int bwStar = 0;
  if (Json::getInt(Json::member(player, "achievements"), "bedwars_level", bwStar)) {
    ps.bedwarsStar = bwStar;
  }

  HypixelJson::readBedwars(HypixelJson::bedwarsObject(player, root), root, ps);

  abyssDbg("PARSE OK uuid=%s star=%d active_star=%s scheme=%s fk=%d wins=%d", uuid.c_str(),
           ps.bedwarsStar, ps.activeStar.c_str(), ps.activePrestigeScheme.c_str(),
           ps.bedwarsFinalKills, ps.bedwarsWins);
  return ps;
}
