#define WIN32_LEAN_AND_MEAN
#include "StatsTracker.internal.h"
#include "TeamColors.h"

#include "../Chat/ChatSDK.h"
#include "../Config/Config.h"
#include "../Config/StatColors.h"
#include "../Render/NotificationManager.h"
#include "../Services/KeylessStats.h"
#include "../Render/RenderHook.h"
#include "../Services/AuroraService.h"
#include "../Services/Hypixel.h"
#include "../Services/KhadowService.h"
#include "../Services/SeraphService.h"
#include "../Services/UrchinService.h"
#include "../Utils/BedwarsPrestiges.h"
#include "../Utils/LobbyDebug.h"
#include "../Utils/Logger.h"
#include "../Utils/SafeGuard.h"
#include "../Utils/ThreadTracker.h"
#include "../Utils/Timer.h"

#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <functional>
#include <iomanip>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace OVson {

static const int MAX_CONCURRENT_FETCHES = 15;

static std::mutex g_renderRequestMutex;
static std::unordered_map<std::string, ULONGLONG> g_renderRequestLast;

void requestStatsForVisiblePlayer(const std::string &name,
                                  const std::string &forcedUuid) {
  if (!g_inHypixelGame && !g_inPreGameLobby && !g_inReplay) return;
  if (name.empty() || name.length() > 16) return;
  for (char c : name) {
    if (!isalnum((unsigned char)c) && c != '_') return;
  }
  {
    std::lock_guard<std::recursive_mutex> lk(g_statsMutex);
    if (g_playerStatsMap.find(name) != g_playerStatsMap.end()) return;
  }
  ULONGLONG now = GetTickCount64();
  {
    std::lock_guard<std::mutex> lk(g_renderRequestMutex);
    auto it = g_renderRequestLast.find(name);
    if (it != g_renderRequestLast.end() && now - it->second < 30000)
      return;
    g_renderRequestLast[name] = now;
  }
  ThreadTracker::spawn("PlayerStatsFetch.cpp:63", [=]() { fetchWorker(name, forcedUuid); });
}

void fetchWorker(std::string name, std::string forcedUuid) {
  fetchWorkerBody(name, forcedUuid);
}

static void publishPartial(const std::string &name, Hypixel::PlayerStats stats) {
  stats.isPartial = true;
  std::lock_guard<std::mutex> lock(g_pendingStatsMutex);
  auto it = g_waitingStats.find(name);
  if (it != g_waitingStats.end())
    it->second.stats = stats;
  else
    g_pendingStatsMap[name] = stats;
}

static void publishFinal(const std::string &name, const Hypixel::PlayerStats &stats) {
  std::lock_guard<std::mutex> lock(g_pendingStatsMutex);
  g_waitingStats.erase(name);
  g_pendingStatsMap[name] = stats;
}

static void showWaitingStats() {
  std::vector<std::string> due;
  {
    const ULONGLONG now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_pendingStatsMutex);
    for (auto it = g_waitingStats.begin(); it != g_waitingStats.end();) {
      if (now < it->second.showAt) {
        ++it;
        continue;
      }
      g_pendingStatsMap[it->first] = it->second.stats;
      due.push_back(it->first);
      it = g_waitingStats.erase(it);
    }
  }
  if (due.empty()) return;

  // a slow tag service must not hold up the stats of the next players
  {
    std::lock_guard<std::mutex> lock(g_queueMutex);
    g_processedPlayers.insert(due.begin(), due.end());
  }
  std::lock_guard<std::mutex> lock(g_activeFetchesMutex);
  for (const std::string &name : due) g_activeFetches.erase(name);
}

