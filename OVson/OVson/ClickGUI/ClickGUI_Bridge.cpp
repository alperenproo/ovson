#include "ClickGUI_Bridge.h"
#include "../Java.h"
#include "../Plugins/PluginLoader.h"
#include "../Utils/Logger.h"
#include "ClickGUI.h"
#include <algorithm>

namespace ClickGUIBridge {

static std::vector<CustomJavaModule> s_cachedJavaModules;

const std::vector<CustomJavaModule>& getCachedModules() {
    if (s_cachedJavaModules.empty()) {
        s_cachedJavaModules = fetchCustomModules();
    }
    return s_cachedJavaModules;
}

void clearCache() {
    freeCustomModules(s_cachedJavaModules);
    s_cachedJavaModules.clear();
}

static std::string JStringToStdString(JNIEnv* env, jstring jStr) {
    if (!jStr) return "";
    const char* chars = env->GetStringUTFChars(jStr, nullptr);
    std::string ret(chars ? chars : "");
    if (chars) env->ReleaseStringUTFChars(jStr, chars);
    return ret;
}

JNIEXPORT void JNICALL Java_net_ovson_api_clickgui_ClickGUI_registerModuleNative
  (JNIEnv *env, jclass cls, jobject moduleObj)
{
    Logger::info("[ClickGUIBridge] Java registered a custom module!");
    clearCache();
    Render::ClickGUI::resetLayoutB();
}

static void JNICALL ClickGUI_close(JNIEnv*, jclass) { Render::ClickGUI::setOpen(false); }

void registerNatives(JNIEnv* env, jclass cls) {
    if (!cls) return;

    JNINativeMethod methods[] = {
        {(char*)"registerModuleNative", (char*)"(Lnet/ovson/api/clickgui/CustomModule;)V", (void*)&Java_net_ovson_api_clickgui_ClickGUI_registerModuleNative},
        {(char*)"close0", (char*)"()V", (void*)&ClickGUI_close}
    };

    jint res = PluginLoader::registerNativesSafe(env, cls, methods, 2, "ClickGUI") == 2 ? JNI_OK : JNI_ERR;
    if (res != JNI_OK || env->ExceptionCheck()) {
        Logger::error("[ClickGUIBridge] Failed to register ClickGUI native methods!");
        if (env->ExceptionCheck()) env->ExceptionClear();
    } else {
        Logger::info("[ClickGUIBridge] Registered ClickGUI native methods successfully.");
    }
}

static void parseSetting(JNIEnv* env, jobject settingObj, int depth, std::vector<CustomJavaSetting>& out) {
    jclass settingCls = env->GetObjectClass(settingObj);
    jmethodID sGetNameM = env->GetMethodID(settingCls, "getName", "()Ljava/lang/String;");
    jmethodID sGetKindM = env->GetMethodID(settingCls, "getKind", "()Ljava/lang/String;");
    if (!sGetNameM || !sGetKindM) {
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->DeleteLocalRef(settingCls);
        return;
    }

    CustomJavaSetting set;
    set.settingObj = env->NewGlobalRef(settingObj);
    set.depth = depth;

    jstring jsName = (jstring)env->CallObjectMethod(settingObj, sGetNameM);
    set.name = JStringToStdString(env, jsName);
    if (jsName) env->DeleteLocalRef(jsName);

    jstring jsKind = (jstring)env->CallObjectMethod(settingObj, sGetKindM);
    set.kind = JStringToStdString(env, jsKind);
    if (jsKind) env->DeleteLocalRef(jsKind);

    if (set.kind == "slider") {
        jmethodID getMinM = env->GetMethodID(settingCls, "getMin", "()F");
        jmethodID getMaxM = env->GetMethodID(settingCls, "getMax", "()F");
        set.minVal = getMinM ? env->CallFloatMethod(settingObj, getMinM) : 0.0f;
        set.maxVal = getMaxM ? env->CallFloatMethod(settingObj, getMaxM) : 1.0f;
    } else if (set.kind == "choice") {
        jmethodID getChoicesM = env->GetMethodID(settingCls, "getChoices", "()[Ljava/lang/String;");
        jobjectArray choicesArr = getChoicesM ? (jobjectArray)env->CallObjectMethod(settingObj, getChoicesM) : nullptr;
        if (choicesArr) {
            jsize len = env->GetArrayLength(choicesArr);
            for (jsize k = 0; k < len; k++) {
                jstring jChoice = (jstring)env->GetObjectArrayElement(choicesArr, k);
                set.choices.push_back(JStringToStdString(env, jChoice));
                if (jChoice) env->DeleteLocalRef(jChoice);
            }
            env->DeleteLocalRef(choicesArr);
        }
    }
    const bool isGroup = set.kind == "group";
    out.push_back(set);

    if (isGroup && depth < 4) {
        jmethodID getChildrenM = Remap::methodID(env, settingCls, "getChildren", "()Ljava/util/List;");
        jobject children = getChildrenM ? env->CallObjectMethod(settingObj, getChildrenM) : nullptr;
        if (children) {
            jclass lc2 = env->GetObjectClass(children);
            jmethodID sizeM = env->GetMethodID(lc2, "size", "()I");
            jmethodID getM = env->GetMethodID(lc2, "get", "(I)Ljava/lang/Object;");
            const int n = (sizeM && getM) ? env->CallIntMethod(children, sizeM) : 0;
            for (int i = 0; i < n; i++) {
                jobject child = env->CallObjectMethod(children, getM, i);
                if (!child) continue;
                parseSetting(env, child, depth + 1, out);
                env->DeleteLocalRef(child);
            }
            env->DeleteLocalRef(lc2);
            env->DeleteLocalRef(children);
        }
    }
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(settingCls);
}

std::vector<CustomJavaModule> fetchCustomModules() {
    std::vector<CustomJavaModule> result;
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env) return result;

