#define WIN32_LEAN_AND_MEAN
#include "OneClientProbe.h"

#include "../Java.h"
#include "Logger.h"

#include <Windows.h>
#include <jvmti.h>

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace OneClientProbe {
namespace {

#define PROBE(...) Logger::info("[OneClientProbe] " __VA_ARGS__)

struct Jni {
  JNIEnv *env;

  bool clear() {
    if (!env->ExceptionCheck()) return false;
    env->ExceptionClear();
    return true;
  }

  std::string str(jobject s) {
    if (!s) return "";
    const char *u = env->GetStringUTFChars((jstring)s, nullptr);
    std::string out = u ? u : "";
    if (u) env->ReleaseStringUTFChars((jstring)s, u);
    return out;
  }

  std::string property(const char *key) {
    jclass sys = env->FindClass("java/lang/System");
    if (!sys) { clear(); return ""; }
    jmethodID gp = env->GetStaticMethodID(sys, "getProperty", "(Ljava/lang/String;)Ljava/lang/String;");
    std::string out;
    if (gp) {
      jstring k = env->NewStringUTF(key);
      jobject v = env->CallStaticObjectMethod(sys, gp, k);
      clear();
      out = str(v);
      if (v) env->DeleteLocalRef(v);
      env->DeleteLocalRef(k);
    }
    env->DeleteLocalRef(sys);
    clear();
    return out;
  }

  std::string className(jobject obj) {
    if (!obj) return "null";
    jclass c = env->GetObjectClass(obj);
    jclass cc = env->FindClass("java/lang/Class");
    jmethodID gn = cc ? env->GetMethodID(cc, "getName", "()Ljava/lang/String;") : nullptr;
    std::string out;
    if (gn) {
      jobject n = env->CallObjectMethod(c, gn);
      clear();
      out = str(n);
      if (n) env->DeleteLocalRef(n);
    }
    if (cc) env->DeleteLocalRef(cc);
    env->DeleteLocalRef(c);
    return out;
  }
};

struct Resolver {
  Jni &j;
  jobject resolver = nullptr;
  jmethodID mapClass = nullptr, mapMethod = nullptr, mapField = nullptr;
  std::string officialNs;

  std::string call(jmethodID m, std::initializer_list<std::string> args) {
    std::vector<jstring> js;
    for (auto &a : args) js.push_back(j.env->NewStringUTF(a.c_str()));
    jobject r = nullptr;
    if (js.size() == 2) r = j.env->CallObjectMethod(resolver, m, js[0], js[1]);
    else if (js.size() == 4) r = j.env->CallObjectMethod(resolver, m, js[0], js[1], js[2], js[3]);
    const bool threw = j.clear();
    std::string out = threw ? "" : j.str(r);
    if (r) j.env->DeleteLocalRef(r);
    for (auto s : js) j.env->DeleteLocalRef(s);
    return out;
  }
  std::string cls(const std::string &official) { return call(mapClass, {officialNs, official}); }

  std::string desc(const std::string &d) {
    std::string out;
    for (size_t i = 0; i < d.size(); ++i) {
      if (d[i] != 'L') { out += d[i]; continue; }
      size_t semi = d.find(';', i);
      if (semi == std::string::npos) { out += d.substr(i); break; }
      std::string name = d.substr(i + 1, semi - i - 1);
      if (name.find('/') == std::string::npos) {  // obfuscated: no package
        std::string mapped = cls(name);
        std::replace(mapped.begin(), mapped.end(), '.', '/');
        if (!mapped.empty()) name = mapped;
      }
      out += 'L' + name + ';';
      i = semi;
    }
    return out;
  }
};

void probeJvmti() {
  jvmtiEnv *jvmti = nullptr;
  if (!lc || !lc->vm || lc->vm->GetEnv((void **)&jvmti, JVMTI_VERSION_1_1) != JNI_OK || !jvmti) {
    PROBE("JVMTI: not available");
    return;
  }
  jvmtiCapabilities caps{};
  if (jvmti->GetPotentialCapabilities(&caps) == JVMTI_ERROR_NONE) {
    PROBE("JVMTI potential: retransform=%d redefine=%d retransformAny=%d",
          (int)caps.can_retransform_classes, (int)caps.can_redefine_classes,
          (int)caps.can_retransform_any_class);
  }
}

} // namespace

bool isOneClient() {
  const char *cmd = GetCommandLineA();
  if (!cmd) return false;
  std::string lower = cmd;
  for (auto &c : lower) c = (char)tolower((unsigned char)c);
  return lower.find("polyfrost\\oneclient") != std::string::npos;
}

void run() {
  JNIEnv *env = lc ? lc->getEnv() : nullptr;
  if (!env) {
    PROBE("no JNI environment");
    return;
  }
  Jni j{env};

  PROBE("=== OneClient detected: OVson runs in probe mode (no hooks) ===");
  PROBE("Java %s (%s, %s)", j.property("java.version").c_str(), j.property("java.vendor").c_str(),
        j.property("java.vm.name").c_str());
  PROBE("fabric.gameVersion=%s", j.property("fabric.gameVersion").c_str());
  probeJvmti();

  jclass fl = env->FindClass("net/fabricmc/loader/api/FabricLoader");
  if (!fl) {
    j.clear();
    PROBE("FabricLoader: not found from the system class loader");
    return;
  }
  jmethodID getInstance = env->GetStaticMethodID(fl, "getInstance", "()Lnet/fabricmc/loader/api/FabricLoader;");
  jmethodID getResolver = env->GetMethodID(fl, "getMappingResolver", "()Lnet/fabricmc/loader/api/MappingResolver;");
  j.clear();
  jobject loader = getInstance ? env->CallStaticObjectMethod(fl, getInstance) : nullptr;
  j.clear();
  jobject resolverObj = (loader && getResolver) ? env->CallObjectMethod(loader, getResolver) : nullptr;
  j.clear();
  if (!resolverObj) {
    PROBE("MappingResolver: not available");
    return;
  }

  jclass mr = env->FindClass("net/fabricmc/loader/api/MappingResolver");
  Resolver r{j, resolverObj};
  r.mapClass = env->GetMethodID(mr, "mapClassName", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;");
  r.mapMethod = env->GetMethodID(mr, "mapMethodName",
                                 "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;");
  r.mapField = env->GetMethodID(mr, "mapFieldName",
                                "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;");
  jmethodID runtimeNs = env->GetMethodID(mr, "getCurrentRuntimeNamespace", "()Ljava/lang/String;");
  jmethodID namespaces = env->GetMethodID(mr, "getNamespaces", "()Ljava/util/Collection;");
  j.clear();

  jobject ns = runtimeNs ? env->CallObjectMethod(resolverObj, runtimeNs) : nullptr;
  j.clear();
  PROBE("runtime namespace: %s", j.str(ns).c_str());
  std::string nsList;
  if (namespaces) {
    jobject coll = env->CallObjectMethod(resolverObj, namespaces);
    j.clear();
    jclass objc = env->FindClass("java/lang/Object");
    jmethodID ts = env->GetMethodID(objc, "toString", "()Ljava/lang/String;");
    jobject s = coll ? env->CallObjectMethod(coll, ts) : nullptr;
    j.clear();
    nsList = j.str(s);
  }
  PROBE("namespaces: %s", nsList.c_str());

  for (const char *cand : {"official", "clientOfficial", "client_official"}) {
    if (nsList.find(cand) == std::string::npos) continue;
    r.officialNs = cand;
    if (!r.cls("ave").empty() && r.cls("ave") != "ave") break;
  }
  if (r.officialNs.empty()) r.officialNs = "official";
  PROBE("obfuscated namespace used: %s", r.officialNs.c_str());

  const std::string mcName = r.cls("ave");
  PROBE("Minecraft (ave) -> %s", mcName.c_str());
  jclass mc = mcName.empty() ? nullptr : lc->GetClass(mcName);
  if (!mc) {
    PROBE("Minecraft class: NOT among the loaded classes");
  } else {
    jclass cc = env->FindClass("java/lang/Class");
    jmethodID gcl = env->GetMethodID(cc, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject cl = env->CallObjectMethod(mc, gcl);
    j.clear();
    PROBE("Minecraft class loader: %s", j.className(cl).c_str());

    const std::string getMc = r.call(r.mapMethod, {r.officialNs, "ave", "A", "()Lave;"});
    const std::string getMcDesc = r.desc("()Lave;");
    jmethodID m = env->GetStaticMethodID(mc, getMc.c_str(), getMcDesc.c_str());
    j.clear();
    PROBE("getMinecraft (ave.A()Lave;) -> %s%s : %s", getMc.c_str(), getMcDesc.c_str(),
          m ? "FOUND" : "missing");
    const std::string thePlayer = r.call(r.mapField, {r.officialNs, "ave", "h", "Lbew;"});
    jfieldID f = env->GetFieldID(mc, thePlayer.c_str(), r.desc("Lbew;").c_str());
    j.clear();
    PROBE("thePlayer (ave.h Lbew;) -> %s : %s", thePlayer.c_str(), f ? "FOUND" : "missing");
  }

  int found = 0, total = 0;
  std::vector<std::string> misses;
  for (const auto &kv : Lunar::getNotchMap()) {
    ++total;
    const std::string mapped = r.cls(kv.second);
    jclass c = mapped.empty() ? nullptr : lc->GetClass(mapped);
    j.clear();
    if (c) {
      ++found;
      if (found <= 8) PROBE("  %s (%s) -> %s", kv.first.c_str(), kv.second.c_str(), mapped.c_str());
    } else if (misses.size() < 40) {
      misses.push_back(kv.first + " (" + kv.second + " -> " + (mapped.empty() ? "?" : mapped) + ")");
    }
  }
  PROBE("known classes found by their runtime name: %d of %d", found, total);
  for (auto &m : misses) PROBE("  not loaded / not found: %s", m.c_str());

  jclass mixins = env->FindClass("org/spongepowered/asm/mixin/Mixins");
  PROBE("Mixin: %s", mixins ? "present" : "absent");
  j.clear();
  PROBE("=== end of probe; uninject from the loader when done ===");
}

} // namespace OneClientProbe