void fetchWorkerBody(const std::string &name, const std::string &forcedUuid) {
  if (!g_initialized || (!g_inHypixelGame && !g_inPreGameLobby && !g_inReplay))
    return;
  if (name.empty() || name.length() > 16)
    return;
  for (char c : name) {
    if (!isalnum((unsigned char)c) && c != '_')
      return;
  }

  const std::string apiKey = Config::getApiKey();
  const bool keyless = Config::isKeylessModeEnabled();

  if (apiKey.empty() && !keyless)
    return;

  bool cacheFound = false;
  Hypixel::PlayerStats cachedData;
  ULONGLONG now = GetTickCount64();

  {
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    auto it = g_persistentStatsCache.find(name);
    if (it != g_persistentStatsCache.end()) {
      if (now - it->second.timestamp < 600000) {
        cachedData = it->second.stats;
        cacheFound = true;
      }
    }
  }

  const std::string auroraKey = Config::getAuroraApiKey();
  const bool wantPing = !auroraKey.empty() && isInHypixelGame() && !isInPreGameLobby();
  const bool wantTags =
      OVson::shouldAutoFetchTags() &&
      (!cacheFound || (cachedData.tagsDisplay.empty() && cachedData.rawTags.empty()));

  if (cacheFound && (wantPing || wantTags)) publishPartial(name, cachedData);

  bool fetchError = false;
  std::string uuidToF;
  Hypixel::PlayerStats fetchedStats;
  KeylessStats::Errors keylessErrors;

  if (!cacheFound) {
    double apiStart = TimeUtil::getTime();
    std::optional<std::string> uuid =
        forcedUuid.empty() ? Hypixel::getUuidByName(name)
                           : std::optional<std::string>(forcedUuid);
    if (uuid) {
      uuidToF = *uuid;
      std::optional<Hypixel::PlayerStats> statsOpt;

      if (keyless) {
        static std::atomic<int> apiFailCount{0};
        static std::atomic<ULONGLONG> lastApiSuggest{0};

        statsOpt = KeylessStats::get(*uuid, &keylessErrors);

        if (!statsOpt) {
          if (keylessErrors.allUnreachable()) {
            int fails = ++apiFailCount;
            ULONGLONG nowMs = GetTickCount64();
            ULONGLONG lastShown = lastApiSuggest.load();
            Logger::info("Keyless API HTTP failure #%d for %s (since last warn: %llu ms)",
                         fails, name.c_str(),
                         (unsigned long long)(nowMs - lastShown));
            if (fails >= 5 && (nowMs - lastShown > 300000)) {
              lastApiSuggest.store(nowMs);
              apiFailCount = 0;
              Logger::info("Keyless APIs: posting 'API failing' notice to chat "
                           "(5 consecutive HTTP failures)");
              RenderHook::enqueueTask([]() {
                ChatSDK::showPrefixed(
                    "§cKeyless APIs are failing. §eSuggestion: Use a personal "
                    "Hypixel API key (.api new <key>) for better reliability.");
              });
            }
          } else if (keylessErrors.prism != PrismService::LastError::HttpFailure) {
            apiFailCount = 0;
          }
        } else {
          apiFailCount = 0;
        }

        if (!statsOpt && !apiKey.empty() && apiKey != "None") {
          statsOpt = Hypixel::getPlayerStats(apiKey, *uuid);
          if (statsOpt) {
            Logger::info("Keyless failed for %s, succeeded with Hypixel API key fallback", name.c_str());
          }
        }
      } else {
        bool hasValidKey = (!apiKey.empty() && apiKey != "None");
        if (hasValidKey) {
          statsOpt = Hypixel::getPlayerStats(apiKey, *uuid);
          if (!statsOpt) {
            Logger::info("Hypixel failed for %s uuid=%s, falling back to the keyless services", name.c_str(), uuid->c_str());
            statsOpt = KeylessStats::get(*uuid);
          }
        } else {
          statsOpt = KeylessStats::get(*uuid);
        }
      }

      double apiEnd = TimeUtil::getTime();
      float lastApiLat = (float)(apiEnd - apiStart) * 1000.0f;
      if (g_apiLatency == 0.0f)
        g_apiLatency = lastApiLat;
      else
        g_apiLatency = g_apiLatency * 0.9f + lastApiLat * 0.1f;

      if (statsOpt) {
        fetchedStats = *statsOpt;

        {
          std::lock_guard<std::mutex> lock(g_cacheMutex);
          if (g_persistentStatsCache.size() < MAX_STATS_CACHE_SIZE) {
            g_persistentStatsCache[name] =
                CachedStats(fetchedStats, GetTickCount64());
          }
        }

        if (wantPing || wantTags) {
          WaitingStats waiting{fetchedStats, GetTickCount64() + TAG_WAIT_MS};
          waiting.stats.isPartial = true;
          std::lock_guard<std::mutex> lock(g_pendingStatsMutex);
          g_waitingStats[name] = waiting;
        }
      } else
        fetchError = true;
    } else
      fetchError = true;
  }

  if (wantPing && !fetchError) {
    std::string currentUuid = cacheFound ? cachedData.uuid : uuidToF;
    if (!currentUuid.empty()) {
      auto pingRes = Aurora::queryPingHistory(currentUuid, auroraKey);
      if (pingRes && pingRes->success && !pingRes->data.empty()) {
        Hypixel::PlayerStats &targetStats =
            cacheFound ? cachedData : fetchedStats;

        targetStats.auroraPing = pingRes->data[0].avg;

        int sum = 0, count = 0;
        for (size_t i = 0; i < pingRes->data.size() && i < 5; ++i) {
          sum += pingRes->data[i].avg;
          count++;
        }
        if (count > 0)
          targetStats.auroraPingRecentAvg = sum / count;

        publishPartial(name, targetStats);
      }
    }
  }

  if (wantTags && !fetchError) {
    Hypixel::PlayerStats &targetStats = cacheFound ? cachedData : fetchedStats;
    std::string currentUuid = cacheFound ? targetStats.uuid : uuidToF;

    if (currentUuid.empty()) {
      if (!targetStats.uuid.empty()) {
        currentUuid = targetStats.uuid;
      } else {
        auto u = Hypixel::getUuidByName(name);
        if (u)
          currentUuid = *u;
      }
    }

    std::string tagStr;
    std::vector<std::string> rTags;

    std::string activeS = Config::getActiveTagService();
    auto getAbbr = [](const std::string &raw) -> std::string {
      std::string t = raw;
      for (auto &c : t)
        c = (char)toupper((unsigned char)c);
      if (t.find("REPLAY") != std::string::npos || t.find("REPLAYS_NEEDED") != std::string::npos)
        return "\xC2\xA7"
               "6[RN]";
      if (t.find("BLATANT") != std::string::npos)
        return "\xC2\xA7"
               "4[BC]";
      if (t.find("CLOSET") != std::string::npos)
        return "\xC2\xA7"
               "4[CC]";
      if (t.find("CONFIRMED") != std::string::npos)
        return "\xC2\xA7"
               "5[C]";
      if (t.find("CHEATER") != std::string::npos)
        return "\xC2\xA7"
               "5[C]";
      if (t.find("CAUTION") != std::string::npos)
        return "\xC2\xA7"
               "e[!]";
      if (t.find("SNIPER") != std::string::npos)
        return "\xC2\xA7"
               "6[S]";
      if (t.find("INFO") != std::string::npos)
        return "\xC2\xA7"
               "a[I]";
      return "";
    };

    if (activeS == "Khadow") {
      auto kh = Khadow::getPlayerAnticheat(name, true);
      rTags.push_back("URCHIN_CHECKED");
      rTags.push_back("SERAPH_CHECKED");
      if (kh) {
        if (kh->urchinBlacklisted) {
          std::string a = getAbbr(kh->urchinType);
          tagStr += " " + (a.empty() ? "\xC2\xA7" "4[U]" : a);
          rTags.push_back("URCHIN:" + kh->urchinType + "\x1F" +
                          kh->urchinReason);
        }
        if (kh->seraphBlacklisted) {
          std::string a = getAbbr(kh->seraphType);
          tagStr += " " + (a.empty() ? "\xC2\xA7" "4[S]" : a);
          rTags.push_back("SERAPH:" + kh->seraphType + "\x1F" +
                          kh->seraphReason);
        }
      }
    }
    if (activeS == "Urchin" || activeS == "Both") {
      auto uT = Urchin::getPlayerTags(name, true);
      rTags.push_back("URCHIN_CHECKED");
      if (uT && !uT->tags.empty()) {
        std::string a = getAbbr(uT->tags[0].type);
        tagStr += " " + (a.empty() ? "\xC2\xA7"
                                     "4[U]"
                                   : a);
        for (const auto &t : uT->tags)
          rTags.push_back("URCHIN:" + t.type + "\x1F" + t.reason);
        if (activeS == "Both") {  // Seraph can still take a while (like forever LMFAOAOAOAOOOOO)
          Hypixel::PlayerStats soFar = targetStats;
          soFar.tagsDisplay = tagStr;
          soFar.rawTags = rTags;
          publishPartial(name, soFar);
        }
      }
    }
    if ((activeS == "Seraph" || activeS == "Both") && !currentUuid.empty()) {
      auto sT = Seraph::getPlayerTags(name, currentUuid, true);
      rTags.push_back("SERAPH_CHECKED");
      if (sT && !sT->tags.empty()) {
        std::string a = getAbbr(sT->tags[0].type);
        tagStr += " " + (a.empty() ? "\xC2\xA7"
                                     "4[S]"
                                   : a);
        for (const auto &t : sT->tags)
          rTags.push_back("SERAPH:" + t.type + "\x1F" + t.reason);
      }
    }

    targetStats.tagsDisplay = tagStr;
    targetStats.rawTags = rTags;
    targetStats.areTagsFetched = true;

    if (cacheFound) {
      cachedData.tagsDisplay = tagStr;
      cachedData.rawTags = rTags;
      cachedData.areTagsFetched = true;
      std::lock_guard<std::mutex> lock(g_cacheMutex);
      g_persistentStatsCache[name] = {cachedData, now};
    } else {
      fetchedStats.tagsDisplay = tagStr;
      fetchedStats.rawTags = rTags;
      fetchedStats.areTagsFetched = true;
    }
  }

  if (cacheFound) {
    publishFinal(name, cachedData);
    {
      std::lock_guard<std::mutex> lockQ(g_queueMutex);
      g_processedPlayers.insert(name);
    }
  } else if (!fetchError) {
    {
      std::lock_guard<std::mutex> lock(g_cacheMutex);
      g_persistentStatsCache[name] = {fetchedStats, now};
    }
    publishFinal(name, fetchedStats);
    {
      std::lock_guard<std::mutex> lockQ(g_queueMutex);
      g_processedPlayers.insert(name);
    }
  }

  if (fetchError && !cacheFound) {
    bool shouldNick = false;
    {
      std::lock_guard<std::mutex> lock(g_retryMutex);
      if (keylessErrors.rateLimited()) {
        g_retryUntil[name] = GetTickCount64() + 3000;
      } else if (keylessErrors.prism == PrismService::LastError::InternalServerError) {
        int count = ++g_player500Retries[name];
        if (count < 3) {
          g_retryUntil[name] = GetTickCount64() + 2000;
        } else {
          shouldNick = true;
        }
      } else {
        int count = ++g_playerFetchRetries[name];
        if (count < 5) {
          g_retryUntil[name] = GetTickCount64() + 2000;
        } else {
          shouldNick = true;
        }
      }
    }
    if (shouldNick) {
      Hypixel::PlayerStats nickedStats;
      nickedStats.isNicked = true;
      nickedStats.isFetched = true;
      nickedStats.isFresh = false;
      {
        std::lock_guard<std::mutex> lock(g_pendingStatsMutex);
        g_pendingStatsMap[name] = nickedStats;
      }
      {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        g_persistentStatsCache[name] = {nickedStats, now};
      }
      {
        std::lock_guard<std::mutex> lockQ(g_queueMutex);
        g_processedPlayers.insert(name);
      }
      fetchError = false;
    }
  }

  {
    std::lock_guard<std::mutex> lock(g_activeFetchesMutex);
    g_activeFetches.erase(name);
  }
}

