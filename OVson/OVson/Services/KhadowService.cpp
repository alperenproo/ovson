#include "KhadowService.h"
#include "../Config/Config.h"
#include "../Logic/StatsTracker.h"
#include "../Net/Http.h"
#include "../Utils/Json.h"
#include "../Utils/Logger.h"
#include "../Utils/SafeGuard.h"
#include "../Utils/ThreadTracker.h"
#include <chrono>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace Khadow {

namespace {

struct CachedEntry {
  AnticheatInfo data;
  std::chrono::steady_clock::time_point timestamp;
};

constexpr size_t kCacheMax        = 200;
constexpr int    kCacheExpirySec  = 300;
constexpr int    kPendingThrottleSec = 10;
constexpr const char *kEndpoint   = "https://api.khadow.lol/stats";

std::unordered_map<std::string, CachedEntry> g_cache;
std::mutex                                   g_cacheMutex;

std::unordered_map<std::string, std::chrono::steady_clock::time_point>
    g_pending;
std::mutex g_pendingMutex;

void pruneLocked() {
  auto now = std::chrono::steady_clock::now();
  for (auto it = g_cache.begin(); it != g_cache.end();) {
    auto age = std::chrono::duration_cast<std::chrono::seconds>(
                   now - it->second.timestamp).count();
    if (age > kCacheExpirySec) it = g_cache.erase(it);
    else ++it;
  }
  while (g_cache.size() > kCacheMax) {
    auto oldest = g_cache.begin();
    for (auto it = g_cache.begin(); it != g_cache.end(); ++it) {
      if (it->second.timestamp < oldest->second.timestamp) oldest = it;
    }
    g_cache.erase(oldest);
  }
}

AnticheatInfo parseResponse(const std::string &body) {
  AnticheatInfo info;
  const auto doc = Json::parse(body);
  const Json::Value *root = Json::root(doc);

  Json::findBool(root, "seraph_blacklisted", info.seraphBlacklisted);
  if (info.seraphBlacklisted) {
    Json::findString(root, "seraph_report_type", info.seraphType);
    Json::findString(root, "reason",      info.seraphReason);
  }

  std::string urchStatus;
  Json::findString(root, "urchin_status", urchStatus);
  info.urchinBlacklisted = (urchStatus == "Blacklisted");
  if (info.urchinBlacklisted) {
    Json::findString(root, "urchin_type",   info.urchinType);
    Json::findString(root, "urchin_reason", info.urchinReason);
  }
  return info;
}

bool isEnabled() {
  if (!Config::isTagsEnabled()) return false;
  const std::string &svc = Config::getActiveTagService();
  return svc == "Khadow";
}

bool doFetch(const std::string &username, AnticheatInfo &out) {
  std::string jsonBody =
      "{\"username\":" + Json::quote(username) + ",\"fetch_type\":\"anticheat\"}";
  std::string body;
  if (!Http::postJson(kEndpoint, jsonBody, body)) return false;
  if (body.empty()) return false;
  {
    const auto doc = Json::parse(body);
    if (Json::find(Json::root(doc), "error") && !Json::find(Json::root(doc), "status")) {
      return false;
    }
  }
  Logger::info("KhadowService raw body: %s", body.c_str());
  out = parseResponse(body);
  return true;
}

} // namespace

