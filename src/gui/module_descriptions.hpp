#pragma once

#include <cstring>

namespace gui
{
    inline const char* module_description(const char* name)
    {
        if (!name) return "";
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
            { "mace swap", "Switch to a mace before hitting" },
            { "anchor macro", "Place, charge and explode an anchor" },
            { "safe anchor", "Place cover, charge and detonate an anchor while standing still" },
            { "hit crystal", "Hold Use to place and break crystals" },
            { "crystal aura", "Attack with a sword and crystals" },
            { "jump reset", "Jump after taking a hit" },
            { "shield breaker", "Switch to an axe against shields" },
            { "auto totem", "Put a totem in your hand" },
            { "pearl macro", "Throw a pearl and switch back" },
            { "strafe", "Redirect movement smoothly while preserving speed" },
            { "macro", "Bind unlimited chat commands and messages to keys" },
            { "inventory profile", "Automatically arrange your hotbar by item rules and presets" },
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
            { "china hat", "Wear a cone hat in third person" },
            { "wings", "Wear animated wings in third person" },
            { "cape", "Wear a cape that sways as you move" },
            { "sky", "Change the sky and horizon colors" },
            { "ambience", "Animated northern lights, starfield, shooting stars, ambient particles and world mood" },
            { "trails", "Leave particles and footprints as you move" },
            { "hit particles", "Show particles when your target takes a hit" },
            { "jump circles", "Show rings when you jump or land" },
            { "block highlight", "Outline the block you look at" },
            { "view model", "Adjust the look of items in your hands" },
            { "player esp", "Mark players with boxes and labels" },
            { "item esp", "Mark items on the ground" },
            { "storage esp", "Mark chests and other storage blocks" },
            { "block esp", "Highlight selected blocks with 3D boxes" },
            { "radar", "Show nearby players on a radar" },
            { "full bright", "Make dark areas brighter" },
            { "nametag", "Show more details above players" },
            { "trajectories", "Show where thrown items will go" },
            { "spotify hud", "Show your Spotify song and lyrics" },
            { "target hud", "Show your target's health and equipment" },
            { "potion hud", "Display active potion effects, icons and timers" },
            { "glint", "Customize item and armor enchantment glint" },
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