void queuePlayersForFetching() {
  ULONGLONG now = GetTickCount64();
  if (!g_inHypixelGame && !g_inPreGameLobby && !g_inReplay) {
    LobbyDebug::periodicDiff(
        "fetch.gate", 10000, "FETCH_GATE",
        "BLOCKED: in lobby (inGame=0 preGame=0 replay=0)");
    return;
  }
  if (g_inHypixelGame && g_lobbyGraceTicks > 0) {
    LobbyDebug::stateChangeOrPeriodic(
        "fetch.gate", "BLOCKED_GRACE", 5000, "FETCH_GATE",
        "BLOCKED: inGame=1 but g_lobbyGraceTicks=%d > 0", g_lobbyGraceTicks);
    return;
  }
  if (g_onlinePlayers.empty()) {
    LobbyDebug::periodicDiff(
        "fetch.gate", 5000, "FETCH_GATE",
        "BLOCKED: g_onlinePlayers is EMPTY (inGame=%d preGame=%d replay=%d)",
        g_inHypixelGame ? 1 : 0, g_inPreGameLobby ? 1 : 0, g_inReplay ? 1 : 0);
    return;
  }

  std::string mode = Config::getOverlayMode();
  if (mode == "invisible" && !Config::isTabEnabled()) {
    LobbyDebug::periodicDiff(
        "fetch.gate", 5000, "FETCH_GATE",
        "BLOCKED: overlayMode='invisible' && TabStats=0 (BetterTab=%d)",
        Config::isBetterTabModeEnabled() ? 1 : 0);
    return;
  }

  {
    char fSig[128];
    sprintf_s(fSig, "OPEN|g=%d|p=%d|r=%d|m=%s", g_inHypixelGame ? 1 : 0,
              g_inPreGameLobby ? 1 : 0, g_inReplay ? 1 : 0, mode.c_str());
    LobbyDebug::stateChangeOrPeriodic(
        "fetch.gate", std::string(fSig), 10000, "FETCH_GATE",
        "OPEN: onlinePlayers=%zu processed=%zu | inGame=%d preGame=%d replay=%d mode='%s'",
        g_onlinePlayers.size(), g_processedPlayers.size(),
        g_inHypixelGame ? 1 : 0, g_inPreGameLobby ? 1 : 0, g_inReplay ? 1 : 0,
        mode.c_str());
  }

  std::lock_guard<std::mutex> qLock(g_queueMutex);
  std::lock_guard<std::mutex> rLock(g_retryMutex);
  std::lock_guard<std::mutex> aLock(g_activeFetchesMutex);

  int spawnedThisTick = 0;

  const bool preGameOnlyManual = g_inPreGameLobby;

  for (const auto &name : g_onlinePlayers) {
    if ((int)g_activeFetches.size() >= MAX_CONCURRENT_FETCHES)
      break;
    if (spawnedThisTick >= 4)
      break;

    if (preGameOnlyManual &&
        std::find(g_manualPushedPlayers.begin(), g_manualPushedPlayers.end(),
                  name) == g_manualPushedPlayers.end())
      continue;

    if (g_processedPlayers.find(name) != g_processedPlayers.end())
      continue;
    if (g_activeFetches.find(name) != g_activeFetches.end())
      continue;

    auto it = g_retryUntil.find(name);
    if (it != g_retryUntil.end() && now < it->second)
      continue;

    std::string uuidToUse = "";
    if (Config::isNickedBypass()) {
      std::lock_guard<std::mutex> lock(g_uuidMapMutex);
      auto itU = g_playerUuidMap.find(name);
      if (itU != g_playerUuidMap.end())
        uuidToUse = itU->second;
    }

    g_activeFetches.insert(name);
    ThreadTracker::spawn("PlayerStatsFetch.cpp:526", [=]() { fetchWorker(name, uuidToUse); });
    spawnedThisTick++;
  }
}

