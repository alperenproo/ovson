#pragma once
#include <jni.h>

namespace OVson {
namespace NameTagRenderer {

void attach(JNIEnv *env, jclass nametagHookClass);

bool isAttached();

void tick();

void shutdown();

}  // namespace NameTagRenderer
}  // namespace OVson