    jobject classLoader = PluginLoader::getAPIClassLoader();
    if (!classLoader) return result;

    jclass guiCls = PluginLoader::loadAPIClass(env, "net.ovson.api.clickgui.ClickGUI");
    if (!guiCls) return result;

    jmethodID getModulesM = Remap::staticMethodID(env, guiCls, "getCustomModules", "()Ljava/util/List;");
    if (!getModulesM) {
        env->DeleteLocalRef(guiCls);
        return result;
    }

    jobject listObj = env->CallStaticObjectMethod(guiCls, getModulesM);
    env->DeleteLocalRef(guiCls);
    if (!listObj) return result;

    jclass listCls = env->GetObjectClass(listObj);
    jmethodID sizeM = env->GetMethodID(listCls, "size", "()I");
    jmethodID getM = env->GetMethodID(listCls, "get", "(I)Ljava/lang/Object;");

    int count = env->CallIntMethod(listObj, sizeM);
    for (int i = 0; i < count; i++) {
        jobject moduleObj = env->CallObjectMethod(listObj, getM, i);
        if (!moduleObj) continue;

        jclass moduleCls = env->GetObjectClass(moduleObj);
        jmethodID getNameM = env->GetMethodID(moduleCls, "getName", "()Ljava/lang/String;");
        jmethodID getCategoryM = Remap::methodID(env, moduleCls, "getCategory", "()Ljava/lang/String;");
        jmethodID getDescM = Remap::methodID(env, moduleCls, "getDescription", "()Ljava/lang/String;");
        jmethodID isEnabledM = Remap::methodID(env, moduleCls, "isEnabled", "()Z");
        jmethodID getSettingsM = Remap::methodID(env, moduleCls, "getSettings", "()Ljava/util/List;");

        CustomJavaModule mod;
        mod.moduleObj = env->NewGlobalRef(moduleObj);

        jstring jName = (jstring)env->CallObjectMethod(moduleObj, getNameM);
        mod.name = JStringToStdString(env, jName);
        if (jName) env->DeleteLocalRef(jName);

        jstring jCat = (jstring)env->CallObjectMethod(moduleObj, getCategoryM);
        mod.category = JStringToStdString(env, jCat);
        if (jCat) env->DeleteLocalRef(jCat);

        jstring jDesc = (jstring)env->CallObjectMethod(moduleObj, getDescM);
        mod.description = JStringToStdString(env, jDesc);
        if (jDesc) env->DeleteLocalRef(jDesc);

        mod.enabled = env->CallBooleanMethod(moduleObj, isEnabledM);

        jobject settingsListObj = env->CallObjectMethod(moduleObj, getSettingsM);
        if (settingsListObj) {
            jclass sListCls = env->GetObjectClass(settingsListObj);
            jmethodID sSizeM = env->GetMethodID(sListCls, "size", "()I");
            jmethodID sGetM = env->GetMethodID(sListCls, "get", "(I)Ljava/lang/Object;");

            int sCount = env->CallIntMethod(settingsListObj, sSizeM);
            for (int j = 0; j < sCount; j++) {
                jobject settingObj = env->CallObjectMethod(settingsListObj, sGetM, j);
                if (!settingObj) continue;
                parseSetting(env, settingObj, 0, mod.settings);
                env->DeleteLocalRef(settingObj);
            }
            env->DeleteLocalRef(sListCls);
            env->DeleteLocalRef(settingsListObj);
        }

        result.push_back(mod);
        env->DeleteLocalRef(moduleCls);
        env->DeleteLocalRef(moduleObj);
    }

