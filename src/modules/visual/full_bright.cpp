#include "full_bright.hpp"
#include <Windows.h>
#include <cmath>
#include "../../cache/cache.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/utility_bridge.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"
namespace
{
bool read_gamma(const maps::SimpleOption& option, double& output)
	{
		maps::Object value = option ? option.getValue.call() : maps::Object{};
		if (!value || platform::jni_context::clear_exception())
			return false;
		maps::Double number(value.object_instance, false);
		output = number.doubleValue.call();
		return !platform::jni_context::clear_exception() && std::isfinite(output);
	}

	bool write_gamma(maps::SimpleOption& option, double value)
	{
		JNIEnv* env = jni::get_env();
		if (!env || !option || !option.value.is_valid() || !std::isfinite(value))
			return false;
		jclass double_class = env->FindClass("java/lang/Double");
		if (!double_class || platform::jni_context::clear_exception())
			return false;
		jmethodID value_of = env->GetStaticMethodID(
			double_class, "valueOf", "(D)Ljava/lang/Double;");
		if (!value_of || platform::jni_context::clear_exception())
			return false;
		jobject boxed = env->CallStaticObjectMethod(double_class, value_of, static_cast<jdouble>(value));
		if (!boxed || platform::jni_context::clear_exception())
			return false;
		// Directly update the stored value so Full Bright is not clamped back to
		// the normal 0.0-1.0 video-settings range by SimpleOption's validator.
		option.value.set(maps::Object(boxed, false));
		return !platform::jni_context::clear_exception();
	}
}

void modules::full_bright::run(::cache& cache)
{
    if constexpr (mc::target.build_id == 12111)
        if (!native_fallback_.load(std::memory_order_acquire)) return;
	if (!cache.instance || !jni::get_env())
		return;

    const int mode = settings_.read().mode;
	try
	{
		jni::frame frame{ 32 };
        auto* env = jni::get_env();
        if (mode == 1)
        {
            restore_gamma(false);
            if (!cache.is_valid() || !cache.player || !cache.world)
            {
                restore_night_vision(false);
                return;
            }
            if (cache.player.isAlive.call() != JNI_TRUE || platform::jni_context::clear_exception())
            {
                restore_night_vision(false);
                return;
            }
            if (nv_player_ && (!env->IsSameObject(nv_player_, cache.player.object_instance) ||
                !nv_world_ || !env->IsSameObject(nv_world_, cache.world.object_instance)))
            {
                env->DeleteGlobalRef(nv_player_); nv_player_ = nullptr;
                if (nv_world_) { env->DeleteGlobalRef(nv_world_); nv_world_ = nullptr; }
            }
            maps::StatusEffects effects{};
            if (!effects.NIGHT_VISION.is_valid()) return;
            auto nv_entry = effects.NIGHT_VISION.get();
            if (!nv_entry || platform::jni_context::clear_exception()) return;

            const bool already_has = cache.player.hasStatusEffect.is_valid() &&
                cache.player.hasStatusEffect.call(nv_entry) == JNI_TRUE;
            if (platform::jni_context::clear_exception()) return;
            if (already_has) return; // Preserve pre-existing potion/server Night Vision or keep our active one.

            maps::StatusEffectInstance instance{};
            if (maps::StatusEffectInstance{}.fullConstructor.is_valid())
                instance = maps::StatusEffectInstance::new_object(&maps::StatusEffectInstance::fullConstructor,
                    nv_entry, static_cast<jint>(-1), static_cast<jint>(0),
                    static_cast<jboolean>(JNI_FALSE), static_cast<jboolean>(JNI_FALSE), static_cast<jboolean>(JNI_FALSE));
            else if (maps::StatusEffectInstance{}.constructor.is_valid())
                instance = maps::StatusEffectInstance::new_object(&maps::StatusEffectInstance::constructor,
                    nv_entry, static_cast<jint>(10000), static_cast<jint>(0));
            if (!instance || !cache.player.addStatusEffect.is_valid() || platform::jni_context::clear_exception())
                return;

            if (!nv_player_)
            {
                nv_player_ = env->NewGlobalRef(cache.player.object_instance);
                nv_world_ = env->NewGlobalRef(cache.world.object_instance);
                if (!nv_player_ || !nv_world_ || platform::jni_context::clear_exception())
                {
                    if (nv_player_) { env->DeleteGlobalRef(nv_player_); nv_player_ = nullptr; }
                    if (nv_world_) { env->DeleteGlobalRef(nv_world_); nv_world_ = nullptr; }
                    return;
                }
            }
            cache.player.addStatusEffect.call(instance);
            platform::jni_context::clear_exception();
            return;
        }

        restore_night_vision(false);
		maps::GameOptions options = cache.instance.options.get();
		maps::SimpleOption gamma = options ? options.getGamma.call() : maps::SimpleOption{};
		if (!options || !gamma || platform::jni_context::clear_exception())
			return;
        if (gamma_option_ && !env->IsSameObject(gamma_option_, gamma.object_instance)) {
            restore_gamma(false);
            if (gamma_option_) return;
        }
        double current = 0.0;
        if (!read_gamma(gamma, current)) return;
        if (!original_gamma_captured) {
            gamma_option_ = env->NewGlobalRef(gamma.object_instance);
            if (!gamma_option_ || platform::jni_context::clear_exception()) return;
            original_gamma = (current == 16.0) ? 1.0 : current;
            original_gamma_captured = true;
        } else if (current != 16.0) {
            original_gamma = current;
        }
		write_gamma(gamma, 16.0);
	}
	catch (...)
	{
		platform::jni_context::clear_exception();
	}
}

