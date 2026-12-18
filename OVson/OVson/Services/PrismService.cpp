#include "PrismService.h"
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

static std::mutex g_prismDbgMutex;
static std::ofstream g_prismDbg;

static std::string resolvePrismLogPath() {
  char buf[MAX_PATH];
  DWORD n = GetEnvironmentVariableA("TEMP", buf, MAX_PATH);
  if (n > 0 && n < MAX_PATH)
    return std::string(buf) + "\\prism_debug.log";
  n = GetEnvironmentVariableA("USERPROFILE", buf, MAX_PATH);
  if (n > 0 && n < MAX_PATH)
    return std::string(buf) + "\\prism_debug.log";
  return "prism_debug.log";
}

static void prismDbg(const char *fmt, ...) {
  std::lock_guard<std::mutex> lk(g_prismDbgMutex);
  if (!g_prismDbg.is_open()) {
    g_prismDbg.open(resolvePrismLogPath(), std::ios::app);
    if (g_prismDbg.is_open()) {
      SYSTEMTIME st;
      GetLocalTime(&st);
      g_prismDbg << "\n[" << st.wYear << "-" << st.wMonth << "-" << st.wDay
                 << " " << st.wHour << ":" << st.wMinute << ":" << st.wSecond
                 << "] ===== PrismService session start (pid="
                 << GetCurrentProcessId() << ") =====\n";
    }
  }
  if (!g_prismDbg.is_open())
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
  g_prismDbg << prefix << body << "\n";
  g_prismDbg.flush();
}

namespace {
int calculateNetworkLevel(double exp) {
  return Hypixel::calculateNetworkLevel(exp);
}

int getLevelForExp(int exp) {
    int prestiges = exp / 487000;
    int level = prestiges * 100;
    int expWithoutPrestiges = exp - (prestiges * 487000);

    if (expWithoutPrestiges < 500) return level;
    level++;
    if (expWithoutPrestiges < 1500) return level;
    level++;
    if (expWithoutPrestiges < 3500) return level;
    level++;
    if (expWithoutPrestiges < 7000) return level;
    level++;
    expWithoutPrestiges -= 7000;
    return level + (expWithoutPrestiges / 5000);
}
} // namespace

static thread_local PrismService::LastError t_lastError =
    PrismService::LastError::None;

PrismService::LastError PrismService::lastError() { return t_lastError; }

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
PrismService::getPlayerStats(const std::string &uuid) {
  t_lastError = LastError::None;

  if (!looksLikeRealMojangUuid(uuid)) {
    t_lastError = LastError::NoPlayerData;
    prismDbg("SKIP uuid=%s (not a v4 Mojang UUID — nicked/offline)",
             uuid.c_str());
    return std::nullopt;
  }

  std::string body;
  std::string url = "https://flashlight.prismoverlay.com/v1/playerdata?uuid=" + uuid;

  prismDbg("REQ uuid=%s", uuid.c_str());

  {
    static std::mutex s_rateLimitMutex;
    static ULONGLONG s_lastRequestTime = 0;
    std::lock_guard<std::mutex> lock(s_rateLimitMutex);
    ULONGLONG now = GetTickCount64();
    if (now - s_lastRequestTime < 500) {
      Sleep((DWORD)(500 - (now - s_lastRequestTime)));
    }
    s_lastRequestTime = GetTickCount64();
  }

  if (!Http::get(url, body, "X-User-Id", "89547c5944a34976a376c5b632a4164a", "")) {
    Logger::error("PrismService: Failed to fetch stats for %s", uuid.c_str());
    t_lastError = LastError::HttpFailure;
    if (body.find("Rate limit exceeded") != std::string::npos) {
      t_lastError = LastError::RateLimited;
    } else if (body.find("failed to cache.GetOrCreate") != std::string::npos || body.find("player not stored") != std::string::npos) {
      t_lastError = LastError::InternalServerError;
    }
    prismDbg("HTTP FAIL uuid=%s err=%d", uuid.c_str(), (int)t_lastError);
    return std::nullopt;
  }

  std::string preview = body.substr(0, 120);
  for (char &c : preview) if (c == '\n' || c == '\r') c = ' ';
  prismDbg("HTTP OK uuid=%s body_len=%zu preview='%s%s'", uuid.c_str(),
           body.size(), preview.c_str(),
           body.size() > 120 ? "..." : "");

  const auto doc = Json::parse(body);
  const Json::Value *root = Json::root(doc);
  const Json::Value *playerMember = Json::member(root, "player");
  if (playerMember && playerMember->is_null()) {
    t_lastError = LastError::NoPlayerData;
    prismDbg("NoPlayerData uuid=%s (player is null)", uuid.c_str());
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
    prismDbg("NoPlayerData uuid=%s hint=%s", uuid.c_str(), hint);
    return std::nullopt;
  }

  Hypixel::PlayerStats ps;
  ps.uuid = uuid;

  if (!HypixelJson::readIdentity(player, ps)) {
    t_lastError = LastError::NoPlayerData;
    prismDbg("NoPlayerData uuid=%s (no displayname)", uuid.c_str());
    return std::nullopt;
  }
  ps.isFetched = true;

  double level = 0.0;
  double netExp = 0.0;
  if (Json::findDouble(root, "networkLevel", level) && level > 0.0) {
    ps.networkLevel = (int)std::floor(level);
  } else if (Json::findDouble(root, "networkExp", netExp) ||
             Json::findDouble(root, "network_exp", netExp)) {
    ps.networkLevel = calculateNetworkLevel(netExp);
  }

  const Json::Value *bw = HypixelJson::bedwarsObject(player, root);
  if (bw) {
    int exp = 0;
    if (Json::getInt(bw, "Experience", exp)) {
      ps.bedwarsStar = getLevelForExp(exp);
    }
    HypixelJson::readBedwars(bw, root, ps);
  }

  prismDbg("PARSE OK uuid=%s star=%d active_star=%s scheme=%s fk=%d wins=%d", uuid.c_str(),
           ps.bedwarsStar, ps.activeStar.c_str(), ps.activePrestigeScheme.c_str(),
           ps.bedwarsFinalKills, ps.bedwarsWins);
  return ps;
}
