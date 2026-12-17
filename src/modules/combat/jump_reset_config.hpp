#pragma once
#include "../core/setting_schema.hpp"
#include <algorithm>

namespace jump_reset_config
{
    struct config
    {
        int damage = 1; // 0: any, 1: living attacker, 2: player
        int chance = 100, jump_delay_ms = 0;
        bool simulate_jump = false;
        int hold_ms = 75, cooldown_ms = 140;
    };
    inline std::span<const modules::settings::descriptor<config>> schema()
    {
        using d = modules::settings::descriptor<config>;
        static constexpr modules::settings::label sources[]{
            {"Any damage"}, {"Players & mobs"}, {"Players only"}
        };
        static const d fields[]{
            d::choice("damage", {"Damage Source"}, &config::damage, sources)
                .tip("Choose which hits can trigger a jump."),
            d::integer("chance", {"Activation Chance"}, &config::chance, 0, 100, "%d%%")
                .tip("Roll once per hit."),
            d::integer("jump_delay_ms", {"Jump Delay"}, &config::jump_delay_ms, 0, 100, "%d ms")
                .tip("Extra millisecond delay after damage tick before jumping."),
            d::integer("cooldown_ms", {"Cooldown"}, &config::cooldown_ms, 100, 1000, "%d ms")
                .tip("Minimum time between jump presses. Hits during cooldown are skipped."),
            d::toggle("simulate_jump", {"Simulate Jump"}, &config::simulate_jump)
                .tip("Use a timed press of your Minecraft jump key instead of one tick."),
            d::integer("hold_ms", {"Hold Duration"}, &config::hold_ms, 50, 150, "%d ms")
                .when([](const config& v) { return v.simulate_jump; })
                .tip("Hold for at least one tick, with a 200 ms safety limit.")
        };
        return fields;
    }
    inline bool normalize(config& value)
    {
        if (value.damage < 0 || value.damage > 2) return false;
        value.chance = std::clamp(value.chance, 0, 100);
        value.jump_delay_ms = std::clamp(value.jump_delay_ms, 0, 100);
        value.cooldown_ms = std::clamp(value.cooldown_ms, 100, 1000);
        value.hold_ms = std::clamp(value.hold_ms, 50, 150);
        return true;
    }
    inline bool same_config(const config& a, const config& b)
    {
        return a.damage == b.damage && a.chance == b.chance && a.jump_delay_ms == b.jump_delay_ms &&
            a.simulate_jump == b.simulate_jump &&
            a.hold_ms == b.hold_ms && a.cooldown_ms == b.cooldown_ms;
    }
    inline bool visit_config(modules::config_visitor& visitor, config& live)
    {
        config candidate = live;
        const bool importing = visitor.importing();
        if (importing) visitor.stage_values(true);
        modules::settings::visit_fields(visitor, candidate, schema());
        if (!importing) return false;
        // Old Space-only profiles now follow the configured game binding too.
        if (visitor.has_field("mode")) {
            int legacy = 0;
            visitor.field("mode", legacy);
            if (legacy < 0 || legacy > 1) visitor.reject("Jump Reset: invalid legacy input mode.");
        }
        if (!visitor.has_field("damage")) {
            bool combat = candidate.damage != 0, players = candidate.damage == 2;
            visitor.field("only_combat", combat);
            visitor.field("players_only", players);
            candidate.damage = !combat ? 0 : players ? 2 : 1;
        }
        if (!normalize(candidate)) visitor.reject("Jump Reset: invalid damage source.");
        visitor.stage_values(false);
        if (visitor.reading() && visitor.valid()) { live = candidate; return true; }
        return false;
    }
}
