#pragma once

#include <jni.h>
#include <string>
#include <vector>

namespace ChatAPIBridge {
    void registerNatives(JNIEnv* env, jclass cls);
    void registerCommandNatives(JNIEnv* env, jclass cls);
    bool dispatchPluginCommand(const std::string& message);
    std::vector<std::string> pluginCommandNames();
    void printPluginCommands();
}
