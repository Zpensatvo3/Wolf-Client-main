#pragma once
#include <jni.h>
#include <string>
#include "../platform/adapter/target_version.hpp"

class jvmti;

namespace mc
{
    version get_version();
    const char* get_version_name();
    const char* get_runtime_label();

    // Reads Fabric metadata; unknown versions never default to 1.21.1.
    version detect(JNIEnv* env, jvmti* jvmti_env);
}
