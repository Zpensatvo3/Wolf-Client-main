#pragma once

namespace services::game
{
    enum class terrain_owner { freecam, xray };

    // Render-thread only. Preserve the setting from before the first request.
    struct terrain_visibility
    {
        bool freecam = false;
        bool xray = false;
        bool original = true;

        bool update(terrain_owner owner, bool enable, bool current)
        {
            if (!freecam && !xray)
                original = current;
            (owner == terrain_owner::freecam ? freecam : xray) = enable;
            return !freecam && !xray && original;
        }
    };
}
