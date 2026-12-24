#pragma once

namespace modules::v421
{
    struct entry
    {
        const char* id;
        const char* display;
        const char* java_name;
        const char* description;
        const char* conflicts[3]{};
    };

    // Runtime names match the supplied sources, including LeftClicker -> AutoClicker.
    inline constexpr entry catalog[]{
        {"v421_aim_assist", "Vape Aim Assist", "AimAssist", "Smoothly aim at nearby targets", {"click_aim_assist", "vape_aim_assist"}},
        {"v421_auto_clicker", "Vape Auto Clicker", "AutoClicker", "Repeat attacks while holding left click", {"triggerbot"}},
        {"v421_auto_mace", "Vape Auto Mace", "AutoMace", "Switch to a mace for falling attacks", {"mace_swap"}},
        {"v421_block_hit", "Vape Block Hit", "BlockHit", "Time blocking between attacks"},
        {"v421_crystal_aura", "Vape Crystal Aura", "CrystalAura", "Place and break end crystals", {"crystal_aura", "hit_crystal"}},
        {"v421_hit_flick", "Vape Hit Flick", "HitFlick", "Adjust the knockback angle on hit", {"click_aim_assist", "vape_aim_assist"}},
        {"v421_hit_select", "Vape Hit Select", "HitSelect", "Control attack timing during trades"},
        {"v421_jump_reset", "Vape Jump Reset", "JumpReset", "Time a jump when taking a hit", {"jump_reset"}},
        {"v421_reach", "Vape Reach", "Reach", "Adjust attack reach"},
        {"v421_right_clicker", "Vape Right Clicker", "RightClicker", "Repeat use while holding right click", {"fast_place"}},
        {"v421_shield_breaker", "Vape Shield Breaker", "ShieldBreaker", "Use an axe against shields", {"shield_breaker"}},
        {"v421_silent_aura", "Vape Silent Aura", "SilentAura", "Select and attack nearby targets", {"click_aim_assist", "vape_aim_assist", "triggerbot"}},
        {"v421_sprint", "Vape Sprint", "Sprint", "Keep sprint active while moving", {"sprint"}},
        {"v421_triggerbot", "Vape Triggerbot", "Triggerbot", "Attack the target under the crosshair", {"triggerbot"}},
        {"v421_wtap", "Vape W-Tap", "WTap", "Reset sprint between hits"},
        {"v421_auto_anchor", "Vape Auto Anchor", "AutoAnchor", "Place, charge and detonate an anchor", {"anchor_macro", "safe_anchor"}},
        {"v421_auto_totem", "Vape Auto Totem", "AutoTotem", "Equip a totem in the offhand", {"auto_totem"}},
    };

    void register_modules();
}
