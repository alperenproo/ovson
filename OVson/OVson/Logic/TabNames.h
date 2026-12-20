#pragma once
#include <jni.h>
#include <string>
#include <vector>

namespace OVson::TabNames {

void setShown(bool shown);
bool isShown();

void show(JNIEnv *env, jobject playerInfo, jobject component);

void fillNow();

std::vector<std::string> playerNames();

void restoreAll(JNIEnv *env);

jobject serverDisplayName(JNIEnv *env, jobject playerInfo);


bool replayName(JNIEnv *env, jobject playerInfo, std::string &name);

std::string fullName(const std::string &name);

std::string profileName(const std::string &name);

void clearReplayNames();

}  // namespace OVson::TabNames
