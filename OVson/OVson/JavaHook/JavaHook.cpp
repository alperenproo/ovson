#include <windows.h>
#include <GL/gl.h>
#include "JavaHook.h"
#include "../Java.h"
#include "../Config/Config.h"
#include "../Utils/ColoredHitboxes.h"
#include "../Utils/HitboxDebug.h"
#include "../Utils/Logger.h"
#include "../Utils/Remap.h"
#include <jvmti.h>
#include <atomic>
#include <mutex>
#include <string>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include "../Plugins/PluginLoader.h"
#include "../Logic/StatsTracker.h"
#include "HitboxHook_bytes.h"
#include "RenderManagerTransformer_bytes.h"
#include "WorldRenderHook_bytes.h"
#include "NametagHook_bytes.h"
#include "../Render/NameTagRenderer.h"
#include "CullHook_bytes.h"
#include "CullHook_Target_bytes.h"
#include "CullHook_1_bytes.h"
#include "../Logic/FpsBoost.h"
#include "../Render/MotionBlur.h"

namespace fs = std::filesystem;

namespace JavaHook {

static jvmtiEnv* s_jvmti = nullptr;
static bool s_active = false;
static std::atomic<int> s_transformCount{0};

static jclass s_transformerClass = nullptr;
static jmethodID s_transformMethod = nullptr;

static thread_local jclass t_retransforming = nullptr;

static bool redefineLoadedClass(jvmtiEnv* jvmti, JNIEnv* env, const char* slashName, const unsigned char* bytes, jint len) {
    if (!jvmti || !env || !bytes || len <= 0) return false;

    std::string targetSig = "L" + std::string(slashName) + ";";

    jint classCount = 0;
    jclass* classes = nullptr;
    jvmtiError err = jvmti->GetLoadedClasses(&classCount, &classes);
    if (err != JVMTI_ERROR_NONE || !classes) return false;

    bool redefined = false;
    for (jint i = 0; i < classCount; ++i) {
        char* sig = nullptr;
        if (jvmti->GetClassSignature(classes[i], &sig, nullptr) == JVMTI_ERROR_NONE && sig) {
            if (targetSig == sig) {
                jvmtiClassDefinition def;
                def.klass = classes[i];
                def.class_byte_count = len;
                def.class_bytes = bytes;
                jvmtiError rErr = jvmti->RedefineClasses(1, &def);
                if (rErr == JVMTI_ERROR_NONE) {
                    HitboxDebug::log("RedefineClasses for %s SUCCESS (%d bytes)", slashName, len);
                    redefined = true;
                } else {
                    HitboxDebug::log("RedefineClasses for %s returned error %d", slashName, rErr);
                }
            }
            jvmti->Deallocate((unsigned char*)sig);
        }
        env->DeleteLocalRef(classes[i]);
    }
    jvmti->Deallocate((unsigned char*)classes);
    return redefined;
}

extern "C" {
JNIEXPORT jboolean JNICALL Java_net_ovson_api_hook_HitboxHook_isTeamColoredHitboxesEnabled(JNIEnv* env, jclass clazz);
JNIEXPORT jint JNICALL Java_net_ovson_api_hook_HitboxHook_resolveBoxColor(JNIEnv* env, jclass clazz, jobject bb, jint r, jint g, jint b);
JNIEXPORT jint JNICALL Java_net_ovson_api_hook_HitboxHook_resolveEntityColor(JNIEnv* env, jclass clazz, jobject entity);
JNIEXPORT void JNICALL Java_net_ovson_api_hook_HitboxHook_debugLog(JNIEnv* env, jclass clazz, jstring jmsg);
JNIEXPORT void JNICALL Java_net_ovson_api_hook_HitboxHook_beginEntity(JNIEnv* env, jclass clazz, jint color);
JNIEXPORT void JNICALL Java_net_ovson_api_hook_HitboxHook_endEntity(JNIEnv* env, jclass clazz);
JNIEXPORT jint JNICALL Java_net_ovson_api_hook_HitboxHook_currentEntityColor(JNIEnv* env, jclass clazz);
}

static bool defineAndRegisterHitboxHook(JNIEnv* env, jobject classLoader, const char* loaderDesc) {
    if (!env) return false;

    jclass hookCls = nullptr;

    if (classLoader) {
        hookCls = env->DefineClass("net/ovson/api/hook/HitboxHook", classLoader,
                                   (const jbyte*)HitboxHook_class, (jsize)HitboxHook_class_len);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            hookCls = nullptr;
        }
    }

    if (!hookCls && classLoader) {
        jclass clsCls = env->FindClass("java/lang/Class");
        if (clsCls) {
            jmethodID m_forName = env->GetStaticMethodID(clsCls, "forName",
                "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;");
            if (m_forName) {
                jstring className = env->NewStringUTF("net.ovson.api.hook.HitboxHook");
                hookCls = (jclass)env->CallStaticObjectMethod(clsCls, m_forName, className, JNI_TRUE, classLoader);
                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                    hookCls = nullptr;
                }
                env->DeleteLocalRef(className);
            }
            env->DeleteLocalRef(clsCls);
        }
    }

    if (!hookCls) {
        hookCls = env->FindClass("net/ovson/api/hook/HitboxHook");
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            hookCls = nullptr;
        }
    }

    if (hookCls) {
        JNINativeMethod hitboxNatives[] = {
            {(char*)"isTeamColoredHitboxesEnabled", (char*)"()Z", (void*)&Java_net_ovson_api_hook_HitboxHook_isTeamColoredHitboxesEnabled},
            {(char*)"resolveBoxColor", (char*)"(Ljava/lang/Object;III)I", (void*)&Java_net_ovson_api_hook_HitboxHook_resolveBoxColor},
            {(char*)"resolveEntityColor", (char*)"(Ljava/lang/Object;)I", (void*)&Java_net_ovson_api_hook_HitboxHook_resolveEntityColor},
            {(char*)"debugLog", (char*)"(Ljava/lang/String;)V", (void*)&Java_net_ovson_api_hook_HitboxHook_debugLog},
            {(char*)"beginEntity", (char*)"(I)V", (void*)&Java_net_ovson_api_hook_HitboxHook_beginEntity},
            {(char*)"endEntity", (char*)"()V", (void*)&Java_net_ovson_api_hook_HitboxHook_endEntity},
            {(char*)"currentEntityColor", (char*)"()I", (void*)&Java_net_ovson_api_hook_HitboxHook_currentEntityColor}
        };
        int bound = 0;
        const int total = (int)(sizeof(hitboxNatives) / sizeof(hitboxNatives[0]));
        for (int i = 0; i < total; ++i) {
            if (env->RegisterNatives(hookCls, &hitboxNatives[i], 1) == JNI_OK && !env->ExceptionCheck()) ++bound;
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
        if (bound < total)
            HitboxDebug::log("HitboxHook on %s: %d/%d natives bound (an older copy of the class is loaded; restart the game)", loaderDesc, bound, total);
        jint res = bound > 0 ? JNI_OK : JNI_ERR;
        if (res == JNI_OK) {
            Logger::info("[JavaHook] Registered HitboxHook natives on %s (loader=%p)", loaderDesc, classLoader);
            HitboxDebug::log("Registered HitboxHook natives on %s (loader=%p)", loaderDesc, classLoader);
        } else {
            if (env->ExceptionCheck()) env->ExceptionClear();
            Logger::error("[JavaHook] Failed to register HitboxHook natives on %s (loader=%p)", loaderDesc, classLoader);
            HitboxDebug::log("Failed to register HitboxHook natives on %s (loader=%p)", loaderDesc, classLoader);
        }
        env->DeleteLocalRef(hookCls);
        return true;
    } else {
        Logger::error("[JavaHook] Could not define HitboxHook on %s (loader=%p)", loaderDesc, classLoader);
        HitboxDebug::log("Could not define HitboxHook on %s (loader=%p)", loaderDesc, classLoader);
        return false;
    }
}

