#include "optimizer.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../../gui/gui.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/client_context.hpp"
#include "../../../resource.h"
#include <jvmti.h>
#include <atomic>
#include <span>
#include <stdexcept>
#include <string>

extern JavaVM* jvm;

namespace
{
    template<class T> T opt_checked(JNIEnv* env, T value)
    {
        if (env->ExceptionCheck() || !value) throw std::runtime_error("Optimizer JNI binding");
        return value;
    }

    std::span<const unsigned char> opt_resource(int id)
    {
        HMODULE owner = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&opt_resource), &owner);
        auto entry = FindResourceW(owner, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (!entry) return {};
        return { static_cast<const unsigned char*>(LockResource(LoadResource(owner, entry))), SizeofResource(owner, entry) };
    }
}

struct modules::optimizer::runtime
{
    inline static std::atomic<runtime*> transforming{ nullptr };
    jvmtiEnv* tooling = nullptr;
    jclass overlay_renderer = nullptr;
    jclass game_renderer = nullptr;
    jclass bridge = nullptr;
    jclass transformer = nullptr;
    jmethodID configure = nullptr;
    jmethodID apply_options = nullptr;
    jmethodID transform = nullptr;
    jmethodID stop = nullptr;
    bool installed = false;
    bool changed = false;
    bool failed = false;
    bool configured = false;
    bool was_active = false;
    module_settings::optimizer previous{};
    std::string error;

