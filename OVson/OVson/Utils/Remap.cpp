#include "Remap.h"

#include "Logger.h"

#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace Remap {
namespace {

#include "McpRemapTable.inc"

std::atomic<bool> g_active{false};
std::recursive_mutex g_mtx;

std::unordered_map<std::string, std::string> g_mcpClass;
std::unordered_map<std::string, std::string> g_methods;
std::unordered_map<std::string, std::string> g_fields;

jobject g_resolver = nullptr;
jobject g_gameLoader = nullptr;
jmethodID g_mapClass = nullptr, g_unmapClass = nullptr, g_mapMethod = nullptr, g_mapField = nullptr;
jmethodID g_forName = nullptr, g_getName = nullptr;
jclass g_classClass = nullptr;
std::string g_officialNs = "official";

std::unordered_map<std::string, std::string> g_toRuntime;
std::unordered_map<std::string, std::string> g_toOfficial;

bool clear(JNIEnv *env) {
  if (!env->ExceptionCheck()) return false;
  env->ExceptionClear();
  return true;
}

std::string jstr(JNIEnv *env, jobject s) {
  if (!s) return "";
  const char *u = env->GetStringUTFChars((jstring)s, nullptr);
  std::string out = u ? u : "";
  if (u) env->ReleaseStringUTFChars((jstring)s, u);
  return out;
}

std::string callStr(JNIEnv *env, jmethodID m, std::initializer_list<const std::string *> args) {
  jstring a[4] = {};
  int n = 0;
  for (auto *s : args) a[n++] = env->NewStringUTF(s->c_str());
  jobject r = nullptr;
  if (n == 2) r = env->CallObjectMethod(g_resolver, m, a[0], a[1]);
  else if (n == 4) r = env->CallObjectMethod(g_resolver, m, a[0], a[1], a[2], a[3]);
  std::string out = clear(env) ? std::string() : jstr(env, r);
  if (r) env->DeleteLocalRef(r);
  for (int i = 0; i < n; ++i) env->DeleteLocalRef(a[i]);
  return out;
}

void loadTable() {
  for (const char *chunk : kMcpRemapTable) {
    const char *p = chunk;
    while (*p) {
      const char *end = p;
      while (*end && *end != '\n') ++end;
      std::string line(p, end);
      p = *end ? end + 1 : end;
      if (line.size() < 3) continue;
      std::string f[6];
      int n = 0;
      size_t s = 2;
      while (n < 6 && s <= line.size()) {
        size_t e = line.find(' ', s);
        if (e == std::string::npos) e = line.size();
        f[n++] = line.substr(s, e - s);
        s = e + 1;
      }
      switch (line[0]) {
      case 'C':
        g_mcpClass[f[1]] = f[0];
        break;
      case 'F':
        g_fields[f[0] + ' ' + f[2]] = f[1];
        if (f[3] != f[2]) g_fields[f[0] + ' ' + f[3]] = f[1];
        break;
      case 'M':
        g_methods[f[0] + ' ' + f[3] + ' ' + f[2]] = f[1];
        if (f[4] != f[3]) g_methods[f[0] + ' ' + f[4] + ' ' + f[2]] = f[1];
        break;
      }
    }
  }
}

bool isJdkClass(const std::string &dotted) {
  return dotted.rfind("java.", 0) == 0 || dotted.rfind("javax.", 0) == 0 ||
         dotted.rfind("sun.", 0) == 0 || dotted.rfind("jdk.", 0) == 0;
}

std::string officialToRuntime(JNIEnv *env, const std::string &official) {
  auto it = g_toRuntime.find(official);
  if (it != g_toRuntime.end()) return it->second;
  std::string dotted = official;
  for (auto &c : dotted) if (c == '/') c = '.';
  std::string r = callStr(env, g_mapClass, {&g_officialNs, &dotted});
  if (r.empty()) r = dotted;
  g_toRuntime[official] = r;
  g_toOfficial[r] = official;
  return r;
}

std::string runtimeToOfficial(JNIEnv *env, const std::string &runtimeDotted) {
  auto it = g_toOfficial.find(runtimeDotted);
  if (it != g_toOfficial.end()) return it->second;
  std::string r = isJdkClass(runtimeDotted) ? runtimeDotted
                                            : callStr(env, g_unmapClass, {&g_officialNs, &runtimeDotted});
  if (r.empty()) r = runtimeDotted;
  g_toOfficial[runtimeDotted] = r;
  return r;
}

template <class Fn> std::string mapDesc(const std::string &d, Fn fn) {
  std::string out;
  out.reserve(d.size() + 16);
  for (size_t i = 0; i < d.size(); ++i) {
    if (d[i] != 'L') { out += d[i]; continue; }
    size_t semi = d.find(';', i);
    if (semi == std::string::npos) { out += d.substr(i); break; }
    out += 'L';
    out += fn(d.substr(i + 1, semi - i - 1));
    out += ';';
    i = semi;
  }
  return out;
}

std::string toOfficialDesc(JNIEnv *env, const std::string &mcpDesc) {
  return mapDesc(mcpDesc, [env](const std::string &slashed) {
    std::string dotted = slashed;
    for (auto &c : dotted) if (c == '/') c = '.';
    auto it = g_mcpClass.find(dotted);
    if (it != g_mcpClass.end()) return it->second;
    if (env && dotted.rfind("net.minecraft.unmapped.", 0) == 0) return runtimeToOfficial(env, dotted);
    return slashed;
  });
}

std::string toRuntimeDesc(JNIEnv *env, const std::string &officialDesc) {
  return mapDesc(officialDesc, [env](const std::string &slashed) {
    if (slashed.rfind("java/", 0) == 0) return slashed;
    std::string r = officialToRuntime(env, slashed);
    for (auto &c : r) if (c == '.') c = '/';
    return r;
  });
}

std::string classNameOf(JNIEnv *env, jclass c) {
  jobject n = env->CallObjectMethod(c, g_getName);
  std::string out = clear(env) ? std::string() : jstr(env, n);
  if (n) env->DeleteLocalRef(n);
  return out;
}

jmethodID g_getInterfaces = nullptr;

std::string mapInHierarchy(JNIEnv *env, jclass start, bool isField, const std::string &offName,
                           const std::string &offDesc) {
  std::vector<jclass> queue{(jclass)env->NewLocalRef(start)};
  std::string found;
  for (size_t i = 0; i < queue.size() && i < 64 && found.empty(); ++i) {
    jclass c = queue[i];
    const std::string runtimeName = classNameOf(env, c);
    if (runtimeName.empty() || isJdkClass(runtimeName)) continue;
    std::string owner = runtimeToOfficial(env, runtimeName);
    for (auto &ch : owner) if (ch == '/') ch = '.';
    const std::string r = callStr(env, isField ? g_mapField : g_mapMethod,
                                  {&g_officialNs, &owner, &offName, &offDesc});
    if (!r.empty() && r != offName) {
      found = r;
      break;
    }
    if (jclass sup = env->GetSuperclass(c)) queue.push_back(sup);
    if (g_getInterfaces) {
      jobjectArray ifs = (jobjectArray)env->CallObjectMethod(c, g_getInterfaces);
      if (!clear(env) && ifs) {
        const jsize n = env->GetArrayLength(ifs);
        for (jsize k = 0; k < n; ++k) queue.push_back((jclass)env->GetObjectArrayElement(ifs, k));
        env->DeleteLocalRef(ifs);
      }
    }
  }
  for (jclass c : queue)
    if (c) env->DeleteLocalRef(c);
  return found;
}

}

