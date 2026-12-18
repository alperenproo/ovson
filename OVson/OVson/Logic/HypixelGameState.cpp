// kapat ışıklarını

#define WIN32_LEAN_AND_MEAN
#include "StatsTracker.internal.h"
#include "TeamColors.h"

#include "../Chat/ChatSDK.h"
#include "../Config/Config.h"
#include "../Java.h"
#include "../Render/NotificationManager.h"
#include "../Utils/LobbyDebug.h"
#include "../Utils/Logger.h"
#include "../SDK/Minecraft.h"
#include "../SDK/Player.h"
#include "Bedwars/BedwarsRuntime.h"

#include <Windows.h>
#include <cctype>
#include <jni.h>
#include <mutex>
#include <string>

namespace OVson {

void detectFinalKillsFromLine(const std::string &chat) {
  // Recognised formats (all share the trailing "FINAL KILL!" sentinel,
  // which is what we anchor on):
  //   standard:
  //     "gamerboy80 was killed by sekerbenimkedim. FINAL KILL!"
  //   glorious:
  //     "gamerboy80 was sekerbenimkedim's final #100,000. FINAL KILL!"
  //   ranks in case:
  //     "[YOUTUBE] gamerboy80 was [MVP++] sekerbenimkedim's final #100,000. FINAL KILL!"
  std::string lowerChat = chat;
  for (auto &c : lowerChat)
    c = (char)toupper((unsigned char)c);

  if (lowerChat.find("FINAL KILL!") == std::string::npos)
    return;

  std::string clean = "";
  for (size_t i = 0; i < chat.length(); ++i) {
    if ((unsigned char)chat[i] == 0xC2 && i + 1 < chat.length() &&
        (unsigned char)chat[i + 1] == 0xA7) {
      i += 2;
      continue;
    }
    if ((unsigned char)chat[i] == 0xA7) {
      i += 1;
      continue;
    }
    clean += chat[i];
  }
  while (!clean.empty() && isspace((unsigned char)clean[0]))
    clean.erase(0, 1);
  if (clean.empty())
    return;

  std::string victim;
  if (clean[0] == '[') {
    size_t firstSpace = clean.find(' ');
    if (firstSpace != std::string::npos) {
      std::string afterRank = clean.substr(firstSpace + 1);
      size_t endOfName = afterRank.find(' ');
      if (endOfName != std::string::npos) {
        victim = afterRank.substr(0, endOfName);
      }
    }
  } else {
    size_t firstSpace = clean.find(' ');
    if (firstSpace != std::string::npos) {
      victim = clean.substr(0, firstSpace);
    }
  }

  if (!victim.empty()) {
    std::lock_guard<std::recursive_mutex> lock(g_statsMutex);
    if (g_playerStatsMap.find(victim) != g_playerStatsMap.end()) {
      g_playerStatsMap.erase(victim);
      Logger::info("Player removed from GUI due to FINAL KILL: %s",
                   victim.c_str());
    }
  }
}

void detectBedDestructionFromLine(const std::string &chat) {
  std::string clean = "";
  for (size_t i = 0; i < chat.length(); ++i) {
    if ((unsigned char)chat[i] == 0xC2 && i + 1 < chat.length() &&
        (unsigned char)chat[i + 1] == 0xA7) {
      i += 2;
      continue;
    }
    if ((unsigned char)chat[i] == 0xA7) {
      i += 1;
      continue;
    }
    clean += chat[i];
  }
  if (clean.find("BED DESTRUCTION >") != std::string::npos) {
    // lets do this later
  }
}

void detectPreGameLobby() {
  LobbyDebug::counters().preGameExecuted.fetch_add(1, std::memory_order_relaxed);
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (!env || !g_initialized) {
    LobbyDebug::periodicDiff("pregame.gate", 5000, "PREGAME_GATE",
                             "EARLY_RETURN: env=%p g_initialized=%d",
                             (void *)env, g_initialized ? 1 : 0);
    return;
  }

  static ULONGLONG lastNameUpdate = 0;
  ULONGLONG now = GetTickCount64();
  if (g_localName.empty() || now - lastNameUpdate > 5000 || (g_isNicked && !g_activeNick.empty() && g_localName != g_activeNick)) {
      lastNameUpdate = now;
      std::string realName = getRealLocalUsername();

      CMinecraft mc;
      CPlayer lp = mc.GetLocalPlayer();
      if (lp.Get()) {
          jclass playerClass = env->GetObjectClass(lp.Get());
          jmethodID getPlayerInfo = lc->GetMethodID(playerClass, "getPlayerInfo",
              "()Lnet/minecraft/client/network/NetworkPlayerInfo;", "func_175155_b", "m", "()Lbdc;");
          env->DeleteLocalRef(playerClass);
          if (getPlayerInfo) {
              jobject pInfo = env->CallObjectMethod(lp.Get(), getPlayerInfo);
              if (pInfo) {
                  jclass infoClass = env->GetObjectClass(pInfo);
                  jmethodID getProf = lc->GetMethodID(infoClass, "getGameProfile", "()Lcom/mojang/authlib/GameProfile;", "func_178845_a", "a", "()Lcom/mojang/authlib/GameProfile;");
                  env->DeleteLocalRef(infoClass);
                  if (getProf) {
                      jobject prof = env->CallObjectMethod(pInfo, getProf);
                      if (prof) {
                          jclass profClass = env->GetObjectClass(prof);
                          jmethodID getName = lc->GetMethodID(profClass, "getName", "()Ljava/lang/String;");
                          env->DeleteLocalRef(profClass);
                          if (getName) {
                              jstring jPName = (jstring)env->CallObjectMethod(prof, getName);
                              if (jPName) {
                                  const char* pUtf = env->GetStringUTFChars(jPName, nullptr);
                                  if (pUtf) {
                                      std::string tabName = pUtf;
                                      env->ReleaseStringUTFChars(jPName, pUtf);
                                      if (!tabName.empty() && !realName.empty() && tabName != realName) {
                                          g_isNicked = true;
                                          g_activeNick = tabName;
                                          g_localName = tabName;
                                      }
                                  }
                                  env->DeleteLocalRef(jPName);
                              }
                          }
                          env->DeleteLocalRef(prof);
                      }
                  }
                  env->DeleteLocalRef(pInfo);
              }
          }

          if (g_isNicked && !g_activeNick.empty()) {
              g_localName = g_activeNick;
          } else if (g_localName.empty() && !realName.empty()) {
              g_localName = realName;
          }

          lp.Cleanup();
      }
  }

  if (now - g_preGameDetectTick < 500)
    return;
  g_preGameDetectTick = now;

  if (g_inHypixelGame) {
    if (g_inPreGameLobby) {
      g_inPreGameLobby = false;
      LobbyDebug::event("PREGAME_STATE_TRANSITION",
                        "g_inPreGameLobby: 1 -> 0 (forced off because g_inHypixelGame=1)");
      Logger::log(Config::DebugCategory::GameDetection,
                  "Pre-game lobby ended (game started)");
    }
  }

  jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
  if (!mcCls) {
    LobbyDebug::periodicDiff("pregame.gate", 5000, "PREGAME_GATE",
                             "EARLY_RETURN: mcCls is NULL");
    return;
  }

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
  if (!theMc) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    LobbyDebug::periodicDiff("pregame.gate", 5000, "PREGAME_GATE",
                             "EARLY_RETURN: theMc fieldID is NULL");
    return;
  }

