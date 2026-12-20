#define WIN32_LEAN_AND_MEAN
#include "StatsTracker.internal.h"
#include "TabNames.h"
#include "TeamColors.h"

#include "../Chat/ChatSDK.h"
#include "../Config/Config.h"
#include "../Config/StatColors.h"
#include "../Java.h"
#include "../Render/NotificationManager.h"
#include "../Services/SeraphService.h"
#include "../Services/UrchinService.h"
#include "../Utils/BedwarsPrestiges.h"
#include "../Utils/JniGuard.h"
#include "../Utils/LobbyDebug.h"
#include "../Utils/Logger.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <jni.h>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace OVson {

namespace {

jclass mcCls = nullptr, nhCls = nullptr;
jfieldID theMc = nullptr;
jmethodID m_getNet = nullptr, m_getMap = nullptr;
jclass iterCls = nullptr, npiCls = nullptr, profCls = nullptr, uuidCls = nullptr,
       cctCls = nullptr, collCls = nullptr;
jmethodID m_iter = nullptr, m_has = nullptr, m_next = nullptr;
jmethodID m_getProf = nullptr, m_getName = nullptr, m_getId = nullptr,
          m_uuidToString = nullptr, cctInit = nullptr;

void writeTabNames(JNIEnv *env, jobject col) {
  jobject iter = env->CallObjectMethod(col, m_iter);
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (!iter) return;

  int processedTab = 0;
  while (TabNames::isShown() && env->CallBooleanMethod(iter, m_has)) {
    if (lc->CheckException())
      break;

    if (env->PushLocalFrame(100) < 0)
      break;

    jobject info = env->CallObjectMethod(iter, m_next);
    if (info && m_getProf && m_getName) {
      jobject prof = env->CallObjectMethod(info, m_getProf);
      if (prof) {
        jstring jn = (jstring)env->CallObjectMethod(prof, m_getName);
        if (jn) {
          const char *utf = env->GetStringUTFChars(jn, 0);
          std::string name(utf ? utf : "");
          if (utf)
            env->ReleaseStringUTFChars(jn, utf);

          while (true) {
            size_t pos = name.find("\xC2\xA7");
            if (pos == std::string::npos)
              break;
            if (pos + 3 <= name.length()) {
              name.erase(pos, 3);
            } else {
              name.erase(pos);
              break;
            }
          }

          if (cctInit && TabNames::replayName(env, info, name)) {
            Hypixel::PlayerStats stats;
            bool hasStats = false;
            {
              std::lock_guard<std::recursive_mutex> lock(g_statsMutex);
              auto itS = g_playerStatsMap.find(name);
              if (itS != g_playerStatsMap.end()) {
                stats = itS->second;
                hasStats = true;
              }
            }

            std::string teamColorCode = "\xC2\xA7"
                                        "f";
            std::string currentTeam;

            {
              std::lock_guard<std::recursive_mutex> lock(g_statsMutex);
              std::string knownTeam = teamColors().get(name);
              if (!knownTeam.empty()) {
                currentTeam = knownTeam;
                teamColorCode = mcColorForTeam(currentTeam);
              }
            }

            std::string sortMetric = Config::getSortMode();
            std::transform(sortMetric.begin(), sortMetric.end(),
                           sortMetric.begin(), ::tolower);
            double sortVal = 0;
            if (hasStats) {
              if (sortMetric == "fk")
                sortVal = (double)stats.bedwarsFinalKills;
              else if (sortMetric == "fkdr")
                sortVal = (stats.bedwarsFinalDeaths == 0)
                              ? (double)stats.bedwarsFinalKills
                              : (double)stats.bedwarsFinalKills /
                                    stats.bedwarsFinalDeaths;
              else if (sortMetric == "wins")
                sortVal = (double)stats.bedwarsWins;
              else if (sortMetric == "wlr")
                sortVal =
                    (stats.bedwarsLosses == 0)
                        ? (double)stats.bedwarsWins
                        : (double)stats.bedwarsWins / stats.bedwarsLosses;
              else if (sortMetric == "star")
                sortVal = (double)stats.bedwarsStar;
              else if (sortMetric == "ws")
                sortVal = (double)stats.winstreak;
            }
            if (sortMetric == "team") {
              if (currentTeam == "Red")
                sortVal = 100;
              else if (currentTeam == "Blue")
                sortVal = 200;
              else if (currentTeam == "Green")
                sortVal = 300;
              else if (currentTeam == "Yellow")
                sortVal = 400;
              else if (currentTeam == "Aqua")
                sortVal = 500;
              else if (currentTeam == "White")
                sortVal = 600;
              else if (currentTeam == "Pink")
                sortVal = 700;
              else if (currentTeam == "Gray" || currentTeam == "Grey")
                sortVal = 800;
              else
                sortVal = 999;
            }

            long rank = (long)(sortVal * 10.0);
            if (Config::isTabSortDescending())
              rank = 9999L - rank;
            if (rank < 0)
              rank = 0;
            if (rank > 9999)
              rank = 9999;
            char rankBuf[8];
            sprintf_s(rankBuf, "%04ld", rank);
            std::string calculatedPrefix = "";
            for (int i = 0; i < 4; ++i) {
              calculatedPrefix += "\xC2\xA7";
              calculatedPrefix += rankBuf[i];
            }

            std::string finalPrefix = calculatedPrefix;
            {
              std::lock_guard<std::mutex> lockR(g_stableRankMutex);
              auto itR = g_stableRankMap.find(name);
              if (hasStats) {
                g_stableRankMap[name] = calculatedPrefix;
                finalPrefix = calculatedPrefix;
              } else if (itR != g_stableRankMap.end()) {
                finalPrefix = itR->second;
              } else if (processedTab > 5 && !currentTeam.empty()) {
                g_stableRankMap[name] = calculatedPrefix;
                finalPrefix = calculatedPrefix;
              }
            }

            (void)finalPrefix;

            std::string fullTabString;
            if (hasStats) {
              if (stats.isNicked) {
                fullTabString = teamColorCode + name +
                                " \xC2\xA7"
                                "4[NICKED]";
              } else if (Hypixel::isFreshAccount(stats)) {
                fullTabString = teamColorCode + name +
                                " \xC2\xA7"
                                "5[FRESH]";
              } else {
                fullTabString =
                    teamColorCode + BedwarsStars::GetFormattedLevel(stats) + " " +
                    teamColorCode + name;
                if (Config::isTagsEnabled())
                  fullTabString += stats.tagsDisplay;
                fullTabString += " \xC2\xA7"
                                 "7: ";

                std::string dMode = Config::getTabDisplayMode();
                std::transform(dMode.begin(), dMode.end(), dMode.begin(),
                               ::tolower);
                auto format2 = [](double v) -> std::string {
                  int i = (int)(v * 100.0 + 0.5);
                  return std::to_string(i / 100) + "." + (i % 100 < 10 ? "0" : "") + std::to_string(i % 100);
                };

                if (dMode == "fk")
                  fullTabString +=
                      StatColors::getMcColor(
                          StatColors::StatType::FinalKills,
                          (double)stats.bedwarsFinalKills) +
                      std::to_string(stats.bedwarsFinalKills);
                else if (dMode == "fkdr") {
                  double fkdr = (stats.bedwarsFinalDeaths == 0)
                                    ? (double)stats.bedwarsFinalKills
                                    : (double)stats.bedwarsFinalKills /
                                          stats.bedwarsFinalDeaths;
                  fullTabString += StatColors::getMcColor(
                                       StatColors::StatType::FKDR, fkdr) +
                                   format2(fkdr);
                } else if (dMode == "wins")
                  fullTabString +=
                      StatColors::getMcColor(StatColors::StatType::Wins,
                                             (double)stats.bedwarsWins) +
                      std::to_string(stats.bedwarsWins);
                else if (dMode == "wlr") {
                  double wlr =
                      (stats.bedwarsLosses == 0)
                          ? (double)stats.bedwarsWins
                          : (double)stats.bedwarsWins / stats.bedwarsLosses;
                  fullTabString +=
                      StatColors::getMcColor(StatColors::StatType::WLR, wlr) +
                      format2(wlr);
                } else if (dMode == "star" || dMode == "lvl")
                  fullTabString += "\xC2\xA7"
                                   "6" +
                                   std::to_string(stats.bedwarsStar) +
                                   "\xC2\xA7"
                                   "e\xE2\x9C\xAF";
                else if (dMode == "ws")
                  fullTabString += "\xC2\xA7"
                                   "d" +
                                   std::to_string(stats.winstreak) + " WS";
                else if (dMode == "team")
                  fullTabString += currentTeam.empty()
                                       ? "\xC2\xA7"
                                         "7None"
                                       : teamColorCode + currentTeam;
              }
            } else {
              fullTabString = teamColorCode + name;
            }

            jstring jf = env->NewStringUTF(fullTabString.c_str());
            jobject component =
                (jf) ? env->NewObject(cctCls, cctInit, jf) : nullptr;
            if (component)
              TabNames::show(env, info, component);
            if (jf)
              env->DeleteLocalRef(jf);
            if (component)
              env->DeleteLocalRef(component);

          }
        }
      }
    }

    if (lc->CheckException()) {
      env->ExceptionClear();
    }

    env->PopLocalFrame(nullptr);
    processedTab++;
    if (processedTab > 500)
      break; // sanity
  }
  env->DeleteLocalRef(iter);
}

}  // namespace

void TabNames::fillNow() {
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (!g_initialized || !env || env->ExceptionCheck()) return;
  if (!theMc || !m_getNet || !m_getMap || !m_iter || !m_has || !m_next) return;

  jobject mc = env->GetStaticObjectField(mcCls, theMc);
  jobject net = mc ? env->CallObjectMethod(mc, m_getNet) : nullptr;
  if (env->ExceptionCheck()) env->ExceptionClear();
  jobject players = net ? env->CallObjectMethod(net, m_getMap) : nullptr;
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (players) writeTabNames(env, players);

  if (players) env->DeleteLocalRef(players);
  if (net) env->DeleteLocalRef(net);
  if (mc) env->DeleteLocalRef(mc);
}

