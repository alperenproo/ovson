#include "ChatAPI_Bridge.h"
#include "../Plugins/PluginLoader.h"
#include "../Java.h"
#include "ChatSDK.h"
#include "Commands.h"
#include "../Config/Config.h"
#include <string>

static std::string JStringToStdString(JNIEnv* env, jstring jStr) {
    if (!jStr) return "";
    const char* chars = env->GetStringUTFChars(jStr, nullptr);
    std::string ret(chars);
    env->ReleaseStringUTFChars(jStr, chars);
    return ret;
}


JNIEXPORT void JNICALL Java_net_ovson_api_chat_ChatAPI_sendChatMessage
  (JNIEnv *env, jclass cls, jstring message)
{
    std::string msg = JStringToStdString(env, message);
    ChatSDK::sendClientChat(msg);
}

JNIEXPORT void JNICALL Java_net_ovson_api_chat_ChatAPI_showClientMessage
  (JNIEnv *env, jclass cls, jstring message)
{
    std::string msg = JStringToStdString(env, message);
    ChatSDK::showClientMessage(msg);
}

JNIEXPORT void JNICALL Java_net_ovson_api_chat_ChatAPI_showPrefixedMessage
  (JNIEnv *env, jclass cls, jstring message)
{
    std::string msg = JStringToStdString(env, message);
    ChatSDK::showPrefixed(msg);
}

JNIEXPORT void JNICALL Java_net_ovson_api_chat_ChatAPI_setPrefix0
  (JNIEnv *env, jclass cls, jstring prefix)
{
    ChatSDK::setPrefix(JStringToStdString(env, prefix));
}

JNIEXPORT jstring JNICALL Java_net_ovson_api_chat_ChatAPI_getPrefix
  (JNIEnv *env, jclass cls)
{
    return Lunar::createSafeJString(env, ChatSDK::formatPrefix());
}

JNIEXPORT void JNICALL Java_net_ovson_api_chat_ChatAPI_showJsonMessage
  (JNIEnv *env, jclass cls, jstring json, jstring fallback)
{
    std::string j = JStringToStdString(env, json);
    std::string f = JStringToStdString(env, fallback);
    ChatSDK::showJsonMessage(j, f);
}

JNIEXPORT void JNICALL Java_net_ovson_api_chat_ChatAPI_showActionBar
  (JNIEnv *env, jclass cls, jstring message)
{
    std::string msg = JStringToStdString(env, message);
    ChatSDK::showActionBar(msg);
}

JNIEXPORT void JNICALL Java_net_ovson_api_chat_ChatAPI_showTitle
  (JNIEnv *env, jclass cls, jstring title, jstring subtitle,
   jint fadeIn, jint stay, jint fadeOut)
{
    std::string t = JStringToStdString(env, title);
    std::string s = JStringToStdString(env, subtitle);
    ChatSDK::showTitle(t, s, (int)fadeIn, (int)stay, (int)fadeOut);
}

JNIEXPORT void JNICALL Java_net_ovson_api_chat_ChatAPI_clearChat
  (JNIEnv *env, jclass cls)
{
    ChatSDK::clearChat();
}

JNIEXPORT jobject JNICALL Java_net_ovson_api_chat_ChatAPI_getChatHistory
  (JNIEnv *env, jclass cls, jint maxCount)
{
    auto history = ChatSDK::getChatHistory((int)maxCount);
    jclass listCls = env->FindClass("java/util/ArrayList");
    jmethodID listCtor = env->GetMethodID(listCls, "<init>", "()V");
    jmethodID addMethod = env->GetMethodID(listCls, "add", "(Ljava/lang/Object;)Z");
    jobject list = env->NewObject(listCls, listCtor);
    for (auto& s : history) {
        jstring js = env->NewStringUTF(s.c_str());
        env->CallBooleanMethod(list, addMethod, js);
        env->DeleteLocalRef(js);
    }
    env->DeleteLocalRef(listCls);
    return list;
}

JNIEXPORT jobject JNICALL Java_net_ovson_api_chat_ChatAPI_getSentHistory
  (JNIEnv *env, jclass cls, jint maxCount)
{
    auto history = ChatSDK::getSentHistory((int)maxCount);
    jclass listCls = env->FindClass("java/util/ArrayList");
    jmethodID listCtor = env->GetMethodID(listCls, "<init>", "()V");
    jmethodID addMethod = env->GetMethodID(listCls, "add", "(Ljava/lang/Object;)Z");
    jobject list = env->NewObject(listCls, listCtor);
    for (auto& s : history) {
        jstring js = env->NewStringUTF(s.c_str());
        env->CallBooleanMethod(list, addMethod, js);
        env->DeleteLocalRef(js);
    }
    env->DeleteLocalRef(listCls);
    return list;
}

