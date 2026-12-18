#include "AdvancedAPI_Bridge.h"
#include "PluginLoader.h"
#include "../Render/NotificationManager.h"
#include <string>
#include <Windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")


namespace AdvancedAPIBridge {

    static std::string jstringToString(JNIEnv* env, jstring jstr) {
        if (!jstr) return "";
        const char* chars = env->GetStringUTFChars(jstr, nullptr);
        std::string result(chars);
        env->ReleaseStringUTFChars(jstr, chars);
        return result;
    }

    void JNICALL sendNotification(JNIEnv* env, jclass clazz, jstring jtitle, jstring jmessage, jint type, jfloat duration) {
        std::string title = jstringToString(env, jtitle);
        std::string msg = jstringToString(env, jmessage);
        
        Render::NotificationType nType = Render::NotificationType::Info;
        if(type == 1) nType = Render::NotificationType::Success;
        else if(type == 2) nType = Render::NotificationType::Warning;
        else if(type == 3) nType = Render::NotificationType::Error;

        Render::NotificationManager::getInstance()->add(title, msg, nType, duration);
    }

    static const JNINativeMethod notificationMethods[] = {
        {(char*)"sendNotification", (char*)"(Ljava/lang/String;Ljava/lang/String;IF)V", (void*)sendNotification}
    };

    void registerNatives(JNIEnv* env, jclass cls) {
        PluginLoader::registerNativesSafe(env, cls, notificationMethods, (int)(sizeof(notificationMethods)/sizeof(notificationMethods[0])), "NotificationAPI");
    }

    jstring JNICALL getClipboard(JNIEnv* env, jclass clazz) {
        if (!OpenClipboard(nullptr)) return env->NewStringUTF("");
        HANDLE hData = GetClipboardData(CF_TEXT);
        std::string result = "";
        if (hData != nullptr) {
            char* pszText = static_cast<char*>(GlobalLock(hData));
            if (pszText != nullptr) {
                result = pszText;
                GlobalUnlock(hData);
            }
        }
        CloseClipboard();
        return env->NewStringUTF(result.c_str());
    }

    void JNICALL setClipboard(JNIEnv* env, jclass clazz, jstring jtext) {
        std::string text = jstringToString(env, jtext);
        if (!OpenClipboard(nullptr)) return;
        EmptyClipboard();
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, text.size() + 1);
        if (hMem) {
            memcpy(GlobalLock(hMem), text.c_str(), text.size() + 1);
            GlobalUnlock(hMem);
            SetClipboardData(CF_TEXT, hMem);
        }
        CloseClipboard();
    }

    static const JNINativeMethod audioMethods[] = {
        {(char*)"getClipboard", (char*)"()Ljava/lang/String;", (void*)getClipboard},
        {(char*)"setClipboard", (char*)"(Ljava/lang/String;)V", (void*)setClipboard}
    };

    void registerAudioNatives(JNIEnv* env, jclass cls) {
        PluginLoader::registerNativesSafe(env, cls, audioMethods, (int)(sizeof(audioMethods)/sizeof(audioMethods[0])), "AudioAPI");
    }

}
