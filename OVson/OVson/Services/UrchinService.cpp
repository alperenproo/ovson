#include "UrchinService.h"
#include "../Chat/ChatSDK.h"
#include "../Config/Config.h"
#include "../Logic/StatsTracker.h"
#include "../Net/Http.h"
#include "../Utils/Json.h"
#include "../Render/NotificationManager.h"
#include "../Utils/Logger.h"
#include "../Utils/SafeGuard.h"
#include "../Utils/ThreadTracker.h"
#include <Windows.h>
#include <chrono>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include "../Services/Hypixel.h"

namespace Urchin {
struct CachedTags {
  PlayerTags data;
  std::chrono::steady_clock::time_point timestamp;
};

static std::unordered_map<std::string, CachedTags> g_cache;
static std::mutex g_cacheMutex;
static const size_t MAX_CACHE_SIZE = 200;
static const int CACHE_EXPIRY_SECONDS = 300;

static bool hasError(const Json::Value *root) {
  const Json::Value *e = Json::find(root, "error");
  return e && !e->is_null();
}

static bool parseTagsResponse(const std::string &body, PlayerTags &result) {
  const auto doc = Json::parse(body);
  const Json::Value *root = Json::root(doc);
  if (!root || hasError(root))
    return false;
  Json::findString(root, "uuid", result.uuid);
  if (const Json::Value *arr = Json::array(Json::find(root, "tags"))) {
    for (const Json::Value &obj : *arr) {
      Tag tag;
      Json::getString(&obj, "tag_type", tag.type);
      Json::getString(&obj, "reason", tag.reason);
      if (!tag.type.empty()) {
        result.tags.push_back(tag);
      }
    }
  }
  return true;
}

static void pruneCacheLocked() {
  auto now = std::chrono::steady_clock::now();

  for (auto it = g_cache.begin(); it != g_cache.end();) {
    auto age = std::chrono::duration_cast<std::chrono::seconds>(
                   now - it->second.timestamp)
                   .count();
    if (age > CACHE_EXPIRY_SECONDS) {
      it = g_cache.erase(it);
    } else {
      ++it;
    }
  }

  while (g_cache.size() > MAX_CACHE_SIZE) {
    auto oldest = g_cache.begin();
    for (auto it = g_cache.begin(); it != g_cache.end(); ++it) {
      if (it->second.timestamp < oldest->second.timestamp) {
        oldest = it;
      }
    }
    g_cache.erase(oldest);
  }
}

static std::string toLower(const std::string &str) {
  std::string s = str;
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return (char)std::tolower(c); });
  return s;
}

static std::unordered_map<std::string, std::chrono::steady_clock::time_point>
    g_pendingFetches;
static std::mutex g_pendingMutex;