bool active() { return g_active.load(std::memory_order_acquire); }

bool initialize(JNIEnv *env) {
  std::lock_guard<std::recursive_mutex> lk(g_mtx);
  if (active()) return true;
  if (!env) return false;

  jclass fl = env->FindClass("net/fabricmc/loader/api/FabricLoader");
  if (!fl) { clear(env); return false; }
  jmethodID inst = env->GetStaticMethodID(fl, "getInstance", "()Lnet/fabricmc/loader/api/FabricLoader;");
  jmethodID res = env->GetMethodID(fl, "getMappingResolver", "()Lnet/fabricmc/loader/api/MappingResolver;");
  clear(env);
  jobject loader = inst ? env->CallStaticObjectMethod(fl, inst) : nullptr;
  clear(env);
  jobject resolver = (loader && res) ? env->CallObjectMethod(loader, res) : nullptr;
  clear(env);
  if (!resolver) {
    Logger::error("[Remap] Fabric's MappingResolver is not available");
    return false;
  }

  jclass mr = env->FindClass("net/fabricmc/loader/api/MappingResolver");
  const char *s2 = "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;";
  const char *s4 = "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;";
  g_mapClass = env->GetMethodID(mr, "mapClassName", s2);
  g_unmapClass = env->GetMethodID(mr, "unmapClassName", s2);
  g_mapMethod = env->GetMethodID(mr, "mapMethodName", s4);
  g_mapField = env->GetMethodID(mr, "mapFieldName", s4);
  jmethodID runtimeNs = env->GetMethodID(mr, "getCurrentRuntimeNamespace", "()Ljava/lang/String;");
  clear(env);
  if (!g_mapClass || !g_unmapClass || !g_mapMethod || !g_mapField || !runtimeNs) {
    Logger::error("[Remap] MappingResolver methods missing");
    return false;
  }
  jobject ns = env->CallObjectMethod(resolver, runtimeNs);
  clear(env);
  const std::string runtime = jstr(env, ns);
  if (runtime != "intermediary") {
    Logger::info("[Remap] runtime namespace is '%s', nothing to translate", runtime.c_str());
    return false;
  }
  g_resolver = env->NewGlobalRef(resolver);

  jclass flb = env->FindClass("net/fabricmc/loader/impl/launch/FabricLauncherBase");
  clear(env);
  if (flb) {
    jmethodID gl = env->GetStaticMethodID(flb, "getLauncher", "()Lnet/fabricmc/loader/impl/launch/FabricLauncher;");
    clear(env);
    jobject launcher = gl ? env->CallStaticObjectMethod(flb, gl) : nullptr;
    clear(env);
    if (launcher) {
      jclass lc = env->GetObjectClass(launcher);
      jmethodID tcl = env->GetMethodID(lc, "getTargetClassLoader", "()Ljava/lang/ClassLoader;");
      clear(env);
      jobject l = tcl ? env->CallObjectMethod(launcher, tcl) : nullptr;
      clear(env);
      if (l) g_gameLoader = env->NewGlobalRef(l);
    }
  }
  jclass cc = env->FindClass("java/lang/Class");
  g_classClass = (jclass)env->NewGlobalRef(cc);
  g_forName = env->GetStaticMethodID(cc, "forName", "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;");
  g_getName = env->GetMethodID(cc, "getName", "()Ljava/lang/String;");
  g_getInterfaces = env->GetMethodID(cc, "getInterfaces", "()[Ljava/lang/Class;");
  clear(env);

  loadTable();
  g_active.store(true, std::memory_order_release);
  Logger::info("[Remap] active: official -> intermediary; %zu classes, %zu methods, %zu fields; game loader %s",
               g_mcpClass.size(), g_methods.size(), g_fields.size(), g_gameLoader ? "found" : "NOT found");
  return true;
}