static bool s_worldHookDefined = false;
static jclass s_worldHookClass = nullptr;  // global ref, for the motion blur natives

static void JNICALL Native_WorldRenderHook_beforeHand(JNIEnv*, jclass) { MotionBlur::beforeHand(); }
static void JNICALL Native_WorldRenderHook_afterHand(JNIEnv*, jclass) { MotionBlur::afterHand(); }

static void bindWorldHookBlur(JNIEnv* env, jclass cls) {
    if (!cls || s_worldHookClass) return;
    JNINativeMethod natives[] = {
        {(char*)"beforeHand", (char*)"()V", (void*)&Native_WorldRenderHook_beforeHand},
        {(char*)"afterHand", (char*)"()V", (void*)&Native_WorldRenderHook_afterHand},
    };
    if (env->RegisterNatives(cls, natives, 2) != JNI_OK || env->ExceptionCheck()) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        Logger::info("[JavaHook] WorldRenderHook from an earlier injection has no motion blur hooks; "
                     "restart the game for the held-item settings");
        return;
    }
    jfieldID bound = env->GetStaticFieldID(cls, "blurBound", "Z");
    if (env->ExceptionCheck()) { env->ExceptionClear(); bound = nullptr; }
    if (!bound) return;
    env->SetStaticBooleanField(cls, bound, JNI_TRUE);
    s_worldHookClass = (jclass)env->NewGlobalRef(cls);
    Logger::info("[JavaHook] motion blur runs inside world rendering");
}

static void defineWorldRenderHook(JNIEnv* env, jobject classLoader) {
    if (!env || !classLoader) return;
    jclass cls = env->DefineClass("net/ovson/api/hook/WorldRenderHook", classLoader,
                                  (const jbyte*)WorldRenderHook_class, (jsize)WorldRenderHook_class_len);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();  // already defined by an earlier injection: fine
        cls = nullptr;
        s_worldHookDefined = true;
        jclass clsCls = env->FindClass("java/lang/Class");
        jmethodID forName = clsCls ? env->GetStaticMethodID(clsCls, "forName",
            "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;") : nullptr;
        if (forName) {
            jstring n = env->NewStringUTF("net.ovson.api.hook.WorldRenderHook");
            cls = (jclass)env->CallStaticObjectMethod(clsCls, forName, n, JNI_FALSE, classLoader);
            env->DeleteLocalRef(n);
        }
        if (env->ExceptionCheck()) { env->ExceptionClear(); cls = nullptr; }
        if (clsCls) env->DeleteLocalRef(clsCls);
        if (cls) {
            bindWorldHookBlur(env, cls);
            env->DeleteLocalRef(cls);
        }
        return;
    }
    if (cls) {
        s_worldHookDefined = true;
        bindWorldHookBlur(env, cls);
        env->DeleteLocalRef(cls);
        Logger::info("[JavaHook] WorldRenderHook defined");
    }
}

static jclass s_cullHookClass = nullptr;  // global ref
static void defineCullHook(JNIEnv* env, jobject classLoader) {
    if (!env || !classLoader || s_cullHookClass) return;
    struct Def { const char* name; const unsigned char* bytes; size_t len; };
    const Def defs[] = {
        {"net/ovson/api/hook/CullHook", CullHook_class, CullHook_class_len},
        {"net/ovson/api/hook/CullHook$Target", CullHook_Target_class, CullHook_Target_class_len},
        {"net/ovson/api/hook/CullHook$1", CullHook_1_class, CullHook_1_class_len},
    };
    jclass main = nullptr;
    for (const Def& d : defs) {
        jclass c = env->DefineClass(d.name, classLoader, (const jbyte*)d.bytes, (jsize)d.len);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();  // already defined by an earlier injection
            c = nullptr;
        }
        if (c && !main) main = c;
        else if (c) env->DeleteLocalRef(c);
    }
    if (!main) {
        // defined before: look it up through that loader
        jclass clsCls = env->FindClass("java/lang/Class");
        jmethodID forName = clsCls ? env->GetStaticMethodID(clsCls, "forName",
            "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;") : nullptr;
        if (forName) {
            jstring n = env->NewStringUTF("net.ovson.api.hook.CullHook");
            main = (jclass)env->CallStaticObjectMethod(clsCls, forName, n, JNI_FALSE, classLoader);
            env->DeleteLocalRef(n);
        }
        if (env->ExceptionCheck()) { env->ExceptionClear(); main = nullptr; }
        if (clsCls) env->DeleteLocalRef(clsCls);
    }
    if (!main) {
        Logger::error("[JavaHook] CullHook could not be defined; FPS Boost unavailable");
        return;
    }
    s_cullHookClass = (jclass)env->NewGlobalRef(main);
    env->DeleteLocalRef(main);
    FpsBoost::attach(env, s_cullHookClass);
    Logger::info("[JavaHook] CullHook ready");
}