JNIEXPORT jstring JNICALL Java_net_ovson_api_chat_ChatAPI_getLatestChatMessage
  (JNIEnv *env, jclass cls)
{
    std::string latest = ChatSDK::getLatestChatMessage();
    return env->NewStringUTF(latest.c_str());
}

JNIEXPORT jobject JNICALL Java_net_ovson_api_chat_ChatAPI_getNewMessages
  (JNIEnv *env, jclass cls)
{
    auto newMsgs = ChatSDK::getNewMessages();
    jclass listCls = env->FindClass("java/util/ArrayList");
    jmethodID listCtor = env->GetMethodID(listCls, "<init>", "()V");
    jmethodID addMethod = env->GetMethodID(listCls, "add", "(Ljava/lang/Object;)Z");
    jobject list = env->NewObject(listCls, listCtor);
    for (auto& s : newMsgs) {
        jstring js = env->NewStringUTF(s.c_str());
        env->CallBooleanMethod(list, addMethod, js);
        env->DeleteLocalRef(js);
    }
    env->DeleteLocalRef(listCls);
    return list;
}

static jstring JNICALL CommandAPI_getPrefix(JNIEnv* env, jclass)
{
    return Lunar::createSafeJString(env, Config::getCommandPrefix());
}

static jboolean JNICALL CommandAPI_isBuiltIn(JNIEnv* env, jclass, jstring name)
{
    return CommandRegistry::instance().has(JStringToStdString(env, name)) ? JNI_TRUE : JNI_FALSE;
}

namespace ChatAPIBridge {
    void registerCommandNatives(JNIEnv* env, jclass cls) {
        if (!cls) return;
        JNINativeMethod methods[] = {
            {(char*)"getPrefix", (char*)"()Ljava/lang/String;", (void*)&CommandAPI_getPrefix},
            {(char*)"isBuiltIn0", (char*)"(Ljava/lang/String;)Z", (void*)&CommandAPI_isBuiltIn},
        };
        PluginLoader::registerNativesSafe(env, cls, methods, (int)(sizeof(methods) / sizeof(methods[0])), "CommandAPI");
    }

