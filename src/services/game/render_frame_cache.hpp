#pragma once

#include "client_context.hpp"
#include "../../platform/adapter/game_adapter.hpp"
#include "../../platform/jni/jni_context.hpp"

namespace services::game::render_frame_cache
{
    struct camera_snapshot
    {
        bool valid = false;
        float tick_delta = 1.0f;
        platform::adapter::CameraData camera{};
    };

    namespace detail
    {
        inline camera_snapshot current_camera{};
        inline bool camera_queried = false;
    }

    // Called once at the start of every render frame before module overlays run.
    inline void begin_frame()
    {
        detail::camera_queried = false;
        detail::current_camera = {};
    }

    // Called during render shutdown / Self Destruct so no cached state outlives unload.
    inline void reset()
    {
        detail::camera_queried = false;
        detail::current_camera = {};
    }

    // Returns the current frame's camera data, querying JNI at most once per frame
    // across all visual overlays (Player ESP, Nametag, Chams, Glow ESP, etc.).
    inline const camera_snapshot& get_camera(const client_context& context)
    {
        if (detail::camera_queried)
            return detail::current_camera;

        detail::camera_queried = true;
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