std::optional<PlayerTags> getPlayerTags(const std::string &username,
                                        bool wait) {
  if (username.empty()) return std::nullopt;
  if (!Config::isTagsEnabled()) return std::nullopt;
  std::string activeSvc = Config::getActiveTagService();
  if (activeSvc != "Urchin" && activeSvc != "Both") return std::nullopt;

  std::string lowerUser = toLower(username);
  auto now = std::chrono::steady_clock::now();

  {
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    auto it = g_cache.find(lowerUser);
    if (it != g_cache.end()) {
      auto age = std::chrono::duration_cast<std::chrono::seconds>(
                     now - it->second.timestamp)
                     .count();
      if (age < CACHE_EXPIRY_SECONDS) {
        Logger::tagDebug("[Urchin] Cache hit for '%s' (age %llds, tags: %zu)", username.c_str(), (long long)age, it->second.data.tags.size());
        return it->second.data;
      }
    }
  }

  {
    std::lock_guard<std::mutex> lock(g_pendingMutex);
    auto it = g_pendingFetches.find(lowerUser);
    if (it != g_pendingFetches.end()) {
      auto age = std::chrono::duration_cast<std::chrono::seconds>(now - it->second).count();
      if (age < 10) {
        if (!wait) {
          Logger::tagDebug("[Urchin] Async fetch skipped (already pending) for '%s'", username.c_str());
          return std::nullopt;
        }
      }
    }
    g_pendingFetches[lowerUser] = now;
  }

  if (!wait && OVson::isInPreGameLobby()) {
    std::lock_guard<std::mutex> lock(g_pendingMutex);
    g_pendingFetches.erase(lowerUser);
    Logger::tagDebug("[Urchin] Async fetch skipped for '%s': In pre-game lobby", username.c_str());
    return std::nullopt;
  }

  if (wait) {
    std::string apiKey = Config::getUrchinApiKey();
    std::string url = "https://api.urchin.gg/v3/player/tags?player=" + username;
    if (!apiKey.empty()) {
      url += "&key=" + apiKey;
    }

    std::string body;
    Logger::tagDebug("[Urchin] Sync GET request for '%s' (API key set: %s)", username.c_str(), apiKey.empty() ? "NO" : "YES");

    bool ok = false;
    int maxRetries = 3;
    for (int attempt = 0; attempt < maxRetries; ++attempt) {
      ok = Http::get(url, body, "X-API-Key", apiKey);
      Logger::tagDebug("[Urchin] Http::get attempt %d ok=%d, bodyLen=%zu", attempt + 1, ok ? 1 : 0, body.size());

      if (body.find("Rate limit exceeded") != std::string::npos ||
          body.find("rate limit") != std::string::npos ||
          body.find("429") != std::string::npos) {
        Logger::tagDebug("[Urchin] Rate limit hit for '%s' (attempt %d): %s", username.c_str(), attempt + 1, body.substr(0, 100).c_str());
        if (attempt < maxRetries - 1) {
          std::this_thread::sleep_for(std::chrono::seconds(10));
          continue;
        }
      }
      break;
    }

    PlayerTags result;
    if (ok && !body.empty() && parseTagsResponse(body, result)) {
      {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        pruneCacheLocked();
        g_cache[lowerUser] = {result, std::chrono::steady_clock::now()};
      }
      {
        std::lock_guard<std::mutex> lock(g_pendingMutex);
        g_pendingFetches.erase(lowerUser);
      }
      Logger::tagDebug("[Urchin] Sync Success for '%s' (uuid: %s, tags: %zu)", username.c_str(), result.uuid.c_str(), result.tags.size());
      for (const auto &t : result.tags) {
        Logger::tagDebug("  -> Tag: type='%s', reason='%s'", t.type.c_str(), t.reason.c_str());
      }
      return result;
    } else {
      {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        pruneCacheLocked();
        g_cache[lowerUser] = {result, std::chrono::steady_clock::now()};
      }
      {
        std::lock_guard<std::mutex> lock(g_pendingMutex);
        g_pendingFetches.erase(lowerUser);
      }
      Logger::tagDebug("[Urchin] Sync Failed for '%s', ok=%d, bodySnippet: %s", username.c_str(), ok ? 1 : 0, body.substr(0, 150).c_str());
    }
    return std::nullopt;
  }

  ThreadTracker::increment();
  if (ThreadTracker::g_activeThreads.load() > 12) {
    ThreadTracker::decrement();
    std::lock_guard<std::mutex> lock(g_pendingMutex);
    g_pendingFetches.erase(lowerUser);
    Logger::tagDebug("[Urchin] Async thread skipped for '%s': Too many active threads (%d)", username.c_str(), ThreadTracker::g_activeThreads.load());
    return std::nullopt;
  }

  std::thread([username, lowerUser]() {
    SafeGuard::installSehTranslator();
    SafeGuard::run("Urchin::worker", [&]() {
      if (ThreadTracker::shouldStop()) return;
      std::string apiKey = Config::getUrchinApiKey();
      
      std::string url = "https://api.urchin.gg/v3/player/tags?player=" + username;
      if (!apiKey.empty()) {
        url += "&key=" + apiKey;
      }

      std::string body;
      Logger::tagDebug("[Urchin] Async worker started for '%s' (API key set: %s)", username.c_str(), apiKey.empty() ? "NO" : "YES");

      bool ok = false;
      int maxRetries = 3;
      for (int attempt = 0; attempt < maxRetries; ++attempt) {
        if (ThreadTracker::shouldStop()) return;
        ok = Http::get(url, body, "X-API-Key", apiKey);
        Logger::tagDebug("[Urchin] Async Http::get attempt %d ok=%d, bodyLen=%zu", attempt + 1, ok ? 1 : 0, body.size());

        if (body.find("Rate limit exceeded") != std::string::npos ||
            body.find("rate limit") != std::string::npos ||
            body.find("429") != std::string::npos) {
          Logger::tagDebug("[Urchin] Async Rate limit hit for '%s' (attempt %d): %s", username.c_str(), attempt + 1, body.substr(0, 100).c_str());
          if (attempt < maxRetries - 1) {
            std::this_thread::sleep_for(std::chrono::seconds(10));
            continue;
          }
        }
        break;
      }

      PlayerTags result;
      bool success = false;
      std::string failReason = "Unknown";

      if (ok && !body.empty() && parseTagsResponse(body, result)) {
        success = true;
      } else {
        if (!ok)
          failReason = "HTTP request failed";
        else if (body.empty())
          failReason = "Empty response";
        else if (body.find("\"error\"") != std::string::npos)
          failReason = "API error response";
        else
          failReason = "JSON parse failed";
      }

      {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        pruneCacheLocked();
        g_cache[lowerUser] = {result, std::chrono::steady_clock::now()};
      }

      {
        std::lock_guard<std::mutex> lock(g_pendingMutex);
        g_pendingFetches.erase(lowerUser);
      }

      if (success) {
        Logger::tagDebug("[Urchin] Async Success for '%s' (uuid: %s, tags: %zu)", username.c_str(), result.uuid.c_str(), result.tags.size());
        for (const auto &t : result.tags) {
          Logger::tagDebug("  -> Tag: type='%s', reason='%s'", t.type.c_str(), t.reason.c_str());
        }
      } else {
        Logger::tagDebug("[Urchin] Async Failed for '%s' - Reason: %s, bodySnippet: %s", username.c_str(), failReason.c_str(), body.substr(0, 150).c_str());
      }
    });
    ThreadTracker::decrement();
  }).detach();

  return std::nullopt;
}