std::vector<std::string> TabNames::playerNames() {
  std::vector<std::string> names;
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (!g_initialized || !env || env->ExceptionCheck()) return names;
  if (!theMc || !m_getNet || !m_getMap || !m_iter || !m_has || !m_next || !m_getProf || !m_getName)
    return names;

  JniGuard::JniScope scope(env);
  jobject mc = env->GetStaticObjectField(mcCls, theMc);
  jobject net = mc ? env->CallObjectMethod(mc, m_getNet) : nullptr;
  jobject players = net && !env->ExceptionCheck() ? env->CallObjectMethod(net, m_getMap) : nullptr;
  jobject iter = players && !env->ExceptionCheck() ? env->CallObjectMethod(players, m_iter) : nullptr;
  while (iter && !env->ExceptionCheck() && names.size() < 500 && env->CallBooleanMethod(iter, m_has)) {
    JniGuard::JniLocalFrame frame(env, 8);
    if (env->ExceptionCheck()) break;
    jobject info = env->CallObjectMethod(iter, m_next);
    jobject profile = info && !env->ExceptionCheck() ? env->CallObjectMethod(info, m_getProf) : nullptr;
    jstring jname = profile && !env->ExceptionCheck() ? (jstring)env->CallObjectMethod(profile, m_getName) : nullptr;
    if (!jname || env->ExceptionCheck()) continue;
    const char *utf = env->GetStringUTFChars(jname, nullptr);
    std::string name = utf ? utf : "";
    if (utf) env->ReleaseStringUTFChars(jname, utf);
    const bool valid = name.size() >= 2 && name.size() <= 16 &&
                       std::all_of(name.begin(), name.end(), [](unsigned char c) { return isalnum(c) || c == '_'; });
    if (valid) names.push_back(fullName(name));
  }
  return names;
}

