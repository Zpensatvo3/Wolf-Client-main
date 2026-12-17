#pragma once

#include "client_context.hpp"
#include "../../platform/adapter/game_adapter.hpp"
#include "../../platform/jni/jni_context.hpp"
#include <cstdint>
#include <string>
#include <vector>

namespace services::game::render_frame_cache
{
    struct camera_snapshot
    {
        bool valid = false;
        float tick_delta = 1.0f;
        platform::adapter::CameraData camera{};
    };

    struct cached_player
    {
        int entity_id = -1;
        double min_x = 0.0, min_y = 0.0, min_z = 0.0;
        double max_x = 0.0, max_y = 0.0, max_z = 0.0;
        float distance = 0.0f;
        float health = 20.0f;
        float max_health = 20.0f;
        bool invisible = false;
        bool is_friend = false;
        std::string name;
    };

    struct players_snapshot
    {
        bool valid = false;
        std::uint64_t generation = 0;
        std::vector<cached_player> players;
    };

    namespace detail
    {
        inline camera_snapshot current_camera{};
        inline bool camera_queried = false;
        inline players_snapshot current_players{};
    }

    // Called once at the start of every render frame before module overlays run.
    inline void begin_frame()
    {
        detail::camera_queried = false;
        detail::current_camera = {};
        detail::current_players.valid = false;
        detail::current_players.players.clear();
    }

    // Called during render shutdown / Self Destruct so no cached state outlives unload.
    inline void reset()
    {
        detail::camera_queried = false;
        detail::current_camera = {};
        detail::current_players = {};
    }

    // Publishes a fresh per-frame player list snapshot collected by a live render reader.
    inline void publish_players(std::uint64_t generation, std::vector<cached_player>&& players)
    {
        detail::current_players.generation = generation;
        detail::current_players.players = std::move(players);
        detail::current_players.valid = true;
    }

    inline const players_snapshot& get_published_players()
    {
        return detail::current_players;
    }

    // Returns the current frame's camera data, querying JNI at most once per frame
    // across all visual overlays (Player ESP, Nametag, Chams, Glow ESP, etc.).
    inline const camera_snapshot& get_camera(const client_context& context)
    {
        if (detail::camera_queried)
            return detail::current_camera;

        detail::camera_queried = true;
        detail::current_camera = {};
        if (!context.instance || !context.player)
            return detail::current_camera;

        jni::frame frame{ 64 };
        auto& adapter = platform::adapter::get();
        const float delta = adapter.get_tick_delta(context.instance);
        const auto data = adapter.get_camera_data(context.instance, context.player, delta);
        if (!platform::jni_context::clear_exception() && data.valid)
        {
            detail::current_camera.valid = true;
            detail::current_camera.tick_delta = delta;
            detail::current_camera.camera = data;
        }
        return detail::current_camera;
    }
}
