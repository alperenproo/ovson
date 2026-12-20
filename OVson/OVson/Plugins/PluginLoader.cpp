#include "PluginLoader.h"
#include "../Java.h"
#include "../Utils/Logger.h"
#include "../JavaHook/JavaHook.h"
#include "../Chat/ChatAPI_Bridge.h"
#include "../ClickGUI/ClickGUI_Bridge.h"
#include "OVsonAPI_Bridge.h"
#include "RenderAPI_Bridge.h"
#include "GL_Bridge.h"
#include "EventDispatcher.h"
#include "WorldAPI_Bridge.h"
#include "ScoreboardAPI_Bridge.h"
#include "StatsAPI_Bridge.h"
#include "AdvancedAPI_Bridge.h"
#include "ApiClassLoader_bytes.h"
#include "../resource.h"
#include <windows.h>
#include <shlobj.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <vector>

EXTERN_C IMAGE_DOS_HEADER __ImageBase;

namespace fs = std::filesystem;

namespace PluginLoader {

static jobject s_eventBusObj = nullptr;
static jmethodID s_postEventMethod = nullptr;
static jobject s_classLoaderRef = nullptr;
static std::atomic<bool> s_hasPlugins{false};

static const char *const kNativeClasses[] = {
    "net.ovson.api.chat.ChatAPI",
    "net.ovson.api.clickgui.ClickGUI",
    "net.ovson.api.OVsonAPI",
    "net.ovson.api.internal.NativeRender",
    "net.ovson.api.render.gl.GL",
    "net.ovson.api.world.WorldAPI",
    "net.ovson.api.world.ScoreboardAPI",
    "net.ovson.api.player.StatsAPI",
    "net.ovson.api.player.AnticheatAPI",
    "net.ovson.api.ui.NotificationAPI",
    "net.ovson.api.media.AudioAPI",
    "net.ovson.api.command.CommandAPI",
    "net.ovson.api.hooks.HookNatives",
};

std::wstring getAppDataDir() {
  wchar_t *localAppData;
  if (SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, NULL, &localAppData) == S_OK) {
    std::wstring path = std::wstring(localAppData) + L"\\OVson";
    CoTaskMemFree(localAppData);
    return path;
  }
  return L"";
}

static void clearException(JNIEnv *env, const char *what) {
  if (!env->ExceptionCheck()) return;
  if (what) {
    Logger::error("[PluginLoader] Java exception: %s", what);
    env->ExceptionDescribe();
  }
  env->ExceptionClear();
}

static jclass loadClassViaLoader(JNIEnv *env, jobject classLoader, const char *dotName) {
  if (!env || !classLoader) return nullptr;
  if (env->ExceptionCheck()) env->ExceptionClear();
  jclass clsLoaderClass = env->GetObjectClass(classLoader);
  jmethodID loadClassMethod =
      env->GetMethodID(clsLoaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
  env->DeleteLocalRef(clsLoaderClass);
  if (!loadClassMethod) {
    env->ExceptionClear();
    return nullptr;
  }
  jstring jName = env->NewStringUTF(dotName);
  jclass result = (jclass)env->CallObjectMethod(classLoader, loadClassMethod, jName);
  env->DeleteLocalRef(jName);
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    return nullptr;
  }
  return result;
}

int registerNativesSafe(JNIEnv *env, jclass cls, const JNINativeMethod *methods, int count,
                        const char *className) {
  if (!env || !cls || !methods) return 0;
  if (env->ExceptionCheck()) env->ExceptionClear();
  int ok = 0;
  for (int i = 0; i < count; ++i) {
    if (env->RegisterNatives(cls, &methods[i], 1) == JNI_OK && !env->ExceptionCheck()) {
      ++ok;
    } else {
      env->ExceptionClear();
      Logger::error("[PluginLoader] %s.%s%s: no matching native in the Java class", className,
                    methods[i].name, methods[i].signature);
    }
  }
  if (ok == count)
    Logger::info("[PluginLoader] %s: %d native(s) bound", className, ok);
  else
    Logger::error("[PluginLoader] %s: %d of %d native(s) bound", className, ok, count);
  return ok;
}


static uint32_t fnv1a(const unsigned char *p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; ++i) {
    h ^= p[i];
    h *= 16777619u;
  }
  return h;
}

static bool fileEquals(const std::wstring &path, const void *data, size_t size) {
  FILE *f = nullptr;
  if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
  std::vector<unsigned char> buf(size + 1);
  const size_t n = fread(buf.data(), 1, size + 1, f);
  fclose(f);
  return n == size && memcmp(buf.data(), data, size) == 0;
}