void updateTabListStats() {
  LobbyDebug::counters().tabExecuted.fetch_add(1, std::memory_order_relaxed);
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  jobject iter = nullptr;
  if (!g_initialized || !env) {
    LobbyDebug::periodicDiff("tab.gate", 5000, "TAB_GATE",
                             "EARLY_RETURN: g_initialized=%d env=%p",
                             g_initialized ? 1 : 0, (void *)env);
    return;
  }

  static bool s_firstTick = true;
  if (s_firstTick) {
    LobbyDebug::event("TAB_FIRST_TICK",
                      "updateTabListStats first execution | TabStats=%d "
                      "BetterTab=%d ForgeEnv=%d jvmti=%p",
                      Config::isTabEnabled() ? 1 : 0,
                      Config::isBetterTabModeEnabled() ? 1 : 0,
                      Config::isForgeEnvironment() ? 1 : 0,
                      (void *)(lc ? lc->jvmti : nullptr));
    if (Config::isGlobalDebugEnabled()) {
      ChatSDK::showPrefixed("§a[DEBUG] updateTabListStats heartbeat active.");
    }
    s_firstTick = false;
  }

  static ULONGLONG lastUpdate = 0;
  ULONGLONG now = GetTickCount64();

  bool isTabEnabled = Config::isTabEnabled();
  if (!isTabEnabled) {
    static ULONGLONG lastWarn = 0;
    if (now - lastWarn > 30000) {
      if (Config::isGlobalDebugEnabled()) {
        ChatSDK::showPrefixed(
            "§7[DEBUG] Detection skipped: Tab is disabled in Config.");
      }
      lastWarn = now;
    }
  }

  static bool s_wasTabEnabled = false;
  bool forceReset = s_wasTabEnabled && !isTabEnabled;
  s_wasTabEnabled = isTabEnabled;

  bool doTabUpdate =
      (isTabEnabled && (now - lastUpdate >= (g_inHypixelGame ? 20 : 50))) ||
      forceReset;
  if (doTabUpdate && isTabEnabled)
    lastUpdate = now;

  if (!isTabEnabled && !forceReset) {
    LobbyDebug::counters().tabSkippedTabDisabled.fetch_add(
        1, std::memory_order_relaxed);
    LobbyDebug::periodicDiff(
        "tab.gate", 5000, "TAB_GATE",
        "SKIPPED_ALL_GAME_DETECTION: Config::isTabEnabled()=0! (BetterTab=%d "
        "forceReset=%d g_inHypixelGame=%d g_inPreGameLobby=%d g_inReplay=%d)",
        Config::isBetterTabModeEnabled() ? 1 : 0, forceReset ? 1 : 0,
        g_inHypixelGame ? 1 : 0, g_inPreGameLobby ? 1 : 0,
        g_inReplay ? 1 : 0);
    return;
  }
  if (!env)
    return;

  static jclass localCollCls = nullptr;
  static jmethodID m_size = nullptr;

  if (!mcCls) {
    mcCls = (jclass)env->NewGlobalRef(
        lc->GetClass("net.minecraft.client.Minecraft"));
    if (mcCls) {
      theMc = Remap::staticFieldID(env, mcCls, "theMinecraft", "Lnet/minecraft/client/Minecraft;");
      if (!theMc) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        theMc = Remap::staticFieldID(env, mcCls, "field_71432_P", "Lnet/minecraft/client/Minecraft;");
      }
      if (!theMc) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        theMc = Remap::staticFieldID(env, mcCls, "S", "Lave;");
      }

      m_getNet = Remap::methodID(env, mcCls, "getNetHandler", "()Lnet/minecraft/client/network/NetHandlerPlayClient;");
      if (!m_getNet) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        m_getNet = Remap::methodID(env, mcCls, "func_147114_u", "()Lnet/minecraft/client/network/NetHandlerPlayClient;");
      }
      if (!m_getNet) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        m_getNet = Remap::methodID(env, mcCls, "u", "()Lbcy;");
      }
    } else {
      ChatSDK::showPrefixed("§cCRITICAL: FAILED to find Minecraft class!");
      Logger::log(Config::DebugCategory::GUI,
                  "FAILED to find Minecraft class!");
    }

    jclass tmpNh =
        lc->GetClass("net.minecraft.client.network.NetHandlerPlayClient");
    if (!tmpNh) {
      LobbyDebug::event(
          "TAB_JNI_INIT_ERR",
          "CRITICAL: NetHandlerPlayClient class NOT FOUND! mcCls=%p theMc=%p m_getNet=%p",
          (void *)mcCls, (void *)theMc, (void *)m_getNet);
      ChatSDK::showPrefixed(
          "§cCRITICAL: FAILED to find NetHandlerPlayClient class!");
      return;
    }

    nhCls = (jclass)env->NewGlobalRef(tmpNh);
    m_getMap =
        Remap::methodID(env, nhCls, "getPlayerInfoMap", "()Ljava/util/Collection;");
    if (!m_getMap) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      m_getMap =
          Remap::methodID(env, nhCls, "func_175106_d", "()Ljava/util/Collection;");
    }
    if (!m_getMap) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      m_getMap = env->GetMethodID(nhCls, "d", "()Ljava/util/Collection;");
    }
    if (!m_getMap) {
      LobbyDebug::dumpClassMethods(
          "TabListScan::NetHandlerPlayClient(missing getPlayerInfoMap)", nhCls);
      if (Config::isGlobalDebugEnabled() && lc->jvmti) {
        Logger::log(Config::DebugCategory::GUI,
                    "FAILED: getPlayerInfoMap. Dumping NetHandler methods...");
        jint mCount = 0;
        jmethodID *pM = nullptr;
        lc->jvmti->GetClassMethods(nhCls, &mCount, &pM);
        for (int i = 0; i < mCount; i++) {
          char *n = nullptr, *s = nullptr;
          lc->jvmti->GetMethodName(pM[i], &n, &s, nullptr);
          if (n && s)
            Logger::log(Config::DebugCategory::GUI, "Method: %s | %s", n, s);
          if (n)
            lc->jvmti->Deallocate((unsigned char *)n);
          if (s)
            lc->jvmti->Deallocate((unsigned char *)s);
        }
        if (pM)
          lc->jvmti->Deallocate((unsigned char *)pM);
      }
    }

    jclass tmpColl = env->FindClass("java/util/Collection");
    if (tmpColl) {
      localCollCls = (jclass)env->NewGlobalRef(tmpColl);
      m_size = env->GetMethodID(localCollCls, "size", "()I");
    }

    LobbyDebug::event(
        "TAB_JNI_INIT_CORE",
        "mcCls=%p theMc=%p m_getNet=%p nhCls=%p m_getMap=%p collCls=%p m_size=%p",
        (void *)mcCls, (void *)theMc, (void *)m_getNet, (void *)nhCls,
        (void *)m_getMap, (void *)localCollCls, (void *)m_size);
    if (mcCls && (!theMc || !m_getNet)) {
      LobbyDebug::dumpClassFields("TabListScan::Minecraft(missing theMc)", mcCls);
      LobbyDebug::dumpClassMethods("TabListScan::Minecraft(missing m_getNet)", mcCls);
    }
  }

  if (!mcCls) {
    LobbyDebug::periodicDiff("tab.gate", 5000, "TAB_GATE",
                             "EARLY_RETURN: mcCls is NULL");
    return;
  }
  jobject mcObj = theMc ? env->GetStaticObjectField(mcCls, theMc) : nullptr;
  if (!mcObj) {
    LobbyDebug::periodicDiff("tab.gate", 5000, "TAB_GATE",
                             "EARLY_RETURN: mcObj (theMinecraft) is NULL (theMc=%p)",
                             (void *)theMc);
    static bool s_oneTime = false;
    if (!s_oneTime) {
      ChatSDK::showPrefixed("§cCRITICAL: theMinecraft object is NULL!");
      s_oneTime = true;
    }
    return;
  }

  bool usedBruteForceNet = false;
  jobject nh = m_getNet ? env->CallObjectMethod(mcObj, m_getNet) : nullptr;
  if (!nh) {
    // brute force
    jmethodID bf_getNet = lc->FindMethodBySignature(
        mcCls, "()Lnet/minecraft/client/network/NetHandlerPlayClient;");
    if (!bf_getNet)
      bf_getNet = lc->FindMethodBySignature(mcCls, "()Lbcy;");
    if (bf_getNet) {
      nh = env->CallObjectMethod(mcObj, bf_getNet);
      usedBruteForceNet = (nh != nullptr);
      if (nh) m_getNet = bf_getNet;
    }
  }

  if (!nh) {
    LobbyDebug::periodicDiff(
        "tab.gate", 5000, "TAB_GATE",
        "EARLY_RETURN: NetHandlerPlayClient (nh) is NULL (likely in main menu / disconnected; m_getNet=%p g_inHypixelGame=%d)",
        (void *)m_getNet, g_inHypixelGame ? 1 : 0);
    env->DeleteLocalRef(mcObj);
    return;
  }

  jobject col = m_getMap ? env->CallObjectMethod(nh, m_getMap) : nullptr;
  if (!col) {
    LobbyDebug::periodicDiff(
        "tab.gate", 5000, "TAB_GATE",
        "EARLY_RETURN: playerInfoMap (col) is NULL (m_getMap=%p usedBfNet=%d)",
        (void *)m_getMap, usedBruteForceNet ? 1 : 0);
    env->DeleteLocalRef(nh);
    env->DeleteLocalRef(mcObj);
    return;
  }

  LobbyDebug::periodicDiff("tab.gate", 15000, "TAB_GATE",
                           "OPEN: mcObj/nh/playerInfoMap valid (usedBfNet=%d)",
                           usedBruteForceNet ? 1 : 0);

  int playerCount = m_size ? env->CallIntMethod(col, m_size) : 0;

  bool appearsToBeLobby = true;
  bool hasStrictGameKeywords = false;
  std::string detectedServer = "unknown";
  std::string detectionReason = "Default (Lobby)";
  std::string footerText = "";
  static std::string s_resolvedCompSig = "";
  std::string compSig = s_resolvedCompSig.empty() ? "Lnet/minecraft/util/IChatComponent;"
                                                  : s_resolvedCompSig;

  static jfieldID f_currServer = nullptr;
  static jclass serverDataCls = nullptr;
  static jfieldID f_serverMOTD = nullptr;

  static jfieldID f_gui = nullptr;
  static jclass guiCls = nullptr;
  static jfieldID f_tab = nullptr;
  static jclass tabCls = nullptr;
  static jfieldID f_footer = nullptr;
  static jclass compCls = nullptr;
  static jmethodID m_getUnf = nullptr;

  if (!f_currServer && mcCls) {
    static int s_guiInitAttempts = 0;
    s_guiInitAttempts++;

    f_currServer =
        Remap::fieldID(env, mcCls, "currentServerData", "Lnet/minecraft/client/multiplayer/ServerData;");
    if (!f_currServer) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      f_currServer =
          Remap::fieldID(env, mcCls, "field_71422_O", "Lnet/minecraft/client/multiplayer/ServerData;");
    }
    if (!f_currServer) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      f_currServer = Remap::fieldID(env, mcCls, "Q", "Lbha;");
    }

    jclass tmpSD = lc->GetClass("net.minecraft.client.multiplayer.ServerData");
    if (!tmpSD) {
      if (s_guiInitAttempts <= 5) {
        LobbyDebug::event(
            "TAB_JNI_INIT_ERR",
            "EARLY_RETURN in GUI/Tab init (attempt #%d): ServerData class NOT FOUND! (f_currServer=%p - NOTE: if f_currServer!=0, GUI/Tab init will NOT re-run!)",
            s_guiInitAttempts, (void *)f_currServer);
      }
      return;
    }
    if (tmpSD) {
      serverDataCls = (jclass)env->NewGlobalRef(tmpSD);
      f_serverMOTD =
          Remap::fieldID(env, serverDataCls, "serverMOTD", "Ljava/lang/String;");
      if (!f_serverMOTD) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        f_serverMOTD = env->GetFieldID(serverDataCls, "field_78847_f",
                                       "Ljava/lang/String;");
      }
    }

    f_gui = Remap::fieldID(env, mcCls, "ingameGUI", "Lnet/minecraft/client/gui/GuiIngame;");
    if (!f_gui) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      f_gui = Remap::fieldID(env, mcCls, "field_71456_v", "Lnet/minecraft/client/gui/GuiIngame;");
    }
    if (!f_gui) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      f_gui = Remap::fieldID(env, mcCls, "q", "Laxe;");
    }
    if (!f_gui) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      f_gui = Remap::fieldID(env, mcCls, "q", "Lavo;");
    }

    jclass tmpGui = lc->GetClass("net.minecraft.client.gui.GuiIngame");
    if (tmpGui) {
      guiCls = (jclass)env->NewGlobalRef(tmpGui);

      jclass clsCls = env->GetObjectClass(guiCls);
      jmethodID mid_getName =
          env->GetMethodID(clsCls, "getName", "()Ljava/lang/String;");
      jstring jsName = (jstring)env->CallObjectMethod(guiCls, mid_getName);
      const char *cName = env->GetStringUTFChars(jsName, 0);
      std::string guiSig =
          "L" +
          (std::string)(cName ? cName : "net/minecraft/client/gui/GuiIngame") +
          ";";
      for (size_t i = 0; i < guiSig.length(); ++i)
        if (guiSig[i] == '.')
          guiSig[i] = '/';
      if (cName)
        env->ReleaseStringUTFChars(jsName, cName);

      if (!f_gui) {
        f_gui = lc->FindFieldBySignature(mcCls, guiSig.c_str());
        if (f_gui)
          Logger::log(Config::DebugCategory::GUI, "AUTO-FOUND GUI: %s",
                      guiSig.c_str());
      }

      f_tab = Remap::fieldID(env, guiCls, "overlayPlayerList", "Lnet/minecraft/client/gui/GuiPlayerTabOverlay;");
      if (!f_tab) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        f_tab = Remap::fieldID(env, guiCls, "v", "Lawh;");
      }
      if (!f_tab) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        f_tab =
            Remap::fieldID(env, guiCls, "field_175181_C", "Lnet/minecraft/client/gui/GuiPlayerTabOverlay;");
      }

      if (!f_tab && lc->jvmti) {
        jint fCount = 0;
        jfieldID *pF = nullptr;
        lc->jvmti->GetClassFields(guiCls, &fCount, &pF);
        for (int i = 0; i < fCount; i++) {
          char *n = nullptr, *s = nullptr;
          lc->jvmti->GetFieldName(guiCls, pF[i], &n, &s, nullptr);
          if (n && s &&
              (std::string(s).find("GuiPlayerTabOverlay") !=
                   std::string::npos ||
               std::string(s) == "Lawh;")) {
            f_tab = pF[i];
            if (f_tab)
              Logger::log(Config::DebugCategory::GUI, "AUTO-FOUND TAB: %s", s);
            break;
          }
          if (n)
            lc->jvmti->Deallocate((unsigned char *)n);
          if (s)
            lc->jvmti->Deallocate((unsigned char *)s);
        }
        if (pF)
          lc->jvmti->Deallocate((unsigned char *)pF);
      }
    }

    jclass tmpTab =
        lc->GetClass("net.minecraft.client.gui.GuiPlayerTabOverlay");
    if (tmpTab) {
      tabCls = (jclass)env->NewGlobalRef(tmpTab);

      jclass tmpComp = lc->GetClass("net.minecraft.util.IChatComponent");
      compSig = "Lnet/minecraft/util/IChatComponent;";
      if (tmpComp) {
        jclass compClsCls = env->GetObjectClass(tmpComp);
        jmethodID comp_getName =
            env->GetMethodID(compClsCls, "getName", "()Ljava/lang/String;");
        jstring jsCompName =
            (jstring)env->CallObjectMethod(tmpComp, comp_getName);
        const char *cCompName = env->GetStringUTFChars(jsCompName, 0);
        if (cCompName) {
          compSig = "L" + std::string(cCompName) + ";";
          for (size_t i = 0; i < compSig.length(); ++i)
            if (compSig[i] == '.')
              compSig[i] = '/';
          env->ReleaseStringUTFChars(jsCompName, cCompName);
        }
      }
      s_resolvedCompSig = compSig;

      f_footer = Remap::fieldID(env, tabCls, "footer", compSig.c_str());
      if (!f_footer) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        f_footer = Remap::fieldID(env, tabCls, "field_175245_I", compSig.c_str());
      }

      if (!f_footer && lc->jvmti) {
        // scan
        jint fCount = 0;
        jfieldID *pF = nullptr;
        lc->jvmti->GetClassFields(tabCls, &fCount, &pF);
        for (int i = 0; i < fCount; i++) {
          char *n = nullptr, *s = nullptr;
          lc->jvmti->GetFieldName(tabCls, pF[i], &n, &s, nullptr);
          if (n && s && std::string(s) == compSig) {
            f_footer = pF[i];
          }
          if (n)
            lc->jvmti->Deallocate((unsigned char *)n);
          if (s)
            lc->jvmti->Deallocate((unsigned char *)s);
        }
        if (pF)
          lc->jvmti->Deallocate((unsigned char *)pF);
      }
    }

    jclass tmpComp = lc->GetClass("net.minecraft.util.IChatComponent");
    if (!tmpComp) {
      if (s_guiInitAttempts <= 5) {
        LobbyDebug::event(
            "TAB_JNI_INIT_ERR",
            "EARLY_RETURN in GUI/Tab init (attempt #%d): IChatComponent class NOT FOUND! (f_currServer=%p)",
            s_guiInitAttempts, (void *)f_currServer);
      }
      return;
    }
    if (tmpComp) {
      compCls = (jclass)env->NewGlobalRef(tmpComp);
      m_getUnf = Remap::methodID(env, compCls, "getUnformattedText", "()Ljava/lang/String;");
      if (!m_getUnf) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        m_getUnf =
            Remap::methodID(env, compCls, "func_150260_c", "()Ljava/lang/String;");
      }
      if (!m_getUnf) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        m_getUnf = env->GetMethodID(compCls, "c", "()Ljava/lang/String;");
      }
    }

    if (s_guiInitAttempts <= 3) {
      LobbyDebug::event(
          "TAB_JNI_INIT_GUI",
          "attempt=#%d | f_currServer=%p serverDataCls=%p f_serverMOTD=%p | "
          "f_gui=%p guiCls=%p f_tab=%p tabCls=%p f_footer=%p | "
          "resolvedCompSig='%s' compCls=%p m_getUnf=%p",
          s_guiInitAttempts, (void *)f_currServer, (void *)serverDataCls,
          (void *)f_serverMOTD, (void *)f_gui, (void *)guiCls, (void *)f_tab,
          (void *)tabCls, (void *)f_footer, s_resolvedCompSig.c_str(),
          (void *)compCls, (void *)m_getUnf);
      if (s_guiInitAttempts == 1) {
        if (tabCls)
          LobbyDebug::dumpClassFields("TabListScan::GuiPlayerTabOverlay", tabCls);
        if (serverDataCls)
          LobbyDebug::dumpClassFields("TabListScan::ServerData", serverDataCls);
        if (!f_currServer || !f_gui)
          LobbyDebug::dumpClassFields("TabListScan::Minecraft(missing f_currServer/f_gui)", mcCls);
        if (!f_tab && guiCls)
          LobbyDebug::dumpClassFields("TabListScan::GuiIngame(missing f_tab)", guiCls);
        if (!m_getUnf && compCls)
          LobbyDebug::dumpClassMethods("TabListScan::IChatComponent(missing m_getUnf)", compCls);
      }
    }
  }

  bool dbgHasServerData = false;
  std::string dbgMotd = "<null>";
  std::string dbgServerIp = "<null>";
  bool dbgMotdTriggeredLobby = false;

  jobject serverData =
      f_currServer ? env->GetObjectField(mcObj, f_currServer) : nullptr;
  if (serverData) {
    dbgHasServerData = true;
    jstring motd = f_serverMOTD
                       ? (jstring)env->GetObjectField(serverData, f_serverMOTD)
                       : nullptr;
    if (motd) {
      const char *motdUtf = env->GetStringUTFChars(motd, 0);
      if (motdUtf) {
        std::string motdStr = motdUtf;
        dbgMotd = motdStr;
        if (motdStr.find("Portal") != std::string::npos ||
            motdStr.find("Lobby") != std::string::npos) {
          appearsToBeLobby = true;
          g_explicitLobbySignal = true;
          dbgMotdTriggeredLobby = true;
          detectionReason = "MOTD (Lobby Keywords)";
        }
        env->ReleaseStringUTFChars(motd, motdUtf);
      }
      env->DeleteLocalRef(motd);
    }

    {
      jclass sdClsDbg = env->GetObjectClass(serverData);
      if (sdClsDbg) {
        jfieldID f_ipDbg = lc->GetFieldID(sdClsDbg, "serverIP", "Ljava/lang/String;", "field_78845_b", "b", "Ljava/lang/String;");
        if (f_ipDbg) {
          jstring ipJ = (jstring)env->GetObjectField(serverData, f_ipDbg);
          if (ipJ) {
            const char *ipUtf = env->GetStringUTFChars(ipJ, 0);
            if (ipUtf) {
              dbgServerIp = ipUtf;
              env->ReleaseStringUTFChars(ipJ, ipUtf);
            }
            env->DeleteLocalRef(ipJ);
          }
        }
        env->DeleteLocalRef(sdClsDbg);
        if (env->ExceptionCheck()) env->ExceptionClear();
      }
    }

    std::string spoofIp = Config::getSpoofIp();
    if (!spoofIp.empty()) {
      jclass sdCls = env->GetObjectClass(serverData);
      if (sdCls) {
        jfieldID f_ip = lc->GetFieldID(sdCls, "serverIP", "Ljava/lang/String;", "field_78845_b", "b", "Ljava/lang/String;");
        if (f_ip) {
          jstring jSpoof = env->NewStringUTF(spoofIp.c_str());
          env->SetObjectField(serverData, f_ip, jSpoof);
          env->DeleteLocalRef(jSpoof);
        }
        env->DeleteLocalRef(sdCls);
        if (env->ExceptionCheck()) env->ExceptionClear();
      }
    }

    env->DeleteLocalRef(serverData);
  }

  bool dbgHasGui = false;
  bool dbgHasTab = false;
  int dbgJvmtiErr = -999;
  int dbgTabFieldTotal = 0;
  int dbgTabCompMatched = 0;
  int dbgTabCompNonNull = 0;
  std::string dbgAllTabText = "";
  std::string dbgDirectFooterProbe = "<none>";
  bool dbgFoundFinalKills = false;
  bool dbgFoundBedsBroken = false;
  bool dbgFoundKills = false;

  jobject gui = f_gui ? env->GetObjectField(mcObj, f_gui) : nullptr;

  if (gui) {
    dbgHasGui = true;
    jobject tab = f_tab ? env->GetObjectField(gui, f_tab) : nullptr;
    if (tab) {
      dbgHasTab = true;
      if (f_footer && m_getUnf) {
        jobject fComp = env->GetObjectField(tab, f_footer);
        if (env->ExceptionCheck()) {
          env->ExceptionClear();
          fComp = nullptr;
        }
        if (fComp) {
          jstring fJs = (jstring)env->CallObjectMethod(fComp, m_getUnf);
          if (env->ExceptionCheck()) {
            env->ExceptionClear();
            fJs = nullptr;
          }
          if (fJs) {
            const char *fUtf = env->GetStringUTFChars(fJs, 0);
            if (fUtf) {
              dbgDirectFooterProbe = fUtf;
              env->ReleaseStringUTFChars(fJs, fUtf);
            }
            env->DeleteLocalRef(fJs);
          }
          env->DeleteLocalRef(fComp);
        } else {
          dbgDirectFooterProbe = "<f_footer_obj_null>";
        }
      } else {
        dbgDirectFooterProbe = "<f_footer_id_null>";
      }

      // again brute force
      std::string allTabText = "";
      jint fCount = 0;
      jfieldID *pF = nullptr;
      jvmtiError gcfErr = (lc && lc->jvmti && tabCls)
                              ? lc->jvmti->GetClassFields(tabCls, &fCount, &pF)
                              : (jvmtiError)-1;
      dbgJvmtiErr = (int)gcfErr;
      dbgTabFieldTotal = (int)fCount;
      if (gcfErr == JVMTI_ERROR_NONE && pF) {
        for (int i = 0; i < fCount; i++) {
          char *n = nullptr, *s = nullptr;
          lc->jvmti->GetFieldName(tabCls, pF[i], &n, &s, nullptr);
          if (n && s && std::string(s) == compSig) {
            dbgTabCompMatched++;
            jobject comp = env->GetObjectField(tab, pF[i]);
            if (comp) {
              dbgTabCompNonNull++;
              jstring js = m_getUnf
                               ? (jstring)env->CallObjectMethod(comp, m_getUnf)
                               : nullptr;
              if (js) {
                const char *utf = env->GetStringUTFChars(js, 0);
                if (utf) {
                  std::string raw = utf;
                  for (size_t k = 0; k < raw.length(); ++k) {
                    if ((unsigned char)raw[k] == 0xC2 && k + 1 < raw.length() &&
                        (unsigned char)raw[k + 1] == 0xA7) {
                      k += 2;
                      continue;
                    }
                    if ((unsigned char)raw[k] == 0xA7) {
                      k += 1;
                      continue;
                    }
                    allTabText += raw[k];
                  }
                  allTabText += " ";
                  env->ReleaseStringUTFChars(js, utf);
                }
                env->DeleteLocalRef(js);
              }
              env->DeleteLocalRef(comp);
            }
          }
          if (n)
            lc->jvmti->Deallocate((unsigned char *)n);
          if (s)
            lc->jvmti->Deallocate((unsigned char *)s);
        }
        lc->jvmti->Deallocate((unsigned char *)pF);
      }

      std::string footerClean = allTabText;
      dbgAllTabText = footerClean;
      if (now - g_lastDetectionLogTick >= 3000) {
        if (Config::isGlobalDebugEnabled()) {
          std::string preview = footerClean;
          if (preview.length() > 100)
            preview = preview.substr(0, 100) + "...";
          Logger::log(Config::DebugCategory::GUI, "Combined Tab Text: '%s'",
                      preview.c_str());
        }
      }

      std::string lowerFooter = footerClean;
      std::transform(lowerFooter.begin(), lowerFooter.end(),
                     lowerFooter.begin(), ::tolower);

      bool foundFinalKills =
          (lowerFooter.find("final kills") != std::string::npos);
      bool foundBedsBroken =
          (lowerFooter.find("beds broken") != std::string::npos ||
           lowerFooter.find("beds b") != std::string::npos);
      bool foundKills = (lowerFooter.find("kills:") != std::string::npos ||
                         lowerFooter.find("kills :") != std::string::npos);

      dbgFoundFinalKills = foundFinalKills;
      dbgFoundBedsBroken = foundBedsBroken;
      dbgFoundKills = foundKills;

      if (foundFinalKills || foundBedsBroken ||
          (foundKills && !foundBedsBroken)) {
        hasStrictGameKeywords = true;
      }

      size_t srvPos = footerClean.find("Server: ");
      if (srvPos != std::string::npos) {
        std::string srv = footerClean.substr(srvPos + 8);
        size_t space = srv.find_first_of(" \n\r");
        if (space != std::string::npos)
          srv = srv.substr(0, space);
        detectedServer = srv;
      }

      {
        std::lock_guard<std::mutex> lock(g_footerMutex);
        g_tabFooterText = allTabText;
      }

      env->DeleteLocalRef(tab);
    }
    env->DeleteLocalRef(gui);
  }

  static jfieldID s_f_world = nullptr;
  static jclass s_worldCls = nullptr;
  static jmethodID s_m_getSB = nullptr;
  static jclass s_sbCls = nullptr;
  static jmethodID s_m_getObj = nullptr;
  static jclass s_objCls = nullptr;
  static jmethodID s_m_getDisp = nullptr;

  if (!s_f_world && mcCls) {
    static int s_sbInitAttempts = 0;
    s_sbInitAttempts++;

    s_f_world = Remap::fieldID(env, mcCls, "theWorld", "Lnet/minecraft/client/multiplayer/WorldClient;");
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
      s_f_world =
          Remap::fieldID(env, mcCls, "field_71441_e", "Lnet/minecraft/client/multiplayer/WorldClient;");
    }
    if (!s_f_world) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      s_f_world =
          Remap::fieldID(env, mcCls, "field_71441_e", "Lnet/minecraft/client/multiplayer/WorldClient;");
    }
    if (!s_f_world) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      s_f_world = Remap::fieldID(env, mcCls, "f", "Lbdb;");
    }

    jclass tmpWorld =
        lc->GetClass("net.minecraft.client.multiplayer.WorldClient");
    if (!tmpWorld) {
      if (s_sbInitAttempts <= 5) {
        LobbyDebug::event(
            "TAB_JNI_INIT_SB_ERR",
            "EARLY_RETURN in Scoreboard init (attempt #%d): WorldClient NOT FOUND! (s_f_world=%p)",
            s_sbInitAttempts, (void *)s_f_world);
      }
      return;
    }
    if (tmpWorld) {
      s_worldCls = (jclass)env->NewGlobalRef(tmpWorld);
      s_m_getSB = Remap::methodID(env, s_worldCls, "getScoreboard", "()Lnet/minecraft/scoreboard/Scoreboard;");
      if (!s_m_getSB) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        s_m_getSB = Remap::methodID(env, s_worldCls, "func_96441_U", "()Lnet/minecraft/scoreboard/Scoreboard;");
      }
      if (!s_m_getSB) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        s_m_getSB = Remap::methodID(env, s_worldCls, "func_96441_as", "()Lnet/minecraft/scoreboard/Scoreboard;");
      }
      if (!s_m_getSB) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        s_m_getSB = Remap::methodID(env, s_worldCls, "func_72967_aN", "()Lnet/minecraft/scoreboard/Scoreboard;");
      }
      if (!s_m_getSB) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        s_m_getSB = Remap::methodID(env, s_worldCls, "func_72883_A", "()Lnet/minecraft/scoreboard/Scoreboard;");
      }
      if (!s_m_getSB) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        s_m_getSB = Remap::methodID(env, s_worldCls, "Z", "()Lauo;");
      }
    }

    jclass tmpSb = lc->GetClass("net.minecraft.scoreboard.Scoreboard");
    if (!tmpSb) {
      if (s_sbInitAttempts <= 5) {
        LobbyDebug::event(
            "TAB_JNI_INIT_SB_ERR",
            "EARLY_RETURN in Scoreboard init (attempt #%d): Scoreboard NOT FOUND! (s_f_world=%p)",
            s_sbInitAttempts, (void *)s_f_world);
      }
      return;
    }
    if (tmpSb) {
      s_sbCls = (jclass)env->NewGlobalRef(tmpSb);
      s_m_getObj =
          Remap::methodID(env, s_sbCls, "getObjectiveInDisplaySlot", "(I)Lnet/minecraft/scoreboard/ScoreObjective;");
      if (!s_m_getObj) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        s_m_getObj =
            Remap::methodID(env, s_sbCls, "func_96539_a", "(I)Lnet/minecraft/scoreboard/ScoreObjective;");
      }
      if (!s_m_getObj) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        s_m_getObj = Remap::methodID(env, s_sbCls, "a", "(I)Lauk;");
      }
    }

    jclass tmpObj = lc->GetClass("net.minecraft.scoreboard.ScoreObjective");
    if (!tmpObj) {
      if (s_sbInitAttempts <= 5) {
        LobbyDebug::event(
            "TAB_JNI_INIT_SB_ERR",
            "EARLY_RETURN in Scoreboard init (attempt #%d): ScoreObjective NOT FOUND! (s_f_world=%p)",
            s_sbInitAttempts, (void *)s_f_world);
      }
      return;
    }
    if (tmpObj) {
      s_objCls = (jclass)env->NewGlobalRef(tmpObj);
      s_m_getDisp =
          Remap::methodID(env, s_objCls, "getDisplayName", "()Ljava/lang/String;");
      if (!s_m_getDisp) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        s_m_getDisp =
            Remap::methodID(env, s_objCls, "func_96678_d", "()Ljava/lang/String;");
      }
      if (!s_m_getDisp) {
        if (env->ExceptionCheck())
          env->ExceptionClear();
        s_m_getDisp = env->GetMethodID(s_objCls, "d", "()Ljava/lang/String;");
      }
    }

    if (s_sbInitAttempts <= 3) {
      LobbyDebug::event(
          "TAB_JNI_INIT_SB",
          "attempt=#%d | s_f_world=%p s_worldCls=%p s_m_getSB=%p | "
          "s_sbCls=%p s_m_getObj=%p | s_objCls=%p s_m_getDisp=%p",
          s_sbInitAttempts, (void *)s_f_world, (void *)s_worldCls,
          (void *)s_m_getSB, (void *)s_sbCls, (void *)s_m_getObj,
          (void *)s_objCls, (void *)s_m_getDisp);
      if (s_sbInitAttempts == 1) {
        if (!s_f_world)
          LobbyDebug::dumpClassFields("TabListScan::Minecraft(missing s_f_world)", mcCls);
        if (!s_m_getSB && s_worldCls)
          LobbyDebug::dumpClassMethods("TabListScan::WorldClient(missing s_m_getSB)", s_worldCls);
        if (!s_m_getObj && s_sbCls)
          LobbyDebug::dumpClassMethods("TabListScan::Scoreboard(missing s_m_getObj)", s_sbCls);
        if (!s_m_getDisp && s_objCls)
          LobbyDebug::dumpClassMethods("TabListScan::ScoreObjective(missing s_m_getDisp)", s_objCls);
      }
    }
  }

  bool dbgHasWorld = false;
  bool dbgHasSb = false;
  bool dbgHasSbObj = false;
  std::string dbgSbTitleRaw = "<null>";
  std::string dbgSbClean = "<null>";
  bool dbgSbMatchedGameBranch = false;
  bool dbgSbIsLobbyTitle = false;

  jobject world = s_f_world ? env->GetObjectField(mcObj, s_f_world) : nullptr;
  if (world) {
    dbgHasWorld = true;
    jobject sb = s_m_getSB ? env->CallObjectMethod(world, s_m_getSB) : nullptr;
    if (sb) {
      dbgHasSb = true;
      jobject obj =
          s_m_getObj ? env->CallObjectMethod(sb, s_m_getObj, 1) : nullptr;
      if (obj) {
        dbgHasSbObj = true;
        jstring dispJ = s_m_getDisp
                            ? (jstring)env->CallObjectMethod(obj, s_m_getDisp)
                            : nullptr;
        if (dispJ) {
          const char *utf = env->GetStringUTFChars(dispJ, 0);
          if (utf) {
            std::string sbTitle = utf;
            dbgSbTitleRaw = sbTitle;
            if (now - g_lastDetectionLogTick >= 10000) {
              if (g_lastDetectedModeName != "SCOREBOARD") {
                Logger::log(Config::DebugCategory::GameDetection,
                            "Raw Scoreboard: %s", sbTitle.c_str());
                g_lastDetectedModeName = "SCOREBOARD";
                g_lastDetectionLogTick = now;
              }
            }
            std::string sbClean;
            for (size_t i = 0; i < sbTitle.length(); ++i) {
              if ((unsigned char)sbTitle[i] == 0xC2 &&
                  i + 1 < sbTitle.length() &&
                  (unsigned char)sbTitle[i + 1] == 0xA7) {
                i += 2;
                continue;
              }
              if ((unsigned char)sbTitle[i] == 0xA7) {
                i += 1;
                continue;
              }
              sbClean += (char)toupper(sbTitle[i]);
            }
            dbgSbClean = sbClean;

            if (sbClean.find("BED WARS") != std::string::npos ||
                sbClean.find("SKYWARS") != std::string::npos ||
                sbClean.find("DUELS") != std::string::npos ||
                sbClean.find("WARS") != std::string::npos ||
                sbClean.find("THE BRIDGE") != std::string::npos ||
                sbClean.find("TNT") != std::string::npos ||
                sbClean.find("MURDER") != std::string::npos ||
                sbClean.find("GAMES") != std::string::npos) {
              dbgSbMatchedGameBranch = true;

              bool isLobbyTitle =
                  (sbClean.find("LOBBY") != std::string::npos ||
                   sbClean.find("WAITING") != std::string::npos ||
                   sbClean.find("STARTING") != std::string::npos);
              dbgSbIsLobbyTitle = isLobbyTitle;

              if (hasStrictGameKeywords && !isLobbyTitle) {
                appearsToBeLobby = false;
                detectionReason = "Tab Footer Keywords (Game)";
              } else {
                appearsToBeLobby = true;
                if (isLobbyTitle) {
                  detectionReason = "Scoreboard (Lobby/Waiting Keywords)";
                } else {
                  detectionReason = "No Game Keywords in Tab (Lobby)";
                }
              }
            } else if (sbClean == "HYPIXEL" ||
                       sbClean.find("LOBBY") != std::string::npos) {
              appearsToBeLobby = true;
              detectionReason = (sbClean.find("LOBBY") != std::string::npos)
                                    ? "Scoreboard (Lobby Keyword)"
                                    : "Scoreboard (Generic HYPIXEL)";
            }
            env->ReleaseStringUTFChars(dispJ, utf);
          }
          env->DeleteLocalRef(dispJ);
        }
        env->DeleteLocalRef(obj);
      }
      env->DeleteLocalRef(sb);
    }
    env->DeleteLocalRef(world);
    world = nullptr;
  }

  if (detectedServer != "unknown") {
    std::string srvLower = detectedServer;
    std::transform(srvLower.begin(), srvLower.end(), srvLower.begin(),
                   ::tolower);
    if (srvLower.find("lobby") != std::string::npos ||
        srvLower.find("mega") != std::string::npos) {
      appearsToBeLobby = true;
      detectionReason = "Server ID (Lobby)";
      if ((now - g_lastDetectionLogTick >= 10000) &&
          g_lastDetectedModeName != "LOBBY (Server ID)") {
        Logger::log(Config::DebugCategory::GameDetection, "Server: %s (LOBBY)",
                    detectedServer.c_str());
        g_lastDetectedModeName = "LOBBY (Server ID)";
        g_lastDetectionLogTick = now;
      }
    } else if (srvLower.find("mini") != std::string::npos ||
               srvLower.find("bed") != std::string::npos) {
      appearsToBeLobby = false;
      detectionReason = "Server ID (Game)";
      if ((now - g_lastDetectionLogTick >= 10000) &&
          g_lastDetectedModeName != "GAME (Server ID)") {
        Logger::log(Config::DebugCategory::GameDetection, "Server: %s (GAME)",
                    detectedServer.c_str());
        g_lastDetectedModeName = "GAME (Server ID)";
        g_lastDetectionLogTick = now;
      }
    } else {
      if ((now - g_lastDetectionLogTick >= 10000) &&
          g_lastDetectedModeName != "UNKNOWN (Server ID)") {
        Logger::log(Config::DebugCategory::GameDetection,
                    "Server: %s (UNKNOWN)", detectedServer.c_str());
        g_lastDetectedModeName = "UNKNOWN (Server ID)";
        g_lastDetectionLogTick = now;
      }
    }
  }

  if (hasStrictGameKeywords &&
      detectionReason != "Scoreboard (Lobby Keyword)" &&
      detectionReason != "Server ID (Lobby)") {
    appearsToBeLobby = false;
    detectionReason = "Tab Keywords Priority (Game)";
  }

  bool detectedLobby = appearsToBeLobby;
  if (detectedLobby) {
    g_lobbyGraceTicks++;
  } else {
    g_lobbyGraceTicks = 0;
  }

  if (now - g_lastDetectionLogTick >= 3000) {
    if (Config::isGlobalDebugEnabled()) {
      Logger::log(Config::DebugCategory::GameDetection,
                  "Current Mode: %s | Reason: %s",
                  (detectedLobby ? "LOBBY" : "GAME"), detectionReason.c_str());
    }
    g_lastDetectionLogTick = now;
  }

  bool wasInHypixelGame = g_inHypixelGame;
  bool wasExplicitSignal = g_explicitLobbySignal;

  bool shouldBeInGame = g_inHypixelGame;
  if (g_lobbyGraceTicks >= 2 || g_explicitLobbySignal) {
    shouldBeInGame = false;
    g_explicitLobbySignal = false;
  } else if (g_lobbyGraceTicks == 0 && hasStrictGameKeywords) {
    shouldBeInGame = true;
  } else if (g_lobbyGraceTicks == 0 && !hasStrictGameKeywords) {
    shouldBeInGame = false;
  }

  {
    int graceBucket = (g_lobbyGraceTicks == 0)
                          ? 0
                          : (g_lobbyGraceTicks < 10 ? g_lobbyGraceTicks : 10);
    std::string escMotd = LobbyDebug::escape(dbgMotd, 200);
    std::string escIp = LobbyDebug::escape(dbgServerIp, 120);
    std::string escSbRaw = LobbyDebug::escape(dbgSbTitleRaw, 160);
    std::string escSbClean = LobbyDebug::escape(dbgSbClean, 160);
    std::string escTabText = LobbyDebug::escape(dbgAllTabText, 600);
    std::string escDirectFooter = LobbyDebug::escape(dbgDirectFooterProbe, 400);

    char sigBuf[2048];
    sprintf_s(
        sigBuf,
        "inGame=%d->%d|detLobby=%d|gb=%d|exp=%d|rsn=%s|srv=%s|strict=%d(%d,%d,%d)|"
        "sd=%d|motd=%s|ip=%s|motdLob=%d|gui=%d|tab=%d|jvmti=%d(%d/%d/%d)|"
        "sb=%d/%d/%d|%s|%d/%d|tabTxt=%s|dirFoot=%s",
        wasInHypixelGame ? 1 : 0, shouldBeInGame ? 1 : 0,
        detectedLobby ? 1 : 0, graceBucket, wasExplicitSignal ? 1 : 0,
        detectionReason.c_str(), detectedServer.c_str(),
        hasStrictGameKeywords ? 1 : 0, dbgFoundFinalKills ? 1 : 0,
        dbgFoundBedsBroken ? 1 : 0, dbgFoundKills ? 1 : 0,
        dbgHasServerData ? 1 : 0, escMotd.c_str(), escIp.c_str(),
        dbgMotdTriggeredLobby ? 1 : 0, dbgHasGui ? 1 : 0, dbgHasTab ? 1 : 0,
        dbgJvmtiErr, dbgTabFieldTotal, dbgTabCompMatched, dbgTabCompNonNull,
        dbgHasWorld ? 1 : 0, dbgHasSb ? 1 : 0, dbgHasSbObj ? 1 : 0,
        escSbClean.c_str(), dbgSbMatchedGameBranch ? 1 : 0,
        dbgSbIsLobbyTitle ? 1 : 0, escTabText.c_str(),
        escDirectFooter.c_str());

    LobbyDebug::stateChangeOrPeriodic(
        "tab.decision", std::string(sigBuf), 4000, "TAB_DECISION",
        "RESULT: inHypixelGame=%d->%d (preGame=%d replay=%d) | detectedLobby=%d "
        "reason='%s' graceTicks=%d explicitSignal=%d | players=%d | "
        "SERVER_DATA: present=%d ip='%s' motd='%s' motdTriggeredLobby=%d | "
        "SCOREBOARD: world=%d sb=%d slot1Obj=%d clean='%s' raw='%s' "
        "gameBranch=%d lobbyTitle=%d | "
        "TAB_OVERLAY: gui=%d tab=%d jvmtiErr=%d fields=%d compSig='%s' "
        "(resolved='%s') matched=%d nonNull=%d strictKw=%d(FK=%d,BB=%d,K=%d) "
        "server='%s' tabText='%s' directFooter='%s'",
        wasInHypixelGame ? 1 : 0, shouldBeInGame ? 1 : 0,
        g_inPreGameLobby ? 1 : 0, g_inReplay ? 1 : 0, detectedLobby ? 1 : 0,
        detectionReason.c_str(), g_lobbyGraceTicks, wasExplicitSignal ? 1 : 0,
        playerCount, dbgHasServerData ? 1 : 0, escIp.c_str(), escMotd.c_str(),
        dbgMotdTriggeredLobby ? 1 : 0, dbgHasWorld ? 1 : 0, dbgHasSb ? 1 : 0,
        dbgHasSbObj ? 1 : 0, escSbClean.c_str(), escSbRaw.c_str(),
        dbgSbMatchedGameBranch ? 1 : 0, dbgSbIsLobbyTitle ? 1 : 0,
        dbgHasGui ? 1 : 0, dbgHasTab ? 1 : 0, dbgJvmtiErr, dbgTabFieldTotal,
        compSig.c_str(), s_resolvedCompSig.c_str(), dbgTabCompMatched,
        dbgTabCompNonNull, hasStrictGameKeywords ? 1 : 0,
        dbgFoundFinalKills ? 1 : 0, dbgFoundBedsBroken ? 1 : 0,
        dbgFoundKills ? 1 : 0, detectedServer.c_str(), escTabText.c_str(),
        escDirectFooter.c_str());
  }

  if (shouldBeInGame != g_inHypixelGame) {
    bool transitionToGame = shouldBeInGame && !g_inHypixelGame;
    LobbyDebug::event(
        "GAME_STATE_TRANSITION",
        "g_inHypixelGame FLIPPED: %s -> %s | reason='%s' | graceTicks=%d "
        "wasExplicitSignal=%d | strictKeywords=%d (FK=%d BB=%d K=%d) | "
        "server='%s' | sbClean='%s' | motd='%s' ip='%s' | players=%d | "
        "tabText='%s' | directFooter='%s'",
        g_inHypixelGame ? "GAME(1)" : "LOBBY(0)",
        shouldBeInGame ? "GAME(1)" : "LOBBY(0)", detectionReason.c_str(),
        g_lobbyGraceTicks, wasExplicitSignal ? 1 : 0,
        hasStrictGameKeywords ? 1 : 0, dbgFoundFinalKills ? 1 : 0,
        dbgFoundBedsBroken ? 1 : 0, dbgFoundKills ? 1 : 0,
        detectedServer.c_str(), LobbyDebug::escape(dbgSbClean, 160).c_str(),
        LobbyDebug::escape(dbgMotd, 200).c_str(),
        LobbyDebug::escape(dbgServerIp, 120).c_str(), playerCount,
        LobbyDebug::escape(dbgAllTabText, 600).c_str(),
        LobbyDebug::escape(dbgDirectFooterProbe, 400).c_str());
    g_inHypixelGame = shouldBeInGame;
    if (g_inHypixelGame) {
      Logger::log(Config::DebugCategory::GameDetection,
                  "Detected Hypixel GAME session (Confirmed) - RESETTING FOR "
                  "FRESH START");

      {
        std::lock_guard<std::recursive_mutex> lock(g_statsMutex);
        g_playerStatsMap.clear();
      }
      {
        std::lock_guard<std::mutex> lock(g_cacheMutex);
        g_persistentStatsCache.clear();
      }
      {
        std::lock_guard<std::mutex> lock(g_uuidMapMutex);
        g_playerUuidMap.clear();
      }

      g_processedPlayers.clear();
      {
        std::lock_guard<std::mutex> lock(g_alertedMutex);
        g_alertedPlayers.clear();
      }
      g_chatPrintedPlayers.clear();
      g_manualPushedPlayers.clear();
      g_forceChatOutputPlayers.clear();

      // clear caches mmm
      Urchin::clearCache();
      Seraph::clearCache();

      if (Config::isGlobalDebugEnabled()) {
        Render::NotificationManager::getInstance()->add(
            "System", "Game Started: Stats Reset",
            Render::NotificationType::Success);
      }
      syncTeamColors();
    } else {
      Logger::log(Config::DebugCategory::GameDetection,
                  "Detected Hypixel LOBBY session (Confirmed)");
      if (Config::isGlobalDebugEnabled()) {
        Render::NotificationManager::getInstance()->add(
            "System", "Lobby Session Detected",
            Render::NotificationType::Warning);
      }
      resetGameCache();
    }
  }


  if (!iterCls) {
    collCls = (jclass)env->NewGlobalRef(lc->GetClass("java.util.Collection"));
    iterCls = (jclass)env->NewGlobalRef(lc->GetClass("java.util.Iterator"));
    npiCls = (jclass)env->NewGlobalRef(
        lc->GetClass("net.minecraft.client.network.NetworkPlayerInfo"));
    profCls = (jclass)env->NewGlobalRef(
        lc->GetClass("com.mojang.authlib.GameProfile"));
    uuidCls = (jclass)env->NewGlobalRef(lc->GetClass("java.util.UUID"));
    cctCls = (jclass)env->NewGlobalRef(
        lc->GetClass("net.minecraft.util.ChatComponentText"));

    m_iter = env->GetMethodID(collCls, "iterator", "()Ljava/util/Iterator;");
    m_has = env->GetMethodID(iterCls, "hasNext", "()Z");
    m_next = env->GetMethodID(iterCls, "next", "()Ljava/lang/Object;");

    m_getProf = Remap::methodID(env, npiCls, "getGameProfile", "()Lcom/mojang/authlib/GameProfile;");
    if (!m_getProf) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      m_getProf = Remap::methodID(env, npiCls, "func_178845_a", "()Lcom/mojang/authlib/GameProfile;");
    }
    if (!m_getProf) {
      if (env->ExceptionCheck())
        env->ExceptionClear();
      m_getProf =
          Remap::methodID(env, npiCls, "a", "()Lcom/mojang/authlib/GameProfile;");
    }

    m_getName = env->GetMethodID(profCls, "getName", "()Ljava/lang/String;");
    m_getId = Remap::methodID(env, profCls, "getId", "()Ljava/util/UUID;");

    m_uuidToString =
        env->GetMethodID(uuidCls, "toString", "()Ljava/lang/String;");
    cctInit = env->GetMethodID(cctCls, "<init>", "(Ljava/lang/String;)V");
  }

  if (!iterCls || !m_iter || !m_has || !m_next) {
    env->DeleteLocalRef(col);
    env->DeleteLocalRef(nh);
    env->DeleteLocalRef(mcObj);
    return;
  }

  world =
      (mcObj && s_f_world) ? env->GetObjectField(mcObj, s_f_world) : nullptr;

  g_jCache.init(env);

  jclass worldCls = g_jCache.worldCls;
  jmethodID m_getSB = g_jCache.m_getScoreboard;
  jclass sbCls = g_jCache.sbCls;
  jmethodID m_getObj = g_jCache.m_getObjectiveInDisplaySlot;
  jmethodID m_getObjByName = g_jCache.m_getObjective;
  jmethodID m_getScore = g_jCache.m_getValueFromObjective;
  jclass scoreCls = g_jCache.scoreCls;
  jmethodID m_getVal = g_jCache.m_getScorePoints;
  jmethodID m_setVal = g_jCache.m_setScorePoints;

  std::string currentSortMode = Config::getSortMode();
  std::vector<std::string> currentNames;

  static ULONGLONG lastExtraction = 0;
  bool doExtraction = (now - lastExtraction >= 50);

  if (doExtraction && m_has && m_next) {
    lastExtraction = now;
    int processedCount = 0;
    iter = env->CallObjectMethod(col, m_iter);
    int extractionsThisFrame = 0;
    if (iter) {
      while (env->CallBooleanMethod(iter, m_has)) {
        if (lc->CheckException())
          break;
        if (env->PushLocalFrame(50) < 0)
          break;

        jobject info = env->CallObjectMethod(iter, m_next);
        if (info) {
          jobject prof =
              m_getProf ? env->CallObjectMethod(info, m_getProf) : nullptr;
          if (prof) {
            jstring jname =
                m_getName ? (jstring)env->CallObjectMethod(prof, m_getName)
                          : nullptr;
            if (jname) {
              const char *nameUtf = env->GetStringUTFChars(jname, 0);
              std::string name(nameUtf);
              bool isObfuscated = (name.find("\xC2\xA7k") != std::string::npos);
              while (true) {
                size_t pos = name.find("\xC2\xA7");
                if (pos == std::string::npos)
                  break;
                if (pos + 3 <= name.length()) {
                  name.erase(pos, 3);
                } else {
                  name.erase(pos);
                  break;
                }
              }
              const std::string cutName = name;
              const bool isViewer = !TabNames::replayName(env, info, name);
              if (name != cutName) {
                // added before the tab list had the whole name
                std::lock_guard<std::recursive_mutex> lock(g_statsMutex);
                g_playerStatsMap.erase(cutName);
              }
              if (!isObfuscated && !isViewer) {
                currentNames.push_back(name);
              }
              env->ReleaseStringUTFChars(jname, nameUtf);

              if (Config::isNickedBypass() && (isViewer || extractionsThisFrame < 4)) {
                bool needsUuid = false;
                {
                  std::lock_guard<std::mutex> lock(g_uuidMapMutex);
                  needsUuid = isViewer || g_playerUuidMap.find(name) == g_playerUuidMap.end();
                }
                if (needsUuid) {
                  jobject guid = env->CallObjectMethod(prof, m_getId);
                  if (guid) {
                    jstring jUuid =
                        (jstring)env->CallObjectMethod(guid, m_uuidToString);
                    if (jUuid) {
                      const char *uUtf = env->GetStringUTFChars(jUuid, 0);
                      if (uUtf) {
                        std::string uuidStr = uUtf;
                        env->ReleaseStringUTFChars(jUuid, uUtf);
                        {
                          std::lock_guard<std::mutex> lock(g_uuidMapMutex);
                          g_playerUuidMap[name] = uuidStr;
                        }
                        extractionsThisFrame++;
                      }
                      env->DeleteLocalRef(jUuid);
                    }
                    env->DeleteLocalRef(guid);
                  }
                }
              }
            }
          }
        }

        processedCount++;
        env->PopLocalFrame(nullptr);
        if (processedCount > 500)
          break; // sanity
      }
      if (iter) {
        env->DeleteLocalRef(iter);
        iter = nullptr;
      }
    }

    {
      std::lock_guard<std::recursive_mutex> lock(g_statsMutex);
      bool needsImmediateTeamSync = false;
      for (const auto &name : currentNames) {
        if (!teamColors().contains(name)) {
          needsImmediateTeamSync = true;
          break;
        }
      }

      if (g_inHypixelGame || g_inPreGameLobby || g_inReplay) {
        g_onlinePlayers = currentNames;
      } else {
        g_onlinePlayers.clear();
      }

      if (needsImmediateTeamSync && (g_inHypixelGame || g_inReplay)) {
        // better team sync
        updateTeamsFromScoreboard();
        g_lastTeamScanTick = now;
      }
    }
  }

  if (doTabUpdate && m_has && m_next) {
    iter = env->CallObjectMethod(col, m_iter);
    if (!iter) {
      env->DeleteLocalRef(col);
      env->DeleteLocalRef(nh);
      env->DeleteLocalRef(mcObj);
      return;
    }

    {
      static bool s_sbDebugOnce = false;
      if (!s_sbDebugOnce && Config::isGlobalDebugEnabled()) {
        char buf[512];
        snprintf(buf, sizeof(buf),
                 "§e[HEALTH-DBG] world=%p s_m_getSB=%p s_m_getObj=%p "
                 "s_f_world=%p mcObj=%p m_getSB(jcache)=%p",
                 world, s_m_getSB, s_m_getObj, s_f_world, mcObj,
                 g_jCache.m_getScoreboard);
        ChatSDK::showPrefixed(buf);
        s_sbDebugOnce = true;
      }
    }
    jobject scoreboard = (world && s_m_getSB)
                             ? env->CallObjectMethod(world, s_m_getSB)
                             : nullptr;
    env->ExceptionClear();

    jobject tabObj = nullptr;
    if (scoreboard && s_m_getObj) {
      tabObj = env->CallObjectMethod(scoreboard, s_m_getObj, 0);
      if (env->ExceptionCheck())
        env->ExceptionClear();
    }

    if (env->ExceptionCheck())
      env->ExceptionClear();

    writeTabNames(env, col);
    if (scoreboard)
      env->DeleteLocalRef(scoreboard);
    if (tabObj)
      env->DeleteLocalRef(tabObj);

    if (!currentNames.empty() && (g_inHypixelGame || g_inReplay)) {
      if (!g_manualPushedPlayers.empty()) {
        for (const auto &mName : g_manualPushedPlayers) {
          if (std::find(currentNames.begin(), currentNames.end(), mName) ==
              currentNames.end()) {
            currentNames.push_back(mName);
          }
        }
      }

      bool changed = false;
      {
        std::lock_guard<std::recursive_mutex> lock(g_statsMutex);
        if (currentNames.size() != g_onlinePlayers.size()) {
          changed = true;
        } else {
          for (size_t i = 0; i < currentNames.size(); ++i) {
            if (currentNames[i] != g_onlinePlayers[i]) {
              changed = true;
              break;
            }
          }
        }
        if (changed) {
          g_onlinePlayers = currentNames;
          g_nextFetchIdx = 0;
        }
      }
    }
  }

  if (iter)
    env->DeleteLocalRef(iter);
  env->DeleteLocalRef(col);
  env->DeleteLocalRef(nh);
  if (world)
    env->DeleteLocalRef(world);
  env->DeleteLocalRef(mcObj);
}