static bool defineNametagHook(JNIEnv* env, jobject classLoader) {
    if (!env || !classLoader) return false;
    jclass c = env->DefineClass("net/ovson/api/hook/NametagHook", classLoader,
                                (const jbyte*)NametagHook_class, (jsize)NametagHook_class_len);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();  // defined by an earlier injection: look it up
        c = nullptr;
        jclass clsCls = env->FindClass("java/lang/Class");
        jmethodID forName = clsCls ? env->GetStaticMethodID(clsCls, "forName",
            "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;") : nullptr;
        if (forName) {
            jstring n = env->NewStringUTF("net.ovson.api.hook.NametagHook");
            c = (jclass)env->CallStaticObjectMethod(clsCls, forName, n, JNI_FALSE, classLoader);
            env->DeleteLocalRef(n);
        }
        if (env->ExceptionCheck()) { env->ExceptionClear(); c = nullptr; }
        if (clsCls) env->DeleteLocalRef(clsCls);
    }
    if (!c) return false;
    OVson::NameTagRenderer::attach(env, c);
    env->DeleteLocalRef(c);
    return true;
}

static void setProperty(JNIEnv* env, jclass sys, jmethodID set, const std::string& k, const std::string& v) {
    jstring jk = env->NewStringUTF(("ovson.mc." + k).c_str());
    jstring jv = env->NewStringUTF(v.c_str());
    jobject old = env->CallStaticObjectMethod(sys, set, jk, jv);
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (old) env->DeleteLocalRef(old);
    env->DeleteLocalRef(jk);
    env->DeleteLocalRef(jv);
}

static void publishRuntimeNames(JNIEnv* env) {
    if (!Remap::active()) return;
    jclass sys = env->FindClass("java/lang/System");
    jmethodID set = sys ? env->GetStaticMethodID(sys, "setProperty",
        "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;") : nullptr;
    if (!set) { if (env->ExceptionCheck()) env->ExceptionClear(); return; }

    const char* classes[] = {
        "net.minecraft.client.renderer.entity.Render",
        "net.minecraft.client.renderer.entity.RendererLivingEntity",
        "net.minecraft.client.renderer.RenderGlobal",
        "net.minecraft.client.renderer.entity.RenderManager",
        "net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher",
        "net.minecraft.profiler.Profiler",
        "net.minecraft.client.renderer.EntityRenderer",
        "net.minecraft.client.gui.FontRenderer",
        "net.minecraft.entity.Entity",
        "net.minecraft.entity.EntityLivingBase",
        "net.minecraft.entity.player.EntityPlayer",
        "net.minecraft.client.entity.AbstractClientPlayer",
        "net.minecraft.client.entity.EntityPlayerSP",
        "net.minecraft.client.entity.EntityOtherPlayerMP",
        "net.minecraft.util.AxisAlignedBB",
        "net.minecraft.tileentity.TileEntity",
    };
    int n = 0;
    for (const char* c : classes) {
        setProperty(env, sys, set, std::string("C.") + c, Remap::className(env, c));
        ++n;
    }

    struct Member { bool field; const char* owner; const char* name; const char* desc; };
    const Member members[] = {
        {false, "net.minecraft.client.renderer.entity.Render", "renderLivingLabel",
         "(Lnet/minecraft/entity/Entity;Ljava/lang/String;DDDI)V"},
        {false, "net.minecraft.client.renderer.entity.RenderManager", "renderEntityStatic",
         "(Lnet/minecraft/entity/Entity;FZ)Z"},
        {false, "net.minecraft.client.renderer.entity.RenderManager", "renderDebugBoundingBox",
         "(Lnet/minecraft/entity/Entity;DDDFF)V"},
        {false, "net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher", "renderTileEntity",
         "(Lnet/minecraft/tileentity/TileEntity;FI)V"},
        {false, "net.minecraft.profiler.Profiler", "startSection", "(Ljava/lang/String;)V"},
        {false, "net.minecraft.profiler.Profiler", "endSection", "()V"},
        {false, "net.minecraft.profiler.Profiler", "endStartSection", "(Ljava/lang/String;)V"},
        {false, "net.minecraft.client.renderer.EntityRenderer", "renderWorldPass", "(IFJ)V"},
        {false, "net.minecraft.client.renderer.EntityRenderer", "renderHand", "(FI)V"},
        {false, "net.minecraft.client.renderer.RenderGlobal", "drawOutlinedBoundingBox",
         "(Lnet/minecraft/util/AxisAlignedBB;IIII)V"},
        {false, "net.minecraft.client.gui.FontRenderer", "getStringWidth", "(Ljava/lang/String;)I"},
        {false, "net.minecraft.client.gui.FontRenderer", "drawString", "(Ljava/lang/String;III)I"},
        {false, "net.minecraft.entity.Entity", "getName", "()Ljava/lang/String;"},
        {false, "net.minecraft.entity.Entity", "getEntityBoundingBox", "()Lnet/minecraft/util/AxisAlignedBB;"},
        {true, "net.minecraft.client.renderer.entity.RenderManager", "playerViewX", "F"},
        {true, "net.minecraft.client.renderer.entity.RenderManager", "playerViewY", "F"},
        {true, "net.minecraft.entity.Entity", "height", "F"},
        {true, "net.minecraft.entity.Entity", "posX", "D"},
        {true, "net.minecraft.entity.Entity", "posY", "D"},
        {true, "net.minecraft.entity.Entity", "posZ", "D"},
        {true, "net.minecraft.util.AxisAlignedBB", "minX", "D"},
        {true, "net.minecraft.util.AxisAlignedBB", "minY", "D"},
        {true, "net.minecraft.util.AxisAlignedBB", "minZ", "D"},
        {true, "net.minecraft.util.AxisAlignedBB", "maxX", "D"},
        {true, "net.minecraft.util.AxisAlignedBB", "maxY", "D"},
        {true, "net.minecraft.util.AxisAlignedBB", "maxZ", "D"},
    };
    int missing = 0;
    for (const Member& m : members) {
        jclass owner = lc->GetClass(m.owner);
        std::string rName, rDesc;
        if (!owner || !Remap::member(env, owner, m.field, m.name, nullptr, m.desc, rName, rDesc)) {
            Logger::error("[JavaHook] OneClient: no runtime name for %s.%s", m.owner, m.name);
            ++missing;
            continue;
        }
        const char* kind = m.field ? "F." : "M.";
        setProperty(env, sys, set, std::string(kind) + m.owner + "." + m.name, rName);
        setProperty(env, sys, set, std::string(kind) + Remap::className(env, m.owner) + "." + m.name, rName);
        if (!m.field) setProperty(env, sys, set, std::string("D.") + m.desc, rDesc);
        ++n;
    }
    env->DeleteLocalRef(sys);
    Logger::info("[JavaHook] OneClient: published %d runtime names for the hooks (%d missing)", n, missing);
}

