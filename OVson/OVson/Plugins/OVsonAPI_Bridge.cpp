#include "OVsonAPI_Bridge.h"
#include "PluginLoader.h"
#include "../Config/Config.h"
#include "../Logic/StatsTracker.h"
#include "../Render/StatsOverlay.h"
#include "../Services/Hypixel.h"
#include <algorithm>
#include <cctype>
#include <string>

namespace {

std::string toStd(JNIEnv *env, jstring s) {
  if (!s) return std::string();
  const char *c = env->GetStringUTFChars(s, nullptr);
  std::string out = c ? c : "";
  if (c) env->ReleaseStringUTFChars(s, c);
  return out;
}

std::string key(const std::string &name) {
  std::string k;
  for (char c : name)
    if (std::isalnum((unsigned char)c)) k += (char)std::tolower((unsigned char)c);
  return k;
}

struct Module {
  const char *name;
  bool (*get)();
  void (*set)(bool);
};

const Module kModules[] = {
    {"StatsOverlay", Config::isOvEnabled, [](bool b) { StatsOverlay::setEnabled(b); }},
    {"Notifications", Config::isNotificationsEnabled, Config::setNotificationsEnabled},
    {"TechOverlay", Config::isTechEnabled, Config::setTechEnabled},
    {"TeamHitboxes", Config::isTeamColoredHitboxesEnabled, Config::setTeamColoredHitboxesEnabled},
    {"MotionBlur", Config::isMotionBlurEnabled, Config::setMotionBlurEnabled},
    {"NameTags", Config::isNameTagsEnabled, Config::setNameTagsEnabled},
    {"BetterTab", Config::isTabEnabled, Config::setTabEnabled},
    {"NowPlaying", Config::isMediaOverlayEnabled, Config::setMediaOverlayEnabled},
    {"Tags", Config::isTagsEnabled, Config::setTagsEnabled},
    {"ChatStats", Config::isChatStatsEnabled, Config::setChatStatsEnabled},
    {"ChatBypasser", Config::isChatBypasserEnabled, Config::setChatBypasserEnabled},
    {"AutoGG", Config::isAutoGGEnabled, Config::setAutoGGEnabled},
    {"Commands", Config::isCommandsEnabled, Config::setCommandsEnabled},
    {"KeylessMode", Config::isKeylessModeEnabled, Config::setKeylessModeEnabled},
    {"Anticheat", Config::isAnticheatEnabled, Config::setAnticheatEnabled},
    {"IRC", Config::isIrcEnabled, Config::setIrcEnabled},
    {"OriginalCapes", Config::isMojangCapeEnabled, Config::setMojangCapeEnabled},
    {"NumberDenicker", Config::isNumberDenickerEnabled, Config::setNumberDenickerEnabled},
    {"NickHelper", Config::isNickRollEnabled, Config::setNickRollEnabled},
    {"BlockHitSound", Config::isBlockHitSoundEnabled, Config::setBlockHitSoundEnabled},
    {"BowDistance", Config::isBowDistanceEnabled, Config::setBowDistanceEnabled},
    {"PreventBowDrop", Config::isPreventBowDropEnabled, Config::setPreventBowDropEnabled},
    {"RawMouseFix", Config::isRawMouseFixEnabled, Config::setRawMouseFixEnabled},
    {"MuteOwnSteps", Config::isMuteOwnStepsEnabled, Config::setMuteOwnStepsEnabled},
    {"DiscordRPC", Config::isDiscordRpcEnabled, Config::setDiscordRpcEnabled},
    {"Urchin", Config::isUrchinEnabled, Config::setUrchinEnabled},
    {"Seraph", Config::isSeraphEnabled, Config::setSeraphEnabled},
    {"TeamReport", Config::isTeamReportEnabled, Config::setTeamReportEnabled},
    {"LobbyMentionStats", Config::isLobbyMentionStatsEnabled, Config::setLobbyMentionStatsEnabled},
    {"UninjectKey", Config::isUninjectKeyEnabled, Config::setUninjectKeyEnabled},
};

const Module *find(const std::string &name) {
  const std::string k = key(name);
  for (const Module &m : kModules)
    if (key(m.name) == k) return &m;
  return nullptr;
}

jboolean JNICALL isModuleEnabled(JNIEnv *env, jclass, jstring name) {
  const Module *m = find(toStd(env, name));
  return m && m->get() ? JNI_TRUE : JNI_FALSE;
}

void JNICALL setModuleEnabled(JNIEnv *env, jclass, jstring name, jboolean enabled) {
  const Module *m = find(toStd(env, name));
  if (m && m->get() != (enabled == JNI_TRUE)) m->set(enabled == JNI_TRUE);
}

jobjectArray JNICALL getModuleNames(JNIEnv *env, jclass) {
  const int n = (int)(sizeof(kModules) / sizeof(kModules[0]));
  jclass strCls = env->FindClass("java/lang/String");
  jobjectArray arr = env->NewObjectArray(n, strCls, nullptr);
  for (int i = 0; arr && i < n; ++i) {
    jstring s = env->NewStringUTF(kModules[i].name);
    env->SetObjectArrayElement(arr, i, s);
    env->DeleteLocalRef(s);
  }
  env->DeleteLocalRef(strCls);
  return arr;
}

jobject JNICALL getPlayerStats(JNIEnv *env, jclass, jstring jname) {
  const std::string name = toStd(env, jname);
  if (name.empty()) return nullptr;
  Hypixel::PlayerStats st;
  bool found = false;
  {
    std::lock_guard<std::recursive_mutex> lock(OVson::g_statsMutex);
    auto it = OVson::g_playerStatsMap.find(name);
    if (it == OVson::g_playerStatsMap.end()) {
      std::string lower = name;
      std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return (char)std::tolower(c); });
      for (auto &kv : OVson::g_playerStatsMap) {
        std::string k = kv.first;
        std::transform(k.begin(), k.end(), k.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        if (k == lower) {
          it = OVson::g_playerStatsMap.find(kv.first);
          break;
        }
      }
    }
    if (it != OVson::g_playerStatsMap.end()) {
      st = it->second;  // copy under the lock
      found = true;
    }
  }
  if (!found) return nullptr;

