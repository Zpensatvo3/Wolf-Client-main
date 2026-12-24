#pragma once

#include <cstring>
#include "../modules/vape/v421_catalog.hpp"

namespace gui
{
    inline const char* module_description(const char* name)
    {
        if (!name) return "";
        if (std::strncmp(name, "Vape ", 5) == 0)
            for (const auto& item : modules::v421::catalog)
                if (std::strcmp(item.display, name) == 0) return item.description;
        struct entry { const char* name; const char* english; };
        static constexpr entry descriptions[]{
            { "friends manager", "Manage your friends list" },
            { "click gui", "Menu controls and shortcuts" },
            { "Self Destruct", "Close the client" },
            { "notifications", "Show module changes and messages" },
            { "nameprotect", "Show an alias instead of your name" },
            { "anti bot", "Skip suspected fake players" },
            { "Click Aim Assist", "Aim while clicking with selectable Legit and Blatant modes" },
            { "triggerbot", "Attack the target you aim at" },
            { "auto pre hit", "Strike with a sword and return to your firework rocket" },
            { "mace swap", "Switch to a mace before hitting" },
            { "anchor macro", "Place, charge and explode an anchor" },
            { "safe anchor", "Place cover, charge and detonate an anchor while standing still" },
            { "hit crystal", "Hold Use to place and break crystals" },
            { "crystal aura", "Attack with a sword and crystals" },
            { "jump reset", "Jump after taking a hit" },
            { "shield breaker", "Switch to an axe against shields" },
            { "auto totem", "Put a totem in your hand" },
            { "pearl macro", "Throw a pearl and switch back" },
            { "strafe", "Humanized A/D key weaving synced to client ticks" },
            { "macro", "Bind unlimited chat commands and messages to keys" },
            { "hotbar optimizer", "Sync hotbar slot changes immediately for smoother switching" },
            { "freecam", "Detach the camera to fly and scout around freely" },
            { "chest stealer", "Move chest items into your inventory" },
            { "elytra swapper", "Swap your elytra and chestplate" },
            { "auto tool", "Choose the right tool to break a block" },
            { "auto armor", "Equip your best armor" },
            { "sprint", "Sprint automatically while moving" },
            { "no jump delay", "Jump again without waiting" },
            { "fast stop", "Stop sliding when you stop moving" },
            { "inv walk", "Move while your inventory is open" },
            { "bridge assist", "Sneak at block edges" },
            { "fast place", "Place blocks and use potions faster" },
            { "fast exp", "Throw experience bottles faster" },
            { "pot refill", "Move healing potions to empty hotbar slots" },
            { "mouse tweaks", "Move items easily by dragging" },
            { "watermark", "Show the client logo" },
            { "arraylist", "List your enabled modules" },
            { "glow esp", "Highlight players with a glow" },
            { "chams", "Color player models" },
            { "player esp", "Mark players with boxes and labels" },
            { "item esp", "Mark items on the ground" },
            { "storage esp", "Mark chests and other storage blocks" },
            { "block esp", "Highlight selected blocks with 3D boxes" },
            { "radar", "Show nearby players on a radar" },
            { "full bright", "Make dark areas brighter" },
            { "nametag", "Show more details above players" },
            { "trajectories", "Show where thrown items will go" },
            { "optimizer", "Hide fire/water overlays, shrink totems and boost FPS" },
            { "aim assist", "Help you aim at a target" },
        };
        auto iequals = [](const char* a, const char* b)
        {
            while (*a && *b)
            {
                auto lower = [](unsigned char c) { return (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c - 'A' + 'a') : c; };
                if (lower(static_cast<unsigned char>(*a)) != lower(static_cast<unsigned char>(*b))) return false;
                ++a; ++b;
            }
            return *a == '\0' && *b == '\0';
        };
        for (const auto& description : descriptions)
            if (iequals(description.name, name))
                return description.english;
        return "Client module";
    }
}