struct CachedMonthly {
  MonthlyStats data;
  std::chrono::steady_clock::time_point timestamp;
};

static std::unordered_map<std::string, CachedMonthly> g_monthlyCache;
static std::mutex g_monthlyCacheMutex;
static std::unordered_map<std::string, std::chrono::steady_clock::time_point> g_pendingMonthlyFetches;
static std::mutex g_pendingMonthlyMutex;
static const size_t MAX_MONTHLY_CACHE_SIZE = 200;
static const int MONTHLY_CACHE_EXPIRY_SECONDS = 300;

static void pruneMonthlyCacheLocked() {
  auto now = std::chrono::steady_clock::now();
  for (auto it = g_monthlyCache.begin(); it != g_monthlyCache.end();) {
    auto age = std::chrono::duration_cast<std::chrono::seconds>(now - it->second.timestamp).count();
    if (age > MONTHLY_CACHE_EXPIRY_SECONDS) {
      it = g_monthlyCache.erase(it);
    } else {
      ++it;
    }
  }

  while (g_monthlyCache.size() > MAX_MONTHLY_CACHE_SIZE) {
    auto oldest = g_monthlyCache.begin();
    for (auto it = g_monthlyCache.begin(); it != g_monthlyCache.end(); ++it) {
      if (it->second.timestamp < oldest->second.timestamp) {
        oldest = it;
      }
    }
    g_monthlyCache.erase(oldest);
  }
}

static bool extractDeltaInt(const Json::Value *delta, const char *key, int &outVal) {
  const Json::Value *v = Json::find(delta, key);
  if (!v)
    return false;
  if (v->is_object()) {
    v = Json::member(v, "new");
    if (!v)
      return false;
  }
  if (v->is_null()) {
    outVal = 0;
    return true;
  }
  if (Json::asInt(v, outVal))
    return true;
  if (v->is_string()) {
    outVal = (int)strtol(v->get_ref<const std::string &>().c_str(), nullptr, 10);
    return true;
  }
  return false;
}