static bool writeFile(const std::wstring &path, const void *data, size_t size) {
  const std::wstring tmp = path + L".tmp";
  FILE *f = nullptr;
  if (_wfopen_s(&f, tmp.c_str(), L"wb") != 0 || !f) return false;
  const bool ok = fwrite(data, 1, size, f) == size;
  fclose(f);
  if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
    DeleteFileW(tmp.c_str());
    return false;
  }
  return true;
}

static std::wstring extractJar(const std::wstring &appDataDir, int resource, const std::wstring &base) {
  const std::wstring mainPath = appDataDir + L"\\" + base + L".jar";
  HMODULE hMod = (HMODULE)&__ImageBase;
  HRSRC hRes = FindResourceW(hMod, MAKEINTRESOURCEW(resource), MAKEINTRESOURCEW(10));
  HGLOBAL hLoad = hRes ? LoadResource(hMod, hRes) : nullptr;
  const DWORD size = hRes ? SizeofResource(hMod, hRes) : 0;
  const void *data = hLoad ? LockResource(hLoad) : nullptr;
  if (!data || size == 0) {
    Logger::error("[PluginLoader] %ls.jar resource not found in the DLL", base.c_str());
    return fs::exists(mainPath) ? mainPath : L"";
  }
  if (fileEquals(mainPath, data, size)) return mainPath;
  if (writeFile(mainPath, data, size)) {
    Logger::info("[PluginLoader] %ls.jar updated from the DLL (%lu bytes)", base.c_str(), (unsigned long)size);
    return mainPath;
  }
  wchar_t name[64];
  swprintf_s(name, L"\\%ls-%08X.jar", base.c_str(), fnv1a((const unsigned char *)data, size));
  const std::wstring versioned = appDataDir + name;
  if (fileEquals(versioned, data, size) || writeFile(versioned, data, size)) {
    Logger::info("[PluginLoader] %ls.jar is in use, using %ls", base.c_str(), name + 1);
    return versioned;
  }
  Logger::error("[PluginLoader] could not write %ls.jar", base.c_str());
  return fs::exists(mainPath) ? mainPath : L"";
}

std::wstring hooksJar() { return extractJar(getAppDataDir(), IDR_OVSON_HOOKS_JAR, L"OVsonHooks"); }

static jclass apiLoaderClass(JNIEnv *env, jobject mcLoader) {
  jclass cls = env->DefineClass("net/ovson/loader/OVsonApiClassLoader", mcLoader,
                                (const jbyte *)OVsonApiClassLoader_class, (jsize)OVsonApiClassLoader_class_len);
  if (cls) return cls;
  env->ExceptionClear();  // already defined by an earlier injection
  cls = loadClassViaLoader(env, mcLoader, "net.ovson.loader.OVsonApiClassLoader");
  if (!cls) Logger::error("[PluginLoader] child-first loader unavailable, using URLClassLoader");
  return cls;
}


static void registerBridges(JNIEnv *env) {
  struct Entry {
    const char *cls;
    void (*reg)(JNIEnv *, jclass);
  };
  const Entry entries[] = {
      {"net.ovson.api.chat.ChatAPI", ChatAPIBridge::registerNatives},
      {"net.ovson.api.command.CommandAPI", ChatAPIBridge::registerCommandNatives},
      {"net.ovson.api.clickgui.ClickGUI", ClickGUIBridge::registerNatives},
      {"net.ovson.api.OVsonAPI", OVsonAPIBridge::registerNatives},
      {"net.ovson.api.internal.NativeRender", RenderAPIBridge::registerNatives},
      {"net.ovson.api.render.gl.GL", GLBridge::registerNatives},
      {"net.ovson.api.world.WorldAPI", WorldAPIBridge::registerNatives},
      {"net.ovson.api.world.ScoreboardAPI", ScoreboardAPIBridge::registerNatives},
      {"net.ovson.api.player.StatsAPI", StatsAPIBridge::registerNatives},
      {"net.ovson.api.player.AnticheatAPI", StatsAPIBridge::registerAnticheatNatives},
      {"net.ovson.api.ui.NotificationAPI", AdvancedAPIBridge::registerNatives},
      {"net.ovson.api.media.AudioAPI", AdvancedAPIBridge::registerAudioNatives},
      {"net.ovson.api.hooks.HookNatives", JavaHook::registerHookNatives},
  };
  for (const Entry &e : entries) {
    jclass cls = loadClassViaLoader(env, s_classLoaderRef, e.cls);
    if (!cls) {
      Logger::error("[PluginLoader] could not load %s - its natives are unavailable", e.cls);
      continue;
    }
    e.reg(env, cls);
    clearException(env, e.cls);
    env->DeleteLocalRef(cls);
  }
}