    static void JNICALL class_bytes(jvmtiEnv* tools, JNIEnv* env, jclass redefining, jobject,
        const char*, jobject, jint size, const unsigned char* bytes, jint* new_size, unsigned char** new_bytes)
    {
        auto* self = transforming.load(std::memory_order_acquire);
        if (!self || !redefining) return;
        const bool is_overlay = self->overlay_renderer && env->IsSameObject(redefining, self->overlay_renderer);
        const bool is_game = self->game_renderer && env->IsSameObject(redefining, self->game_renderer);
        if (!is_overlay && !is_game) return;

        if (env->PushLocalFrame(8) != JNI_OK) { if (env->ExceptionCheck()) env->ExceptionClear(); return; }
        auto input = env->NewByteArray(size);
        if (input) env->SetByteArrayRegion(input, 0, size, reinterpret_cast<const jbyte*>(bytes));
        auto result = input && !env->ExceptionCheck()
            ? static_cast<jbyteArray>(env->CallStaticObjectMethod(self->transformer, self->transform, input, static_cast<jint>(mc::target.build_id)))
            : nullptr;
        if (result && !env->ExceptionCheck())
        {
            const int length = env->GetArrayLength(result);
            unsigned char* output = nullptr;
            if (length > 0 && length < size * 4 + 65536 && tools->Allocate(length, &output) == JVMTI_ERROR_NONE)
            {
                env->GetByteArrayRegion(result, 0, length, reinterpret_cast<jbyte*>(output));
                if (!env->ExceptionCheck()) { *new_size = length; *new_bytes = output; self->changed = true; }
                else tools->Deallocate(output);
            }
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->PopLocalFrame(nullptr);
    }

    void disable(JNIEnv* env)
    {
        if (bridge && stop) env->CallStaticVoidMethod(bridge, stop);
        if (env->ExceptionCheck()) env->ExceptionClear();
        was_active = false;
        configured = false;
    }

    void shutdown(JNIEnv* env)
    {
        disable(env);
        if (tooling)
        {
            tooling->SetEventNotificationMode(JVMTI_DISABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
            if (changed)
            {
                jclass targets[2]{};
                int count = 0;
                if (overlay_renderer) targets[count++] = overlay_renderer;
                if (game_renderer) targets[count++] = game_renderer;
                if (count > 0) tooling->RetransformClasses(count, targets);
            }
            tooling->DisposeEnvironment();
            tooling = nullptr;
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        for (auto* ref : { &overlay_renderer, &game_renderer, &bridge, &transformer })
        {
            if (*ref) { env->DeleteGlobalRef(*ref); *ref = nullptr; }
        }
        installed = changed = false;
        configure = apply_options = transform = stop = nullptr;
    }

    bool connect(JNIEnv* env)
    {
        if (installed) return true;
        if (failed || !jvm) return false;
        try
        {
            auto game = opt_checked(env, jni::get_cached_jclass<maps::MinecraftClient>());
            auto klass = opt_checked(env, env->FindClass("java/lang/Class"));
            auto get_loader = opt_checked(env, env->GetMethodID(klass, "getClassLoader", "()Ljava/lang/ClassLoader;"));
            auto loader = opt_checked(env, env->CallObjectMethod(game, get_loader));
            auto for_name = opt_checked(env, env->GetStaticMethodID(klass, "forName", "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;"));

            auto load = [&](const char* dotted, const char* binary, int resource) -> jclass
            {
                auto name = opt_checked(env, env->NewStringUTF(dotted));
                auto type = static_cast<jclass>(env->CallStaticObjectMethod(klass, for_name, name, JNI_TRUE, loader));
                if (env->ExceptionCheck()) { env->ExceptionClear(); type = nullptr; }
                if (!type && resource)
                {
                    auto bytes = opt_resource(resource);
                    if (bytes.empty()) throw std::runtime_error("Optimizer resource missing");
                    type = env->DefineClass(binary, loader, reinterpret_cast<const jbyte*>(bytes.data()), static_cast<jsize>(bytes.size()));
                }
                return static_cast<jclass>(opt_checked(env, env->NewGlobalRef(opt_checked(env, type))));
            };

            bridge = load("net.onestep.visual.OptimizerBridge", "net/onestep/visual/OptimizerBridge", IDR_OPTIMIZER_BRIDGE);
            transformer = load("net.onestep.visual.OptimizerTransformer", "net/onestep/visual/OptimizerTransformer", IDR_OPTIMIZER_TRANSFORMER);
            overlay_renderer = load(ONESTEP_MINECRAFT_26_1 ? "net.minecraft.client.renderer.ScreenEffectRenderer" : "net.minecraft.class_4603", nullptr, 0);
            game_renderer = load(ONESTEP_MINECRAFT_26_1 ? "net.minecraft.client.renderer.GameRenderer" : "net.minecraft.class_757", nullptr, 0);

            configure = opt_checked(env, env->GetStaticMethodID(bridge, "configure", "(ZZZZZFFZIF)V"));
            apply_options = opt_checked(env, env->GetStaticMethodID(bridge, "applyOptions", "()V"));
            stop = opt_checked(env, env->GetStaticMethodID(bridge, "stop", "()V"));
            auto prepare = opt_checked(env, env->GetStaticMethodID(bridge, "prepare", "(Ljava/lang/ClassLoader;I)V"));
            env->CallStaticVoidMethod(bridge, prepare, loader, static_cast<jint>(mc::target.build_id));
            if (env->ExceptionCheck()) throw std::runtime_error("Optimizer bridge prepare failed");

            transform = opt_checked(env, env->GetStaticMethodID(transformer, "transform", "([BI)[B"));
            if (jvm->GetEnv(reinterpret_cast<void**>(&tooling), JVMTI_VERSION_1_2) != JNI_OK || !tooling)
                throw std::runtime_error("JVMTI unavailable");

            jvmtiCapabilities capability{};
            capability.can_retransform_classes = 1;
            if (tooling->AddCapabilities(&capability) != JVMTI_ERROR_NONE)
                throw std::runtime_error("Retransformation unavailable");

            jvmtiEventCallbacks callbacks{};
            callbacks.ClassFileLoadHook = &class_bytes;
            if (tooling->SetEventCallbacks(&callbacks, sizeof(callbacks)) != JVMTI_ERROR_NONE)
                throw std::runtime_error("Hook callback failed");

            transforming.store(this, std::memory_order_release);
            auto status = tooling->SetEventNotificationMode(JVMTI_ENABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
            jvmtiError s1 = JVMTI_ERROR_NONE, s2 = JVMTI_ERROR_NONE;
            if (status == JVMTI_ERROR_NONE)
            {
                s1 = tooling->RetransformClasses(1, &overlay_renderer);
                s2 = tooling->RetransformClasses(1, &game_renderer);
                status = (s1 != JVMTI_ERROR_NONE) ? s1 : s2;
            }
            tooling->SetEventNotificationMode(JVMTI_DISABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
            transforming.store(nullptr, std::memory_order_release);
            if (status != JVMTI_ERROR_NONE || !changed)
                throw std::runtime_error("Hook failed (s1=" + std::to_string(static_cast<int>(s1)) +
                    ", s2=" + std::to_string(static_cast<int>(s2)) + ", changed=" + (changed ? "1" : "0") + ")");

            installed = true;
            return true;
        }
        catch (const std::exception& ex)
        {
            std::string detail = ex.what();
            if (env->ExceptionCheck())
            {
                jthrowable exc = env->ExceptionOccurred();
                env->ExceptionClear();
                if (exc)
                {
                    jclass cls = env->GetObjectClass(exc);
                    jmethodID to_str = cls ? env->GetMethodID(cls, "toString", "()Ljava/lang/String;") : nullptr;
                    if (to_str)
                    {
                        auto jstr = static_cast<jstring>(env->CallObjectMethod(exc, to_str));
                        if (jstr && !env->ExceptionCheck())
                        {
                            const char* chars = env->GetStringUTFChars(jstr, nullptr);
                            if (chars) { detail += ": "; detail += chars; env->ReleaseStringUTFChars(jstr, chars); }
                            env->DeleteLocalRef(jstr);
                        }
                    }
                    if (cls) env->DeleteLocalRef(cls);
                    env->DeleteLocalRef(exc);
                }
            }
            if (env->ExceptionCheck()) env->ExceptionClear();
            transforming.store(nullptr, std::memory_order_release);
            shutdown(env);
            failed = true;
            error = detail;
            return false;
        }
        catch (...)
        {
            if (env->ExceptionCheck()) env->ExceptionClear();
            transforming.store(nullptr, std::memory_order_release);
            shutdown(env);
            failed = true;
            error = "Optimizer could not connect to the game renderer.";
            return false;
        }
    }

    void update(JNIEnv* env, const module_settings::optimizer& cfg, bool active)
    {
        if (configured && previous == cfg && active == was_active) return;

        env->CallStaticVoidMethod(
            bridge,
            configure,
            active ? JNI_TRUE : JNI_FALSE,
            cfg.no_fire ? JNI_TRUE : JNI_FALSE,
            cfg.no_water ? JNI_TRUE : JNI_FALSE,
            cfg.no_hurt_cam ? JNI_TRUE : JNI_FALSE,
            cfg.mini_totem ? JNI_TRUE : JNI_FALSE,
            static_cast<jfloat>(cfg.totem_scale),
            static_cast<jfloat>(cfg.totem_y),
            cfg.no_entity_shadows ? JNI_TRUE : JNI_FALSE,
            static_cast<jint>(cfg.particle_mode),
            static_cast<jfloat>(cfg.entity_distance)
        );
        if (!env->ExceptionCheck())
            env->CallStaticVoidMethod(bridge, apply_options);
        if (env->ExceptionCheck())
        {
            env->ExceptionClear();
            return;
        }
        previous = cfg;
        was_active = active;
        configured = true;
    }
};

modules::optimizer::optimizer() : module("optimizer", "Visual", "optimizer"), state_(std::make_unique<runtime>()) {}
modules::optimizer::~optimizer() = default;

void modules::optimizer::on_render_shutdown()
{
    if (!state_) return;
    if (platform::jni_context::bind_current_thread())
    {
        jni::frame frame{ 16 };
        if (auto* env = jni::get_env()) state_->shutdown(env);
    }
}

void modules::optimizer::render_overlay()
{
    if (!state_) return;
    if (!enabled && !state_->was_active) return;
    if (!platform::jni_context::bind_current_thread())
    {
        if (!enabled) render_cleanup_pending = true;
        return;
    }
    jni::frame frame{ 48 };
    auto* env = jni::get_env();
    if (!env) return;

    if (!enabled || gui::loader_visible || gui::should_unload)
    {
        if (state_->installed && state_->was_active) state_->disable(env);
        return;
    }

    services::game::client_context context;
    if (!services::game::capture_client_context(context, false, false))
    {
        if (state_->installed && state_->was_active) state_->disable(env);
        return;
    }

    if (!state_->connect(env)) return;
    state_->update(env, settings_.read(), true);
}

void modules::optimizer::render_options()
{
    gui::settings::render(settings_, module_settings::optimizer::schema());
    if (state_ && !state_->error.empty())
        ImGui::TextColored({ 1.f, .45f, .45f, 1.f }, "%s", state_->error.c_str());
}