    env->DeleteLocalRef(listCls);
    env->DeleteLocalRef(listObj);

    if (env->ExceptionCheck()) env->ExceptionClear();
    return result;
}

void freeCustomModules(std::vector<CustomJavaModule>& modules) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env) return;

    for (auto& mod : modules) {
        if (mod.moduleObj) {
            env->DeleteGlobalRef(mod.moduleObj);
            mod.moduleObj = nullptr;
        }
        for (auto& set : mod.settings) {
            if (set.settingObj) {
                env->DeleteGlobalRef(set.settingObj);
                set.settingObj = nullptr;
            }
        }
    }
}

bool hasCustomModules() {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env) return false;

    jobject classLoader = PluginLoader::getAPIClassLoader();
    if (!classLoader) return false;

    jclass guiCls = PluginLoader::loadAPIClass(env, "net.ovson.api.clickgui.ClickGUI");
    if (!guiCls) return false;

    jmethodID getModulesM = Remap::staticMethodID(env, guiCls, "getCustomModules", "()Ljava/util/List;");
    if (!getModulesM) {
        env->DeleteLocalRef(guiCls);
        return false;
    }

    jobject listObj = env->CallStaticObjectMethod(guiCls, getModulesM);
    env->DeleteLocalRef(guiCls);
    if (!listObj) return false;

    jclass listCls = env->GetObjectClass(listObj);
    jmethodID sizeM = env->GetMethodID(listCls, "size", "()I");
    int count = env->CallIntMethod(listObj, sizeM);

    env->DeleteLocalRef(listCls);
    env->DeleteLocalRef(listObj);
    if (env->ExceptionCheck()) env->ExceptionClear();

    return count > 0;
}