  jobject mcObj = env->GetStaticObjectField(mcCls, theMc);
  if (!mcObj) {
    LobbyDebug::periodicDiff("pregame.gate", 5000, "PREGAME_GATE",
                             "EARLY_RETURN: mcObj is NULL");
    return;
  }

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
  if (!f_world) {
    if (env->ExceptionCheck())
      env->ExceptionClear();
    LobbyDebug::periodicDiff("pregame.gate", 5000, "PREGAME_GATE",
                             "EARLY_RETURN: f_world fieldID is NULL");
    env->DeleteLocalRef(mcObj);
    return;
  }

  jobject world = env->GetObjectField(mcObj, f_world);
  if (!world) {
    LobbyDebug::periodicDiff(
        "pregame.gate", 5000, "PREGAME_GATE",
        "EARLY_RETURN: world is NULL (inGame=%d preGame=%d replay=%d)",
        g_inHypixelGame ? 1 : 0, g_inPreGameLobby ? 1 : 0, g_inReplay ? 1 : 0);
    env->DeleteLocalRef(mcObj);
    return;
  }

  g_jCache.init(env);
  jmethodID m_getSB = g_jCache.m_getScoreboard;
  if (!m_getSB) {
    LobbyDebug::periodicDiff("pregame.gate", 5000, "PREGAME_GATE",
                             "EARLY_RETURN: g_jCache.m_getScoreboard is NULL (jCacheInit=%d)",
                             g_jCache.initialized ? 1 : 0);
    env->DeleteLocalRef(world);
    env->DeleteLocalRef(mcObj);
    return;
  }