static bool parseMonthlyResponse(const std::string &body, MonthlyStats &result) {
  const auto doc = Json::parse(body);
  const Json::Value *root = Json::root(doc);
  if (!root || hasError(root))
    return false;

  const Json::Value *delta = Json::find(root, "delta");
  if (!delta || delta->is_null())
    return false;

  Json::findString(root, "uuid", result.uuid);
  Json::findString(root, "displayname", result.displayName);
  Json::findString(root, "from_readable", result.fromReadable);
  long long from = 0;
  if (Json::findInt64(root, "from", from))
    result.fromTimestamp = from;

  bool hasFk = extractDeltaInt(delta, "final_kills_bedwars", result.finalKills);
  bool hasFd = extractDeltaInt(delta, "final_deaths_bedwars", result.finalDeaths);
  bool hasWins = extractDeltaInt(delta, "wins_bedwars", result.wins);
  bool hasLosses = extractDeltaInt(delta, "losses_bedwars", result.losses);
  bool hasBeds = extractDeltaInt(delta, "beds_broken_bedwars", result.bedsBroken);
  bool hasBedsLost = extractDeltaInt(delta, "beds_lost_bedwars", result.bedsLost);
  bool hasKills = extractDeltaInt(delta, "kills_bedwars", result.kills);
  bool hasDeaths = extractDeltaInt(delta, "deaths_bedwars", result.deaths);

  bool hasAny = hasFk || hasFd || hasWins || hasLosses || hasBeds || hasBedsLost || hasKills || hasDeaths;
  if (!hasAny) {
    const std::string text = delta->dump();
    if (text.find("Bedwars") != std::string::npos || text.find("bedwars") != std::string::npos) {
      hasAny = true;
    }
  }

  if (!hasAny) {
    return false;
  }

  result.hasData = true;
  if (result.finalDeaths <= 0) {
    result.fkdr = (result.finalKills > 0) ? (double)result.finalKills : 0.0;
  } else {
    result.fkdr = (double)result.finalKills / (double)result.finalDeaths;
  }

  if (result.losses <= 0) {
    result.wlr = (result.wins > 0) ? (double)result.wins : 0.0;
  } else {
    result.wlr = (double)result.wins / (double)result.losses;
  }

  return true;
}