static void hookNametags(JNIEnv* env) {
    jclass classCls = env->FindClass("java/lang/Class");
    jmethodID getLoader = classCls ? env->GetMethodID(classCls, "getClassLoader", "()Ljava/lang/ClassLoader;") : nullptr;
    if (classCls) env->DeleteLocalRef(classCls);
    if (!getLoader) return;

    std::string runtimeRender;
    if (Remap::active()) {
        runtimeRender = Remap::className(env, "net.minecraft.client.renderer.entity.Render");
        std::replace(runtimeRender.begin(), runtimeRender.end(), '.', '/');
        runtimeRender = "L" + runtimeRender + ";";
    }

    jint count = 0;
    jclass* classes = nullptr;
    if (s_jvmti->GetLoadedClasses(&count, &classes) != JVMTI_ERROR_NONE || !classes) return;
    int hooked = 0, found = 0;
    for (jint i = 0; i < count; i++) {
        char* sig = nullptr;
        if (s_jvmti->GetClassSignature(classes[i], &sig, nullptr) != JVMTI_ERROR_NONE || !sig) continue;
        bool isRender = std::strcmp(sig, "Lnet/minecraft/client/renderer/entity/Render;") == 0 ||
                        std::strcmp(sig, "Lbiv;") == 0 ||
                        std::strcmp(sig, "Lnet/minecraft/client/renderer/entity/RendererLivingEntity;") == 0 ||
                        (!runtimeRender.empty() && runtimeRender == sig);
        s_jvmti->Deallocate((unsigned char*)sig);
        if (!isRender) continue;
        found++;
        jobject loader = env->CallObjectMethod(classes[i], getLoader);
        if (env->ExceptionCheck()) { env->ExceptionClear(); loader = nullptr; }
        bool ok = defineNametagHook(env, loader);
        if (ok && loader) {
            jclass clsCls2 = env->FindClass("java/lang/Class");
            jmethodID forName = clsCls2 ? env->GetStaticMethodID(clsCls2, "forName",
                "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;") : nullptr;
            if (forName) {
                jstring n = env->NewStringUTF("net.ovson.api.hook.NametagHook");
                jclass seen = (jclass)env->CallStaticObjectMethod(clsCls2, forName, n, JNI_FALSE, loader);
                env->DeleteLocalRef(n);
                if (env->ExceptionCheck()) { env->ExceptionClear(); seen = nullptr; }
                if (seen) {
                    OVson::NameTagRenderer::attach(env, seen);
                    env->DeleteLocalRef(seen);
                }
            }
            if (clsCls2) env->DeleteLocalRef(clsCls2);
        }
        if (loader) env->DeleteLocalRef(loader);
        if (!ok) {
            Logger::error("[NameTags] could not define NametagHook next to a Render class; left as is");
            continue;
        }
        jvmtiError err = s_jvmti->RetransformClasses(1, &classes[i]);
        if (err == JVMTI_ERROR_NONE) hooked++;
        else Logger::error("[NameTags] retransforming Render failed (error %d)", err);
    }
    s_jvmti->Deallocate((unsigned char*)classes);
    Logger::info("[NameTags] label classes: %d found, %d retransformed", found, hooked);
}

static void JNICALL classFileLoadHookCallback(
    jvmtiEnv* jvmti_env,
    JNIEnv* jni_env,
    jclass class_being_redefined,
    jobject loader,
    const char* name,
    jobject protection_domain,
    jint class_data_len,
    const unsigned char* class_data,
    jint* new_class_data_len,
    unsigned char** new_class_data)
{
    if (!s_transformerClass || !s_transformMethod || !name) return;

    if (strncmp(name, "java/", 5) == 0 ||
        strncmp(name, "javax/", 6) == 0 ||
        strncmp(name, "sun/", 4) == 0 ||
        strncmp(name, "jdk/", 4) == 0 ||
        strncmp(name, "net/ovson/", 10) == 0 ||
        strncmp(name, "org/objectweb/asm/", 18) == 0) {
        return;
    }

    std::string dotName(name);
    for (auto& c : dotName) if (c == '/') c = '.';

    bool isTarget = (dotName == "net.minecraft.client.renderer.RenderGlobal" || 
                     dotName == "bfr" ||
                     dotName == "net.minecraft.client.renderer.entity.RenderManager" ||
                     dotName == "biu" ||
                     dotName == "net.badlion.client.mods.render.Hitboxes");
    if (isTarget) {
    HitboxDebug::log("ClassFileLoadHook: name='%s' len=%d", name, class_data_len);
        std::wstring dumpDir = PluginLoader::getAppDataDir() + L"\\dumps";
        fs::create_directories(dumpDir);
        std::string inPath = fs::path(dumpDir).string() + "\\target_in_" + dotName + ".class";
        FILE* fIn = nullptr;
        if (fopen_s(&fIn, inPath.c_str(), "wb") == 0 && fIn) {
            fwrite(class_data, 1, class_data_len, fIn);
            fclose(fIn);
        }
    }

    jbyteArray jClassData = jni_env->NewByteArray(class_data_len);
    if (!jClassData) return;
    jni_env->SetByteArrayRegion(jClassData, 0, class_data_len,
                                reinterpret_cast<const jbyte*>(class_data));

    jstring jClassName = jni_env->NewStringUTF(dotName.c_str());

    jclass outer = t_retransforming;
    t_retransforming = class_being_redefined;
    jbyteArray result = (jbyteArray)jni_env->CallStaticObjectMethod(
        s_transformerClass, s_transformMethod, jClassName, jClassData);
    t_retransforming = outer;

    if (jni_env->ExceptionCheck()) {
        if (isTarget) HitboxDebug::log("Exception during transform of %s", name);
        jni_env->ExceptionDescribe();
        jni_env->ExceptionClear();
        jni_env->DeleteLocalRef(jClassData);
        jni_env->DeleteLocalRef(jClassName);
        return;
    }

    if (result && result != jClassData) {
        jint newLen = jni_env->GetArrayLength(result);
        unsigned char* newData = nullptr;

        jvmtiError err = jvmti_env->Allocate(newLen, &newData);
        if (err == JVMTI_ERROR_NONE && newData) {
            jni_env->GetByteArrayRegion(result, 0, newLen,
                                        reinterpret_cast<jbyte*>(newData));
            *new_class_data = newData;
            *new_class_data_len = newLen;
            s_transformCount.fetch_add(1);
            HitboxDebug::log("Bytecode transformed for %s: %d -> %d bytes", name, class_data_len, newLen);

            if (isTarget) {
                std::wstring dumpDir = PluginLoader::getAppDataDir() + L"\\dumps";
                std::string outPath = fs::path(dumpDir).string() + "\\target_out_" + dotName + ".class";
                FILE* fOut = nullptr;
                if (fopen_s(&fOut, outPath.c_str(), "wb") == 0 && fOut) {
                    fwrite(newData, 1, newLen, fOut);
                    fclose(fOut);
                }
            }
        }
    } else if (isTarget) {
        HitboxDebug::log("Transformer returned null/same for %s", name);
    }

    jni_env->DeleteLocalRef(jClassData);
    jni_env->DeleteLocalRef(jClassName);
    if (result) jni_env->DeleteLocalRef(result);
}