  jobject scoreboard = env->CallObjectMethod(world, m_getSB);
  if (env->ExceptionCheck())
    env->ExceptionClear();
  if (!scoreboard) {
    LobbyDebug::periodicDiff("pregame.gate", 5000, "PREGAME_GATE",
                             "EARLY_RETURN: scoreboard object is NULL");
    env->DeleteLocalRef(world);
    env->DeleteLocalRef(mcObj);
    return;
  }

  jmethodID m_getObj = g_jCache.m_getObjectiveInDisplaySlot;
  if (!m_getObj) {
    LobbyDebug::periodicDiff("pregame.gate", 5000, "PREGAME_GATE",
                             "EARLY_RETURN: g_jCache.m_getObjectiveInDisplaySlot is NULL");
    env->DeleteLocalRef(scoreboard);
    env->DeleteLocalRef(world);
    env->DeleteLocalRef(mcObj);
    return;
  }

  jobject sidebarObj = env->CallObjectMethod(scoreboard, m_getObj, 1);
  if (env->ExceptionCheck())
    env->ExceptionClear();
  if (!sidebarObj) {
    LobbyDebug::periodicDiff(
        "pregame.gate", 5000, "PREGAME_GATE",
        "EARLY_RETURN: sidebarObj (slot 1) is NULL (inGame=%d preGameWas=%d replayWas=%d)",
        g_inHypixelGame ? 1 : 0, g_inPreGameLobby ? 1 : 0, g_inReplay ? 1 : 0);
    if (Config::isDebugging()) {
      static ULONGLONG lastSbDbg = 0;
      if (now - lastSbDbg > 3000) {
        ChatSDK::showClientMessage(
            ChatSDK::formatPrefix() + "\xC2\xA7" +
            "7[DEBUG] detectPreGameLobby: Sidebar is NULL");
        lastSbDbg = now;
      }
    }
    if (g_inPreGameLobby) {
      g_inPreGameLobby = false;
      LobbyDebug::event("PREGAME_STATE_TRANSITION",
                        "g_inPreGameLobby: 1 -> 0 (sidebarObj slot 1 became NULL)");
      Logger::log(Config::DebugCategory::GameDetection,
                  "Pre-game lobby ended (no sidebar)");
    }
    env->DeleteLocalRef(scoreboard);
    env->DeleteLocalRef(world);
    env->DeleteLocalRef(mcObj);
    return;
  }

  LobbyDebug::periodicDiff("pregame.gate", 15000, "PREGAME_GATE",
                           "OPEN: world/scoreboard/sidebarObj(slot 1) valid");

  static jmethodID s_m_getSorted = nullptr;
  static jmethodID s_m_getPlayerName = nullptr;
  static bool s_resolved = false;
  static std::string s_objClassName;