std::string className(JNIEnv *env, const std::string &mcpDotted) {
  if (!active() || !env) return mcpDotted;
  std::lock_guard<std::recursive_mutex> lk(g_mtx);
  clear(env);
  auto it = g_mcpClass.find(mcpDotted);
  if (it != g_mcpClass.end()) return officialToRuntime(env, it->second);
  return mcpDotted;
}

jclass loadClass(JNIEnv *env, const std::string &runtimeDotted) {
  if (!active() || !env || !g_gameLoader || !g_forName) return nullptr;
  clear(env);
  jstring n = env->NewStringUTF(runtimeDotted.c_str());
  jobject c = env->CallStaticObjectMethod(g_classClass, g_forName, n, JNI_FALSE, g_gameLoader);
  env->DeleteLocalRef(n);
  if (clear(env)) return nullptr;
  return (jclass)c;
}

bool member(JNIEnv *env, jclass cls, bool isField, const char *name, const char *srgName,
            const char *mcpDesc, std::string &outName, std::string &outDesc) {
  if (!active() || !env || !cls || !name || !mcpDesc) return false;
  std::lock_guard<std::recursive_mutex> lk(g_mtx);
  clear(env);
  const std::string officialDesc = toOfficialDesc(env, mcpDesc);

  jclass c = (jclass)env->NewLocalRef(cls);
  for (int depth = 0; c && depth < 24; ++depth) {
    const std::string runtimeName = classNameOf(env, c);
    if (runtimeName.empty() || isJdkClass(runtimeName)) break;
    const std::string official = runtimeToOfficial(env, runtimeName);
    for (const char *cand : {name, srgName}) {
      if (!cand || !*cand) continue;
      std::string key = official + ' ' + cand;
      if (!isField) key += ' ' + officialDesc;
      auto &table = isField ? g_fields : g_methods;
      auto it = table.find(key);
      if (it == table.end()) continue;
      const std::string r = mapInHierarchy(env, c, isField, it->second, officialDesc);
      if (r.empty()) continue;
      outName = r;
      outDesc = toRuntimeDesc(env, officialDesc);
      env->DeleteLocalRef(c);
      return true;
    }
    jclass sup = env->GetSuperclass(c);
    env->DeleteLocalRef(c);
    c = sup;
  }
  if (c) env->DeleteLocalRef(c);
  return false;
}

