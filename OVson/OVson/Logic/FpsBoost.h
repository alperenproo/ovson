#pragma once
#include <jni.h>

namespace FpsBoost {

void attach(JNIEnv *env, jclass cullHookClass);

void tick();

void shutdown();

}  // namespace FpsBoost
