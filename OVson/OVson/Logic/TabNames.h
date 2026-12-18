#pragma once
#include <jni.h>
#include <string>

namespace OVson::TabNames {

void setShown(bool shown);
bool isShown();

void show(JNIEnv *env, jobject playerInfo, jobject component);

void fillNow();

void restoreAll(JNIEnv *env);

jobject serverDisplayName(JNIEnv *env, jobject playerInfo);


bool replayName(JNIEnv *env, jobject playerInfo, std::string &name);

std::string fullName(const std::string &name);

std::string profileName(const std::string &name);

void clearReplayNames();

}  // namespace OVson::TabNames