std::string descriptor(JNIEnv *env, const std::string &mcpDesc) {
  if (!active() || !env) return mcpDesc;
  std::lock_guard<std::recursive_mutex> lk(g_mtx);
  clear(env);
  return toRuntimeDesc(env, toOfficialDesc(env, mcpDesc));
}

}

namespace Remap {
namespace {
std::mutex g_missMtx;
std::unordered_map<std::string, int> g_missed;
bool firstMiss(const std::string &key) {
  std::lock_guard<std::mutex> lk(g_missMtx);
  return g_missed.size() < 2000 && g_missed.emplace(key, 1).second;
}
}

void reportMissingClass(const std::string &mcpDotted) {
  if (!active() || !firstMiss("C " + mcpDotted)) return;
  Logger::error("[Remap] MISSING class %s", mcpDotted.c_str());
}

void reportMissingMember(JNIEnv *env, jclass cls, char kind, const char *name, const char *sig) {
  if (!active() || !env || !cls || !name) return;
  std::string owner;
  {
    std::lock_guard<std::recursive_mutex> lk(g_mtx);
    clear(env);
    owner = classNameOf(env, cls);
    if (!owner.empty()) owner = runtimeToOfficial(env, owner) + " (" + owner + ")";
  }
  const char *what = kind == 'f' ? "field" : kind == 'F' ? "static field"
                   : kind == 'm' ? "method" : "static method";
  if (!firstMiss(std::string(1, kind) + owner + ' ' + name + ' ' + (sig ? sig : ""))) return;
  Logger::error("[Remap] MISSING %s %s.%s %s", what, owner.c_str(), name, sig ? sig : "");
}

}

namespace Remap {
void reportTranslatedMiss(const char *name, const std::string &runtimeName, const std::string &runtimeDesc) {
  if (!active() || !firstMiss("T " + std::string(name ? name : "") + ' ' + runtimeName + runtimeDesc)) return;
  Logger::error("[Remap] translated %s -> %s %s, but the JVM has no such member", name ? name : "?",
                runtimeName.c_str(), runtimeDesc.c_str());
}
}

namespace Remap {
namespace {
std::unordered_map<std::string, std::pair<std::string, std::string>> g_memberMemo;

template <class Id, class Get>
Id translatedId(JNIEnv *env, jclass cls, bool isField, const char *name, const char *sig, Get get) {
  if (active() && env && cls && name && sig) {
    std::string rName, rSig;
    bool known = false;
    {
      std::lock_guard<std::recursive_mutex> lk(g_mtx);
      clear(env);
      const std::string key = classNameOf(env, cls) + (isField ? " f " : " m ") + name + ' ' + sig;
      auto it = g_memberMemo.find(key);
      if (it != g_memberMemo.end()) {
        rName = it->second.first;
        rSig = it->second.second;
      } else {
        if (!member(env, cls, isField, name, nullptr, sig, rName, rSig)) {
          rName = name;
          rSig = toRuntimeDesc(env, toOfficialDesc(env, sig));
        }
        g_memberMemo.emplace(key, std::make_pair(rName, rSig));
      }
      known = rName != name || rSig != sig;
    }
    if (known) {
      Id r = get(rName.c_str(), rSig.c_str());
      if (r) return r;
      clear(env);
    }
  }
  return get(name, sig);
}
}

jmethodID methodID(JNIEnv *env, jclass cls, const char *name, const char *sig) {
  return translatedId<jmethodID>(env, cls, false, name, sig,
                                 [&](const char *n, const char *s) { return env->GetMethodID(cls, n, s); });
}
jmethodID staticMethodID(JNIEnv *env, jclass cls, const char *name, const char *sig) {
  return translatedId<jmethodID>(env, cls, false, name, sig,
                                 [&](const char *n, const char *s) { return env->GetStaticMethodID(cls, n, s); });
}
jfieldID fieldID(JNIEnv *env, jclass cls, const char *name, const char *sig) {
  return translatedId<jfieldID>(env, cls, true, name, sig,
                                [&](const char *n, const char *s) { return env->GetFieldID(cls, n, s); });
}
jfieldID staticFieldID(JNIEnv *env, jclass cls, const char *name, const char *sig) {
  return translatedId<jfieldID>(env, cls, true, name, sig,
                                [&](const char *n, const char *s) { return env->GetStaticFieldID(cls, n, s); });
}
}