std::optional<AnticheatInfo> getPlayerAnticheat(const std::string &username,
                                                bool wait) {
  if (!isEnabled()) {
    Logger::tagDebug("[Khadow] Fetch skipped for '%s': Service disabled or active tag service is '%s'", username.c_str(), Config::getActiveTagService().c_str());
    return std::nullopt;
  }

  auto now = std::chrono::steady_clock::now();

  // cache hit?
  {
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    auto it = g_cache.find(username);
    if (it != g_cache.end()) {
      auto age = std::chrono::duration_cast<std::chrono::seconds>(
                     now - it->second.timestamp).count();
      if (age < kCacheExpirySec) {
        Logger::tagDebug("[Khadow] Cache hit for '%s' (age %llds, urchin: %d, seraph: %d)", username.c_str(), (long long)age, it->second.data.urchinBlacklisted ? 1 : 0, it->second.data.seraphBlacklisted ? 1 : 0);
        return it->second.data;
      }
    }
  }

  if (!wait && OVson::isInPreGameLobby()) {
    Logger::tagDebug("[Khadow] Async fetch skipped for '%s': In pre-game lobby", username.c_str());
    return std::nullopt;
  }

  if (wait) {
    Logger::tagDebug("[Khadow] Sync POST request for '%s'", username.c_str());
    AnticheatInfo info;
    bool ok = doFetch(username, info);
    if (ok) {
      std::lock_guard<std::mutex> lock(g_cacheMutex);
      pruneLocked();
      g_cache[username] = {info, std::chrono::steady_clock::now()};
      Logger::tagDebug("[Khadow] Sync Success for '%s' (urchin: %d, type: '%s', seraph: %d, type: '%s')", username.c_str(), info.urchinBlacklisted ? 1 : 0, info.urchinType.c_str(), info.seraphBlacklisted ? 1 : 0, info.seraphType.c_str());
      return info;
    } else {
      Logger::tagDebug("[Khadow] Sync Failed for '%s'", username.c_str());
    }
    return std::nullopt;
  }

  {
    std::lock_guard<std::mutex> lock(g_pendingMutex);
    auto it = g_pending.find(username);
    if (it != g_pending.end()) {
      auto age = std::chrono::duration_cast<std::chrono::seconds>(
                     now - it->second).count();
      if (age < kPendingThrottleSec) {
        Logger::tagDebug("[Khadow] Async fetch throttled for '%s': Pending fetch age %llds", username.c_str(), (long long)age);
        return std::nullopt;
      }
    }
    g_pending[username] = now;
  }

  ThreadTracker::increment();
  if (ThreadTracker::g_activeThreads.load() > 12) {
    ThreadTracker::decrement();
    std::lock_guard<std::mutex> lock(g_pendingMutex);
    g_pending.erase(username);
    Logger::tagDebug("[Khadow] Async thread skipped for '%s': Too many active threads (%d)", username.c_str(), ThreadTracker::g_activeThreads.load());
    return std::nullopt;
  }

  std::thread([username]() {
    SafeGuard::installSehTranslator();
    SafeGuard::run("Khadow::worker", [&]() {
      if (ThreadTracker::shouldStop()) return;
      Logger::tagDebug("[Khadow] Async worker started for '%s'", username.c_str());
      AnticheatInfo info;
      bool ok = doFetch(username, info);
      if (ThreadTracker::shouldStop()) return;
      if (ok) {
        Logger::tagDebug("[Khadow] Async Success for '%s' (urchin: %d, type: '%s', seraph: %d, type: '%s')", username.c_str(), info.urchinBlacklisted ? 1 : 0, info.urchinType.c_str(), info.seraphBlacklisted ? 1 : 0, info.seraphType.c_str());
      } else {
        Logger::tagDebug("[Khadow] Async Failed for '%s'", username.c_str());
      }
      {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        pruneLocked();
        g_cache[username] = {info, std::chrono::steady_clock::now()};
      }
      {
        std::lock_guard<std::mutex> lock(g_pendingMutex);
        g_pending.erase(username);
      }
      if (ok && Config::isGlobalDebugEnabled()) {
        Logger::log(Config::DebugCategory::General,
                    "Khadow: %s urchin=%d seraph=%d",
                    username.c_str(),
                    info.urchinBlacklisted ? 1 : 0,
                    info.seraphBlacklisted ? 1 : 0);
      }
    });
    ThreadTracker::decrement();
  }).detach();

  return std::nullopt;
}

void clearCache() {
  std::lock_guard<std::mutex> lock(g_cacheMutex);
  g_cache.clear();
}

} // namespace Khadow
