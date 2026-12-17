#pragma once
#include <array>
#include <memory>
#include "settings/sky_settings.hpp"

namespace sky_panorama
{
    struct ambience_sky_state
    {
        bool enabled = false;
        bool reduce_motion = false;
        bool northern_lights = true;
        int aurora_quality = 1;
        float aurora_intensity = 0.95f;
        float aurora_speed = 1.0f;
        float aurora_height = 0.34f;
        std::array<float, 3> aurora_primary{ 0.10f, 0.96f, 0.62f };
        std::array<float, 3> aurora_secondary{ 0.58f, 0.28f, 0.98f };
        bool stars = true;
        float star_brightness = 0.90f;
        bool shooting_stars = true;
        bool horizon_glow = true;
        float sky_contrast = 0.32f;
    };

    // All calls and the Fabric callback run on Minecraft's render thread.
    class renderer
    {
    public:
        renderer();
        ~renderer();
        bool connect();
        void configure(const module_settings::sky&,bool enabled,bool reduce_motion);
        void configure_colors(int sky, int fog, float strength, bool match_fog, bool enabled);
        void configure_ambience(const ambience_sky_state& state);
        bool ambience_gpu_active() const;
        const char* ambience_error() const;
        void shutdown();
        const char* error() const;
    private:
        struct runtime;
        std::unique_ptr<runtime> state_;
    };

    // Shared render-thread sky pass used by both Sky and Ambience modules.
    renderer& shared();
}
