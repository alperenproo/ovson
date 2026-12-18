#pragma once
#include <jni.h>
#include <string>

namespace Remap {

bool initialize(JNIEnv *env);
bool active();

std::string className(JNIEnv *env, const std::string &mcpDotted);

jclass loadClass(JNIEnv *env, const std::string &runtimeDotted);

bool member(JNIEnv *env, jclass cls, bool isField, const char *name, const char *srgName,
            const char *mcpDesc, std::string &outName, std::string &outDesc);

std::string descriptor(JNIEnv *env, const std::string &mcpDesc);

}

namespace Remap {
void reportMissingClass(const std::string &mcpDotted);
void reportMissingMember(JNIEnv *env, jclass cls, char kind, const char *name, const char *sig);
}

namespace Remap {
void reportTranslatedMiss(const char *name, const std::string &runtimeName, const std::string &runtimeDesc);
}

namespace Remap {
jmethodID methodID(JNIEnv *env, jclass cls, const char *name, const char *sig);
jmethodID staticMethodID(JNIEnv *env, jclass cls, const char *name, const char *sig);
jfieldID fieldID(JNIEnv *env, jclass cls, const char *name, const char *sig);
jfieldID staticFieldID(JNIEnv *env, jclass cls, const char *name, const char *sig);
}