static void refreshHasPlugins(JNIEnv *env) {
  jclass pm = loadClassViaLoader(env, s_classLoaderRef, "net.ovson.api.PluginManager");
  if (!pm) return;
  jmethodID has = env->GetStaticMethodID(pm, "hasPlugins", "()Z");
  if (has) {
    const jboolean v = env->CallStaticBooleanMethod(pm, has);
    clearException(env, "PluginManager.hasPlugins");
    s_hasPlugins.store(v == JNI_TRUE, std::memory_order_relaxed);
    Logger::info("[PluginLoader] active plugins/scripts: %s", v == JNI_TRUE ? "YES" : "NO");
  } else {
    env->ExceptionClear();
  }
  env->DeleteLocalRef(pm);
}

static void loadPluginsFromDisk(JNIEnv *env) {
  const std::wstring pluginsDir = getAppDataDir() + L"\\plugins";
  if (!fs::exists(pluginsDir)) fs::create_directories(pluginsDir);
  jclass pm = loadClassViaLoader(env, s_classLoaderRef, "net.ovson.api.PluginManager");
  if (!pm) {
    Logger::error("[PluginLoader] could not load PluginManager");
    return;
  }
  jmethodID load = env->GetStaticMethodID(pm, "loadPlugins", "(Ljava/lang/String;Ljava/lang/ClassLoader;)V");
  if (load) {
    const std::string utf8 = fs::path(pluginsDir).string();
    jstring jDir = env->NewStringUTF(utf8.c_str());
    Logger::info("[PluginLoader] loading plugins from %s", utf8.c_str());
    env->CallStaticVoidMethod(pm, load, jDir, s_classLoaderRef);
    clearException(env, "PluginManager.loadPlugins");
    env->DeleteLocalRef(jDir);
  } else {
    env->ExceptionClear();
  }
  env->DeleteLocalRef(pm);
  refreshHasPlugins(env);
}


void initialize() {
  JNIEnv *env = lc->getEnv();
  if (!env) return;
  if (env->ExceptionCheck()) env->ExceptionClear();
  Logger::info("[PluginLoader] initializing");

  const std::wstring appDataDir = getAppDataDir();
  if (appDataDir.empty()) return;
  if (!fs::exists(appDataDir)) fs::create_directories(appDataDir);
  const std::wstring apiJarPath = extractJar(appDataDir, IDR_OVSON_API_JAR, L"OVsonAPI");
  if (apiJarPath.empty()) return;

  jclass mcClass = lc->GetClass("net.minecraft.client.Minecraft");
  if (!mcClass) {
    Logger::error("[PluginLoader] Minecraft class not found");
    return;
  }
  jclass classClass = env->FindClass("java/lang/Class");
  jmethodID getClassLoader = env->GetMethodID(classClass, "getClassLoader", "()Ljava/lang/ClassLoader;");
  jobject mcLoader = env->CallObjectMethod(mcClass, getClassLoader);
  env->DeleteLocalRef(classClass);
  if (!mcLoader) {
    env->ExceptionClear();
    Logger::error("[PluginLoader] Minecraft class loader is null");
    return;
  }

  jclass fileClass = env->FindClass("java/io/File");
  jobject fileObj = nullptr, uriObj = nullptr, urlObj = nullptr;
  {
    const std::string utf8 = fs::path(apiJarPath).string();
    jstring jPath = env->NewStringUTF(utf8.c_str());
    fileObj = env->NewObject(fileClass, env->GetMethodID(fileClass, "<init>", "(Ljava/lang/String;)V"), jPath);
    env->DeleteLocalRef(jPath);
    uriObj = env->CallObjectMethod(fileObj, env->GetMethodID(fileClass, "toURI", "()Ljava/net/URI;"));
    jclass uriClass = env->GetObjectClass(uriObj);
    urlObj = env->CallObjectMethod(uriObj, env->GetMethodID(uriClass, "toURL", "()Ljava/net/URL;"));
    env->DeleteLocalRef(uriClass);
  }
  jclass urlCls = env->FindClass("java/net/URL");
  jobjectArray urls = env->NewObjectArray(1, urlCls, urlObj);

  jclass loaderCls = apiLoaderClass(env, mcLoader);
  if (!loaderCls) loaderCls = env->FindClass("java/net/URLClassLoader");
  jmethodID loaderCtor = env->GetMethodID(loaderCls, "<init>", "([Ljava/net/URL;Ljava/lang/ClassLoader;)V");
  jobject apiLoader = loaderCtor ? env->NewObject(loaderCls, loaderCtor, urls, mcLoader) : nullptr;
  if (env->ExceptionCheck() || !apiLoader) {
    clearException(env, "creating the API class loader");
    Logger::error("[PluginLoader] could not create the API class loader");
    return;
  }
  s_classLoaderRef = env->NewGlobalRef(apiLoader);
  Logger::info("[PluginLoader] API class loader ready (%ls)", fs::path(apiJarPath).filename().c_str());

  if (jclass busCls = loadClassViaLoader(env, s_classLoaderRef, "net.ovson.api.event.EventBus")) {
    jmethodID getInstance = env->GetStaticMethodID(busCls, "getInstance", "()Lnet/ovson/api/event/EventBus;");
    jobject bus = getInstance ? env->CallStaticObjectMethod(busCls, getInstance) : nullptr;
    if (bus) {
      s_eventBusObj = env->NewGlobalRef(bus);
      env->DeleteLocalRef(bus);
      s_postEventMethod = env->GetMethodID(busCls, "post", "(Lnet/ovson/api/event/Event;)V");
    }
    clearException(env, "EventBus.getInstance");
    env->DeleteLocalRef(busCls);
  } else {
    Logger::error("[PluginLoader] could not load EventBus");
  }

  registerBridges(env);
  EventDispatcher::initialize();
  loadPluginsFromDisk(env);

  env->DeleteLocalRef(apiLoader);
  env->DeleteLocalRef(loaderCls);
  env->DeleteLocalRef(urls);
  env->DeleteLocalRef(urlCls);
  env->DeleteLocalRef(urlObj);
  env->DeleteLocalRef(uriObj);
  env->DeleteLocalRef(fileObj);
  env->DeleteLocalRef(fileClass);
  env->DeleteLocalRef(mcLoader);
  Logger::info("[PluginLoader] initialization complete");
}