void syncTeamColors() {
  JNIEnv *env = lc->getEnv();
  if (!env)
    return;

  g_jCache.init(env);

  jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
  if (!mcCls)
    return;
  jfieldID theMc = Remap::staticFieldID(env, mcCls, "theMinecraft", "Lnet/minecraft/client/Minecraft;");
  if (!theMc) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    theMc = Remap::staticFieldID(env, mcCls, "field_71432_P", "Lnet/minecraft/client/Minecraft;");
  }
  if (!theMc) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    theMc = Remap::staticFieldID(env, mcCls, "S", "Lave;");
  }
  jobject mcObj = theMc ? env->GetStaticObjectField(mcCls, theMc) : nullptr;
  if (!mcObj)
    return;

  jfieldID f_world = Remap::fieldID(env, mcCls, "theWorld", "Lnet/minecraft/client/multiplayer/WorldClient;");
  if (!f_world) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    f_world = Remap::fieldID(env, mcCls, "field_71441_e", "Lnet/minecraft/client/multiplayer/WorldClient;");
  }
  if (!f_world) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    f_world = Remap::fieldID(env, mcCls, "f", "Lbdb;");
  }
  jobject world = f_world ? env->GetObjectField(mcObj, f_world) : nullptr;

  if (world) {
    jmethodID m_getScoreboard = g_jCache.m_getScoreboard;
    jobject scoreboard = m_getScoreboard
                             ? env->CallObjectMethod(world, m_getScoreboard)
                             : nullptr;
    env->ExceptionClear();
    if (scoreboard) {
      int dbgWrote = 0;
      int dbgSkippedNoTeam = 0;
      int dbgSkippedDowngrade = 0;
      const bool dbgGate = g_jCache.m_getPlayersTeam && g_jCache.m_getPrefix;

      {
        std::vector<std::string> namesToSync;
        {
          std::lock_guard<std::recursive_mutex> stLock(g_statsMutex);
          for (const auto &pair : g_playerStatsMap) {
            namesToSync.push_back(pair.first);
          }
        }

        std::unordered_map<std::string, std::string> resolvedTeams;
        if (g_jCache.m_getPlayersTeam && g_jCache.m_getPrefix) {
          for (const auto &name : namesToSync) {
            std::string team = resolveTeamForNameEx(
                env, name, scoreboard, g_jCache.m_getPlayersTeam,
                g_jCache.teamCls, g_jCache.m_getPrefix);
            if (!team.empty()) {
              resolvedTeams[name] = team;
            }
          }
        }

        {
          std::lock_guard<std::recursive_mutex> stLock2(g_statsMutex);
          for (const auto &name : namesToSync) {
            auto it = resolvedTeams.find(name);
            const std::string existing = teamColors().get(name);
            std::string team;
            if (!existing.empty() && teamColors().isAuthoritative(name)) {
              team = existing;
            } else if (it != resolvedTeams.end()) {
              team = it->second;
            } else {
              team = existing;
            }

            if (!team.empty()) {
              bool downgrade = (isRealBedwarsTeam(existing) && existing != team &&
                                (team == "Gray" || team == "Grey"));
              if (!downgrade) {
                auto statIt = g_playerStatsMap.find(name);
                if (statIt != g_playerStatsMap.end()) {
                  statIt->second.teamColor = team;
                  ++dbgWrote;
                }
              } else {
                ++dbgSkippedDowngrade;
              }
              setTeamColorSticky(name, team);
            } else {
              ++dbgSkippedNoTeam;
            }
          }
        }
      }

      if (Config::isGlobalDebugEnabled()) {
        static ULONGLONG lastSyncDbg = 0;
        const ULONGLONG nowDbg = GetTickCount64();
        if (lastSyncDbg == 0 || nowDbg - lastSyncDbg >= 2000) {
          lastSyncDbg = nowDbg;
          std::ofstream out(
              (Config::getDataDirectory() + "\\ovson_team_sync_debug.txt").c_str(),
              std::ios::out);
          out << "--- syncTeamColors ---" << std::endl;
          out << "gate(m_getPlayersTeam && m_getPrefix)=" << (dbgGate ? 1 : 0)
              << "  wrote=" << dbgWrote
              << "  skippedNoTeam=" << dbgSkippedNoTeam
              << "  skippedDowngrade=" << dbgSkippedDowngrade << std::endl;
          std::lock_guard<std::recursive_mutex> dl(g_statsMutex);
          out << "statsMap=" << g_playerStatsMap.size()
              << "  teamColorMap=" << teamColors().size() << std::endl;
          for (const auto &pr : g_playerStatsMap) {
            out << "  " << pr.first
                << "  stats.teamColor='" << pr.second.teamColor << "'"
                << "  teamColors='"
                << (teamColors().contains(pr.first) ? teamColors().get(pr.first)
                                                    : std::string("<missing>"))
                << "'" << std::endl;
          }
        }
      }

      env->DeleteLocalRef(scoreboard);
    }
    env->DeleteLocalRef(world);
  }
  env->DeleteLocalRef(mcObj);
}

