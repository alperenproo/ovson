#include "EventDispatcher.h"
#include "../Java.h"
#include "../Utils/Logger.h"
#include "PluginLoader.h"
#include <windows.h>
#include <atomic>

namespace {

std::atomic<bool> s_active{false};

struct EventClass {
  jclass cls = nullptr;
  jmethodID ctor = nullptr;
  jmethodID isCancelled = nullptr;
};

EventClass s_chatReceived, s_key, s_keyPress, s_mouse, s_anticheat;
jmethodID s_chatModified = nullptr, s_chatJson = nullptr;
jclass s_runtimeCls = nullptr;
jmethodID s_runtimeFrame = nullptr;
jmethodID s_runtimeShutdown = nullptr;

void load(JNIEnv *env, const char *name, const char *ctorSig, EventClass &out, bool cancellable) {
  jclass local = PluginLoader::loadAPIClass(env, name);
  if (!local) {
    Logger::error("[EventDispatcher] event class missing: %s", name);
    return;
  }
  out.cls = (jclass)env->NewGlobalRef(local);
  env->DeleteLocalRef(local);
  out.ctor = env->GetMethodID(out.cls, "<init>", ctorSig);
  if (!out.ctor) {
    if (env->ExceptionCheck()) env->ExceptionClear();
    Logger::error("[EventDispatcher] constructor %s%s missing", name, ctorSig);
  }
  if (cancellable) {
    out.isCancelled = env->GetMethodID(out.cls, "isCancelled", "()Z");
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
}

void release(JNIEnv *env, EventClass &e) {
  if (e.cls) env->DeleteGlobalRef(e.cls);
  e = EventClass{};
}

JNIEnv *ready(const EventClass &e) {
  if (!s_active.load() || g_cleaningUp || !e.cls || !e.ctor) return nullptr;
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (env && env->ExceptionCheck()) env->ExceptionClear();
  return env;
}

bool postAndCheck(JNIEnv *env, const EventClass &e, jobject event) {
  if (!event) {
    if (env->ExceptionCheck()) env->ExceptionClear();
    return false;
  }
  PluginLoader::postEvent(event);
  bool cancelled = false;
  if (e.isCancelled) {
    cancelled = env->CallBooleanMethod(event, e.isCancelled) == JNI_TRUE;
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
  env->DeleteLocalRef(event);
  return cancelled;
}

}  // namespace

namespace EventDispatcher {

void initialize() {
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (!env) return;
  load(env, "net.ovson.api.event.ChatReceivedEvent", "(Ljava/lang/String;Ljava/lang/String;)V", s_chatReceived, true);
  if (s_chatReceived.cls) {
    s_chatModified = env->GetMethodID(s_chatReceived.cls, "isModified", "()Z");
    s_chatJson = env->GetMethodID(s_chatReceived.cls, "getJson", "()Ljava/lang/String;");
    if (env->ExceptionCheck()) env->ExceptionClear();
  }
  load(env, "net.ovson.api.event.input.KeyEvent", "(Ljava/lang/String;IZZ)V", s_key, false);
  load(env, "net.ovson.api.event.input.KeyPressEvent", "(CI)V", s_keyPress, true);
  load(env, "net.ovson.api.event.input.MouseEvent", "(IZIII)V", s_mouse, true);
  load(env, "net.ovson.api.event.player.AnticheatFlagEvent", "(Ljava/lang/String;)V", s_anticheat, false);

  jclass rt = PluginLoader::loadAPIClass(env, "net.ovson.api.internal.ApiRuntime");
  if (rt) {
    s_runtimeCls = (jclass)env->NewGlobalRef(rt);
    env->DeleteLocalRef(rt);
    s_runtimeFrame = env->GetStaticMethodID(s_runtimeCls, "onFrame", "()V");
    s_runtimeShutdown = env->GetStaticMethodID(s_runtimeCls, "shutdown", "()V");
    if (env->ExceptionCheck()) env->ExceptionClear();
  } else {
    Logger::error("[EventDispatcher] ApiRuntime missing - tick/render/world events will not fire");
  }
  s_active.store(true);
}

void shutdown() {
  if (!s_active.exchange(false)) return;
  Sleep(50);
  JNIEnv *env = lc ? lc->getEnvForCleanup() : nullptr;
  if (!env) return;
  if (s_runtimeCls && s_runtimeShutdown) {
    env->CallStaticVoidMethod(s_runtimeCls, s_runtimeShutdown);
    if (env->ExceptionCheck()) env->ExceptionClear();
    Sleep(100);
  }
  release(env, s_chatReceived);
  s_chatModified = s_chatJson = nullptr;
  release(env, s_key);
  release(env, s_keyPress);
  release(env, s_mouse);
  release(env, s_anticheat);
  if (s_runtimeCls) env->DeleteGlobalRef(s_runtimeCls);
  s_runtimeCls = nullptr;
  s_runtimeFrame = s_runtimeShutdown = nullptr;
  if (env->ExceptionCheck()) env->ExceptionClear();
}

void runFrame() {
  try {
    if (!s_active.load() || g_cleaningUp || !s_runtimeCls || !s_runtimeFrame) return;
    if (!PluginLoader::hasPlugins()) return;
    JNIEnv *env = lc ? lc->getEnv() : nullptr;
    if (!env) return;
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->CallStaticVoidMethod(s_runtimeCls, s_runtimeFrame);
    if (env->ExceptionCheck()) {
      env->ExceptionDescribe();
      env->ExceptionClear();
    }
  } catch (...) {
  }
}

bool postChatReceivedEvent(const std::string &message, std::string &json) {
  try {
    JNIEnv *env = ready(s_chatReceived);
    if (!env || !PluginLoader::hasPlugins()) return false;
    jstring jMsg = env->NewStringUTF(message.c_str());
    jstring jJson = jMsg ? env->NewStringUTF(json.c_str()) : nullptr;
    if (!jJson) {
      if (env->ExceptionCheck()) env->ExceptionClear();
      if (jMsg) env->DeleteLocalRef(jMsg);
      return false;
    }
    jobject event = env->NewObject(s_chatReceived.cls, s_chatReceived.ctor, jMsg, jJson);
    jobject keep = event ? env->NewLocalRef(event) : nullptr;
    const bool cancelled = postAndCheck(env, s_chatReceived, event);
    if (keep && !cancelled && s_chatModified && s_chatJson && env->CallBooleanMethod(keep, s_chatModified)) {
      jstring changed = (jstring)env->CallObjectMethod(keep, s_chatJson);
      const char *chars = changed ? env->GetStringUTFChars(changed, nullptr) : nullptr;
      if (chars) {
        json.assign(chars);
        env->ReleaseStringUTFChars(changed, chars);
      }
      if (changed) env->DeleteLocalRef(changed);
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (keep) env->DeleteLocalRef(keep);
    env->DeleteLocalRef(jJson);
    env->DeleteLocalRef(jMsg);
    return cancelled;
  } catch (...) {
    return false;
  }
}

void postKeyEvent(const std::string &name, int code, bool pressed, bool inGui) {
  try {
    JNIEnv *env = ready(s_key);
    if (!env || !PluginLoader::hasPlugins()) return;
    jstring jName = Lunar::createSafeJString(env, name);
    if (!jName) return;
    jobject event = env->NewObject(s_key.cls, s_key.ctor, jName, (jint)code, (jboolean)pressed, (jboolean)inGui);
    postAndCheck(env, s_key, event);
    env->DeleteLocalRef(jName);
  } catch (...) {
  }
}

bool postKeyPressEvent(wchar_t character, int keyCode) {
  try {
    JNIEnv *env = ready(s_keyPress);
    if (!env || !PluginLoader::hasPlugins()) return false;
    jobject event = env->NewObject(s_keyPress.cls, s_keyPress.ctor, (jchar)character, (jint)keyCode);
    return postAndCheck(env, s_keyPress, event);
  } catch (...) {
    return false;
  }
}

bool postMouseEvent(int button, bool pressed, int x, int y, int scroll) {
  try {
    JNIEnv *env = ready(s_mouse);
    if (!env || !PluginLoader::hasPlugins()) return false;
    jobject event = env->NewObject(s_mouse.cls, s_mouse.ctor, (jint)button, (jboolean)pressed, (jint)x, (jint)y,
                                   (jint)scroll);
    return postAndCheck(env, s_mouse, event);
  } catch (...) {
    return false;
  }
}

void postAnticheatFlagEvent(const std::string &playerName) {
  try {
    JNIEnv *env = ready(s_anticheat);
    if (!env || !PluginLoader::hasPlugins()) return;
    jstring jName = Lunar::createSafeJString(env, playerName);
    if (!jName) return;
    jobject event = env->NewObject(s_anticheat.cls, s_anticheat.ctor, jName);
    postAndCheck(env, s_anticheat, event);
    env->DeleteLocalRef(jName);
  } catch (...) {
  }
}

}  // namespace EventDispatcher
