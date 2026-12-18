#define WIN32_LEAN_AND_MEAN
#include "TabNames.h"

#include "../Java.h"
#include "../Utils/Logger.h"
#include "StatsTracker.h"

#include <atomic>
#include <cctype>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace OVson::TabNames {

namespace {

struct Replaced {
  jobject info = nullptr;    // the NetworkPlayerInfo
  jobject ours = nullptr;    // what OVson put in displayName
  jobject server = nullptr;  // what was there before (may be null)
};

std::mutex s_mutex;
std::vector<Replaced> s_replaced;
std::atomic<bool> s_shown{false};
std::atomic<bool> s_any{false};

jmethodID s_get = nullptr;
jmethodID s_set = nullptr;

void clearException(JNIEnv *env) {
  if (env->ExceptionCheck()) env->ExceptionClear();
}

bool resolve() {
  if (s_get && s_set) return true;
  jclass cls = lc ? lc->GetClass("net.minecraft.client.network.NetworkPlayerInfo") : nullptr;
  if (!cls) return false;
  s_get = lc->GetMethodID(cls, "getDisplayName", "()Lnet/minecraft/util/IChatComponent;",
                          "func_178854_k", "k", "()Leu;");
  s_set = lc->GetMethodID(cls, "setDisplayName", "(Lnet/minecraft/util/IChatComponent;)V",
                          "func_178859_a", "a", "(Leu;)V");
  return s_get && s_set;
}

jobject current(JNIEnv *env, jobject info) {
  jobject c = env->CallObjectMethod(info, s_get);
  clearException(env);
  return c;
}

Replaced *find(JNIEnv *env, jobject info) {
  for (Replaced &r : s_replaced) {
    if (env->IsSameObject(r.info, info)) return &r;
  }
  return nullptr;
}

}  // namespace

void setShown(bool shown) { s_shown.store(shown); }
bool isShown() { return s_shown.load(); }

void show(JNIEnv *env, jobject info, jobject component) {
  if (!env || !info || !component) return;
  std::lock_guard<std::mutex> lock(s_mutex);
  if (!resolve()) return;

  jobject now = current(env, info);
  Replaced *r = find(env, info);
  if (!r) {
    s_replaced.push_back({env->NewGlobalRef(info), nullptr, now ? env->NewGlobalRef(now) : nullptr});
    r = &s_replaced.back();
    s_any.store(true);
  } else if (!env->IsSameObject(now, r->ours)) {
    if (r->server) env->DeleteGlobalRef(r->server);
    r->server = now ? env->NewGlobalRef(now) : nullptr;
  }
  if (now) env->DeleteLocalRef(now);

  if (r->ours) env->DeleteGlobalRef(r->ours);
  r->ours = env->NewGlobalRef(component);
  env->CallVoidMethod(info, s_set, component);
  clearException(env);
}

void restoreAll(JNIEnv *env) {
  if (!env || !s_any.load()) return;
  std::lock_guard<std::mutex> lock(s_mutex);
  for (Replaced &r : s_replaced) {
    jobject now = current(env, r.info);
    if (env->IsSameObject(now, r.ours)) {
      env->CallVoidMethod(r.info, s_set, r.server);
      clearException(env);
    }
    if (now) env->DeleteLocalRef(now);
    env->DeleteGlobalRef(r.info);
    if (r.ours) env->DeleteGlobalRef(r.ours);
    if (r.server) env->DeleteGlobalRef(r.server);
  }
  s_replaced.clear();
  s_any.store(false);
}

jobject serverDisplayName(JNIEnv *env, jobject info) {
  if (!env || !info) return nullptr;
  std::lock_guard<std::mutex> lock(s_mutex);
  if (!resolve()) return nullptr;
  jobject now = current(env, info);
  Replaced *r = find(env, info);
  if (!r || !env->IsSameObject(now, r->ours)) return now;
  if (now) env->DeleteLocalRef(now);
  return r->server ? env->NewLocalRef(r->server) : nullptr;
}