  if (!s_resolved) {
    jclass sbCls = g_jCache.sbCls;
    jclass scoreCls = g_jCache.scoreCls;

    jclass objRealCls = env->GetObjectClass(sidebarObj);
    if (objRealCls) {
      jclass classCls = env->FindClass("java/lang/Class");
      jmethodID m_getName =
          env->GetMethodID(classCls, "getName", "()Ljava/lang/String;");
      if (m_getName) {
        jstring nameJ = (jstring)env->CallObjectMethod(objRealCls, m_getName);
        if (nameJ) {
          const char *nameUtf = env->GetStringUTFChars(nameJ, 0);
          if (nameUtf) {
            s_objClassName = nameUtf;
            for (auto &ch : s_objClassName) {
              if (ch == '.')
                ch = '/';
            }
            env->ReleaseStringUTFChars(nameJ, nameUtf);
          }
          env->DeleteLocalRef(nameJ);
        }
      }
      env->DeleteLocalRef(classCls);
      env->DeleteLocalRef(objRealCls);
    }

    if (sbCls && !s_objClassName.empty()) {
      std::string dynSig = "(L" + s_objClassName + ";)Ljava/util/Collection;";

      const char *knownNames[] = {"getSortedScores", "func_96534_i", nullptr};
      const char *sigs[] = {
          "(Lnet/minecraft/scoreboard/ScoreObjective;)Ljava/util/Collection;",
          dynSig.c_str(), nullptr};

      for (int s = 0; sigs[s] && !s_m_getSorted; s++) {
        for (int n = 0; knownNames[n] && !s_m_getSorted; n++) {
          s_m_getSorted = Remap::methodID(env, sbCls, knownNames[n], sigs[s]);
          if (env->ExceptionCheck()) {
            env->ExceptionClear();
            s_m_getSorted = nullptr;
          }
        }
      }

      if (!s_m_getSorted) {
        for (char c = 'a'; c <= 'z' && !s_m_getSorted; c++) {
          char name[2] = {c, 0};
          s_m_getSorted = Remap::methodID(env, sbCls, name, dynSig.c_str());
          if (env->ExceptionCheck()) {
            env->ExceptionClear();
            s_m_getSorted = nullptr;
          }
        }
      }
    }

    if (scoreCls) {
      const char *scoreNames[] = {"getPlayerName", "func_96653_e", nullptr};
      for (int n = 0; scoreNames[n] && !s_m_getPlayerName; n++) {
        s_m_getPlayerName =
            Remap::methodID(env, scoreCls, scoreNames[n], "()Ljava/lang/String;");
        if (env->ExceptionCheck()) {
          env->ExceptionClear();
          s_m_getPlayerName = nullptr;
        }
      }

      if (!s_m_getPlayerName) {
        for (char c = 'a'; c <= 'z' && !s_m_getPlayerName; c++) {
          char name[2] = {c, 0};
          s_m_getPlayerName =
              Remap::methodID(env, scoreCls, name, "()Ljava/lang/String;");
          if (env->ExceptionCheck()) {
            env->ExceptionClear();
            s_m_getPlayerName = nullptr;
          }
        }
      }
    }

    s_resolved = true;
    LobbyDebug::event(
        "PREGAME_JNI_INIT_SCORES",
        "sbCls=%p scoreCls=%p s_objClassName='%s' s_m_getSorted=%p s_m_getPlayerName=%p",
        (void *)sbCls, (void *)scoreCls, s_objClassName.c_str(),
        (void *)s_m_getSorted, (void *)s_m_getPlayerName);
    if (!s_m_getSorted && sbCls) {
      LobbyDebug::dumpClassMethods("PreGame::Scoreboard(missing s_m_getSorted)",
                                   sbCls);
    }
    if (!s_m_getPlayerName && scoreCls) {
      LobbyDebug::dumpClassMethods("PreGame::Score(missing s_m_getPlayerName)",
                                   scoreCls);
    }
  }

  static jmethodID s_m_getPlayersTeam = nullptr;
  static jmethodID s_m_getPrefix = nullptr;
  static jmethodID s_m_getSuffix = nullptr;
  static bool s_teamRes = false;

