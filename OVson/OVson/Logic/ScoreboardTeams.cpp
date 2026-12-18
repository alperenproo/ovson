#define WIN32_LEAN_AND_MEAN
#include "StatsTracker.internal.h"
#include "TabNames.h"
#include "TeamColors.h"

#include "../Java.h"
#include "../Config/Config.h"
#include "../Utils/Logger.h"
#include "../Utils/Anticheat/Anticheat.h"

#include <Windows.h>
#include <algorithm>
#include <cstring>
#include <jni.h>
#include <mutex>
#include <string>
#include <unordered_set>
#include <fstream>
#include <chrono>

namespace OVson {


const char *mcColorForTeam(const std::string &team) {
  if (team == "Red")
    return "\xC2\xA7"
           "c";
  if (team == "Blue")
    return "\xC2\xA7"
           "9";
  if (team == "Green")
    return "\xC2\xA7"
           "a";
  if (team == "Yellow")
    return "\xC2\xA7"
           "e";
  if (team == "Aqua")
    return "\xC2\xA7"
           "b";
  if (team == "White")
    return "\xC2\xA7"
           "f";
  if (team == "Pink")
    return "\xC2\xA7"
           "d";
  if (team == "Gray" || team == "Grey")
    return "\xC2\xA7"
           "8";
  return "\xC2\xA7"
         "f";
}

const char *teamInitial(const std::string &team) {
  if (team == "Red")
    return "R";
  if (team == "Blue")
    return "B";
  if (team == "Green")
    return "G";
  if (team == "Yellow")
    return "Y";
  if (team == "Aqua")
    return "A";
  if (team == "White")
    return "W";
  if (team == "Pink")
    return "P";
  if (team == "Gray" || team == "Grey")
    return "G";
  return "?";
}

bool isRealBedwarsTeam(const std::string &t) {
  return t == "Red" || t == "Blue" || t == "Green" || t == "Yellow" ||
         t == "Aqua" || t == "Pink" || t == "White" || t == "Gray" ||
         t == "Grey";
}

void setTeamColorSticky(const std::string &name, const std::string &newTeam, bool fromHelmet) {
  if (newTeam.empty())
    return;

  if (!teamColors().setSticky(name, newTeam, fromHelmet))
    return;

  std::string realLocal = getRealLocalUsername();
  bool isLocal = (!g_localName.empty() && name == g_localName) ||
                 (!realLocal.empty() && name == realLocal) ||
                 (g_isNicked && !g_activeNick.empty() && name == g_activeNick);

  if (isLocal && isRealBedwarsTeam(newTeam)) {
    if ((fromHelmet || g_localTeam.empty()) && g_localTeam != newTeam) {
      // the helmet scan confirms the same team every second; log changes only
      g_localTeam = newTeam;
      Logger::info("Local team set sticky (fromHelmet=%d): %s", fromHelmet,
                   newTeam.c_str());
    }
  }
}

std::string teamFromColorCode(char code) {
  switch (code) {
  case 'c':
    return "Red";
  case '9':
    return "Blue";
  case 'a':
    return "Green";
  case 'e':
    return "Yellow";
  case 'b':
    return "Aqua";
  case 'f':
    return "White";
  case 'd':
    return "Pink";
  case '8':
    return "Gray";
  default:
    return "Unknown";
  }
}

void detectTeamsFromLine(const std::string &chat) {
  static const char *teams[] = {"Red",   "Blue", "Green", "Yellow", "Aqua",
                                "White", "Pink", "Gray",  "Grey"};
  for (const char *t : teams) {
    std::string needle1 = std::string("You are on the ") + t + " Team!";
    if (chat.find(needle1) != std::string::npos) {
      Logger::info("Local team detected from chat: %s", t);
      g_localTeam = t;
      std::string myName = !g_localName.empty() ? g_localName : getRealLocalUsername();
      if (!myName.empty() && !g_localTeam.empty()) {
        teamColors().assign(myName, g_localTeam);
      }
    }
    std::string needle2 = std::string(" joined (") + t + ")";
    auto p2 = chat.find(needle2);
    if (p2 != std::string::npos) {
      auto s = chat.rfind(' ', p2);
      std::string name =
          (s == std::string::npos) ? std::string() : chat.substr(0, s);
      auto sp = name.find_last_of(' ');
      if (sp != std::string::npos)
        name = name.substr(sp + 1);
      if (!name.empty()) {
        setTeamColorSticky(name, t);
        Logger::info("Team detected: %s -> %s", name.c_str(), t);
      }
    }
  }
}

std::string closestTeamColor(int color) {
  if (color == 10511680 || color == -1) return ""; // default leather color or invalid

  const int r = (color >> 16) & 0xFF;
  const int g = (color >> 8) & 0xFF;
  const int b = color & 0xFF;
  const int hi = (std::max)({r, g, b});
  const int lo = (std::min)({r, g, b});
  const int range = hi - lo;

  if (range * 100 < hi * 15 || hi == 0) {  // no real hue
    if (hi >= 200) return "White";
    return hi >= 40 ? "Gray" : "";
  }

  double hue;
  if (hi == r) hue = 60.0 * (g - b) / range;
  else if (hi == g) hue = 60.0 * (b - r) / range + 120.0;
  else hue = 60.0 * (r - g) / range + 240.0;
  if (hue < 0) hue += 360.0;

  if (hue >= 350.0 || hue < 15.0) return "Red";
  if (hue < 40.0) return "";
  if (hue < 72.0) return "Yellow";
  if (hue < 165.0) return "Green";
  if (hue < 220.0) return "Aqua";
  if (hue < 265.0) return "Blue";
  return "Pink";
}

std::string teamFromLeatherArmor(JNIEnv *env, jobject player, int *colorOut) {
  if (!env || !player || !lc) return "";
  jclass playerCls = lc->GetClass("net.minecraft.entity.player.EntityPlayer");
  jclass invCls = lc->GetClass("net.minecraft.entity.player.InventoryPlayer");
  jclass stackCls = lc->GetClass("net.minecraft.item.ItemStack");
  jclass armorCls = lc->GetClass("net.minecraft.item.ItemArmor");
  if (!playerCls || !invCls || !stackCls || !armorCls || !env->IsInstanceOf(player, playerCls))
    return "";
  jfieldID fInventory = lc->GetFieldID(playerCls, "inventory",
                                       "Lnet/minecraft/entity/player/InventoryPlayer;",
                                       "field_71071_by", "bi", "Lwm;");
  jfieldID fArmor = lc->GetFieldID(invCls, "armorInventory", "[Lnet/minecraft/item/ItemStack;",
                                   "field_70460_b", "b", "[Lzx;");
  jmethodID mItem = lc->GetMethodID(stackCls, "getItem", "()Lnet/minecraft/item/Item;",
                                    "func_77973_b", "b", "()Lzw;");
  jmethodID mColor = lc->GetMethodID(armorCls, "getColor", "(Lnet/minecraft/item/ItemStack;)I",
                                     "func_82814_b", "b", "(Lzx;)I");
  if (!fInventory || !fArmor || !mItem || !mColor) return "";

  if (env->PushLocalFrame(16) != 0) {
    env->ExceptionClear();
    return "";
  }
  std::string team;
  jobject inv = env->GetObjectField(player, fInventory);
  jobjectArray armor = inv ? (jobjectArray)env->GetObjectField(inv, fArmor) : nullptr;
  if (armor && env->GetArrayLength(armor) >= 4) {
    for (int slot : {3, 2}) {
      jobject stack = env->GetObjectArrayElement(armor, slot);
      if (!stack) continue;
      jobject item = env->CallObjectMethod(stack, mItem);
      if (env->ExceptionCheck()) env->ExceptionClear();
      if (!item || !env->IsInstanceOf(item, armorCls)) continue;
      const int color = env->CallIntMethod(item, mColor, stack);
      if (env->ExceptionCheck()) {
        env->ExceptionClear();
        continue;
      }
      team = closestTeamColor(color);
      if (!team.empty()) {
        if (colorOut) *colorOut = color;
        break;
      }
    }
  }
  env->PopLocalFrame(nullptr);
  return team;
}

static bool isRankPrefix(const std::string &str) {
  if (str.empty()) return false;
  std::string s = str;
  for (char &c : s) c = (char)tolower((unsigned char)c);
  if (s.find("vip") != std::string::npos ||
      s.find("mvp") != std::string::npos ||
      s.find("helper") != std::string::npos ||
      s.find("mod") != std::string::npos ||
      s.find("admin") != std::string::npos ||
      s.find("yt") != std::string::npos ||
      s.find("youtube") != std::string::npos ||
      s.find("hypixel") != std::string::npos ||
      s.find("build team") != std::string::npos ||
      s.find("mojang") != std::string::npos ||
      s.find("owner") != std::string::npos) {
    return true;
  }
  return false;
}

static std::string findColorCodeBeforeName(const std::string &formatted, const std::string &name) {
  if (formatted.empty()) return "";

  static const char *teamNames[] = {"Red", "Blue", "Green", "Yellow", "Aqua", "White", "Pink", "Gray", "Grey"};
  for (const char *t : teamNames) {
    std::string needle = std::string("[") + t + "]";
    if (formatted.find(needle) != std::string::npos) {
      return (strcmp(t, "Grey") == 0) ? "Gray" : t;
    }
  }

  std::string fLower = formatted;
  for (char &c : fLower) c = (char)tolower((unsigned char)c);
  std::string nLower = name;
  for (char &c : nLower) c = (char)tolower((unsigned char)c);

  size_t pos = fLower.rfind(nLower);
  if (pos == std::string::npos) {
    pos = formatted.length();
  }

  char colorCode = 0;

  for (int i = (int)pos - 1; i >= 0; --i) {
    unsigned char c = (unsigned char)formatted[i];
    if (c == ']' && colorCode == 0) {
      break;
    }

    if (i >= 2 && (unsigned char)formatted[i - 2] == 0xC2 && (unsigned char)formatted[i - 1] == 0xA7) {
      char code = (char)tolower(c);
      if ((code >= '0' && code <= '9') || (code >= 'a' && code <= 'f')) {
        if (!isRealBedwarsTeam(teamFromColorCode(code))) {  // e.g. 7: keep looking
          i -= 2;
          continue;
        }
        colorCode = code;
        break;
      } else if (code == 'k' || code == 'l' || code == 'm' || code == 'n' || code == 'o' || code == 'r') {
        i -= 2;
        continue;
      }
    } else if (i >= 1 && (unsigned char)formatted[i - 1] == 0xA7) {
      char code = (char)tolower(c);
      if ((code >= '0' && code <= '9') || (code >= 'a' && code <= 'f')) {
        if (!isRealBedwarsTeam(teamFromColorCode(code))) {
          i -= 1;
          continue;
        }
        colorCode = code;
        break;
      } else if (code == 'k' || code == 'l' || code == 'm' || code == 'n' || code == 'o' || code == 'r') {
        i -= 1;
        continue;
      }
    }
  }

  if (colorCode == 0) {
    return "";
  }

  std::string team = teamFromColorCode(colorCode);
  if (isRealBedwarsTeam(team)) {
    return team;
  }
  return "";
}

struct TabLocalFrame {
  JNIEnv *env;
  bool ok;
  TabLocalFrame(JNIEnv *e, jint cap = 64) : env(e), ok(false) {
    if (env && env->PushLocalFrame(cap) == 0) ok = true;
  }
  ~TabLocalFrame() {
    if (ok && env) env->PopLocalFrame(nullptr);
  }
};

std::string resolveTeamFromTabList(const std::string &targetPlayerName) {
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (!env) return "";

  TabLocalFrame topFrame(env, 128);
  if (!topFrame.ok) return "";

  struct Ids {
    bool done = false;
    jclass mcCls = nullptr;
    jmethodID getMc = nullptr;
    jfieldID theMc = nullptr;
    jmethodID getNet = nullptr;
    jfieldID thePlayer = nullptr;
    jmethodID getGameProfile = nullptr, getPlayerTeam = nullptr;
    jmethodID gpGetName = nullptr, getFormattedText = nullptr;
    jmethodID getPrefix = nullptr, getRegisteredName = nullptr;
    jfieldID sendQueue = nullptr;
    jmethodID getPlayerInfoMap = nullptr;
  };
  static Ids ids;
  if (!ids.done) {
    jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
    if (!mcCls) return "";
    ids.mcCls = mcCls;
    ids.getMc = lc->GetStaticMethodID(mcCls, "getMinecraft", "()Lnet/minecraft/client/Minecraft;",
                                      "func_71410_x", "A", "()Lave;");
    ids.theMc = lc->GetStaticFieldID(mcCls, "theMinecraft", "Lnet/minecraft/client/Minecraft;",
                                     "field_71432_P", "S", "Lave;");
    ids.getNet = lc->GetMethodID(
        mcCls, "getNetHandler", "()Lnet/minecraft/client/network/NetHandlerPlayClient;",
        "func_147114_u", "u", "()Lbcy;");
    if (!ids.getNet) {
      ids.getNet = lc->FindMethodBySignature(mcCls, "()Lnet/minecraft/client/network/NetHandlerPlayClient;");
      if (!ids.getNet) ids.getNet = lc->FindMethodBySignature(mcCls, "()Lbcy;");
    }
    ids.thePlayer = lc->GetFieldID(
        mcCls, "thePlayer", "Lnet/minecraft/client/entity/EntityPlayerSP;",
        "field_71439_g", "h");
    jclass npiCls = lc->GetClass("net.minecraft.client.network.NetworkPlayerInfo");
    if (npiCls) {
      ids.getGameProfile = lc->GetMethodID(
          npiCls, "getGameProfile", "()Lcom/mojang/authlib/GameProfile;",
          "func_178845_a", "a", "()Lcom/mojang/authlib/GameProfile;");
      ids.getPlayerTeam = lc->GetMethodID(
          npiCls, "getPlayerTeam", "()Lnet/minecraft/scoreboard/ScorePlayerTeam;",
          "func_178850_i", "i", "()Laul;");
    }
    jclass gpCls = lc->GetClass("com.mojang.authlib.GameProfile");
    if (gpCls) ids.gpGetName = env->GetMethodID(gpCls, "getName", "()Ljava/lang/String;");
    if (env->ExceptionCheck()) env->ExceptionClear();
    jclass chatCompCls = lc->GetClass("net.minecraft.util.IChatComponent");
    if (chatCompCls) {
      ids.getFormattedText = lc->GetMethodID(
          chatCompCls, "getFormattedText", "()Ljava/lang/String;",
          "func_150254_d", "d", "()Ljava/lang/String;");
    }
    jclass teamCls = lc->GetClass("net.minecraft.scoreboard.ScorePlayerTeam");
    if (teamCls) {
      ids.getPrefix = lc->GetMethodID(
          teamCls, "getColorPrefix", "()Ljava/lang/String;",
          "func_96668_e", "e", "()Ljava/lang/String;");
      ids.getRegisteredName = lc->GetMethodID(
          teamCls, "getRegisteredName", "()Ljava/lang/String;",
          "func_96661_b", "b", "()Ljava/lang/String;");
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    ids.done = true;
  }
  jclass mcCls = ids.mcCls;

  jobject mcObj = nullptr;
  if (ids.getMc)
    mcObj = env->CallStaticObjectMethod(mcCls, ids.getMc);
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (!mcObj && ids.theMc)
    mcObj = env->GetStaticObjectField(mcCls, ids.theMc);
  if (!mcObj) return "";

  jobject nh = ids.getNet ? env->CallObjectMethod(mcObj, ids.getNet) : nullptr;
  if (env->ExceptionCheck()) env->ExceptionClear();

  if (!nh && ids.thePlayer) {
    jobject playerObj = env->GetObjectField(mcObj, ids.thePlayer);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (playerObj) {
      if (!ids.sendQueue) {
        jclass pCls = env->GetObjectClass(playerObj);
        ids.sendQueue = lc->GetFieldID(
            pCls, "sendQueue", "Lnet/minecraft/client/network/NetHandlerPlayClient;",
            "field_71174_a", "a");
        if (!ids.sendQueue) ids.sendQueue = lc->FindFieldBySignature(pCls, "Lnet/minecraft/client/network/NetHandlerPlayClient;");
        if (!ids.sendQueue) ids.sendQueue = lc->FindFieldBySignature(pCls, "Lbcy;");
      }
      if (ids.sendQueue) {
        nh = env->GetObjectField(playerObj, ids.sendQueue);
        if (env->ExceptionCheck()) env->ExceptionClear();
      }
    }
  }
  if (!nh) return "";

  if (!ids.getPlayerInfoMap) {
    jclass nhCls = env->GetObjectClass(nh);
    ids.getPlayerInfoMap = lc->GetMethodID(
        nhCls, "getPlayerInfoMap", "()Ljava/util/Collection;",
        "func_175106_d", "d", "()Ljava/util/Collection;");
    if (!ids.getPlayerInfoMap) {
      ids.getPlayerInfoMap = lc->FindMethodBySignature(nhCls, "()Ljava/util/Collection;");
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
  if (!ids.getPlayerInfoMap) return "";

  jobject coll = env->CallObjectMethod(nh, ids.getPlayerInfoMap);
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (!coll) return "";

  jclass collCls = env->GetObjectClass(coll);
  jmethodID m_iterator = env->GetMethodID(collCls, "iterator", "()Ljava/util/Iterator;");
  jobject iter = m_iterator ? env->CallObjectMethod(coll, m_iterator) : nullptr;
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (!iter) return "";

  jclass iterCls = env->GetObjectClass(iter);
  jmethodID m_hasNext = env->GetMethodID(iterCls, "hasNext", "()Z");
  jmethodID m_next = env->GetMethodID(iterCls, "next", "()Ljava/lang/Object;");

  const jmethodID m_getGameProfile = ids.getGameProfile;
  const jmethodID m_getPlayerTeam = ids.getPlayerTeam;
  const jmethodID m_getName = ids.gpGetName;
  const jmethodID m_getFormattedText = ids.getFormattedText;
  const jmethodID m_getPrefix = ids.getPrefix;
  const jmethodID m_getRegisteredName = ids.getRegisteredName;

  std::string lowerTarget = targetPlayerName;
  for (char &c : lowerTarget) c = (char)tolower((unsigned char)c);

  std::string realLocalLower = getRealLocalUsername();
  for (char &c : realLocalLower) c = (char)tolower((unsigned char)c);

  std::string nickLower = g_activeNick;
  for (char &c : nickLower) c = (char)tolower((unsigned char)c);

  std::string localNameLower = g_localName;
  for (char &c : localNameLower) c = (char)tolower((unsigned char)c);

  bool lookingForLocal = lowerTarget.empty() || lowerTarget == realLocalLower ||
                         lowerTarget == nickLower || lowerTarget == localNameLower;

  std::string foundTeam = "";

  while (m_hasNext && env->CallBooleanMethod(iter, m_hasNext)) {
    if (env->ExceptionCheck()) { env->ExceptionClear(); break; }
    TabLocalFrame loopFrame(env, 32);
    if (!loopFrame.ok) break;

    jobject npi = env->CallObjectMethod(iter, m_next);
    if (env->ExceptionCheck()) { env->ExceptionClear(); continue; }
    if (!npi) continue;

    std::string pName = "";
    if (m_getGameProfile && m_getName) {
      jobject gp = env->CallObjectMethod(npi, m_getGameProfile);
      if (env->ExceptionCheck()) env->ExceptionClear();
      if (gp) {
        jstring jn = (jstring)env->CallObjectMethod(gp, m_getName);
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (jn) {
          const char *utf = env->GetStringUTFChars(jn, nullptr);
          if (utf) {
            pName = utf;
            env->ReleaseStringUTFChars(jn, utf);
          }
        }
      }
    }

    if (pName.empty() || !TabNames::replayName(env, npi, pName)) continue;

    std::string pNameLower = pName;
    for (char &c : pNameLower) c = (char)tolower((unsigned char)c);

    bool match = false;
    if (pNameLower == lowerTarget) {
      match = true;
    } else if (lookingForLocal &&
               ((!realLocalLower.empty() && pNameLower == realLocalLower) ||
                (!nickLower.empty() && pNameLower == nickLower) ||
                (!localNameLower.empty() && pNameLower == localNameLower))) {
      match = true;
    }

    if (match) {
      std::string tabFormatted = "";

      if (m_getFormattedText) {
        jobject chatComp = TabNames::serverDisplayName(env, npi);
        if (chatComp) {
          jstring jFormatted = (jstring)env->CallObjectMethod(chatComp, m_getFormattedText);
          if (env->ExceptionCheck()) env->ExceptionClear();
          if (jFormatted) {
            const char *utf = env->GetStringUTFChars(jFormatted, nullptr);
            if (utf) {
              tabFormatted = utf;
              env->ReleaseStringUTFChars(jFormatted, utf);
            }
          }
        }
      }

      jobject teamObj = m_getPlayerTeam ? env->CallObjectMethod(npi, m_getPlayerTeam) : nullptr;
      if (env->ExceptionCheck()) env->ExceptionClear();

      if (teamObj) {
        if (m_getRegisteredName) {
          jstring jReg = (jstring)env->CallObjectMethod(teamObj, m_getRegisteredName);
          if (env->ExceptionCheck()) env->ExceptionClear();
          if (jReg) {
            const char *utf = env->GetStringUTFChars(jReg, nullptr);
            if (utf) {
              std::string regStr = utf;
              env->ReleaseStringUTFChars(jReg, utf);
              for (const char *t : {"Red", "Blue", "Green", "Yellow", "Aqua", "White", "Pink", "Gray"}) {
                if (strstr(regStr.c_str(), t)) {
                  foundTeam = t;
                  break;
                }
              }
            }
          }
        }

        if (tabFormatted.empty() && m_getPrefix) {
          jstring jPref = (jstring)env->CallObjectMethod(teamObj, m_getPrefix);
          if (env->ExceptionCheck()) env->ExceptionClear();
          if (jPref) {
            const char *utf = env->GetStringUTFChars(jPref, nullptr);
            if (utf) {
              tabFormatted = std::string(utf) + pName;
              env->ReleaseStringUTFChars(jPref, utf);
            }
          }
        }
      }

      if (foundTeam.empty() && !tabFormatted.empty()) {
        foundTeam = findColorCodeBeforeName(tabFormatted, pName);
      }

      if (isRealBedwarsTeam(foundTeam)) {
        break;
      }
    }
  }

  return foundTeam;
}

void updateTeamsFromScoreboard() {
  JNIEnv *env = lc->getEnv();
  if (!env)
    return;

  struct Ids {
    bool done = false;
    jclass mcCls = nullptr, worldCls = nullptr, sbCls = nullptr, teamCls = nullptr;
    jclass epCls = nullptr;
    jmethodID getMc = nullptr;
    jfieldID theMc = nullptr, theWorld = nullptr;
    jfieldID players = nullptr;
    jmethodID listToArray = nullptr;
    jmethodID epGetName = nullptr;
    jmethodID getScoreboard = nullptr, getPlayersTeam = nullptr, getPrefix = nullptr;
  };
  static Ids ids;
  if (!ids.done) {
    ids.mcCls = lc->GetClass("net.minecraft.client.Minecraft");
    ids.worldCls = lc->GetClass("net.minecraft.client.multiplayer.WorldClient");
    ids.sbCls = lc->GetClass("net.minecraft.scoreboard.Scoreboard");
    ids.teamCls = lc->GetClass("net.minecraft.scoreboard.ScorePlayerTeam");
    if (!ids.mcCls || !ids.worldCls || !ids.sbCls || !ids.teamCls)
      return;

    auto oldReporter = Lunar::reporter;
    Lunar::reporter = nullptr;
    ids.getMc = lc->GetStaticMethodID(ids.mcCls, "getMinecraft",
                                      "()Lnet/minecraft/client/Minecraft;",
                                      "func_71410_x", "A", "()Lave;");
    ids.theMc = lc->GetStaticFieldID(ids.mcCls, "theMinecraft",
                                     "Lnet/minecraft/client/Minecraft;",
                                     "field_71432_P", "S", "Lave;");
    ids.theWorld = lc->GetFieldID(ids.mcCls, "theWorld",
                                  "Lnet/minecraft/client/multiplayer/WorldClient;",
                                  "field_71441_e", "f", "Lbdb;");
    ids.players = lc->GetFieldID(ids.worldCls, "playerEntities", "Ljava/util/List;",
                                 "field_73010_i", "j", "Ljava/util/List;");
    if (!ids.players)
      ids.players = lc->GetFieldID(ids.worldCls, "loadedEntityList", "Ljava/util/List;",
                                   "field_72996_f", "f", "Ljava/util/List;");
    jclass listCls = lc->GetClass("java.util.List");
    if (listCls)
      ids.listToArray = env->GetMethodID(listCls, "toArray", "()[Ljava/lang/Object;");
    if (env->ExceptionCheck())
      env->ExceptionClear();

    ids.epCls = lc->GetClass("net.minecraft.entity.player.EntityPlayer");
    if (ids.epCls) {
      ids.epGetName = lc->GetMethodID(ids.epCls, "getName", "()Ljava/lang/String;",
                                      "func_70005_c_", "e_");
    }

    ids.getScoreboard = lc->GetMethodID(ids.worldCls, "getScoreboard",
                                        "()Lnet/minecraft/scoreboard/Scoreboard;",
                                        "func_96441_U", "Z", "()Lauo;");
    ids.getPlayersTeam = lc->GetMethodID(
        ids.sbCls, "getPlayersTeam",
        "(Ljava/lang/String;)Lnet/minecraft/scoreboard/ScorePlayerTeam;",
        "func_96509_i", "h", "(Ljava/lang/String;)Laul;");
    ids.getPrefix = lc->GetMethodID(ids.teamCls, "getColorPrefix", "()Ljava/lang/String;",
                                    "func_96668_e", "e", "()Ljava/lang/String;");
    Lunar::reporter = oldReporter;
    if (env->ExceptionCheck())
      env->ExceptionClear();
    ids.done = true;
  }
  if (!ids.theWorld || !ids.getScoreboard || !ids.getPlayersTeam)
    return;

  jclass mcCls = ids.mcCls;
  jobject mcObj = nullptr;
  if (ids.getMc)
    mcObj = env->CallStaticObjectMethod(mcCls, ids.getMc);
  if (env->ExceptionCheck())
    env->ExceptionClear();
  if (!mcObj && ids.theMc)
    mcObj = env->GetStaticObjectField(mcCls, ids.theMc);
  if (!mcObj)
    return;

  jobject world = env->GetObjectField(mcObj, ids.theWorld);
  if (!world) {
    env->DeleteLocalRef(mcObj);
    return;
  }

  if ((g_inHypixelGame || g_inReplay) && ids.players && ids.listToArray) {
    jobject playerList = env->GetObjectField(world, ids.players);
    if (playerList) {
      jobjectArray array = (jobjectArray)env->CallObjectMethod(playerList, ids.listToArray);
      if (env->ExceptionCheck())
        env->ExceptionClear();
      if (array) {
        const int len = (ids.epCls && ids.epGetName) ? env->GetArrayLength(array) : 0;
        for (int i = 0; i < len; i++) {
          jobject player = env->GetObjectArrayElement(array, i);
          if (!player) continue;
          int color = 0;
          const std::string team = env->IsInstanceOf(player, ids.epCls)
                                       ? teamFromLeatherArmor(env, player, &color)
                                       : std::string();
          jstring jName = team.empty() ? nullptr
                                       : (jstring)env->CallObjectMethod(player, ids.epGetName);
          if (env->ExceptionCheck()) env->ExceptionClear();
          const char *utf = jName ? env->GetStringUTFChars(jName, nullptr) : nullptr;
          if (utf) {
            std::string name;
            for (const char *c = utf; *c; ++c) {  // without colour codes
              if ((unsigned char)c[0] == 0xC2 && (unsigned char)c[1] == 0xA7 && c[2]) c += 2;
              else if ((unsigned char)c[0] == 0xA7 && c[1]) c += 1;
              else name += *c;
            }
            env->ReleaseStringUTFChars(jName, utf);
            name = TabNames::fullName(name);
            const std::string before = teamColors().get(name);
            if (before != team)
              Logger::info("[Team] %s: %s from leather #%06X (was '%s', replay=%d)", name.c_str(),
                           team.c_str(), color & 0xFFFFFF, before.c_str(), g_inReplay ? 1 : 0);
            setTeamColorSticky(name, team, true);
          }
          if (jName) env->DeleteLocalRef(jName);
          env->DeleteLocalRef(player);
        }
            env->DeleteLocalRef(array);
          }
        env->DeleteLocalRef(playerList);
      }
  }


  jobject scoreboard = env->CallObjectMethod(world, ids.getScoreboard);
  if (env->ExceptionCheck())
    env->ExceptionClear();
  if (!scoreboard) {
    env->DeleteLocalRef(world);
    env->DeleteLocalRef(mcObj);
    return;
  }
  const jmethodID m_getPlayersTeam = ids.getPlayersTeam;
  const jmethodID m_getPrefix = ids.getPrefix;

  static auto lastDbg = std::chrono::steady_clock::now();
  auto now = std::chrono::steady_clock::now();
  bool shouldDbg =
      Config::isGlobalDebugEnabled() &&
      std::chrono::duration_cast<std::chrono::seconds>(now - lastDbg).count() >= 2;
  if (shouldDbg) lastDbg = now;

  std::ofstream dbg;
  if (shouldDbg) {
    const std::string path = Config::getDataDirectory() + "\\ovson_team_debug.txt";
    dbg.open(path.c_str(), std::ios::out);
    dbg << "--- updateTeamsFromScoreboard ---" << std::endl;
    dbg << "inReplay=" << (g_inReplay ? 1 : 0)
        << " inGame=" << (g_inHypixelGame ? 1 : 0)
        << " onlinePlayers=" << g_onlinePlayers.size()
        << " helmetResolved=" << teamColors().authoritativeCount()
        << " teamColorEntries=" << teamColors().size() << std::endl;
  }

  for (const std::string &name : g_onlinePlayers) {
    jstring jn = env->NewStringUTF(TabNames::profileName(name).c_str());
    jobject team = env->CallObjectMethod(scoreboard, m_getPlayersTeam, jn);
    if (team) {
      jstring pref = nullptr;
      if (m_getPrefix)
        pref = (jstring)env->CallObjectMethod(team, m_getPrefix);
      env->ExceptionClear();
      if (pref) {
        const char *utf = env->GetStringUTFChars(pref, 0);
        if (utf) {
          if (shouldDbg) dbg << "Player: " << name << " -> Prefix: " << utf;
          std::string teamWord = "";
          const char* tNames[] = {"Red", "Blue", "Green", "Yellow", "Aqua", "Pink", "Gray", "White"};
          for (const char* t : tNames) {
              if (strstr(utf, t)) {
                  teamWord = t;
                  break;
              }
          }

          if (!teamWord.empty()) {
            setTeamColorSticky(name, teamWord);
            if (shouldDbg) dbg << "    -> Assigned Team (by Word): " << teamWord << std::endl;
          } else if (!isRankPrefix(utf)) {
            char code = 0;
            const unsigned char *u = (const unsigned char *)utf;
            for (size_t i = 0; u[i]; ++i) {
              if (u[i] == 0xC2 && u[i + 1] == 0xA7 && u[i + 2]) {
                char c = (char)tolower(u[i + 2]);
                if (((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) &&
                    isRealBedwarsTeam(teamFromColorCode(c))) {
                  code = c;  // only team colors count (skip e.g. trailing 7)
                }
              } else if (u[i] == 0xA7 && u[i + 1]) {
                char c = (char)tolower(u[i + 1]);
                if (((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) &&
                    isRealBedwarsTeam(teamFromColorCode(c))) {
                  code = c;
                }
              }
            }
            if (shouldDbg) dbg << " -> Extracted Color: " << (code ? std::string(1, code) : "none") << std::endl;
            if (code) {
              std::string tname = teamFromColorCode(code);
              if (!tname.empty() && isRealBedwarsTeam(tname)) {
                setTeamColorSticky(name, tname);
                if (shouldDbg) dbg << "    -> Assigned Team: " << tname << std::endl;
              }
            }
          } else {
            if (shouldDbg) dbg << "    -> Rank Prefix (" << utf << "), checking tab list..." << std::endl;
            std::string tabTeam = resolveTeamFromTabList(name);
            if (isRealBedwarsTeam(tabTeam)) {
              setTeamColorSticky(name, tabTeam);
              if (shouldDbg) dbg << "    -> Assigned Team (from Tab): " << tabTeam << std::endl;
            }
          }
          env->ReleaseStringUTFChars(pref, utf);
        }
        env->DeleteLocalRef(pref);
      } else {
        if (shouldDbg) dbg << "Player: " << name << " -> NO PREFIX FOUND (m_getPrefix returned NULL)" << std::endl;
      }
      env->DeleteLocalRef(team);
    } else {
      if (shouldDbg) dbg << "Player: " << name << " -> NO TEAM OBJECT FOUND" << std::endl;
    }
    env->DeleteLocalRef(jn);

    if (g_inReplay && !teamColors().contains(name)) {
      const std::string tabTeam = resolveTeamFromTabList(name);
      if (isRealBedwarsTeam(tabTeam)) {
        setTeamColorSticky(name, tabTeam);
        Logger::info("[Team] %s: %s from the replay tab list", name.c_str(), tabTeam.c_str());
      }
    }
  }
  env->DeleteLocalRef(scoreboard);
  env->DeleteLocalRef(world);
  env->DeleteLocalRef(mcObj);
}

std::string resolveTeamForNameEx(JNIEnv *env, const std::string &name,
                                 jobject scoreboard, jmethodID m_getPlayersTeam,
                                 jclass teamCls, jmethodID m_getPrefix) {
  if (!env || !scoreboard || !m_getPlayersTeam || !teamCls || !m_getPrefix)
    return std::string();

  jstring jname = env->NewStringUTF(name.c_str());
  jobject teamObj = env->CallObjectMethod(scoreboard, m_getPlayersTeam, jname);
  env->ExceptionClear();
  env->DeleteLocalRef(jname);

  std::string result;
  if (teamObj) {
    jstring pref = (jstring)env->CallObjectMethod(teamObj, m_getPrefix);
    env->ExceptionClear();
    if (pref) {
      const unsigned char *u =
          (const unsigned char *)env->GetStringUTFChars(pref, 0);
      char code = 0;
      if (u) {
        std::string pStr = (const char *)u;
        if (!isRankPrefix(pStr)) {
          for (size_t i = 0; u[i]; ++i) {
            if (u[i] == 0xC2 && u[i + 1] == 0xA7 && u[i + 2]) {
              char c = (char)tolower(u[i + 2]);
              if (((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) &&
                  isRealBedwarsTeam(teamFromColorCode(c))) {
                code = c;  // only team colors count (skip e.g. trailing 7)
              }
            } else if (u[i] == 0xA7 && u[i + 1]) {
              char c = (char)tolower(u[i + 1]);
              if (((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) &&
                  isRealBedwarsTeam(teamFromColorCode(c))) {
                code = c;
              }
            }
          }
          if (code) {
            std::string tname = teamFromColorCode(code);
            if (!tname.empty() && isRealBedwarsTeam(tname))
              result = tname;
          }
        }
        env->ReleaseStringUTFChars(pref, (const char *)u);
      }
      env->DeleteLocalRef(pref);
    }
    env->DeleteLocalRef(teamObj);
  }
  return result;
}

std::string resolveTeamForName(const std::string &name) {
  JNIEnv *env = lc->getEnv();
  if (!g_initialized || !env)
    return std::string();

  if (!g_localName.empty() && name == g_localName) {
    if (!g_localTeam.empty())
      return g_localTeam;
  }

  {
    std::string known = teamColors().get(name);
    if (!known.empty()) {
      return known;
    }
  }

  g_jCache.init(env);

  jclass mcCls = lc->GetClass("net.minecraft.client.Minecraft");
  if (!mcCls)
    return std::string();

  jmethodID m_getMc = Remap::staticMethodID(env, mcCls, "getMinecraft", "()Lnet/minecraft/client/Minecraft;");
  if (!m_getMc) {
    if (env->ExceptionCheck()) env->ExceptionClear();
    m_getMc = Remap::staticMethodID(env, mcCls, "func_71410_x", "()Lnet/minecraft/client/Minecraft;");
  }
  if (!m_getMc) {
    if (env->ExceptionCheck()) env->ExceptionClear();
    m_getMc = Remap::staticMethodID(env, mcCls, "A", "()Lave;");
  }
  if (!m_getMc) {
    if (env->ExceptionCheck()) env->ExceptionClear();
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
  }

  jobject mcObj = nullptr;
  if (m_getMc)
    mcObj = env->CallStaticObjectMethod(mcCls, m_getMc);
  if (!mcObj && theMc)
    mcObj = env->GetStaticObjectField(mcCls, theMc);
  if (!mcObj)
    return std::string();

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

  std::string result;
  if (world) {
    jmethodID m_getScoreboard = g_jCache.m_getScoreboard;
    jobject scoreboard = m_getScoreboard
                             ? env->CallObjectMethod(world, m_getScoreboard)
                             : nullptr;
    env->ExceptionClear();
    if (scoreboard) {
      result =
          resolveTeamForNameEx(env, name, scoreboard, g_jCache.m_getPlayersTeam,
                               g_jCache.teamCls, g_jCache.m_getPrefix);
      env->DeleteLocalRef(scoreboard);
    }
    env->DeleteLocalRef(world);
  }
  env->DeleteLocalRef(mcObj);

  if (!isRealBedwarsTeam(result)) {
    std::string tabResult = resolveTeamFromTabList(name);
    if (isRealBedwarsTeam(tabResult)) {
      result = tabResult;
      setTeamColorSticky(name, result);
    }
  }

  return result;
}

} // namespace OVson