namespace {

std::mutex s_namesMutex;
std::unordered_map<std::string, std::string> s_fullNames;

std::string callString(JNIEnv *env, jobject obj, jmethodID m) {
  if (!obj || !m) return "";
  jstring js = (jstring)env->CallObjectMethod(obj, m);
  clearException(env);
  if (!js) return "";
  std::string out;
  if (const char *c = env->GetStringUTFChars(js, nullptr)) {
    out = c;
    env->ReleaseStringUTFChars(js, c);
  }
  env->DeleteLocalRef(js);
  return out;
}

std::string tabText(JNIEnv *env, jobject info, const std::string &name) {
  jclass compCls = lc->GetClass("net.minecraft.util.IChatComponent");
  jclass npiCls = lc->GetClass("net.minecraft.client.network.NetworkPlayerInfo");
  jclass teamCls = lc->GetClass("net.minecraft.scoreboard.ScorePlayerTeam");
  if (jobject comp = serverDisplayName(env, info)) {
    std::string text =
        callString(env, comp, compCls ? lc->GetMethodID(compCls, "getFormattedText", "()Ljava/lang/String;",
                                                        "func_150254_d", "d", "()Ljava/lang/String;")
                                      : nullptr);
    env->DeleteLocalRef(comp);
    return text;
  }
  if (!npiCls || !teamCls) return "";
  jmethodID getTeam = lc->GetMethodID(npiCls, "getPlayerTeam", "()Lnet/minecraft/scoreboard/ScorePlayerTeam;",
                                      "func_178850_i", "i", "()Laul;");
  jobject team = getTeam ? env->CallObjectMethod(info, getTeam) : nullptr;
  clearException(env);
  if (!team) return "";
  std::string text = callString(env, team, lc->GetMethodID(teamCls, "getColorPrefix", "()Ljava/lang/String;",
                                                           "func_96668_e", "e", "()Ljava/lang/String;")) +
                     name +
                     callString(env, team, lc->GetMethodID(teamCls, "getColorSuffix", "()Ljava/lang/String;",
                                                           "func_96663_f", "f", "()Ljava/lang/String;"));
  env->DeleteLocalRef(team);
  return text;
}

bool isNameChar(char c) { return isalnum((unsigned char)c) || c == '_'; }

void splitColors(const std::string &text, std::string &plain, std::string &colors) {
  char color = 0;
  for (size_t i = 0; i < text.size(); ++i) {
    if ((unsigned char)text[i] == 0xC2 && i + 2 < text.size() && (unsigned char)text[i + 1] == 0xA7) {
      const char code = (char)tolower((unsigned char)text[i + 2]);
      if (isxdigit((unsigned char)code)) color = code;
      i += 2;
      continue;
    }
    plain += text[i];
    colors += color;
  }
}

std::string wholeName(const std::string &plain, const std::string &colors, const std::string &name) {
  for (size_t at = plain.find(name); at != std::string::npos; at = plain.find(name, at + 1)) {
    if (at > 0 && isNameChar(plain[at - 1])) continue;
    size_t end = at + name.size();
    while (end < plain.size() && end - at < 16 && isNameChar(plain[end]) && colors[end] == colors[at]) ++end;
    return plain.substr(at, end - at);
  }
  return name;
}

}  // namespace

bool replayName(JNIEnv *env, jobject info, std::string &name) {
  if (!env || !info || name.empty() || !lc || !OVson::isInReplay()) return true;
  const std::string text = tabText(env, info, name);
  std::string plain, colors;
  splitColors(text, plain, colors);
  if (plain.find("[Viewer]") != std::string::npos) return false;

  if (name.size() < 12) return true;
  const std::string full = wholeName(plain, colors, name);
  if (full == name) return true;
  {
    std::lock_guard<std::mutex> lock(s_namesMutex);
    std::string &known = s_fullNames[name];
    if (known != full) {
      known = full;
      Logger::info("[Replay] name %s is %s (tab: %s)", name.c_str(), full.c_str(), text.c_str());
    }
  }
  name = full;
  return true;
}

std::string fullName(const std::string &name) {
  if (!OVson::isInReplay()) return name;
  std::string plain, colors;
  splitColors(name, plain, colors);
  std::lock_guard<std::mutex> lock(s_namesMutex);
  auto it = s_fullNames.find(plain);
  return it != s_fullNames.end() ? it->second : name;
}

std::string profileName(const std::string &name) {
  std::lock_guard<std::mutex> lock(s_namesMutex);
  for (const auto &kv : s_fullNames)
    if (kv.second == name) return kv.first;
  return name;
}

void clearReplayNames() {
  std::lock_guard<std::mutex> lock(s_namesMutex);
  s_fullNames.clear();
}

}  // namespace OVson::TabNames