  if (!s_teamRes) {
    jclass sbCls = g_jCache.sbCls;
    if (sbCls) {
      const char *names[] = {"getPlayersTeam", "func_96509_i", "h", "i",
                             nullptr};
      const char *sigs[] = {
          "(Ljava/lang/String;)Lnet/minecraft/scoreboard/ScorePlayerTeam;",
          "(Ljava/lang/String;)Laul;", "(Ljava/lang/String;)Lauq;", nullptr};
      for (int s = 0; sigs[s] && !s_m_getPlayersTeam; s++) {
        for (int n = 0; names[n] && !s_m_getPlayersTeam; n++) {
          s_m_getPlayersTeam = Remap::methodID(env, sbCls, names[n], sigs[s]);
          if (env->ExceptionCheck()) {
            env->ExceptionClear();
            s_m_getPlayersTeam = nullptr;
          } else {
            Logger::info("Resolved getPlayersTeam with %s %s", names[n],
                         sigs[s]);
          }
        }
      }
    }

    jclass ptCls = lc->GetClass("net.minecraft.scoreboard.ScorePlayerTeam");
    if (!ptCls) {
      ptCls = (Remap::active() ? nullptr : env->FindClass("aul"));
      if (env->ExceptionCheck())
        env->ExceptionClear();
    }
    if (!ptCls) {
      ptCls = (Remap::active() ? nullptr : env->FindClass("auq"));
      if (env->ExceptionCheck())
        env->ExceptionClear();
    }

    if (ptCls) {
      const char *prefNames[] = {"getColorPrefix", "func_96668_e", "e",
                                 nullptr};
      const char *sufNames[] = {"getColorSuffix", "func_96663_f", "f", nullptr};

      for (int i = 0; prefNames[i] && !s_m_getPrefix; i++) {
        s_m_getPrefix =
            Remap::methodID(env, ptCls, prefNames[i], "()Ljava/lang/String;");
        if (env->ExceptionCheck()) {
          env->ExceptionClear();
          s_m_getPrefix = nullptr;
        }
      }

      for (int i = 0; sufNames[i] && !s_m_getSuffix; i++) {
        s_m_getSuffix =
            Remap::methodID(env, ptCls, sufNames[i], "()Ljava/lang/String;");
        if (env->ExceptionCheck()) {
          env->ExceptionClear();
          s_m_getSuffix = nullptr;
        }
      }
    }
    s_teamRes = true;
    LobbyDebug::event(
        "PREGAME_JNI_INIT_TEAMS",
        "s_m_getPlayersTeam=%p ptCls=%p s_m_getPrefix=%p s_m_getSuffix=%p",
        (void *)s_m_getPlayersTeam, (void *)ptCls, (void *)s_m_getPrefix,
        (void *)s_m_getSuffix);
    if (!s_m_getPlayersTeam && sbCls) {
      LobbyDebug::dumpClassMethods(
          "PreGame::Scoreboard(missing s_m_getPlayersTeam)", sbCls);
    }
    if (ptCls && (!s_m_getPrefix || !s_m_getSuffix)) {
      LobbyDebug::dumpClassMethods(
          "PreGame::ScorePlayerTeam(missing prefix/suffix)", ptCls);
    }
  }

  bool wasPreGame = g_inPreGameLobby;
  bool foundMap = false, foundPlayers = false, foundMode = false;
  bool dbgHasScoresCol = false;
  int dbgLineCount = 0;
  std::string dbgSidebarCleanSummary;
  std::string dbgSidebarPartsSummary;

  if (s_m_getSorted && s_m_getPlayerName) {
    jobject scoresCollection =
        env->CallObjectMethod(scoreboard, s_m_getSorted, sidebarObj);
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
      scoresCollection = nullptr;
    }