void shutdown() {
  JNIEnv *env = lc ? lc->getEnvForCleanup() : nullptr;
  if (!env) {
    Logger::error("[PluginLoader] no JNI env at shutdown; plugins not disabled");
    return;
  }
  if (env->ExceptionCheck()) env->ExceptionClear();
  Logger::info("[PluginLoader] disabling plugins");

  s_hasPlugins.store(false, std::memory_order_relaxed);
  EventDispatcher::shutdown();

  if (s_classLoaderRef) {
    if (jclass pm = loadClassViaLoader(env, s_classLoaderRef, "net.ovson.api.PluginManager")) {
      jmethodID disable = env->GetStaticMethodID(pm, "disablePlugins", "()V");
      if (disable) env->CallStaticVoidMethod(pm, disable);
      clearException(env, "PluginManager.disablePlugins");
      env->DeleteLocalRef(pm);
    }
    for (const char *name : kNativeClasses) {
      if (jclass cls = loadClassViaLoader(env, s_classLoaderRef, name)) {
        env->UnregisterNatives(cls);
        env->DeleteLocalRef(cls);
      }
      if (env->ExceptionCheck()) env->ExceptionClear();
    }
    env->DeleteGlobalRef(s_classLoaderRef);
    s_classLoaderRef = nullptr;
  }
  if (s_eventBusObj) {
    env->DeleteGlobalRef(s_eventBusObj);
    s_eventBusObj = nullptr;
  }
  s_postEventMethod = nullptr;
  if (env->ExceptionCheck()) env->ExceptionClear();
}

void reloadPlugins() {
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (!env || !s_classLoaderRef) return;
  if (env->ExceptionCheck()) env->ExceptionClear();
  loadPluginsFromDisk(env);
}

void refreshPluginState() {
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (!env || !s_classLoaderRef) return;
  refreshHasPlugins(env);
}

jobject getEventBus() { return s_eventBusObj; }

void postEvent(jobject eventInstance) {
  if (!s_eventBusObj || !s_postEventMethod || !eventInstance) return;
  JNIEnv *env = lc->getEnv();
  if (!env) return;
  env->CallVoidMethod(s_eventBusObj, s_postEventMethod, eventInstance);
  if (env->ExceptionCheck()) env->ExceptionClear();
}

jclass getPluginManagerClass(JNIEnv *env) {
  if (!env || !s_classLoaderRef) return nullptr;
  return loadClassViaLoader(env, s_classLoaderRef, "net.ovson.api.PluginManager");
}

jobject getAPIClassLoader() { return s_classLoaderRef; }

jclass loadAPIClass(JNIEnv *env, const char *name) {
  if (!env || !s_classLoaderRef) return nullptr;
  return loadClassViaLoader(env, s_classLoaderRef, name);
}

bool hasPlugins() { return s_hasPlugins.load(std::memory_order_relaxed); }

}  // namespace PluginLoader
