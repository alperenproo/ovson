#include "NameTagRenderer.h"
#include "../Config/Config.h"
#include "../Config/StatColors.h"
#include "../Java.h"
#include "../Logic/StatsTracker.h"
#include "../Logic/StatsTracker.internal.h"
#include "../Services/Hypixel.h"
#include "../Utils/BedwarsPrestiges.h"
#include "../Utils/Logger.h"
#include <Windows.h>
#include <cstdio>
#include <string>
#include <vector>

namespace OVson {
namespace NameTagRenderer {

namespace {

struct Hook {
  jclass cls = nullptr;  // global ref
  jfieldID f_enabled = nullptr;
  jfieldID f_status = nullptr;
  jmethodID m_setTags = nullptr;
  jmethodID m_drainWanted = nullptr;
  jmethodID m_stop = nullptr;
};
std::vector<Hook> s_hooks;

std::vector<std::string> s_loggedStatus;
void logStatus(JNIEnv *env) {
  s_loggedStatus.resize(s_hooks.size());
  for (size_t i = 0; i < s_hooks.size(); ++i) {
    if (!s_hooks[i].f_status) continue;
    jstring js = (jstring)env->GetStaticObjectField(s_hooks[i].cls, s_hooks[i].f_status);
    if (env->ExceptionCheck()) { env->ExceptionClear(); continue; }
    std::string s;
    if (js) {
      const char *c = env->GetStringUTFChars(js, nullptr);
      if (c) { s = c; env->ReleaseStringUTFChars(js, c); }
      env->DeleteLocalRef(js);
    }
    if (s != s_loggedStatus[i]) {
      s_loggedStatus[i] = s;
      Logger::info("[NameTags] hook #%zu: %s", i, s.c_str());
    }
  }
}

bool s_pushedValid = false;
bool s_pushedEnabled = false;
ULONGLONG s_lastBuild = 0;
constexpr ULONGLONG kBuildMs = 250;

const char *SEC = "\xC2\xA7";

std::string fmtF(float v) {
  char b[16];
  sprintf_s(b, "%.2f", v);
  return b;
}

std::string buildLine(const Hypixel::PlayerStats &s,
                      const std::vector<std::pair<std::string, bool>> &slots) {
  if (s.isNicked) return std::string(SEC) + "4[NICKED]";
  if (Hypixel::isFreshAccount(s)) return std::string(SEC) + "5[FRESH]";
  const float fkdr = s.bedwarsFinalDeaths > 0
                         ? (float)s.bedwarsFinalKills / (float)s.bedwarsFinalDeaths
                         : (float)s.bedwarsFinalKills;
  const float wlr = s.bedwarsLosses > 0 ? (float)s.bedwarsWins / (float)s.bedwarsLosses
                                        : (float)s.bedwarsWins;
  const std::string LBL = std::string(SEC) + "e";

  std::string line;
  for (const auto &slot : slots) {
    if (!slot.second) continue;
    const std::string &k = slot.first;
    std::string part;
    if (k == "star") {
      part = BedwarsStars::GetFormattedLevel(s);
    } else if (k == "fkdr") {
      part = LBL + "FKDR " + StatColors::getMcColor(StatColors::StatType::FKDR, fkdr) + fmtF(fkdr);
    } else if (k == "fk") {
      part = LBL + "FK " +
             StatColors::getMcColor(StatColors::StatType::FinalKills, (double)s.bedwarsFinalKills) +
             std::to_string(s.bedwarsFinalKills);
    } else if (k == "wins") {
      part = LBL + "W " + StatColors::getMcColor(StatColors::StatType::Wins, (double)s.bedwarsWins) +
             std::to_string(s.bedwarsWins);
    } else if (k == "wlr") {
      part = LBL + "WLR " + StatColors::getMcColor(StatColors::StatType::WLR, wlr) + fmtF(wlr);
    } else if (k == "ws") {
      part = LBL + "WS " + StatColors::getMcColor(StatColors::StatType::WS, (double)s.winstreak) +
             std::to_string(s.winstreak);
    }
    if (part.empty()) continue;
    if (!line.empty()) line += std::string(" ") + SEC + "7| ";
    line += part;
  }
  return line;
}

jobjectArray toJavaArray(JNIEnv *env, const std::vector<std::string> &v, jclass stringCls) {
  jobjectArray arr = env->NewObjectArray((jsize)v.size(), stringCls, nullptr);
  if (!arr) return nullptr;
  for (size_t i = 0; i < v.size(); ++i) {
    jstring js = env->NewStringUTF(v[i].c_str());
    env->SetObjectArrayElement(arr, (jsize)i, js);
    if (js) env->DeleteLocalRef(js);
  }
  return arr;
}

void pushEnabled(JNIEnv *env, bool on) {
  for (const Hook &h : s_hooks) env->SetStaticBooleanField(h.cls, h.f_enabled, on ? JNI_TRUE : JNI_FALSE);
  if (env->ExceptionCheck()) env->ExceptionClear();
}

void refresh(JNIEnv *env) {
  for (const Hook &h : s_hooks) {
    jobjectArray wanted = (jobjectArray)env->CallStaticObjectMethod(h.cls, h.m_drainWanted);
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
      continue;
    }
    if (!wanted) continue;
    jsize n = env->GetArrayLength(wanted);
    for (jsize i = 0; i < n; ++i) {
      jstring js = (jstring)env->GetObjectArrayElement(wanted, i);
      if (!js) continue;
      const char *c = env->GetStringUTFChars(js, nullptr);
      if (c) {
        OVson::requestStatsForVisiblePlayer(c);
        env->ReleaseStringUTFChars(js, c);
      }
      env->DeleteLocalRef(js);
    }
    env->DeleteLocalRef(wanted);
  }

