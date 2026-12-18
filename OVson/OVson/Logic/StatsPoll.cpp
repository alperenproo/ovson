#define WIN32_LEAN_AND_MEAN
#include "StatsTracker.internal.h"

#include "../Config/Config.h"
#include "../Java.h"
#include "../Render/RenderHook.h"
#include "../Utils/LobbyDebug.h"
#include "../Utils/Perf.h"
#include "../Utils/SafeGuard.h"
#include "../Utils/Timer.h"
#include "FootstepMuter.h"
#include "BowDistance.h"
#include "MojangCape.h"

#include <Windows.h>
#include <atomic>

namespace OVson {

void poll() {
  SafeGuard::installSehTranslator();
  SafeGuard::run("OVson::poll", []() { pollBody(); });
}

void pollBody() {
  LobbyDebug::counters().pollCalls.fetch_add(1, std::memory_order_relaxed);
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (!g_initialized || !env) {
    LobbyDebug::counters().pollBlockedUninit.fetch_add(1, std::memory_order_relaxed);
    LobbyDebug::periodicDiff("poll.gate", 5000, "POLL_GATE",
                             "BLOCKED: g_initialized=%d env=%p lc=%p",
                             g_initialized ? 1 : 0, (void *)env,
                             (void *)lc);
    return;
  }
  if (lc->CheckException()) {
    LobbyDebug::counters().pollBlockedException.fetch_add(1, std::memory_order_relaxed);
    LobbyDebug::periodicDiff("poll.gate", 5000, "POLL_GATE",
                             "BLOCKED: pending JNI exception on poll thread");
    return;
  }

  Config::update();

  FootstepMuter::tick(env);
  BowDistance::tick(env);
  MojangCape::tick(env);

  ULONGLONG now = GetTickCount64();
  if (g_lastChatReadTick == 0 || (now - g_lastChatReadTick) >= 20) {
    g_lastChatReadTick = now;
    {
      Perf::Scope _perf("McLogTail::tailLogOnce");
      tailLogOnce();
    }

    static std::atomic<bool> tabStatsRunning{false};
    static std::atomic<bool> preGameRunning{false};
    static std::atomic<bool> teamScanRunning{false};

    static ULONGLONG s_lastTabScan = 0;
    const ULONGLONG tabInterval =
        (g_inHypixelGame && (now - g_lastResetTick < 10000)) ? 100 : 250;
    if (now - s_lastTabScan >= tabInterval) {
      bool tabWasBusy = tabStatsRunning.exchange(true);
      if (!tabWasBusy) {
        s_lastTabScan = now;
        LobbyDebug::counters().tabEnqueued.fetch_add(1, std::memory_order_relaxed);
        RenderHook::enqueueTask([]() {
          Perf::Scope _perf("TabListScan::updateTabListStats");
          updateTabListStats();
          tabStatsRunning.store(false);
        });
      }
    }
    static ULONGLONG s_lastPreGame = 0;
    if (now - s_lastPreGame >= 250) {
      bool preWasBusy = preGameRunning.exchange(true);
      if (!preWasBusy) {
        s_lastPreGame = now;
        LobbyDebug::counters().preGameEnqueued.fetch_add(1, std::memory_order_relaxed);
        RenderHook::enqueueTask([]() {
          Perf::Scope _perf("HypixelGameState::detectPreGameLobby");
          detectPreGameLobby();
          preGameRunning.store(false);
        });
      }
    }

#if OVSON_LOBBY_DEBUG
    {
      char sig[128];
      sprintf_s(sig, "OK|TabCfg=%d|BetterTabCfg=%d",
                Config::isTabEnabled() ? 1 : 0,
                Config::isBetterTabModeEnabled() ? 1 : 0);
      LobbyDebug::stateChangeOrPeriodic(
          "poll.gate", sig, 10000, "POLL_HEALTH",
          "ACTIVE | TabCfg=%d BetterTabCfg=%d | tabBusy=%d preBusy=%d | "
          "enq(tab=%llu,pre=%llu) exec(tab=%llu,pre=%llu,skipTabOff=%llu)",
          Config::isTabEnabled() ? 1 : 0,
          Config::isBetterTabModeEnabled() ? 1 : 0, tabWasBusy ? 1 : 0,
          preWasBusy ? 1 : 0, LobbyDebug::counters().tabEnqueued.load(),
          LobbyDebug::counters().preGameEnqueued.load(),
          LobbyDebug::counters().tabExecuted.load(),
          LobbyDebug::counters().preGameExecuted.load(),
          LobbyDebug::counters().tabSkippedTabDisabled.load());
    }
#endif

    if (g_lastTeamScanTick == 0 ||
        (now - g_lastTeamScanTick) >=
            (g_inHypixelGame && (now - g_lastResetTick < 10000) ? 200 : 1000)) {
      g_lastTeamScanTick = now;
      if (!teamScanRunning.exchange(true)) {
        RenderHook::enqueueTask([]() {
          Perf::Scope _perf("ScoreboardTeams::updateTeamsFromScoreboard");
          updateTeamsFromScoreboard();
          teamScanRunning.store(false);
        });
      }
    }

    static ULONGLONG lastCleanup = 0;
    if (lastCleanup == 0 || (now - lastCleanup) >= 10000) {
      lastCleanup = now;
      cleanupStaleStats();
      pruneStatsCache();
    }

    static ULONGLONG lastSync = 0;
    if (lastSync == 0 || (now - lastSync) >= 5000) {
      lastSync = now;
      syncTeamColors();
    }

    static ULONGLONG lastTagSync = 0;
    if (lastTagSync == 0 || (now - lastTagSync) >= 2000) {
      lastTagSync = now;
      syncTags();
    }

    static ULONGLONG s_lastStatsQueue = 0;
    if (now - s_lastStatsQueue >= 100) {
      s_lastStatsQueue = now;
      Perf::Scope _perf("PlayerStatsFetch::queue+process");
      queuePlayersForFetching();
      processPendingStats();
    }

    static ULONGLONG gameStartTick = 0;
    if (g_inHypixelGame && !g_inPreGameLobby) {
      if (gameStartTick == 0)
        gameStartTick = now;
    } else {
      gameStartTick = 0;
    }

    if (g_inHypixelGame && !g_inPreGameLobby && Config::isTeamReportEnabled() && !g_teamReportSent) {
      if (now - gameStartTick >= 3000) {
        bool allReady = areAllGameStatsReady();
        bool timeout = (now - gameStartTick >= 20000);
        if ((allReady || timeout) && !g_playerStatsMap.empty()) {
          sendTeamStatsReport(false, "");
        }
      }
    }
  }

  double startTime = TimeUtil::getTime();

  static jclass s_mcCls = nullptr;
  static jfieldID s_theMc = nullptr;
  static jfieldID s_f_screen = nullptr;
  static bool s_cached = false;

  if (!s_cached) {
    jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
    if (mcCls) {
      s_mcCls = (jclass)env->NewGlobalRef(mcCls);
      s_theMc = lc->GetStaticFieldID(s_mcCls, "theMinecraft",
                                     "Lnet/minecraft/client/Minecraft;",
                                     "field_71432_P", "S", "Lave;");
      s_f_screen = lc->GetFieldID(s_mcCls, "currentScreen",
                                  "Lnet/minecraft/client/gui/GuiScreen;",
                                  "field_71462_r", "m", "Laxu;");
    }
    s_cached = true;
  }

  if (s_mcCls && s_theMc && s_f_screen) {
    jobject mcObj = env->GetStaticObjectField(s_mcCls, s_theMc);
    if (mcObj) {
      jobject screen = env->GetObjectField(mcObj, s_f_screen);
      if (screen) {
        env->DeleteLocalRef(screen);
      }
      env->DeleteLocalRef(mcObj);
    }
  }

  double endTime = TimeUtil::getTime();
  float rawLatency = (float)((endTime - startTime) * 1000.0);
  if (g_jniLatency == 0.0f) {
    g_jniLatency = rawLatency;
  } else {
    g_jniLatency = (g_jniLatency * 0.9f) + (rawLatency * 0.1f);
  }
}

} // namespace OVson