static jint JNICALL HookNatives_retransform(JNIEnv*, jclass, jclass target) {
    if (!s_jvmti || !target) return JVMTI_ERROR_WRONG_PHASE;
    return s_jvmti->RetransformClasses(1, &target);
}

static jboolean JNICALL HookNatives_define(JNIEnv* env, jclass, jclass neighbour, jstring name, jbyteArray bytes) {
    jclass classCls = env->FindClass("java/lang/Class");
    jmethodID getLoader = classCls ? env->GetMethodID(classCls, "getClassLoader", "()Ljava/lang/ClassLoader;") : nullptr;
    jobject loader = getLoader ? env->CallObjectMethod(neighbour, getLoader) : nullptr;
    const char* chars = loader ? env->GetStringUTFChars(name, nullptr) : nullptr;
    jbyte* data = chars ? env->GetByteArrayElements(bytes, nullptr) : nullptr;
    jclass defined = data ? env->DefineClass(chars, loader, data, env->GetArrayLength(bytes)) : nullptr;
    if (env->ExceptionCheck()) env->ExceptionClear();
    if (data) env->ReleaseByteArrayElements(bytes, data, JNI_ABORT);
    if (chars) env->ReleaseStringUTFChars(name, chars);
    return defined ? JNI_TRUE : JNI_FALSE;
}

static jboolean JNICALL HookNatives_isRetransforming(JNIEnv* env, jclass, jclass target) {
    return t_retransforming && env->IsSameObject(t_retransforming, target) ? JNI_TRUE : JNI_FALSE;
}

void registerHookNatives(JNIEnv* env, jclass cls) {
    JNINativeMethod methods[] = {
        {(char*)"retransform", (char*)"(Ljava/lang/Class;)I", (void*)&HookNatives_retransform},
        {(char*)"define", (char*)"(Ljava/lang/Class;Ljava/lang/String;[B)Z", (void*)&HookNatives_define},
        {(char*)"isRetransforming", (char*)"(Ljava/lang/Class;)Z", (void*)&HookNatives_isRetransforming},
    };
    PluginLoader::registerNativesSafe(env, cls, methods, (int)(sizeof(methods) / sizeof(methods[0])), "HookNatives");
}

static void installPluginHooks(JNIEnv* env) {
    if (!env || !s_transformerClass) return;
    jclass cls = PluginLoader::loadAPIClass(env, "net.ovson.api.hooks.HookManager");
    if (cls) {
        jmethodID ready = env->GetStaticMethodID(cls, "ready", "()V");
        if (ready) env->CallStaticVoidMethod(cls, ready);
        env->DeleteLocalRef(cls);
    }
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        Logger::error("[JavaHook] plugin hooks could not be installed");
    }
}

JNIEXPORT void JNICALL Java_net_ovson_api_hook_TransformerRegistry_retransform
  (JNIEnv *env, jclass cls, jstring className)
{
    if (!s_jvmti) return;

    const char* chars = env->GetStringUTFChars(className, nullptr);
    if (!chars) return;

    std::string nameStr(chars);
    env->ReleaseStringUTFChars(className, chars);

    jclass classCls = env->FindClass("java/lang/Class");
    jmethodID getClassLoaderMethod = classCls ? env->GetMethodID(classCls, "getClassLoader", "()Ljava/lang/ClassLoader;") : nullptr;
    if (classCls) env->DeleteLocalRef(classCls);

    jclass cached = lc->GetClass(nameStr);
    if (cached) {
        if (getClassLoaderMethod) {
            jobject loader = env->CallObjectMethod(cached, getClassLoaderMethod);
            defineAndRegisterHitboxHook(env, loader, nameStr.c_str());
            if (loader) env->DeleteLocalRef(loader);
        }

        jvmtiError retransErr = s_jvmti->RetransformClasses(1, &cached);
        if (retransErr == JVMTI_ERROR_NONE) {
            Logger::info("[JavaHook] Retransformed class %s directly via lc->GetClass", nameStr.c_str());
            HitboxDebug::logTransform(nameStr, true);
            return;
        } else {
            Logger::error("[JavaHook] Direct retransform failed for %s (error %d)", nameStr.c_str(), retransErr);
            HitboxDebug::log("Direct retransform failed for %s (error %d)", nameStr.c_str(), retransErr);
        }
    }

    jint classCount = 0;
    jclass* classes = nullptr;
    jvmtiError err = s_jvmti->GetLoadedClasses(&classCount, &classes);
    if (err != JVMTI_ERROR_NONE || !classes) {
        Logger::error("[JavaHook] GetLoadedClasses failed (error %d)", err);
        HitboxDebug::logTransform(nameStr, false);
        return;
    }

    std::string targetSig = "L" + nameStr + ";";
    std::replace(targetSig.begin(), targetSig.end(), '.', '/');

    std::string notchSig = "";
    if (nameStr == "net.minecraft.client.renderer.entity.RenderManager") {
        notchSig = "Lbiu;";
    } else if (nameStr == "net.minecraft.client.renderer.RenderGlobal") {
        notchSig = "Lbfr;";
    }

    jclass targetClass = nullptr;
    for (jint i = 0; i < classCount; i++) {
        char* sig = nullptr;
        err = s_jvmti->GetClassSignature(classes[i], &sig, nullptr);
        if (err == JVMTI_ERROR_NONE && sig) {
            if (targetSig == sig || (!notchSig.empty() && notchSig == sig)) {
                targetClass = classes[i];
                s_jvmti->Deallocate((unsigned char*)sig);
                break;
            }
            s_jvmti->Deallocate((unsigned char*)sig);
        }
    }

    if (targetClass) {
        if (getClassLoaderMethod) {
            jobject loader = env->CallObjectMethod(targetClass, getClassLoaderMethod);
            defineAndRegisterHitboxHook(env, loader, nameStr.c_str());
            if (loader) env->DeleteLocalRef(loader);
        }

        jvmtiError retransErr = s_jvmti->RetransformClasses(1, &targetClass);
        if (retransErr != JVMTI_ERROR_NONE) {
            Logger::error("[JavaHook] Failed to retransform class %s (error %d)", nameStr.c_str(), retransErr);
            HitboxDebug::logTransform(nameStr, false);
            HitboxDebug::log("Fallback retransform failed for %s (error %d)", nameStr.c_str(), retransErr);
        } else {
            Logger::info("[JavaHook] Retransformed class %s", nameStr.c_str());
            HitboxDebug::logTransform(nameStr, true);
        }
    } else {
        Logger::error("[JavaHook] Could not find loaded class to retransform: %s", nameStr.c_str());
        HitboxDebug::logTransform(nameStr, false);
    }

    s_jvmti->Deallocate((unsigned char*)classes);
}