std::optional<MonthlyStats> getSessionStats(Period period, const std::string &player, bool wait) {
  if (player.empty()) return std::nullopt;
  std::string apiKey = Config::getUrchinApiKey();
  if (apiKey.empty()) {
    Logger::tagDebug("[Urchin] Session stats fetch skipped: API key empty");
    return std::nullopt;
  }

  const std::string periodName = period == Period::Daily    ? "daily"
                                 : period == Period::Weekly ? "weekly"
                                                            : "monthly";
  std::string lowerUser = periodName + ":" + toLower(player);
  auto now = std::chrono::steady_clock::now();

  {
    std::lock_guard<std::mutex> lock(g_monthlyCacheMutex);
    auto it = g_monthlyCache.find(lowerUser);
    if (it != g_monthlyCache.end()) {
      auto age = std::chrono::duration_cast<std::chrono::seconds>(now - it->second.timestamp).count();
      if (age < MONTHLY_CACHE_EXPIRY_SECONDS) {
        Logger::tagDebug("[Urchin] Session stats cache hit for '%s' (age %llds, fkdr: %.2f)", player.c_str(), (long long)age, it->second.data.fkdr);
        if (it->second.data.hasData) return it->second.data;
        return std::nullopt;
      }
    }
  }

  {
    std::lock_guard<std::mutex> lock(g_pendingMonthlyMutex);
    auto it = g_pendingMonthlyFetches.find(lowerUser);
    if (it != g_pendingMonthlyFetches.end()) {
      auto age = std::chrono::duration_cast<std::chrono::seconds>(now - it->second).count();
      if (age < 10) {
        if (!wait) {
          return std::nullopt;
        }
      }
    }
    g_pendingMonthlyFetches[lowerUser] = now;
  }

  std::string url = "https://api.urchin.gg/v3/player/sessions/" + periodName + "?player=" + player;

  if (wait) {
    std::string body;
    bool ok = false;
    int maxRetries = 3;
    for (int attempt = 0; attempt < maxRetries; ++attempt) {
      ok = Http::get(url, body, "X-API-Key", apiKey);
      if (body.find("Rate limit exceeded") != std::string::npos ||
          body.find("rate limit") != std::string::npos ||
          body.find("429") != std::string::npos) {
        if (attempt < maxRetries - 1) {
          std::this_thread::sleep_for(std::chrono::seconds(2));
          continue;
        }
      }
      break;
    }

    MonthlyStats result;
    bool parsed = ok && parseMonthlyResponse(body, result);

    {
      std::lock_guard<std::mutex> lock(g_monthlyCacheMutex);
      pruneMonthlyCacheLocked();
      g_monthlyCache[lowerUser] = {result, std::chrono::steady_clock::now()};
    }
    {
      std::lock_guard<std::mutex> lock(g_pendingMonthlyMutex);
      g_pendingMonthlyFetches.erase(lowerUser);
    }

    if (parsed) {
      Logger::tagDebug("[Urchin] Session stats success for '%s': FK=%d, FD=%d, FKDR=%.2f", player.c_str(), result.finalKills, result.finalDeaths, result.fkdr);
      return result;
    }
    return std::nullopt;
  }

  ThreadTracker::increment();
  if (ThreadTracker::g_activeThreads.load() > 12) {
    ThreadTracker::decrement();
    std::lock_guard<std::mutex> lock(g_pendingMonthlyMutex);
    g_pendingMonthlyFetches.erase(lowerUser);
    return std::nullopt;
  }

  std::thread([player, lowerUser, url, apiKey]() {
    SafeGuard::installSehTranslator();
    SafeGuard::run("Urchin::monthlyWorker", [&]() {
      if (ThreadTracker::shouldStop()) return;
      std::string body;
      bool ok = false;
      int maxRetries = 3;
      for (int attempt = 0; attempt < maxRetries; ++attempt) {
        if (ThreadTracker::shouldStop()) return;
        ok = Http::get(url, body, "X-API-Key", apiKey);
        if (body.find("Rate limit exceeded") != std::string::npos ||
            body.find("rate limit") != std::string::npos ||
            body.find("429") != std::string::npos) {
          if (attempt < maxRetries - 1) {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            continue;
          }
        }
        break;
      }

      MonthlyStats result;
      bool parsed = ok && parseMonthlyResponse(body, result);

      {
        std::lock_guard<std::mutex> lock(g_monthlyCacheMutex);
        pruneMonthlyCacheLocked();
        g_monthlyCache[lowerUser] = {result, std::chrono::steady_clock::now()};
      }
      {
        std::lock_guard<std::mutex> lock(g_pendingMonthlyMutex);
        g_pendingMonthlyFetches.erase(lowerUser);
      }
      if (parsed) {
        Logger::tagDebug("[Urchin] Async session stats success for '%s': FK=%d, FD=%d, FKDR=%.2f", player.c_str(), result.finalKills, result.finalDeaths, result.fkdr);
      }
    });
    ThreadTracker::decrement();
  }).detach();

  return std::nullopt;
}

std::optional<MonthlyStats> getMonthlyStats(const std::string &player, bool wait) {
  return getSessionStats(Period::Monthly, player, wait);
}

void clearMonthlyCache() {
  std::lock_guard<std::mutex> lock(g_monthlyCacheMutex);
  g_monthlyCache.clear();
}

void clearCache() {
  {
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    g_cache.clear();
  }
  clearMonthlyCache();
}

bool hasAnyTags(const std::string &username) {
  auto result = getPlayerTags(username);
  return result.has_value() && !result->tags.empty();
}

} // namespace Urchin