void modules::full_bright::on_disable(::cache& cache)
{
    if constexpr (mc::target.build_id == 12111)
    {
        reset_requested_.store(true, std::memory_order_release);
        if (!native_fallback_.load(std::memory_order_acquire)) return;
    }
    restore_gamma(false);
    restore_night_vision(false);
}

void modules::full_bright::restore_gamma(bool final)
{
    auto* env=jni::get_env();
    if (!env || !gamma_option_) return;
    bool restored=false;
    try {
        jni::frame frame{24};
        maps::SimpleOption gamma(gamma_option_,false);
        restored=write_gamma(gamma,original_gamma);
    } catch (...) { platform::jni_context::clear_exception(); }
    if (restored || final) {
        if (!restored) OutputDebugStringA("OneStep: gamma restore failed at unload\n");
        env->DeleteGlobalRef(gamma_option_); gamma_option_=nullptr;
        original_gamma_captured=false;
    }
}

void modules::full_bright::restore_night_vision(bool final)
{
    auto* env = jni::get_env();
    if (!env || !nv_player_) return;
    bool released = false;
    try {
        jni::frame frame{24};
        maps::MinecraftClient client = maps::MinecraftClient{}.instance.get();
        maps::ClientPlayerEntity live_player = client ? client.player.get() : maps::ClientPlayerEntity{};
        maps::ClientWorld live_world = client ? client.world.get() : maps::ClientWorld{};
        if (!platform::jni_context::clear_exception())
        {
            if (live_player && live_world && nv_world_ &&
                env->IsSameObject(nv_player_, live_player.object_instance) &&
                env->IsSameObject(nv_world_, live_world.object_instance) &&
                live_player.isAlive.call() == JNI_TRUE && !platform::jni_context::clear_exception())
            {
                maps::StatusEffects effects{};
                if (effects.NIGHT_VISION.is_valid() && live_player.removeStatusEffect.is_valid())
                {
                    auto nv_entry = effects.NIGHT_VISION.get();
                    if (nv_entry && !platform::jni_context::clear_exception())
                        live_player.removeStatusEffect.call(nv_entry);
                }
                released = !platform::jni_context::clear_exception();
            }
            else
            {
                // Player/world changed or gone; stale entity must not be mutated.
                released = true;
            }
        }
    } catch (...) { platform::jni_context::clear_exception(); }
    if (released || final) {
        env->DeleteGlobalRef(nv_player_); nv_player_ = nullptr;
        if (nv_world_) { env->DeleteGlobalRef(nv_world_); nv_world_ = nullptr; }
    }
}

void modules::full_bright::maintenance(::cache&)
{
    if (!enabled)
    {
        restore_gamma(false);
        restore_night_vision(false);
    }
}
void modules::full_bright::on_worker_shutdown(::cache&)
{
    restore_gamma(true);
    restore_night_vision(true);
}

void modules::full_bright::render_overlay()
{
    if constexpr (mc::target.build_id != 12111) return;
    if (native_fallback_.load(std::memory_order_acquire) || !platform::jni_context::bind_current_thread()) return;
    if (reset_requested_.exchange(false, std::memory_order_acq_rel) &&
        !services::game::utility::release(services::game::utility::feature::full_bright))
    {
        reset_requested_.store(true, std::memory_order_release);
        return;
    }
    const int mode = settings_.read().mode;
    const auto result = services::game::utility::update(services::game::utility::feature::full_bright, enabled, mode);
    if (result == services::game::hybrid::result::native_fallback)
        native_fallback_.store(true, std::memory_order_release);
}

void modules::full_bright::render_options()
{
    gui::settings::render(settings_, module_settings::full_bright::schema());
}

void modules::full_bright::on_render_shutdown()
{
    if constexpr (mc::target.build_id == 12111)
        services::game::utility::release(services::game::utility::feature::full_bright);
}
