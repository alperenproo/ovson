#pragma once

#include <string>
#include <jni.h>

namespace PluginLoader {

    std::wstring getAppDataDir();

    std::wstring hooksJar();

    void initialize();

    void shutdown();

    void reloadPlugins();

    void refreshPluginState();

    jobject getEventBus();

    jclass getPluginManagerClass(JNIEnv* env);

    jobject getAPIClassLoader();

    jclass loadAPIClass(JNIEnv* env, const char* name);

    void postEvent(jobject eventInstance);

    bool hasPlugins();

    int registerNativesSafe(JNIEnv* env, jclass cls, const JNINativeMethod* methods, int count,
                            const char* className);
}
