#include "anti_bot_service.hpp"
#include "client_context.hpp"
#include "overlay_context.hpp"
#include "../../modules/combat/anti_bot_engine.hpp"
#include "../../platform/jni/jni_context.hpp"
#include <atomic>
#include <chrono>
#include <mutex>
#include <unordered_map>

namespace
{
    struct cached_verdict
    {
        bool is_bot = false;
        std::int64_t expires_ms = 0;
    };

    std::atomic_bool active{false};
    std::mutex mutex;
    module_settings::anti_bot config;
    anti_bot_engine::runtime decisions;
    services::game::overlay_session session;
    std::unordered_map<int, cached_verdict> verdict_cache;
    std::int64_t session_verified_until_ms = 0;

    std::int64_t now_ms()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    void clear_locked()
    {
        decisions.clear();
        verdict_cache.clear();
        session_verified_until_ms = 0;
        if (jni::get_env()) session.reset(); else session.invalidate();
    }
}

void services::anti_bot::configure(bool enabled, const module_settings::anti_bot& settings)
{
    std::lock_guard lock(mutex);
    if (active.load(std::memory_order_relaxed) == enabled && config == settings) return;
    config = settings; clear_locked();
    active.store(enabled, std::memory_order_release);
}

void services::anti_bot::clear_session()
{
    std::lock_guard lock(mutex);
    clear_locked();
}

bool services::anti_bot::is_bot(const maps::Entity& entity)
{
    if (!active.load(std::memory_order_acquire) || !entity || !platform::jni_context::bind_current_thread()) return false;
    struct clear_on_exit { ~clear_on_exit() { platform::jni_context::clear_exception(); } } cleanup;
    try
    {
        // Fast path: reuse recent per-entity bot verdict (~100ms TTL) so crowded
        // lobbies with 60+ players and multiple overlays do not repeat ~20 JNI calls
        // per player on every single frame.
        const int entity_id = entity.getId.call();
        if (platform::jni_context::clear_exception()) return false;
        const std::int64_t now = now_ms();
        {
            std::lock_guard lock(mutex);
            if (!active.load(std::memory_order_relaxed)) return false;
            if (now < session_verified_until_ms)
            {
                if (const auto it = verdict_cache.find(entity_id); it != verdict_cache.end() && now < it->second.expires_ms)
                    return it->second.is_bot;
            }
        }

        jni::frame frame{64};
        if (!entity.is_instance_of<maps::PlayerEntity>() || platform::jni_context::clear_exception()) return false;
        services::game::client_context context;
        if (!services::game::capture_client_context(context, true, false)) { clear_session(); return false; }
        if (entity.is_same_object(context.player)) return false;
        auto entity_world = entity.getWorld.call();
        if (platform::jni_context::clear_exception() || !entity_world || !entity_world.is_same_object(context.world)) return false;
        auto network = context.instance.getNetworkHandler.call();
        maps::PlayerEntity player(entity.object_instance, false);
        auto profile = player.getGameProfile.call();
        auto uuid = profile ? profile.getId.call() : maps::UUID{};
        auto local_profile = context.player.getGameProfile.call();
        auto local_uuid = local_profile ? local_profile.getId.call() : maps::UUID{};
        if (platform::jni_context::clear_exception() || !network || !uuid || !local_uuid) { clear_session(); return false; }
        // Even unlisted (hidden-from-Tab) real players have network entries.
        // If our own entry is missing, the whole list is not reliable yet.
        auto local_entry = network.getPlayerListEntry.call(local_uuid);
        auto entry = network.getPlayerListEntry.call(uuid);
        auto text = uuid.toString.call();
        const int age = entity.age.get();
        if (platform::jni_context::clear_exception() || !text) { clear_session(); return false; }
        const std::string identity = text.to_string() + ":" + std::to_string(entity_id);
        if (platform::jni_context::clear_exception()) { clear_session(); return false; }

        std::lock_guard lock(mutex);
        if (!active.load(std::memory_order_relaxed)) return false;
        if (session.observe({context.world, context.player}))
        {
            decisions.clear();
            verdict_cache.clear();
        }
        session_verified_until_ms = now + 80;
        const bool result = decisions.observe(config, identity, age, static_cast<bool>(local_entry), static_cast<bool>(entry), now);
        if (verdict_cache.size() > 512) verdict_cache.clear();
        verdict_cache[entity_id] = { result, now + 100 };
        return result;
    }
    catch (...) { platform::jni_context::clear_exception(); clear_session(); return false; }
}