    bool dispatchPluginCommand(const std::string& message) {
        JNIEnv* env = lc ? lc->getEnv() : nullptr;
        if (!env || !PluginLoader::hasPlugins()) return false;
        if (env->ExceptionCheck()) env->ExceptionClear();
        jclass cls = PluginLoader::loadAPIClass(env, "net.ovson.api.command.CommandAPI");
        if (!cls) return false;
        bool handled = false;
        jmethodID dispatch = env->GetStaticMethodID(cls, "dispatch", "(Ljava/lang/String;Ljava/lang/String;)Z");
        jstring jmsg = Lunar::createSafeJString(env, message);
        jstring jprefix = Lunar::createSafeJString(env, Config::getCommandPrefix());
        if (dispatch && jmsg && jprefix) {
            handled = env->CallStaticBooleanMethod(cls, dispatch, jmsg, jprefix) == JNI_TRUE;
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        if (jmsg) env->DeleteLocalRef(jmsg);
        if (jprefix) env->DeleteLocalRef(jprefix);
        env->DeleteLocalRef(cls);
        return handled;
    }

    std::vector<std::string> pluginCommandNames() {
        std::vector<std::string> out;
        JNIEnv* env = lc ? lc->getEnv() : nullptr;
        if (!env || !PluginLoader::hasPlugins()) return out;
        if (env->ExceptionCheck()) env->ExceptionClear();
        jclass cls = PluginLoader::loadAPIClass(env, "net.ovson.api.command.CommandAPI");
        if (!cls) return out;
        jmethodID names = env->GetStaticMethodID(cls, "names", "()[Ljava/lang/String;");
        jobjectArray list = names ? (jobjectArray)env->CallStaticObjectMethod(cls, names) : nullptr;
        if (env->ExceptionCheck()) env->ExceptionClear();
        const jsize count = list ? env->GetArrayLength(list) : 0;
        for (jsize i = 0; i < count; ++i) {
            jstring name = (jstring)env->GetObjectArrayElement(list, i);
            if (!name) continue;
            out.push_back(JStringToStdString(env, name));
            env->DeleteLocalRef(name);
        }
        if (list) env->DeleteLocalRef(list);
        env->DeleteLocalRef(cls);
        return out;
    }

    void printPluginCommands() {
        JNIEnv* env = lc ? lc->getEnv() : nullptr;
        if (!env || !PluginLoader::hasPlugins()) return;
        if (env->ExceptionCheck()) env->ExceptionClear();
        jclass cls = PluginLoader::loadAPIClass(env, "net.ovson.api.command.CommandAPI");
        if (!cls) return;
        jmethodID help = env->GetStaticMethodID(cls, "help", "(Ljava/lang/String;)[Ljava/lang/String;");
        jstring jprefix = Lunar::createSafeJString(env, Config::getCommandPrefix());
        jobjectArray lines = help && jprefix ? (jobjectArray)env->CallStaticObjectMethod(cls, help, jprefix) : nullptr;
        if (env->ExceptionCheck()) env->ExceptionClear();
        const jsize count = lines ? env->GetArrayLength(lines) : 0;
        if (count > 0) ChatSDK::showPrefixed("§7Plugin commands:");
        for (jsize i = 0; i < count; ++i) {
            jstring line = (jstring)env->GetObjectArrayElement(lines, i);
            if (!line) continue;
            ChatSDK::showClientMessage(JStringToStdString(env, line));
            env->DeleteLocalRef(line);
        }
        if (lines) env->DeleteLocalRef(lines);
        if (jprefix) env->DeleteLocalRef(jprefix);
        env->DeleteLocalRef(cls);
    }

    void registerNatives(JNIEnv* env, jclass cls) {
        if (!cls) {
            return;
        }

        JNINativeMethod methods[] = {
            {(char*)"sendChatMessage", (char*)"(Ljava/lang/String;)V", (void*)&Java_net_ovson_api_chat_ChatAPI_sendChatMessage},
            {(char*)"showClientMessage", (char*)"(Ljava/lang/String;)V", (void*)&Java_net_ovson_api_chat_ChatAPI_showClientMessage},
            {(char*)"showPrefixedMessage", (char*)"(Ljava/lang/String;)V", (void*)&Java_net_ovson_api_chat_ChatAPI_showPrefixedMessage},
            {(char*)"setPrefix0", (char*)"(Ljava/lang/String;)V", (void*)&Java_net_ovson_api_chat_ChatAPI_setPrefix0},
            {(char*)"getPrefix", (char*)"()Ljava/lang/String;", (void*)&Java_net_ovson_api_chat_ChatAPI_getPrefix},
            {(char*)"showJsonMessage", (char*)"(Ljava/lang/String;Ljava/lang/String;)V", (void*)&Java_net_ovson_api_chat_ChatAPI_showJsonMessage},
            {(char*)"showActionBar", (char*)"(Ljava/lang/String;)V", (void*)&Java_net_ovson_api_chat_ChatAPI_showActionBar},
            {(char*)"showTitle", (char*)"(Ljava/lang/String;Ljava/lang/String;III)V", (void*)&Java_net_ovson_api_chat_ChatAPI_showTitle},
            {(char*)"clearChat", (char*)"()V", (void*)&Java_net_ovson_api_chat_ChatAPI_clearChat},
            {(char*)"getChatHistory", (char*)"(I)Ljava/util/List;", (void*)&Java_net_ovson_api_chat_ChatAPI_getChatHistory},
            {(char*)"getSentHistory", (char*)"(I)Ljava/util/List;", (void*)&Java_net_ovson_api_chat_ChatAPI_getSentHistory},
            {(char*)"getLatestChatMessage", (char*)"()Ljava/lang/String;", (void*)&Java_net_ovson_api_chat_ChatAPI_getLatestChatMessage},
            {(char*)"getNewMessages", (char*)"()Ljava/util/List;", (void*)&Java_net_ovson_api_chat_ChatAPI_getNewMessages}
        };

        jint res = PluginLoader::registerNativesSafe(env, cls, methods, (int)(sizeof(methods) / sizeof(methods[0])), "ChatAPI") == (int)(sizeof(methods) / sizeof(methods[0])) ? JNI_OK : JNI_ERR;
        if (res != JNI_OK || env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
    }
}
