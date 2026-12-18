#include "FpsBoost.h"

#include "../Config/Config.h"
#include "../Java.h"
#include "../Utils/Logger.h"
#include "../Utils/Perf.h"

#include <Windows.h>
#include <string>

namespace FpsBoost {
namespace {

jclass s_cls = nullptr;
jfieldID f_enabled, f_entityCull, f_entityDistance, f_tileCull, f_tileDistance;
jfieldID f_occlusion, f_occlusionPlayers;
jfieldID f_entitiesChecked, f_entitiesCulled, f_tilesChecked, f_tilesCulled, f_status;
jfieldID f_hookNs, f_workerPasses, f_workerNs, f_workerComputed, f_workerReused, f_workerRays;
jmethodID m_stop, m_markRenderThread, m_profReport;
bool s_renderThreadMarked = false;

struct Settings {
  bool enabled = false, entityCull = false, tileCull = false, occlusion = false,
       occlusionPlayers = false;
  float entityDistance = 0, tileDistance = 0;
  bool operator==(const Settings &) const = default;
};
Settings s_pushed;
bool s_pushedValid = false;
ULONGLONG s_windowStart = 0;
unsigned long long s_frames = 0;  // frames in the current window

constexpr ULONGLONG kWindowMs = 30000;

Settings current() {
  Settings s;
  s.enabled = Config::isFpsBoostEnabled();
  s.entityCull = Config::isFpsBoostEntityCull();
  s.entityDistance = Config::getFpsBoostEntityDistance();
  s.tileCull = Config::isFpsBoostTileCull();
  s.tileDistance = Config::getFpsBoostTileDistance();
  s.occlusion = Config::isFpsBoostOcclusion();
  s.occlusionPlayers = Config::isFpsBoostOcclusionPlayers();
  return s;
}

std::string javaString(JNIEnv *env, jstring js) {
  std::string out;
  if (!js) return out;
  const char *utf = env->GetStringUTFChars(js, nullptr);
  if (utf) {
    out = utf;
    env->ReleaseStringUTFChars(js, utf);
  }
  env->DeleteLocalRef(js);
  return out;
}

std::string readStatus(JNIEnv *env) {
  if (!f_status) return "?";
  std::string out = javaString(env, (jstring)env->GetStaticObjectField(s_cls, f_status));
  if (env->ExceptionCheck()) env->ExceptionClear();
  return out.empty() ? "?" : out;
}

jlong takeLong(JNIEnv *env, jfieldID f) {
  if (!f) return 0;
  const jlong v = env->GetStaticLongField(s_cls, f);
  env->SetStaticLongField(s_cls, f, 0);
  return v;
}

void resetCounters(JNIEnv *env) {
  for (jfieldID f : {f_entitiesChecked, f_entitiesCulled, f_tilesChecked, f_tilesCulled, f_hookNs,
                     f_workerPasses, f_workerNs, f_workerComputed, f_workerReused, f_workerRays})
    takeLong(env, f);
  if (m_profReport) {  // discard the sections measured so far
    jstring js = (jstring)env->CallStaticObjectMethod(s_cls, m_profReport, (jlong)1);
    if (js) env->DeleteLocalRef(js);
  }
  if (env->ExceptionCheck()) env->ExceptionClear();
}

void report(JNIEnv *env, bool enabled, double seconds) {
  const double frames = s_frames ? (double)s_frames : 1.0;
  Logger::info("[FrameBreakdown] %.0fs, %llu frames (%.0f FPS), FPS Boost %s - Minecraft's frame by "
               "profiler section (nested: a section includes its children):",
               seconds, s_frames, s_frames / (seconds > 0 ? seconds : 1.0), enabled ? "ON" : "OFF");
  if (m_profReport) {
    std::string text = javaString(
        env, (jstring)env->CallStaticObjectMethod(s_cls, m_profReport, (jlong)s_frames));
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
      text = "(report failed)";
    }
    size_t start = 0;
    while (start < text.size()) {
      size_t end = text.find('\n', start);
      if (end == std::string::npos) end = text.size();
      std::string line = text.substr(start, end - start);
      if (!line.empty() && line.back() == '\r') line.pop_back();
      if (!line.empty()) Logger::info("[FrameBreakdown]   %s", line.c_str());
      start = end + 1;
    }
  }

  const jlong ec = takeLong(env, f_entitiesChecked), ex = takeLong(env, f_entitiesCulled);
  const jlong tc = takeLong(env, f_tilesChecked), tx = takeLong(env, f_tilesCulled);
  const jlong hookNs = takeLong(env, f_hookNs);
  const jlong passes = takeLong(env, f_workerPasses), workerNs = takeLong(env, f_workerNs);
  const jlong computed = takeLong(env, f_workerComputed), reused = takeLong(env, f_workerReused);
  const jlong rays = takeLong(env, f_workerRays);
  if (!enabled) return;
  Logger::info("[FpsBoost] %.0fs: entities culled %lld of %lld draws (%.0f%%), tile entities %lld of %lld "
               "(%.0f%%); hook %s",
               seconds, (long long)ex, (long long)ec, ec ? 100.0 * ex / ec : 0.0, (long long)tx,
               (long long)tc, tc ? 100.0 * tx / tc : 0.0, readStatus(env).c_str());
  Logger::info("[FpsBoost]   cost on the render thread: %.3f ms/frame; occlusion worker: %lld passes, "
               "busy %.0f%% of a core, %.2f ms/pass, boxes %lld computed / %lld reused, %lld rays",
               hookNs / 1e6 / frames, (long long)passes,
               seconds > 0 ? workerNs / 1e9 / seconds * 100.0 : 0.0,
               passes ? workerNs / 1e6 / passes : 0.0, (long long)computed, (long long)reused,
               (long long)rays);
}

}  // namespace