  const auto slots = Config::getNameTagStats();
  std::vector<std::string> names, lines;
  {
    std::lock_guard<std::recursive_mutex> lk(OVson::g_statsMutex);
    names.reserve(OVson::g_playerStatsMap.size());
    for (const auto &kv : OVson::g_playerStatsMap) {
      if (kv.first.empty()) continue;
      std::string line = buildLine(kv.second, slots);
      if (line.empty()) continue;
      names.push_back(kv.first);
      lines.push_back(std::move(line));
    }
  }

  jclass stringCls = env->FindClass("java/lang/String");
  if (!stringCls) {
    if (env->ExceptionCheck()) env->ExceptionClear();
    return;
  }
  jobjectArray jn = toJavaArray(env, names, stringCls);
  jobjectArray jl = toJavaArray(env, lines, stringCls);
  if (jn && jl) {
    for (const Hook &h : s_hooks) env->CallStaticVoidMethod(h.cls, h.m_setTags, jn, jl);
  }
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (jn) env->DeleteLocalRef(jn);
  if (jl) env->DeleteLocalRef(jl);
  env->DeleteLocalRef(stringCls);
  logStatus(env);
}

}  // namespace

void attach(JNIEnv *env, jclass nametagHookClass) {
  if (!env || !nametagHookClass) return;
  for (const Hook &h : s_hooks)
    if (env->IsSameObject(h.cls, nametagHookClass)) return;

  Hook h;
  h.cls = (jclass)env->NewGlobalRef(nametagHookClass);
  h.f_enabled = Remap::staticFieldID(env, h.cls, "enabled", "Z");
  h.f_status = Remap::staticFieldID(env, h.cls, "status", "Ljava/lang/String;");
  if (env->ExceptionCheck()) env->ExceptionClear();
  h.m_setTags = env->GetStaticMethodID(h.cls, "setTags", "([Ljava/lang/String;[Ljava/lang/String;)V");
  h.m_drainWanted = env->GetStaticMethodID(h.cls, "drainWanted", "()[Ljava/lang/String;");
  h.m_stop = env->GetStaticMethodID(h.cls, "stop", "()V");
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (!h.f_enabled || !h.m_setTags || !h.m_drainWanted || !h.m_stop) {
    Logger::error("[NameTags] NametagHook members missing (restart the game to update it)");
    env->DeleteGlobalRef(h.cls);
    return;
  }
  s_hooks.push_back(h);
  s_pushedValid = false;
  s_lastBuild = 0;
  Logger::info("[NameTags] hook ready (%zu loader(s))", s_hooks.size());
}

bool isAttached() { return !s_hooks.empty(); }

void tick() {
  if (s_hooks.empty() || !lc) return;
  JNIEnv *env = lc->getEnv();
  if (!env) return;

  const bool on = Config::isNameTagsEnabled() && OVson::isInHypixelGame() && !OVson::isInPreGameLobby();
  if (!s_pushedValid || on != s_pushedEnabled) {
    if (on) refresh(env);
    pushEnabled(env, on);
    s_pushedEnabled = on;
    s_pushedValid = true;
    s_lastBuild = GetTickCount64();
    return;
  }
  if (!on) return;
  const ULONGLONG now = GetTickCount64();
  if (now - s_lastBuild < kBuildMs) return;
  s_lastBuild = now;
  refresh(env);
}

void shutdown() {
  if (s_hooks.empty()) return;
  JNIEnv *env = lc ? lc->getEnvForCleanup() : nullptr;
  if (env) {
    for (const Hook &h : s_hooks) {
      env->SetStaticBooleanField(h.cls, h.f_enabled, JNI_FALSE);
      env->CallStaticVoidMethod(h.cls, h.m_stop);
      if (env->ExceptionCheck()) env->ExceptionClear();
      env->DeleteGlobalRef(h.cls);
    }
  }
  s_hooks.clear();
  s_loggedStatus.clear();
  s_pushedValid = false;
}

}  // namespace NameTagRenderer
}  // namespace OVson
