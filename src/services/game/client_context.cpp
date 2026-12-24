#include "client_context.hpp"

#include "../../platform/jni/jni_context.hpp"

bool services::game::capture_client_context(client_context& output,
    bool require_world, bool require_interaction)
{
    output = {};
    if (!platform::jni_context::bind_current_thread())
        return false;

    output.instance = maps::MinecraftClient{}.instance.get();
    if (!output.instance || platform::jni_context::clear_exception())
        return false;

    output.player = output.instance.player.get();
    output.world = output.instance.world.get();
    output.interaction = output.instance.interactionManager.get();
    output.screen = output.instance.currentScreen.get();
    if (platform::jni_context::clear_exception() || !output.player)
        return false;
    if (require_world && !output.world)
        return false;
    if (require_interaction && !output.interaction)
        return false;
    return true;
}

void services::game::set_unculled_terrain(terrain_owner owner, bool enable, jobject client)
{
    static terrain_visibility visibility;
    if (!enable && !visibility.freecam && !visibility.xray) return;
    auto* env = jni::get_env();
    if (!env) return;
    jni::frame frame{ 8 };
    // The client singleton survives disconnects even when no world is available.
    if (!client)
    {
        auto instance = maps::MinecraftClient{}.instance.get();
        if (platform::jni_context::clear_exception() || !instance) return;
        client = env->NewLocalRef(instance.object_instance);
        if (platform::jni_context::clear_exception() || !client) return;
    }

    constexpr bool named = ONESTEP_MINECRAFT_26_1;
    static jfieldID culling = nullptr;
    if (!culling)
    {
        auto cls = env->GetObjectClass(client);
        if (platform::jni_context::clear_exception() || !cls) return;
        culling = env->GetFieldID(cls, named ? "smartCull" : "field_1730", "Z");
        if (platform::jni_context::clear_exception() || !culling) return;
    }

    const bool current = env->GetBooleanField(client, culling) == JNI_TRUE;
    if (platform::jni_context::clear_exception()) return;
    auto next = visibility;
    const bool desired = next.update(owner, enable, current);
    if (current == desired)
    {
        visibility = next;
        return;
    }
    env->SetBooleanField(client, culling, desired ? JNI_TRUE : JNI_FALSE);
    if (platform::jni_context::clear_exception()) return;
    visibility = next;

    // Invalidate the visibility graph only on a change, without remeshing chunks.
    auto cls = env->GetObjectClass(client);
    if (platform::jni_context::clear_exception() || !cls) return;
    auto field = env->GetFieldID(cls, named ? "levelRenderer" : "field_1769",
        named ? "Lnet/minecraft/client/renderer/LevelRenderer;" : "Lnet/minecraft/class_761;");
    if (platform::jni_context::clear_exception() || !field) return;
    auto renderer = env->GetObjectField(client, field);
    if (platform::jni_context::clear_exception() || !renderer) return;
    auto renderer_cls = env->GetObjectClass(renderer);
    if (platform::jni_context::clear_exception() || !renderer_cls) return;
    auto refresh = env->GetMethodID(renderer_cls, named ? "needsUpdate" : "method_3292", "()V");
    if (platform::jni_context::clear_exception() || !refresh) return;
    env->CallVoidMethod(renderer, refresh);
    platform::jni_context::clear_exception();
}