    if (scoresCollection) {
      dbgHasScoresCol = true;
      jclass collCls = env->FindClass("java/util/Collection");
      jmethodID m_iterator =
          env->GetMethodID(collCls, "iterator", "()Ljava/util/Iterator;");
      jclass iterCls = env->FindClass("java/util/Iterator");
      jmethodID m_hasNext = env->GetMethodID(iterCls, "hasNext", "()Z");
      jmethodID m_next =
          env->GetMethodID(iterCls, "next", "()Ljava/lang/Object;");

      if (m_iterator && m_hasNext && m_next) {
        jobject iter = env->CallObjectMethod(scoresCollection, m_iterator);
        int lineCount = 0;
        while (iter && env->CallBooleanMethod(iter, m_hasNext) &&
               lineCount < 20) {
          jobject scoreObj = env->CallObjectMethod(iter, m_next);
          if (scoreObj) {
            jstring pnJ =
                (jstring)env->CallObjectMethod(scoreObj, s_m_getPlayerName);
            if (env->ExceptionCheck()) {
              env->ExceptionClear();
              pnJ = nullptr;
            }

            if (pnJ) {
              std::string rawLine;
              std::string prefRaw, nameRaw, suffRaw;
              bool hadTeamObj = false;

              const char *pnUtf = env->GetStringUTFChars(pnJ, 0);
              if (pnUtf) {
                nameRaw = pnUtf;
                env->ReleaseStringUTFChars(pnJ, pnUtf);
              }

              if (s_m_getPlayersTeam && s_m_getPrefix && s_m_getSuffix) {
                jobject teamObj =
                    env->CallObjectMethod(scoreboard, s_m_getPlayersTeam, pnJ);
                if (env->ExceptionCheck())
                  env->ExceptionClear();

                if (teamObj) {
                  hadTeamObj = true;
                  jstring prefJ =
                      (jstring)env->CallObjectMethod(teamObj, s_m_getPrefix);
                  if (env->ExceptionCheck())
                    env->ExceptionClear();
                  if (prefJ) {
                    const char *prefUtf = env->GetStringUTFChars(prefJ, 0);
                    if (prefUtf) {
                      prefRaw = prefUtf;
                      env->ReleaseStringUTFChars(prefJ, prefUtf);
                    }
                    env->DeleteLocalRef(prefJ);
                  }

                  jstring suffJ =
                      (jstring)env->CallObjectMethod(teamObj, s_m_getSuffix);
                  if (env->ExceptionCheck())
                    env->ExceptionClear();
                  if (suffJ) {
                    const char *suffUtf = env->GetStringUTFChars(suffJ, 0);
                    if (suffUtf) {
                      suffRaw = suffUtf;
                      env->ReleaseStringUTFChars(suffJ, suffUtf);
                    }
                    env->DeleteLocalRef(suffJ);
                  }
                  env->DeleteLocalRef(teamObj);
                }
              }

              rawLine = prefRaw + nameRaw + suffRaw;

              std::string clean;
              for (size_t i = 0; i < rawLine.length(); ++i) {
                unsigned char c = (unsigned char)rawLine[i];
                if (c == 0xC2 && i + 1 < rawLine.length() &&
                    (unsigned char)rawLine[i + 1] == 0xA7) {
                  i += 2;
                  continue;
                }
                if (c == 0xA7) {
                  i += 1;
                  continue;
                }
                clean += (char)c;
              }

              {
                char idxTag[24];
                sprintf_s(idxTag, "[%d]", lineCount);
                dbgSidebarCleanSummary += idxTag;
                dbgSidebarCleanSummary += "'";
                dbgSidebarCleanSummary += LobbyDebug::escape(clean, 100);
                dbgSidebarCleanSummary += "' ";

                dbgSidebarPartsSummary += idxTag;
                dbgSidebarPartsSummary += "(t=";
                dbgSidebarPartsSummary += (hadTeamObj ? "1" : "0");
                dbgSidebarPartsSummary += ",p='";
                dbgSidebarPartsSummary += LobbyDebug::escape(prefRaw, 60);
                dbgSidebarPartsSummary += "',n='";
                dbgSidebarPartsSummary += LobbyDebug::escape(nameRaw, 60);
                dbgSidebarPartsSummary += "',s='";
                dbgSidebarPartsSummary += LobbyDebug::escape(suffRaw, 60);
                dbgSidebarPartsSummary += "') ";
              }

              Bedwars::Runtime::instance().onScoreboardLine(clean);

              if (clean.find("YOU") != std::string::npos) {
                static const char *sidebarTeams[] = {
                    "Red", "Blue", "Green", "Yellow", "Aqua", "White", "Pink", "Gray"};
                for (const char *t : sidebarTeams) {
                  if (clean.find(t) != std::string::npos) {
                    if (g_localTeam != t) {
                      Logger::info("[Scoreboard Sidebar] Detected local team from YOU indicator: %s", t);
                      g_localTeam = t;
                      std::string myName = !g_localName.empty() ? g_localName : getRealLocalUsername();
                      if (!myName.empty()) {
                        setTeamColorSticky(myName, t, true);
                      }
                    }
                    break;
                  }
                }
              }

              if (clean.find("Map:") != std::string::npos)
                foundMap = true;
              if (clean.find("Players:") != std::string::npos)
                foundPlayers = true;
              if (clean.find("Mode:") != std::string::npos)
                foundMode = true;

              if (clean.length() >= 8 && isdigit((unsigned char)clean[0]) &&
                  isdigit((unsigned char)clean[1]) && clean[2] == '/' &&
                  isdigit((unsigned char)clean[3]) &&
                  isdigit((unsigned char)clean[4]) && clean[5] == '/') {
                static std::string lastServerLine = "";
                if (clean != lastServerLine) {
                  lastServerLine = clean;
                  g_chatPrintedPlayers.clear();
                }
              }

              env->DeleteLocalRef(pnJ);
            }
            env->DeleteLocalRef(scoreObj);
          }
          lineCount++;
        }
        dbgLineCount = lineCount;
        if (iter)
          env->DeleteLocalRef(iter);
      }
      if (collCls)
        env->DeleteLocalRef(collCls);
      if (iterCls)
        env->DeleteLocalRef(iterCls);
      env->DeleteLocalRef(scoresCollection);
    }
  }

  bool wasReplay = g_inReplay;
  bool isReplay = false;
  std::string dbgTitleRaw = "<null>";
  std::string dbgTitleClean = "<null>";

  static jmethodID s_m_getDisp = nullptr;
  static bool s_dispLogged = false;
  if (!s_m_getDisp) {
    jclass oCls = env->GetObjectClass(sidebarObj);
    if (oCls) {
      s_m_getDisp = Remap::methodID(env, oCls, "getDisplayName", "()Ljava/lang/String;");
      if (!s_m_getDisp) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        s_m_getDisp = Remap::methodID(env, oCls, "func_96678_d", "()Ljava/lang/String;");
      }
      if (!s_m_getDisp) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        s_m_getDisp = env->GetMethodID(oCls, "d", "()Ljava/lang/String;");
      }
      if (!s_dispLogged) {
        s_dispLogged = true;
        LobbyDebug::event("PREGAME_JNI_INIT_DISP", "s_m_getDisp=%p",
                          (void *)s_m_getDisp);
        if (!s_m_getDisp) {
          LobbyDebug::dumpClassMethods(
              "PreGame::ScoreObjective(missing getDisplayName)", oCls);
        }
      }
      env->DeleteLocalRef(oCls);
    }
  }

  if (s_m_getDisp) {
    jstring dispJ = (jstring)env->CallObjectMethod(sidebarObj, s_m_getDisp);
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
      dispJ = nullptr;
    }
    if (dispJ) {
      const char* utf = env->GetStringUTFChars(dispJ, 0);
      if (utf) {
        std::string title = utf;
        dbgTitleRaw = title;
        env->ReleaseStringUTFChars(dispJ, utf);
        std::string cleanTitle;
        for (size_t i = 0; i < title.length(); i++) {
          if ((unsigned char)title[i] == 0xC2 && i+1 < title.length() && (unsigned char)title[i+1] == 0xA7) { i++; continue; }
          if ((unsigned char)title[i] == 0xA7) { i++; continue; }
          cleanTitle += (char)toupper(title[i]);
        }
        dbgTitleClean = cleanTitle;
        if (cleanTitle.find("REPLAY") != std::string::npos) {
          isReplay = true;
        }
      }
      env->DeleteLocalRef(dispJ);
    }
  }

  bool rawPreGameMatch = (foundMap && foundPlayers) || (foundMap && foundMode) ||
                         (foundPlayers && foundMode);
  bool isPreGame = rawPreGameMatch;

  if (isReplay || g_inHypixelGame) {
      isPreGame = false;
  }

  {
    std::string escTitleClean = LobbyDebug::escape(dbgTitleClean, 120);
    std::string escTitleRaw = LobbyDebug::escape(dbgTitleRaw, 160);
    char sigBuf[4096];
    sprintf_s(sigBuf,
              "pre=%d->%d|rep=%d->%d|inGame=%d|rawMatch=%d(M=%d,P=%d,Md=%d)|"
              "col=%d|cnt=%d|title=%s|lines=%s",
              wasPreGame ? 1 : 0, isPreGame ? 1 : 0, wasReplay ? 1 : 0,
              isReplay ? 1 : 0, g_inHypixelGame ? 1 : 0,
              rawPreGameMatch ? 1 : 0, foundMap ? 1 : 0, foundPlayers ? 1 : 0,
              foundMode ? 1 : 0, dbgHasScoresCol ? 1 : 0, dbgLineCount,
              escTitleClean.c_str(), dbgSidebarCleanSummary.c_str());

    LobbyDebug::stateChangeOrPeriodic(
        "pregame.scan", std::string(sigBuf), 5000, "PREGAME_SCAN",
        "RESULT: preGame=%d->%d (rawMatch=%d suppressedByInGame=%d) | "
        "replay=%d->%d | g_inHypixelGame=%d | flags(Map=%d,Players=%d,Mode=%d) "
        "| scoresCol=%d lineCount=%d | titleClean='%s' titleRaw='%s' | "
        "CLEAN_LINES: %s | RAW_PARTS: %s",
        wasPreGame ? 1 : 0, isPreGame ? 1 : 0, rawPreGameMatch ? 1 : 0,
        (rawPreGameMatch && g_inHypixelGame) ? 1 : 0, wasReplay ? 1 : 0,
        isReplay ? 1 : 0, g_inHypixelGame ? 1 : 0, foundMap ? 1 : 0,
        foundPlayers ? 1 : 0, foundMode ? 1 : 0, dbgHasScoresCol ? 1 : 0,
        dbgLineCount, escTitleClean.c_str(), escTitleRaw.c_str(),
        dbgSidebarCleanSummary.c_str(), dbgSidebarPartsSummary.c_str());
  }

  if (Config::isDebugging()) {
    static ULONGLONG lastPreDbg = 0;
    if (now - lastPreDbg > 5000) {
      ChatSDK::showClientMessage(
          ChatSDK::formatPrefix() + "\xC2\xA7" +
          "e[DEBUG] PreGame Detection Results: Map=" +
          (foundMap ? "Yes" : "No") +
          " Players=" + (foundPlayers ? "Yes" : "No") +
          " Mode=" + (foundMode ? "Yes" : "No") +
          " Result=" + (isPreGame ? "PreGame" : "NotPreGame"));
      lastPreDbg = now;
    }
  }

  if (isPreGame && !wasPreGame) {
    g_inPreGameLobby = true;
    LobbyDebug::event(
        "PREGAME_STATE_TRANSITION",
        "g_inPreGameLobby FLIPPED: 0 -> 1 | Map=%d Players=%d Mode=%d | title='%s' | lines=%s",
        foundMap ? 1 : 0, foundPlayers ? 1 : 0, foundMode ? 1 : 0,
        LobbyDebug::escape(dbgTitleClean, 120).c_str(),
        dbgSidebarCleanSummary.c_str());
    clearAllCaches();

    Logger::log(Config::DebugCategory::GameDetection,
                "Pre-game lobby DETECTED (sidebar has Map/Players/Mode)");
    Render::NotificationManager::getInstance()->add(
        "System", "Pre-Game Lobby Detected", Render::NotificationType::Success);
  } else if (!isPreGame && wasPreGame) {
    g_inPreGameLobby = false;
    LobbyDebug::event(
        "PREGAME_STATE_TRANSITION",
        "g_inPreGameLobby FLIPPED: 1 -> 0 (inHypixelGame=%d isReplay=%d rawMatch=%d) | title='%s' | lines=%s",
        g_inHypixelGame ? 1 : 0, isReplay ? 1 : 0, rawPreGameMatch ? 1 : 0,
        LobbyDebug::escape(dbgTitleClean, 120).c_str(),
        dbgSidebarCleanSummary.c_str());
    clearAllCaches();

    Logger::log(Config::DebugCategory::GameDetection, "Pre-game lobby ended");
  }

  if (isReplay && !wasReplay) {
    g_inReplay = true;
    LobbyDebug::event("REPLAY_STATE_TRANSITION",
                      "g_inReplay FLIPPED: 0 -> 1 | title='%s'",
                      LobbyDebug::escape(dbgTitleClean, 120).c_str());
    clearAllCaches();

    Logger::log(Config::DebugCategory::GameDetection, "Replay DETECTED (scoreboard title REPLAY)");
    Render::NotificationManager::getInstance()->add(
        "System", "Replay Detected", Render::NotificationType::Success);
  } else if (!isReplay && wasReplay) {
    g_inReplay = false;
    LobbyDebug::event("REPLAY_STATE_TRANSITION",
                      "g_inReplay FLIPPED: 1 -> 0 | title='%s'",
                      LobbyDebug::escape(dbgTitleClean, 120).c_str());
    clearAllCaches();

    Logger::log(Config::DebugCategory::GameDetection, "Replay ended");
  }

  g_inReplay = isReplay;
  g_inPreGameLobby = isPreGame;

  env->DeleteLocalRef(sidebarObj);
  env->DeleteLocalRef(scoreboard);
  env->DeleteLocalRef(world);
  env->DeleteLocalRef(mcObj);
}

} // namespace OVson