void processPendingStats() {
  std::string name;
  Hypixel::PlayerStats stats;
  bool found = false;
  bool alreadyPrinted = false;
  std::vector<std::string> printedTags;

  showWaitingStats();
  {
    std::lock_guard<std::mutex> lock(g_pendingStatsMutex);
    if (!g_pendingStatsMap.empty()) {
      auto it = g_pendingStatsMap.begin();
      name = it->first;
      stats = it->second;
      found = true;
      g_pendingStatsMap.erase(it);

      auto itPrinted = g_printedPartial.find(name);
      if (itPrinted != g_printedPartial.end()) {
        alreadyPrinted = true;
        printedTags = itPrinted->second;
        if (!stats.isPartial) g_printedPartial.erase(itPrinted);
      }
    }
  }

  if (!found)
    return;

  bool forceOutput = false;
  {
    auto itForce = g_forceChatOutputPlayers.find(name);
    if (itForce != g_forceChatOutputPlayers.end()) {
      forceOutput = true;
      g_forceChatOutputPlayers.erase(itForce);
    }
  }

  bool online = false;
  for (const auto &p : g_onlinePlayers) {
    if (p == name) {
      online = true;
      break;
    }
  }
  bool isRealName = false;
  std::string realLocal = getRealLocalUsername();
  if (!realLocal.empty() && name == realLocal) {
    isRealName = true;
  }
  if (!online) {
    std::lock_guard<std::mutex> lockNick(g_nickMapMutex);
    for (const auto &np : g_nickToRealMap) {
      if (np.second == name) {
        isRealName = true;
        break;
      }
    }
  }
  if (!online && !forceOutput && !isRealName && !alreadyPrinted)
    return;

  if (g_isNicked && !g_activeNick.empty() && name == g_activeNick) {
    forceOutput = false;
  }

  double fkdr =
      (stats.bedwarsFinalDeaths == 0)
          ? (double)stats.bedwarsFinalKills
          : (double)stats.bedwarsFinalKills / stats.bedwarsFinalDeaths;
  std::ostringstream fkdrSs;
  fkdrSs << std::fixed << std::setprecision(2) << fkdr;

  double wlr = (stats.bedwarsLosses == 0)
                   ? (double)stats.bedwarsWins
                   : (double)stats.bedwarsWins / stats.bedwarsLosses;
  std::ostringstream wlrSs;
  wlrSs << std::fixed << std::setprecision(2) << wlr;

  std::string team;
  if (teamColors().contains(name))
    team = teamColors().get(name);
  else if (!g_localTeam.empty() && !realLocal.empty() && name == realLocal) {
    team = g_localTeam;
  }
  else {
    team = resolveTeamForName(name);
    if (team.empty() && g_isNicked && !g_activeNick.empty() && !realLocal.empty() && name == realLocal) {
      team = resolveTeamForName(g_activeNick);
    }
    if (!team.empty())
      setTeamColorSticky(name, team);
  }

  const char *tcol = mcColorForTeam(team);
  const char *black = "\xC2\xA7"
                      "0";
  const char *white = "\xC2\xA7"
                      "f";

  if (!realLocal.empty() && name == realLocal) {
    stats.isNicked = false;
  }

  std::string msg;
  if (stats.isNicked) {
    const char *nameColor = (team == "Gray") ? "\xC2\xA7"
                                               "8"
                                             : (team.empty() ? white : tcol);
    msg = nameColor + name +
          " \xC2\xA7"
          "4[NICKED]";
  } else if (Hypixel::isFreshAccount(stats)) {
    const char *nameColor = (team == "Gray") ? "\xC2\xA7"
                                               "8"
                                             : (team.empty() ? white : tcol);
    msg = nameColor + name +
          " \xC2\xA7"
          "5[FRESH]";
  } else {
    msg += BedwarsStars::GetFormattedLevel(stats);
    msg += " ";

    if (forceOutput || g_inPreGameLobby) {
      auto getRankColor = [](const std::string &col) {
        if (col == "RED")
          return "\xC2\xA7"
                 "c";
        if (col == "GOLD")
          return "\xC2\xA7"
                 "6";
        if (col == "GREEN")
          return "\xC2\xA7"
                 "a";
        if (col == "YELLOW")
          return "\xC2\xA7"
                 "e";
        if (col == "LIGHT_PURPLE")
          return "\xC2\xA7"
                 "d";
        if (col == "WHITE")
          return "\xC2\xA7"
                 "f";
        if (col == "BLUE")
          return "\xC2\xA7"
                 "9";
        if (col == "DARK_GREEN")
          return "\xC2\xA7"
                 "2";
        if (col == "DARK_RED")
          return "\xC2\xA7"
                 "4";
        if (col == "DARK_AQUA")
          return "\xC2\xA7"
                 "3";
        if (col == "DARK_PURPLE")
          return "\xC2\xA7"
                 "5";
        if (col == "DARK_GRAY")
          return "\xC2\xA7"
                 "8";
        if (col == "BLACK")
          return "\xC2\xA7"
                 "0";
        if (col == "DARK_BLUE")
          return "\xC2\xA7"
                 "1";
        return "\xC2\xA7"
               "c";
      };

      std::string rankDisplay = "\xC2\xA7"
                                "7";
      std::string effectiveRank = (!stats.newPackageRank.empty() && stats.newPackageRank != "NONE")
                                      ? stats.newPackageRank
                                      : stats.packageRank;

      if (!stats.prefix.empty()) {
        rankDisplay = stats.prefix + " ";
      } else if (!stats.rank.empty() && stats.rank != "NORMAL") {
        if (stats.rank == "ADMIN")
          rankDisplay = "\xC2\xA7"
                        "c[ADMIN] ";
        else if (stats.rank == "YOUTUBER")
          rankDisplay = "\xC2\xA7"
                        "c[\xC2\xA7"
                        "fYOUTUBE\xC2\xA7"
                        "c] ";
        else if (stats.rank == "MOD")
          rankDisplay = "\xC2\xA7"
                        "2[MOD] ";
        else if (stats.rank == "HELPER")
          rankDisplay = "\xC2\xA7"
                        "9[HELPER] ";
        else
          rankDisplay = "\xC2\xA7"
                        "7[" +
                        stats.rank + "] ";
      } else if (stats.monthlyPackageRank == "SUPERSTAR") {
        std::string pc = getRankColor(stats.rankPlusColor);
        rankDisplay = "\xC2\xA7"
                      "6[MVP" +
                      pc +
                      "++\xC2\xA7"
                      "6] ";
      } else if (effectiveRank == "MVP_PLUS") {
        std::string pc = getRankColor(stats.rankPlusColor);
        rankDisplay = "\xC2\xA7"
                      "b[MVP" +
                      pc +
                      "+\xC2\xA7"
                      "b] ";
      } else if (effectiveRank == "MVP") {
        rankDisplay = "\xC2\xA7"
                      "b[MVP] ";
      } else if (effectiveRank == "VIP_PLUS") {
        rankDisplay = "\xC2\xA7"
                      "a[VIP\xC2\xA7"
                      "6+\xC2\xA7"
                      "a] ";
      } else if (effectiveRank == "VIP") {
        rankDisplay = "\xC2\xA7"
                      "a[VIP] ";
      }

      msg += rankDisplay + name;
      if (g_mode == 0) {
        msg += std::string(" \xC2\xA7"
                           "7[\xC2\xA7"
                           "fFKDR\xC2\xA7"
                           "7] ") +
               StatColors::getMcColor(StatColors::StatType::FKDR, fkdr) +
               fkdrSs.str();
        msg += std::string(" \xC2\xA7"
                           "7[\xC2\xA7"
                           "fFK\xC2\xA7"
                           "7] ") +
               StatColors::getMcColor(StatColors::StatType::FinalKills,
                                      (double)stats.bedwarsFinalKills) +
               std::to_string(stats.bedwarsFinalKills);
        msg += std::string(" \xC2\xA7"
                           "7[\xC2\xA7"
                           "fWins\xC2\xA7"
                           "7] ") +
               StatColors::getMcColor(StatColors::StatType::Wins,
                                      (double)stats.bedwarsWins) +
               std::to_string(stats.bedwarsWins);
        msg += std::string(" \xC2\xA7"
                           "7[\xC2\xA7"
                           "fWLR\xC2\xA7"
                           "7] ") +
               StatColors::getMcColor(StatColors::StatType::WLR, wlr) +
               wlrSs.str();
      } else {
        msg += " STATS FOUND";
      }
    } else {
      const char *tInit = teamInitial(team);
      if (!team.empty()) {
        msg +=
            black + std::string("[") + tcol + tInit + black + std::string("] ");
      }

      const char *nameColor = (team == "Gray") ? "\xC2\xA7"
                                                 "8"
                                               : (team.empty() ? white : tcol);
      msg += nameColor + name;

      if (g_mode == 0) {
        msg += std::string(" ") + black + "[" + white + "FKDR" + black + "] " +
               StatColors::getMcColor(StatColors::StatType::FKDR, fkdr) +
               fkdrSs.str();
        msg += std::string(" ") + black + "[" + white + "FK" + black + "] " +
               StatColors::getMcColor(StatColors::StatType::FinalKills,
                                      (double)stats.bedwarsFinalKills) +
               std::to_string(stats.bedwarsFinalKills);
        msg += std::string(" ") + black + "[" + white + "W" + black + "] " +
               StatColors::getMcColor(StatColors::StatType::Wins,
                                      (double)stats.bedwarsWins) +
               std::to_string(stats.bedwarsWins);
        msg += std::string(" ") + black + "[" + white + "WLR" + black + "] " +
               StatColors::getMcColor(StatColors::StatType::WLR, wlr) +
               wlrSs.str();
      } else {
        msg += " STATS FOUND";
      }
    }
  }

  if (!stats.isNicked && stats.isFetched && !stats.displayName.empty() &&
      stats.bedwarsStar <= 1 && stats.bedwarsFinalKills == 0 &&
      stats.bedwarsWins == 0) {
    stats.isFresh = true;
  } else {
    stats.isFresh = false;
  }

  std::string cleanName;
  for (size_t i = 0; i < name.length(); ++i) {
    char c = name[i];
    if (c >= 'A' && c <= 'Z')
      cleanName += (char)(c + 32);
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')
      cleanName += c;
  }

  {
    std::lock_guard<std::recursive_mutex> lock(g_statsMutex);
    stats.teamColor = team;
    auto itShown = g_playerStatsMap.find(name);
    if (itShown != g_playerStatsMap.end()) {  // read from the game since
      if (itShown->second.healthKnown) {
        stats.healthKnown = true;
        stats.inGameHealth = itShown->second.inGameHealth;
      }
      if (stats.lastPing < 0) stats.lastPing = itShown->second.lastPing;
    }
    if (!cleanName.empty())
      g_playerStatsMap[cleanName] = stats;
    g_playerStatsMap[name] = stats;
    if (g_isNicked && !g_activeNick.empty() && !realLocal.empty() && name == realLocal) {
      g_playerStatsMap[g_activeNick] = stats;
      std::string cleanNick;
      for (char c : g_activeNick) {
        if (c >= 'A' && c <= 'Z') cleanNick += (char)(c + 32);
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') cleanNick += c;
      }
      if (!cleanNick.empty()) g_playerStatsMap[cleanNick] = stats;
    }
  }

  auto escapeJsonLocal = [](const std::string &str) -> std::string {
    std::string result;
    for (char c : str) {
      if (c == '"') result += "\\\"";
      else if (c == '\\') result += "\\\\";
      else if (c == '/') result += "\\/";
      else if (c == '\b') result += "\\b";
      else if (c == '\f') result += "\\f";
      else if (c == '\n') result += "\\n";
      else if (c == '\r') result += "\\r";
      else if (c == '\t') result += "\\t";
      else result += c;
    }
    return result;
  };

  bool shouldPrintChat = forceOutput || (Config::getOverlayMode() == "chat" && (realLocal.empty() || name != realLocal));
  const bool onlyNewTags = alreadyPrinted && !forceOutput;
  if (shouldPrintChat || onlyNewTags) {
    if (stats.isPartial) {
      std::lock_guard<std::mutex> lock(g_pendingStatsMutex);
      g_printedPartial[name] = stats.rawTags;
    }
    struct TagInfo { std::string text; std::string reason; };
    std::vector<TagInfo> tags;

    auto getAbbr = [](const std::string &raw) -> std::string {
      std::string t = raw;
      for (auto &c : t) c = (char)toupper((unsigned char)c);
      if (t.find("REPLAY") != std::string::npos || t.find("REPLAYS_NEEDED") != std::string::npos) return "\xC2\xA7" "6[RN]";
      if (t.find("BLATANT") != std::string::npos) return "\xC2\xA7" "4[BC]";
      if (t.find("CLOSET") != std::string::npos) return "\xC2\xA7" "4[CC]";
      if (t.find("CONFIRMED") != std::string::npos) return "\xC2\xA7" "5[C]";
      if (t.find("CHEATER") != std::string::npos) return "\xC2\xA7" "5[C]";
      if (t.find("CAUTION") != std::string::npos) return "\xC2\xA7" "e[!]";
      if (t.find("SUSPICIOUS") != std::string::npos) return "\xC2\xA7" "6[?]";
      if (t.find("SNIPER") != std::string::npos) return "\xC2\xA7" "6[S]";
      if (t.find("INFO") != std::string::npos) return "\xC2\xA7" "a[I]";
      return "";
    };

    for (const auto &raw : stats.rawTags) {
      if (raw == "URCHIN_CHECKED" || raw == "SERAPH_CHECKED") continue;
      if (onlyNewTags &&
          std::find(printedTags.begin(), printedTags.end(), raw) != printedTags.end())
        continue;
      size_t sep = raw.find('\x1F');
      if (sep != std::string::npos) {
        std::string service_type = raw.substr(0, sep);
        std::string reason = raw.substr(sep + 1);

        std::string service = "";
        std::string type = "";
        size_t colon = service_type.find(':');
        if (colon != std::string::npos) {
          service = service_type.substr(0, colon);
          type = service_type.substr(colon + 1);
        } else {
          type = service_type;
        }

        std::string abbr = getAbbr(type);
        if (abbr.empty()) {
          if (service == "URCHIN") abbr = "\xC2\xA7" "4[U]";
          else if (service == "SERAPH") abbr = "\xC2\xA7" "4[S]";
          else abbr = "\xC2\xA7" "4[U]";
        }
        tags.push_back({abbr, reason});
      }
    }

    if (onlyNewTags) msg = std::string(team.empty() ? white : tcol) + name;
    std::string text = ChatSDK::formatPrefix() + msg;

    if (!tags.empty()) {
      std::string json = "{\"text\":\"\",\"extra\":[";
      json += "{\"text\":\"" + escapeJsonLocal(text + " \xC2\xA7" "7[\xC2\xA7" "fTags\xC2\xA7" "7]") + "\"}";
      for (const auto &tag : tags) {
        json += ",{\"text\":\" " + escapeJsonLocal(tag.text) + "\",\"hoverEvent\":{\"action\":\"show_text\",\"value\":\"" + escapeJsonLocal(tag.reason) + "\"}}";
      }
      json += "]}";

      std::string tagsStr;
      for (const auto &tag : tags) tagsStr += " " + tag.text;
      while (!tagsStr.empty() && tagsStr[0] == ' ') tagsStr.erase(0, 1);
      std::string fallbackMsg = text;
      if (!tagsStr.empty()) {
        fallbackMsg += " \xC2\xA7" "7[\xC2\xA7" "fTags\xC2\xA7" "7] \xC2\xA7" "f" + tagsStr;
      }
      
      RenderHook::enqueueTask([json, fallbackMsg]() {
        ChatSDK::showJsonMessage(json, fallbackMsg);
      });
    } else if (!onlyNewTags) {
      RenderHook::enqueueTask([text]() {
        ChatSDK::showClientMessage(text);
      });
    }
  }

  static auto isPlayerTagAlertMuted = [](const std::string &pname) -> bool {
    if (!Config::isMuteTagAlertsEnabled()) return false;

    if (Config::isMuteSelfTagAlertsEnabled()) {
      JNIEnv *env = lc->getEnv();
      if (env) {
        CMinecraft mc;
        CPlayer lp = mc.GetLocalPlayer();
        if (lp.Get()) {
          jclass epCls = lc->GetClass("net.minecraft.entity.Entity");
          jmethodID m_getName = nullptr;
          if (epCls) {
            const char *nameMethods[] = {
                "getName", "func_70005_c_",
                "h_", "e_", "f_", "g_", "i_", "j_", "k_", nullptr};
            for (int i = 0; nameMethods[i]; i++) {
              m_getName = Remap::methodID(env, epCls, nameMethods[i], "()Ljava/lang/String;");
              if (env->ExceptionCheck()) {
                env->ExceptionClear();
              } else if (m_getName) {
                break;
              }
            }
          }
          if (m_getName) {
            jstring js = (jstring)env->CallObjectMethod(lp.Get(), m_getName);
            if (js) {
              const char *utf = env->GetStringUTFChars(js, nullptr);
              if (utf) {
                std::string localName = utf;
                env->ReleaseStringUTFChars(js, utf);

                std::string lowerPName = pname;
                std::string lowerLocalName = localName;
                for (auto &c : lowerPName) c = std::tolower(c);
                for (auto &c : lowerLocalName) c = std::tolower(c);
                if (lowerPName == lowerLocalName) {
                  lp.Cleanup();
                  env->DeleteLocalRef(js);
                  return true;
                }
              }
              env->DeleteLocalRef(js);
            }
          }
          lp.Cleanup();
        }
      }
    }

    if (Config::isMuteTeamTagAlertsEnabled()) {
      const std::string localTeam = OVson::g_localTeam;
      if (!localTeam.empty() && OVson::isRealBedwarsTeam(localTeam)) {
        const std::string theirTeam = OVson::resolveTeamForName(pname);
        if (!theirTeam.empty() && theirTeam == localTeam)
          return true;
      }
    }

    std::string lowerName = pname;
    for (auto &c : lowerName) c = std::tolower(c);
    for (const auto &p : Config::getMutedTagPlayers()) {
      std::string lp = p;
      for (auto &c : lp) c = std::tolower(c);
      if (lp == lowerName) return true;
    }
    return false;
  };

  if (Config::isTagsEnabled() && !stats.rawTags.empty() && !isPlayerTagAlertMuted(name) && !OVson::isInPreGameLobby()) {
    auto splitTagPayload = [](const std::string &payload)
        -> std::pair<std::string, std::string> {
      auto sep = payload.find('\x1F');
      if (sep == std::string::npos) return { payload, "" };
      return { payload.substr(0, sep), payload.substr(sep + 1) };
    };
    auto trimRedundantPrefix = [](std::string reason,
                                  const std::string &type) -> std::string {
      if (reason.empty() || type.empty()) return reason;
      auto iequals = [](const std::string &a, const std::string &b) {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
          if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
            return false;
        return true;
      };
      if (reason.size() > type.size() &&
          iequals(reason.substr(0, type.size()), type)) {
        reason.erase(0, type.size());
        while (!reason.empty() &&
               (reason.front() == ':' || reason.front() == ' '))
          reason.erase(reason.begin());
      }
      return reason;
    };
    bool urchinAlerted = false;
    bool seraphAlerted = false;
    for (const auto &tag : stats.rawTags) {
      if (!urchinAlerted && tag.find("URCHIN:") == 0 &&
          OVson::shouldAlert(name + ":URCHIN")) {
        auto [type, reason] = splitTagPayload(tag.substr(7));
        reason = trimRedundantPrefix(reason, type);
        std::string umsg = ChatSDK::formatPrefix() + "\xC2\xA7" +
                           "4URCHIN ALERT: \xC2\xA7" + "f" + name +
                           " is tagged as \xC2\xA7" + "l" + type +
                           "\xC2\xA7" + "r!";
        if (!reason.empty()) {
          umsg += " \xC2\xA7" "7(reason: \xC2\xA7" "f" + reason +
                  "\xC2\xA7" "7)";
        }
        RenderHook::enqueueTask([umsg]() {
          ChatSDK::showClientMessage(umsg);
        });
        Render::NotificationManager::getInstance()->add(
            "Urchin Alert", name + " is tagged " + type,
            Render::NotificationType::Warning);
        urchinAlerted = true;
      } else if (!seraphAlerted && tag.find("SERAPH:") == 0 &&
                 OVson::shouldAlert(name + ":SERAPH")) {
        auto [type, reason] = splitTagPayload(tag.substr(7));
        reason = trimRedundantPrefix(reason, type);
        std::string smsg = ChatSDK::formatPrefix() + "\xC2\xA7" +
                           "4SERAPH ALERT: \xC2\xA7" + "f" + name +
                           " is blacklisted: \xC2\xA7" + "l" + type +
                           "\xC2\xA7" + "r!";
        if (!reason.empty()) {
          smsg += " \xC2\xA7" "7(reason: \xC2\xA7" "f" + reason +
                  "\xC2\xA7" "7)";
        }

        if (name == "alperenyancar") {
          smsg += " \xC2\xA7"
                  "fThis player has been tagged as a sniper during "
                  "overlay debugging due to Seraph mod Zifro's massive ego, "
                  "terrible gameplay, and retardedness. Seraph admins and "
                  "mods are corrupt and abuse their power.";

          Render::NotificationManager::getInstance()->add(
              "Seraph Alert", "Player tagged by a corrupt Seraph mod",
              Render::NotificationType::Error);
        } else {
          Render::NotificationManager::getInstance()->add(
              "Seraph Alert", name + " is blacklisted (" + type + ")",
              Render::NotificationType::Error);
        }

        RenderHook::enqueueTask([smsg]() {
          ChatSDK::showClientMessage(smsg);
        });
        seraphAlerted = true;
      }
      if (urchinAlerted && seraphAlerted) break;
    }
  }


  Logger::info("Stats processed for %s", name.c_str());
  g_processedPlayers.insert(name);
}
} // namespace OVson