  jclass cls = PluginLoader::loadAPIClass(env, "net.ovson.api.player.PlayerStats");
  if (!cls) return nullptr;
  jmethodID ctor = env->GetMethodID(cls, "<init>",
                                    "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ILjava/lang/String;"
                                    "IIIIIILjava/lang/String;Z)V");
  jobject obj = nullptr;
  if (ctor) {
    jstring jn = env->NewStringUTF(name.c_str());
    jstring ju = env->NewStringUTF(st.uuid.c_str());
    jstring jr = env->NewStringUTF(st.rank.c_str());
    jstring jt = env->NewStringUTF(st.teamColor.c_str());
    jstring jtags = env->NewStringUTF(st.tagsDisplay.c_str());
    obj = env->NewObject(cls, ctor, jn, ju, jr, (jint)st.networkLevel, jt, (jint)st.bedwarsStar,
                         (jint)st.bedwarsFinalKills, (jint)st.bedwarsFinalDeaths, (jint)st.bedwarsWins,
                         (jint)st.bedwarsLosses, (jint)st.winstreak, jtags, (jboolean)st.isNicked);
    env->DeleteLocalRef(jn);
    env->DeleteLocalRef(ju);
    env->DeleteLocalRef(jr);
    env->DeleteLocalRef(jt);
    env->DeleteLocalRef(jtags);
  }
  if (env->ExceptionCheck()) env->ExceptionClear();
  env->DeleteLocalRef(cls);
  return obj;
}

}  // namespace

namespace OVsonAPIBridge {
void registerNatives(JNIEnv *env, jclass cls) {
  static JNINativeMethod methods[] = {
      {(char *)"isModuleEnabled", (char *)"(Ljava/lang/String;)Z", (void *)isModuleEnabled},
      {(char *)"setModuleEnabled", (char *)"(Ljava/lang/String;Z)V", (void *)setModuleEnabled},
      {(char *)"getModuleNames", (char *)"()[Ljava/lang/String;", (void *)getModuleNames},
      {(char *)"getPlayerStats", (char *)"(Ljava/lang/String;)Lnet/ovson/api/player/PlayerStats;",
       (void *)getPlayerStats},
  };
  PluginLoader::registerNativesSafe(env, cls, methods, (int)(sizeof(methods) / sizeof(methods[0])), "OVsonAPI");
}
}  // namespace OVsonAPIBridge
