#pragma once
#include "../../mappings.hpp"

// Private Fabric/Intermediary bindings for client-side Ambience weather and time control.
namespace ambience_bindings
{
    BEGIN_KLASS_DEF(World, ONESTEP_MC_NAME("net/minecraft/class_1937"))
        jni::method<jfloat, ONESTEP_MC_NAME("method_8430"), jni::NOT_STATIC, jfloat> getRainGradient{ *this };
        jni::method<void, ONESTEP_MC_NAME("method_8519"), jni::NOT_STATIC, jfloat> setRainGradient{ *this };
        jni::method<void, ONESTEP_MC_NAME("method_8496"), jni::NOT_STATIC, jfloat> setThunderGradient{ *this };
        jni::field<jfloat, ONESTEP_MC_NAME("field_9253")> rainGradientPrev{ *this };
        jni::field<jfloat, ONESTEP_MC_NAME("field_9235")> rainGradient{ *this };
        jni::field<jfloat, ONESTEP_MC_NAME("field_9238")> thunderGradientPrev{ *this };
        jni::field<jfloat, ONESTEP_MC_NAME("field_9251")> thunderGradient{ *this };
    END_KLASS_DEF()

    BEGIN_KLASS_DEF(ClientWorld, ONESTEP_MC_NAME("net/minecraft/class_638"))
#if ONESTEP_MINECRAFT_VERSION >= 12104 && !ONESTEP_MINECRAFT_26_1
        jni::method<void, ONESTEP_MC_NAME("method_29089"), jni::NOT_STATIC, jlong, jlong, jboolean> setTime{ *this };
#endif
    END_KLASS_DEF()
}