extern "C" {
JNIEXPORT jboolean JNICALL Java_net_ovson_api_hook_HitboxHook_isTeamColoredHitboxesEnabled(JNIEnv* env, jclass clazz) {
    return Config::isTeamColoredHitboxesEnabled() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_net_ovson_api_hook_HitboxHook_resolveBoxColor(JNIEnv* env, jclass clazz, jobject bb, jint r, jint g, jint b) {
    if (!env || !bb) return -1;
    uint32_t col = OVson::Utils::resolveBoxColor(env, bb, (uint32_t)-1);
    return (col != (uint32_t)-1) ? static_cast<jint>(col) : -1;
}

JNIEXPORT jint JNICALL Java_net_ovson_api_hook_HitboxHook_resolveEntityColor(JNIEnv* env, jclass clazz, jobject entity) {
    if (!env || !entity) return -1;
    uint32_t col = OVson::Utils::resolvePlayerTeamColor(env, entity);
    return (col != (uint32_t)-1) ? static_cast<jint>(col & 0xFFFFFF) : -1;
}

static int s_entityDepth = 0;
static jint s_entityColor = -1;

JNIEXPORT void JNICALL Java_net_ovson_api_hook_HitboxHook_beginEntity(JNIEnv* env, jclass clazz, jint color) {
    if (s_entityDepth > 8) s_entityDepth = 0;  // an end was skipped by an exception
    if (s_entityDepth == 0 || color != -1) s_entityColor = color;
    ++s_entityDepth;
}

JNIEXPORT void JNICALL Java_net_ovson_api_hook_HitboxHook_endEntity(JNIEnv* env, jclass clazz) {
    if (s_entityDepth > 0 && --s_entityDepth == 0) s_entityColor = -1;
}

JNIEXPORT jint JNICALL Java_net_ovson_api_hook_HitboxHook_currentEntityColor(JNIEnv* env, jclass clazz) {
    return s_entityDepth > 0 ? s_entityColor : -2;
}

JNIEXPORT void JNICALL Java_net_ovson_api_hook_HitboxHook_debugLog(JNIEnv* env, jclass clazz, jstring jmsg) {
    if (!env || !jmsg) return;
    const char* chars = env->GetStringUTFChars(jmsg, nullptr);
    if (chars) {
        HitboxDebug::log("%s", chars);
        env->ReleaseStringUTFChars(jmsg, chars);
    }
}
}

void initialize() {
    if (!lc || !lc->vm) return;

    Logger::info("[JavaHook] Initializing JVMTI bytecode hook system...");
    if (JNIEnv* penv = lc->getEnv()) publishRuntimeNames(penv);

    jint res = lc->vm->GetEnv(reinterpret_cast<void**>(&s_jvmti), JVMTI_VERSION_1_2);
    if (res != JNI_OK || !s_jvmti) {
        Logger::error("[JavaHook] Failed to get JVMTI environment (error %d)", res);
        return;
    }

    jvmtiCapabilities caps = {};
    caps.can_generate_all_class_hook_events = 1;
    caps.can_retransform_classes = 1;
    caps.can_redefine_classes = 1;
    jvmtiError err = s_jvmti->AddCapabilities(&caps);
    if (err != JVMTI_ERROR_NONE) {
        Logger::error("[JavaHook] Failed to add JVMTI capabilities (error %d)", err);
        s_jvmti = nullptr;
        return;
    }

    jvmtiEventCallbacks callbacks = {};
    callbacks.ClassFileLoadHook = classFileLoadHookCallback;
    err = s_jvmti->SetEventCallbacks(&callbacks, sizeof(callbacks));
    if (err != JVMTI_ERROR_NONE) {
        Logger::error("[JavaHook] Failed to set event callbacks (error %d)", err);
        s_jvmti = nullptr;
        return;
    }

    err = s_jvmti->SetEventNotificationMode(JVMTI_ENABLE,
                                             JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
    if (err != JVMTI_ERROR_NONE) {
        Logger::error("[JavaHook] Failed to enable ClassFileLoadHook (error %d)", err);
        s_jvmti = nullptr;
        return;
    }

    const std::wstring jarPath = PluginLoader::hooksJar();
    if (!jarPath.empty()) {
        std::string path = fs::path(jarPath).string();
        jvmtiError bErr = s_jvmti->AddToBootstrapClassLoaderSearch(path.c_str());
        jvmtiError sErr = s_jvmti->AddToSystemClassLoaderSearch(path.c_str());
        HitboxDebug::log("hook classes: bootstrap %d, system %d (%s)", bErr, sErr, path.c_str());
        if (bErr != JVMTI_ERROR_NONE) Logger::error("[JavaHook] hook classes not added to the bootstrap loader (error %d)", bErr);
    }

    JNIEnv* env = lc->getEnv();
    if (env) {
        defineAndRegisterHitboxHook(env, nullptr, "Bootstrap");

        jobject apiLoader = PluginLoader::getAPIClassLoader();
        if (apiLoader) {
            defineAndRegisterHitboxHook(env, apiLoader, "apiLoader");
        }

        jclass classClsInit = env->FindClass("java/lang/Class");
        jmethodID getLoaderInit = classClsInit ? env->GetMethodID(classClsInit, "getClassLoader", "()Ljava/lang/ClassLoader;") : nullptr;
        if (classClsInit) env->DeleteLocalRef(classClsInit);
        if (getLoaderInit) {
            const char* probeClasses[] = {
                "net.minecraft.client.Minecraft", "ave",
                "net.minecraft.client.renderer.entity.RenderManager", "biu"
            };
            for (const char* pc : probeClasses) {
                jclass clsProbe = lc->GetClass(pc);
                if (clsProbe) {
                    jobject pLoader = env->CallObjectMethod(clsProbe, getLoaderInit);
                    if (pLoader) {
                        defineWorldRenderHook(env, pLoader);
                        defineCullHook(env, pLoader);
                        defineAndRegisterHitboxHook(env, pLoader, pc);
                        env->DeleteLocalRef(pLoader);
                    }
                }
            }
        }
        jclass cls = nullptr;
        jmethodID loadClassMethod = nullptr;
        if (apiLoader) {
            jclass clsLoaderClass = env->GetObjectClass(apiLoader);
            loadClassMethod = env->GetMethodID(clsLoaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
            env->DeleteLocalRef(clsLoaderClass);
            if (loadClassMethod) {
                jstring jName = env->NewStringUTF("net.ovson.api.hook.TransformerRegistry");
                cls = (jclass)env->CallObjectMethod(apiLoader, loadClassMethod, jName);
                env->DeleteLocalRef(jName);
                if (env->ExceptionCheck()) {
                    env->ExceptionClear();
                    cls = nullptr;
                }
            }
        }

        if (cls) {
            s_transformerClass = (jclass)env->NewGlobalRef(cls);
            s_transformMethod = env->GetStaticMethodID(cls, "transform",
                "(Ljava/lang/String;[B)[B");
            env->DeleteLocalRef(cls);

            if (!s_transformMethod) {
                Logger::error("[JavaHook] TransformerRegistry.transform() method not found!");
                env->DeleteGlobalRef(s_transformerClass);
                s_transformerClass = nullptr;
            } else {
                JNINativeMethod registryNatives[] = {
                    {(char*)"retransform", (char*)"(Ljava/lang/String;)V", (void*)&Java_net_ovson_api_hook_TransformerRegistry_retransform}
                };
                jint nativeRes = env->RegisterNatives(s_transformerClass, registryNatives, 1);
                if (nativeRes != JNI_OK || env->ExceptionCheck()) {
                    Logger::error("[JavaHook] Failed to register natives for TransformerRegistry!");
                    if (env->ExceptionCheck()) env->ExceptionClear();
                } else {
                    Logger::info("[JavaHook] Registered native retransform method for TransformerRegistry.");
                }

                jmethodID clearMethod = env->GetStaticMethodID(s_transformerClass, "clear", "()V");
                if (clearMethod) {
                    env->CallStaticVoidMethod(s_transformerClass, clearMethod);
                    HitboxDebug::log("Cleared previous transformers from TransformerRegistry");
                }

                redefineLoadedClass(s_jvmti, env, "net/ovson/api/hook/HitboxHook", HitboxHook_class, (jint)HitboxHook_class_len);
                redefineLoadedClass(s_jvmti, env, "net/ovson/api/hook/RenderManagerTransformer", RenderManagerTransformer_class, (jint)RenderManagerTransformer_class_len);

                jmethodID regMethod = env->GetStaticMethodID(s_transformerClass, "register", "(Lnet/ovson/api/hook/ClassTransformer;)V");
                if (regMethod && apiLoader && loadClassMethod) {
                    jstring jTransName = env->NewStringUTF("net.ovson.api.hook.RenderManagerTransformer");
                    jclass rTransCls = (jclass)env->CallObjectMethod(apiLoader, loadClassMethod, jTransName);
                    env->DeleteLocalRef(jTransName);
                    if (rTransCls) {
                        jmethodID rTransCtor = env->GetMethodID(rTransCls, "<init>", "()V");
                        if (rTransCtor) {
                            jobject rTransObj = env->NewObject(rTransCls, rTransCtor);
                            if (rTransObj) {
                                env->CallStaticVoidMethod(s_transformerClass, regMethod, rTransObj);
                                env->DeleteLocalRef(rTransObj);
                                Logger::info("[JavaHook] Registered RenderManagerTransformer with TransformerRegistry.");
                            }
                        }
                        env->DeleteLocalRef(rTransCls);
                    }
                }


                if (regMethod && apiLoader && loadClassMethod && s_worldHookDefined) {
                    jstring jName = env->NewStringUTF("net.ovson.api.hook.WorldRenderTransformer");
                    jclass wCls = (jclass)env->CallObjectMethod(apiLoader, loadClassMethod, jName);
                    env->DeleteLocalRef(jName);
                    if (env->ExceptionCheck()) { env->ExceptionClear(); wCls = nullptr; }
                    if (wCls) {
                        jmethodID ctor = env->GetMethodID(wCls, "<init>", "()V");
                        jobject wObj = ctor ? env->NewObject(wCls, ctor) : nullptr;
                        if (wObj) {
                            env->CallStaticVoidMethod(s_transformerClass, regMethod, wObj);
                            env->DeleteLocalRef(wObj);
                            Logger::info("[JavaHook] Registered WorldRenderTransformer.");
                            const char* worldTargets[] = {"net.minecraft.client.renderer.EntityRenderer", "bfk"};
                            for (const char* t : worldTargets) {
                                jstring jt = env->NewStringUTF(t);
                                Java_net_ovson_api_hook_TransformerRegistry_retransform(env, nullptr, jt);
                                env->DeleteLocalRef(jt);
                            }
                        }
                        if (env->ExceptionCheck()) env->ExceptionClear();
                        env->DeleteLocalRef(wCls);
                    }
                }

                if (regMethod && apiLoader && loadClassMethod && s_cullHookClass) {
                    jstring jName = env->NewStringUTF("net.ovson.api.hook.CullTransformer");
                    jclass cCls = (jclass)env->CallObjectMethod(apiLoader, loadClassMethod, jName);
                    env->DeleteLocalRef(jName);
                    if (env->ExceptionCheck()) { env->ExceptionClear(); cCls = nullptr; }
                    if (cCls) {
                        jmethodID ctor = env->GetMethodID(cCls, "<init>", "()V");
                        jobject cObj = ctor ? env->NewObject(cCls, ctor) : nullptr;
                        if (cObj) {
                            env->CallStaticVoidMethod(s_transformerClass, regMethod, cObj);
                            env->DeleteLocalRef(cObj);
                            Logger::info("[JavaHook] Registered CullTransformer.");
                            const char* tileTargets[] = {
                                "net.minecraft.client.renderer.tileentity.TileEntityRendererDispatcher", "bhc"};
                            for (const char* t : tileTargets) {
                                jstring jt = env->NewStringUTF(t);
                                Java_net_ovson_api_hook_TransformerRegistry_retransform(env, nullptr, jt);
                                env->DeleteLocalRef(jt);
                            }
                            jmethodID pS = env->GetStaticMethodID(s_cullHookClass, "profStart", "(Ljava/lang/String;)V");
                            if (env->ExceptionCheck()) { env->ExceptionClear(); pS = nullptr; }
                            jmethodID pE = env->GetStaticMethodID(s_cullHookClass, "profEnd", "()V");
                            if (env->ExceptionCheck()) { env->ExceptionClear(); pE = nullptr; }
                            jmethodID pES = env->GetStaticMethodID(s_cullHookClass, "profEndStart", "(Ljava/lang/String;)V");
                            if (env->ExceptionCheck()) { env->ExceptionClear(); pES = nullptr; }
                            if (pS && pE && pES) {
                                const char* profTargets[] = {"net.minecraft.profiler.Profiler", "nt"};
                                for (const char* t : profTargets) {
                                    jstring jt = env->NewStringUTF(t);
                                    Java_net_ovson_api_hook_TransformerRegistry_retransform(env, nullptr, jt);
                                    env->DeleteLocalRef(jt);
                                }
                            } else {
                                Logger::info("[JavaHook] CullHook from an earlier injection has no profiler "
                                             "hooks; restart the game for the frame breakdown");
                            }
                        }
                        if (env->ExceptionCheck()) env->ExceptionClear();
                        env->DeleteLocalRef(cCls);
                    }
                }

                if (regMethod && apiLoader && loadClassMethod) {
                    jstring jName = env->NewStringUTF("net.ovson.api.hook.NametagTransformer");
                    jclass nCls = (jclass)env->CallObjectMethod(apiLoader, loadClassMethod, jName);
                    env->DeleteLocalRef(jName);
                    if (env->ExceptionCheck()) { env->ExceptionClear(); nCls = nullptr; }
                    if (nCls) {
                        jmethodID ctor = env->GetMethodID(nCls, "<init>", "()V");
                        jobject nObj = ctor ? env->NewObject(nCls, ctor) : nullptr;
                        if (nObj) {
                            env->CallStaticVoidMethod(s_transformerClass, regMethod, nObj);
                            env->DeleteLocalRef(nObj);
                            Logger::info("[JavaHook] Registered NametagTransformer.");
                            hookNametags(env);
                        }
                        if (env->ExceptionCheck()) env->ExceptionClear();
                        env->DeleteLocalRef(nCls);
                    }
                }

                const char* targetsToRetransform[] = {
                    "net.badlion.client.mods.render.Hitboxes",
                    "net.minecraft.client.renderer.entity.RenderManager",
                    "biu",
                    "net.minecraft.client.renderer.RenderGlobal",
                    "bfr"
                };
                for (const char* tName : targetsToRetransform) {
                    jstring jName = env->NewStringUTF(tName);
                    Java_net_ovson_api_hook_TransformerRegistry_retransform(env, nullptr, jName);
                    env->DeleteLocalRef(jName);
                }
            }
        } else {
            Logger::info("[JavaHook] TransformerRegistry class not found (plugins may register later).");
            if (env->ExceptionCheck()) env->ExceptionClear();
        }
    }

    s_active = true;
    installPluginHooks(env);
    Logger::info("[JavaHook] JVMTI bytecode hook system active. Transformer: %s",
                 s_transformerClass ? "ready" : "pending");
}

void shutdown() {
    // the hook's natives stay bound (classes cannot be unloaded): stop them
    MotionBlur::shutdown();
    if (s_worldHookClass) {
        if (JNIEnv* e = lc ? lc->getEnv() : nullptr) {
            jfieldID bound = e->GetStaticFieldID(s_worldHookClass, "blurBound", "Z");
            if (e->ExceptionCheck()) { e->ExceptionClear(); bound = nullptr; }
            if (bound) e->SetStaticBooleanField(s_worldHookClass, bound, JNI_FALSE);
            e->DeleteGlobalRef(s_worldHookClass);
        }
        s_worldHookClass = nullptr;
    }
    if (!s_jvmti) return;

    Logger::info("[JavaHook] Shutting down... (%d classes transformed)", s_transformCount.load());

    // the injected culling / name tag calls stay in Minecraft's classes; switch them off
    FpsBoost::shutdown();
    OVson::NameTagRenderer::shutdown();
    if (s_cullHookClass) {
        if (JNIEnv* e = lc ? lc->getEnv() : nullptr) e->DeleteGlobalRef(s_cullHookClass);
        s_cullHookClass = nullptr;
    }

    s_jvmti->SetEventNotificationMode(JVMTI_DISABLE,
                                       JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);

    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    OVson::Utils::resetBoxColorState(env);

    if (s_transformerClass) {
        if (env) {
            env->DeleteGlobalRef(s_transformerClass);
        }
        s_transformerClass = nullptr;
        s_transformMethod = nullptr;
    }

    s_jvmti->DisposeEnvironment();

    s_active = false;
    s_jvmti = nullptr;
}

bool isActive() {
    return s_active;
}

int getTransformCount() {
    return s_transformCount.load();
}

} // namespace JavaHook