#pragma warning(push)
#pragma warning(disable : 26110 26117)
void syncTags() {
  if (!OVson::shouldAutoFetchTags())
    return;

  std::string activeS = Config::getActiveTagService();
  auto getAbbr = [](const std::string &raw) -> std::string {
    std::string t = raw;
    for (auto &c : t)
      c = toupper(c);
    if (t.find("REPLAY") != std::string::npos || t.find("REPLAYS_NEEDED") != std::string::npos)
      return "\xC2\xA7"
             "6[RN]";
    if (t.find("BLATANT") != std::string::npos)
      return "\xC2\xA7"
             "4[BC]";
    if (t.find("CLOSET") != std::string::npos)
      return "\xC2\xA7"
             "4[CC]";
    if (t.find("CHEATER") != std::string::npos)
      return "\xC2\xA7"
             "5[C]";
    if (t.find("CONFIRMED") != std::string::npos)
      return "\xC2\xA7"
             "5[C]";
    if (t.find("CAUTION") != std::string::npos)
      return "\xC2\xA7"
             "e[!]";
    if (t.find("SUSPICIOUS") != std::string::npos)
      return "\xC2\xA7"
             "6[?]";
    if (t.find("SNIPER") != std::string::npos)
      return "\xC2\xA7"
             "6[S]";
    return "";
  };

  std::vector<std::pair<std::string, std::string>> playersNeedingTags;
  {
    std::lock_guard<std::recursive_mutex> tagLock(g_statsMutex);
    for (auto &pair : g_playerStatsMap) {
      if (pair.second.isPartial) continue;  // its fetch worker is getting the tags
      bool needsUrchin = (activeS == "Urchin" || activeS == "Both");
      bool needsSeraph = (activeS == "Seraph" || activeS == "Both");

      for (const auto &rt : pair.second.rawTags) {
        if (rt.find("URCHIN") == 0)
          needsUrchin = false;
        if (rt.find("SERAPH") == 0)
          needsSeraph = false;
      }

      if (needsUrchin || needsSeraph) {
        playersNeedingTags.push_back({pair.first, pair.second.uuid});
      }
    }
  }

  if (playersNeedingTags.empty())
    return;

  std::vector<std::tuple<std::string, std::string, std::vector<std::string>>>
      updates;
  for (const auto &p : playersNeedingTags) {
    std::string tagStr;
    std::vector<std::string> rTags;
    bool foundAny = false;

    bool needsUrchin = (activeS == "Urchin" || activeS == "Both");
    bool needsSeraph = (activeS == "Seraph" || activeS == "Both");
    {
      std::lock_guard<std::recursive_mutex> lock(g_statsMutex);
      auto itS = g_playerStatsMap.find(p.first);
      if (itS != g_playerStatsMap.end()) {
        for (const auto &rt : itS->second.rawTags) {
          if (rt.find("URCHIN") == 0)
            needsUrchin = false;
          if (rt.find("SERAPH") == 0)
            needsSeraph = false;
        }
      }
    }

    if (activeS == "Urchin" || activeS == "Both") {
      if (needsUrchin) {
        auto uT = Urchin::getPlayerTags(p.first);
        rTags.push_back("URCHIN_CHECKED");
        foundAny = true;
        if (uT && !uT->tags.empty()) {
          std::string a = getAbbr(uT->tags[0].type);
          tagStr += " " + (a.empty() ? "\xC2\xA7"
                                       "4[U]"
                                     : a);
          for (const auto &t : uT->tags)
            rTags.push_back("URCHIN:" + t.type);
        }
      }
    }
    if ((activeS == "Seraph" || activeS == "Both") && !p.second.empty()) {
      if (needsSeraph) {
        auto sT = Seraph::getPlayerTags(p.first, p.second);
        rTags.push_back("SERAPH_CHECKED");
        foundAny = true;
        if (sT && !sT->tags.empty()) {
          std::string a = getAbbr(sT->tags[0].type);
          tagStr += " " + (a.empty() ? "\xC2\xA7"
                                       "4[S]"
                                     : a);
          for (const auto &t : sT->tags)
            rTags.push_back("SERAPH:" + t.type);
        }
      }
    }

    if (foundAny) {
      updates.push_back({p.first, tagStr, rTags});
    }
  }

  if (!updates.empty()) {
    std::lock_guard<std::recursive_mutex> tagLock2(g_statsMutex);
    for (const auto &u : updates) {
      auto it = g_playerStatsMap.find(std::get<0>(u));
      if (it != g_playerStatsMap.end()) {
        for (const auto &newTag : std::get<2>(u)) {
          bool exists = false;
          for (const auto &oldTag : it->second.rawTags) {
            if (oldTag == newTag) {
              exists = true;
              break;
            }
          }
          if (!exists)
            it->second.rawTags.push_back(newTag);
        }

        std::string newDisplay = "";
        std::set<std::string> seenTags;

        for (const auto &rt : it->second.rawTags) {
          if (seenTags.find(rt) != seenTags.end())
            continue;
          seenTags.insert(rt);

          if (rt.find("URCHIN:") == 0) {
            std::string type = rt.substr(7);
            std::string abbr = getAbbr(type);
            newDisplay += " " + (abbr.empty() ? ("\xC2\xA7"
                                                 "7[" +
                                                 type + "]")
                                              : abbr);
          } else if (rt.find("SERAPH:") == 0) {
            std::string type = rt.substr(7);
            std::string abbr = getAbbr(type);
            newDisplay += " " + (abbr.empty() ? ("\xC2\xA7"
                                                 "7[" +
                                                 type + "]")
                                              : abbr);
          }
        }
        it->second.tagsDisplay = newDisplay;
      }
    }
  }
}
#pragma warning(pop)

} // namespace OVson