void attach(JNIEnv *env, jclass cullHookClass) {
  if (!env || !cullHookClass || s_cls) return;
  s_cls = (jclass)env->NewGlobalRef(cullHookClass);
  f_enabled = Remap::staticFieldID(env, s_cls, "enabled", "Z");
  f_entityCull = env->GetStaticFieldID(s_cls, "entityCull", "Z");
  f_entityDistance = env->GetStaticFieldID(s_cls, "entityDistance", "D");
  f_tileCull = env->GetStaticFieldID(s_cls, "tileCull", "Z");
  f_tileDistance = env->GetStaticFieldID(s_cls, "tileDistance", "D");
  f_occlusion = env->GetStaticFieldID(s_cls, "occlusion", "Z");
  f_occlusionPlayers = env->GetStaticFieldID(s_cls, "occlusionPlayers", "Z");
  f_entitiesChecked = env->GetStaticFieldID(s_cls, "entitiesChecked", "J");
  f_entitiesCulled = env->GetStaticFieldID(s_cls, "entitiesCulled", "J");
  f_tilesChecked = env->GetStaticFieldID(s_cls, "tilesChecked", "J");
  f_tilesCulled = env->GetStaticFieldID(s_cls, "tilesCulled", "J");
  f_status = Remap::staticFieldID(env, s_cls, "status", "Ljava/lang/String;");
  m_stop = env->GetStaticMethodID(s_cls, "stop", "()V");
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (!f_enabled || !f_entityCull || !f_entityDistance || !f_tileCull || !f_tileDistance ||
      !f_occlusion || !f_occlusionPlayers || !f_entitiesChecked || !f_entitiesCulled ||
      !f_tilesChecked || !f_tilesCulled) {
    Logger::error("[FpsBoost] CullHook fields missing; FPS Boost unavailable");
    env->DeleteGlobalRef(s_cls);
    s_cls = nullptr;
    return;
  }
  auto optField = [&](const char *name) {
    jfieldID f = Remap::staticFieldID(env, s_cls, name, "J");
    if (env->ExceptionCheck()) env->ExceptionClear();
    return f;
  };
  f_hookNs = optField("hookNs");
  f_workerPasses = optField("workerPasses");
  f_workerNs = optField("workerNs");
  f_workerComputed = optField("workerComputed");
  f_workerReused = optField("workerReused");
  f_workerRays = optField("workerRays");
  m_markRenderThread = env->GetStaticMethodID(s_cls, "markRenderThread", "()V");
  if (env->ExceptionCheck()) env->ExceptionClear();
  m_profReport = env->GetStaticMethodID(s_cls, "profReport", "(J)Ljava/lang/String;");
  if (env->ExceptionCheck()) env->ExceptionClear();
  if (!m_profReport || !m_markRenderThread)
    Logger::info("[FpsBoost] this CullHook has no frame breakdown (restart the game to update it)");
  s_pushedValid = false;
  s_renderThreadMarked = false;
  Logger::info("[FpsBoost] ready");
}

void tick() {
  if (!s_cls || !lc) return;
  JNIEnv *env = lc->getEnv();
  if (!env) return;

  // profiler sections are recorded on this (the render) thread only
  if (!s_renderThreadMarked && m_markRenderThread) {
    env->CallStaticVoidMethod(s_cls, m_markRenderThread);
    if (env->ExceptionCheck()) env->ExceptionClear();
    s_renderThreadMarked = true;
  }

  const Settings now = current();
  if (!s_pushedValid || !(now == s_pushed)) {
    env->SetStaticBooleanField(s_cls, f_entityCull, now.entityCull);
    env->SetStaticDoubleField(s_cls, f_entityDistance, now.entityDistance);
    env->SetStaticBooleanField(s_cls, f_tileCull, now.tileCull);
    env->SetStaticDoubleField(s_cls, f_tileDistance, now.tileDistance);
    env->SetStaticBooleanField(s_cls, f_occlusion, now.occlusion);
    env->SetStaticBooleanField(s_cls, f_occlusionPlayers, now.occlusionPlayers);
    env->SetStaticBooleanField(s_cls, f_enabled, now.enabled);  // last: settings first
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (!s_pushedValid || now.enabled != s_pushed.enabled) {
      Logger::info("[FpsBoost] %s", now.enabled ? "enabled" : "disabled");
      // measure the on and off states in separate windows
      if (s_pushedValid) Perf::restartWindow(now.enabled ? "FPS Boost on" : "FPS Boost off");
    }
    s_pushed = now;
    s_pushedValid = true;
    s_windowStart = 0;  // fresh stats window
  }

  const ULONGLONG t = GetTickCount64();
  if (s_windowStart == 0) {
    s_windowStart = t;
    s_frames = 0;
    resetCounters(env);
    return;
  }
  s_frames++;
  if (t - s_windowStart < kWindowMs) return;
  report(env, now.enabled, (t - s_windowStart) / 1000.0);
  s_windowStart = t;
  s_frames = 0;
}

void shutdown() {
  if (!s_cls) return;
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (env) {
    env->SetStaticBooleanField(s_cls, f_enabled, JNI_FALSE);
    if (m_stop) env->CallStaticVoidMethod(s_cls, m_stop);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteGlobalRef(s_cls);
  }
  s_cls = nullptr;
  s_pushedValid = false;
}

}  // namespace FpsBoost