void setModuleEnabled(jobject moduleObj, bool enabled) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !moduleObj) return;

    jclass cls = env->GetObjectClass(moduleObj);
    jmethodID setEn = Remap::methodID(env, cls, "setEnabled", "(Z)V");
    if (setEn) {
        env->CallVoidMethod(moduleObj, setEn, enabled ? JNI_TRUE : JNI_FALSE);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

void setToggleValue(jobject settingObj, bool val) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return;

    jclass cls = env->GetObjectClass(settingObj);
    jmethodID setVal = Remap::methodID(env, cls, "setValue", "(Z)V");
    if (setVal) {
        env->CallVoidMethod(settingObj, setVal, val ? JNI_TRUE : JNI_FALSE);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

void setSliderValue(jobject settingObj, float val) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return;

    jclass cls = env->GetObjectClass(settingObj);
    jmethodID setVal = Remap::methodID(env, cls, "setValue", "(F)V");
    if (setVal) {
        env->CallVoidMethod(settingObj, setVal, val);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

void setChoiceValue(jobject settingObj, const std::string& val) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return;

    jclass cls = env->GetObjectClass(settingObj);
    jmethodID setVal = Remap::methodID(env, cls, "setValue", "(Ljava/lang/String;)V");
    if (setVal) {
        jstring jval = env->NewStringUTF(val.c_str());
        env->CallVoidMethod(settingObj, setVal, jval);
        env->DeleteLocalRef(jval);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

void setInputValue(jobject settingObj, const std::string& val) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return;

    jclass cls = env->GetObjectClass(settingObj);
    jmethodID setVal = Remap::methodID(env, cls, "setValue", "(Ljava/lang/String;)V");
    if (setVal) {
        jstring jval = env->NewStringUTF(val.c_str());
        env->CallVoidMethod(settingObj, setVal, jval);
        env->DeleteLocalRef(jval);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

bool getToggleValue(jobject settingObj) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return false;

    jclass cls = env->GetObjectClass(settingObj);
    jmethodID getVal = env->GetMethodID(cls, "getValue", "()Z");
    bool ret = false;
    if (getVal) {
        ret = env->CallBooleanMethod(settingObj, getVal);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
    return ret;
}

float getSliderValue(jobject settingObj) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return 0.0f;

    jclass cls = env->GetObjectClass(settingObj);
    jmethodID getVal = env->GetMethodID(cls, "getValue", "()F");
    float ret = 0.0f;
    if (getVal) {
        ret = env->CallFloatMethod(settingObj, getVal);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
    return ret;
}

std::string getChoiceValue(jobject settingObj) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return "";

    jclass cls = env->GetObjectClass(settingObj);
    jmethodID getVal = env->GetMethodID(cls, "getValue", "()Ljava/lang/String;");
    std::string ret = "";
    if (getVal) {
        jstring jval = (jstring)env->CallObjectMethod(settingObj, getVal);
        ret = JStringToStdString(env, jval);
        if (jval) env->DeleteLocalRef(jval);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
    return ret;
}

std::string getInputValue(jobject settingObj) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return "";

    jclass cls = env->GetObjectClass(settingObj);
    jmethodID getVal = env->GetMethodID(cls, "getValue", "()Ljava/lang/String;");
    std::string ret = "";
    if (getVal) {
        jstring jval = (jstring)env->CallObjectMethod(settingObj, getVal);
        ret = JStringToStdString(env, jval);
        if (jval) env->DeleteLocalRef(jval);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
    return ret;
}

unsigned int getColorValue(jobject settingObj) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return 0xFFFFFFFFu;
    jclass cls = env->GetObjectClass(settingObj);
    jmethodID m = env->GetMethodID(cls, "getARGB", "()I");
    unsigned int ret = m ? (unsigned int)env->CallIntMethod(settingObj, m) : 0xFFFFFFFFu;
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(cls);
    return ret;
}

void setColorValue(jobject settingObj, unsigned int argb) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return;
    jclass cls = env->GetObjectClass(settingObj);
    jmethodID m = env->GetMethodID(cls, "setARGB", "(I)V");
    if (m) env->CallVoidMethod(settingObj, m, (jint)argb);
    if (env->ExceptionCheck()) env->ExceptionClear();
    env->DeleteLocalRef(cls);
}

int getKeybindValue(jobject settingObj) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return 0;
    jclass cls = env->GetObjectClass(settingObj);
    jmethodID getVal = env->GetMethodID(cls, "getValue", "()I");
    int ret = getVal ? env->CallIntMethod(settingObj, getVal) : 0;
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
    return ret;
}

void setKeybindValue(jobject settingObj, int lwjglKey) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return;
    jclass cls = env->GetObjectClass(settingObj);
    jmethodID setVal = Remap::methodID(env, cls, "setValue", "(I)V");
    if (setVal) env->CallVoidMethod(settingObj, setVal, (jint)lwjglKey);
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

int vkToLwjgl(int vk) {
    UINT scan = MapVirtualKeyA((UINT)vk, MAPVK_VK_TO_VSC);
    switch (vk) {
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
    case VK_PRIOR: case VK_NEXT: case VK_HOME: case VK_END:
    case VK_INSERT: case VK_DELETE: case VK_DIVIDE:
    case VK_RCONTROL: case VK_RMENU: case VK_LWIN: case VK_RWIN: case VK_APPS:
        scan |= 0x80;
        break;
    default:
        break;
    }
    return (int)(scan & 0xFF);
}

std::string lwjglKeyName(int lwjglKey) {
    if (lwjglKey <= 0) return "None";
    LONG lParam = ((LONG)(lwjglKey & 0x7F) << 16) | ((lwjglKey & 0x80) ? (1L << 24) : 0L);
    char name[64] = {0};
    if (GetKeyNameTextA(lParam, name, sizeof(name)) > 0) return name;
    return "Key " + std::to_string(lwjglKey);
}

void clickButton(jobject settingObj) {
    JNIEnv* env = lc ? lc->getEnv() : nullptr;
    if (!env || !settingObj) return;

    jclass cls = env->GetObjectClass(settingObj);
    jmethodID clickM = env->GetMethodID(cls, "click", "()V");
    if (clickM) {
        env->CallVoidMethod(settingObj, clickM);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

void requestLayoutRefresh() {
    clearCache();
    Render::ClickGUI::resetLayoutB();
}

} // namespace ClickGUIBridge

namespace ClickGUIBridge {

bool isTyping() {
    for (const auto& mod : getCachedModules())
        for (const auto& set : mod.settings)
            if (set.typingState) return true;
    return false;
}

void commitInput() {
    for (auto& mod : const_cast<std::vector<CustomJavaModule>&>(getCachedModules()))
        for (auto& set : mod.settings) {
            if (!set.typingState) continue;
            set.typingState = false;
            setInputValue(set.settingObj, set.inputBuf);
        }
}

}
