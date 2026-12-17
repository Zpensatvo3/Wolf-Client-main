#define ONESTEP_UI_NO_REDIRECT
#include "modules.hpp"
#undef ONESTEP_UI_NO_REDIRECT
#include "module_catalog.hpp"

namespace
{
    using module_factory = modules::module* (*)();

    template <typename Module>
    modules::module* create_module()
    {
        return new Module();
    }


    struct descriptor
    {
        const char* stable_id;
        module_factory create;
    };

    const descriptor default_modules[] = {
        { "friends_manager", &create_module<modules::friend_manager> },
        { "click_gui", &create_module<modules::click_gui> },
        { "panic", &create_module<modules::panic> },
        { "notifications", &create_module<modules::notifications> },
        { "nameprotect", &create_module<modules::nameprotect> },
        { "anti_bot", &create_module<modules::anti_bot> },
        { "click_aim_assist", &create_module<modules::click_aim_assist> },
        { "vape_aim_assist", &modules::create_vape_aim },
        { "triggerbot", &create_module<modules::triggerbot> },
        { "mace_swap", &create_module<modules::mace_swap> },
        { "anchor_macro", &create_module<modules::anchor_macro> },
        { "safe_anchor", &create_module<modules::safe_anchor> },
        { "hit_crystal", &create_module<modules::hit_crystal> },
        { "crystal_aura", &create_module<modules::crystal_aura> },
        { "watermark", &create_module<modules::watermark> },
        { "arraylist", &create_module<modules::arraylist> },
        { "glow_esp", &create_module<modules::glow_esp> },
        { "chams", &create_module<modules::chams> },
        { "china_hat", &create_module<modules::china_hat> },
        { "wings", &create_module<modules::wings> },
        { "cape", &create_module<modules::cape> },
        { "sky", &create_module<modules::sky> },
        { "ambience", &create_module<modules::ambience> },
        { "trails", &create_module<modules::trails> },
        { "hit_particles", &create_module<modules::hit_particles> },
        { "jump_circles", &create_module<modules::jump_circles> },
        { "block_highlight", &create_module<modules::block_highlight> },
        { "view_model", &create_module<modules::view_model> },
        { "player_esp", &create_module<modules::player_esp> },
        { "item_esp", &create_module<modules::item_esp> },
        { "storage_esp", &create_module<modules::storage_esp> },
        { "block_esp", &create_module<modules::block_esp> },
        { "xray", &create_module<modules::xray> },
        { "radar", &create_module<modules::radar> },
        { "spotify_hud", &create_module<modules::spotify_hud> },
        { "target_hud", &create_module<modules::target_hud> },
        { "potion_hud", &create_module<modules::potion_hud> },
        { "full_bright", &create_module<modules::full_bright> },
        { "glint", &create_module<modules::glint> },
        { "optimizer", &create_module<modules::optimizer> },
        { "nametag", &create_module<modules::nametag> },
        { "jump_reset", &create_module<modules::jump_reset> },
        { "shield_breaker", &create_module<modules::shield_breaker> },
        { "auto_totem", &create_module<modules::auto_totem> },
        { "pearl_macro", &create_module<modules::pearl_macro> },
        { "chest_stealer", &create_module<modules::chest_stealer> },
        { "elytra_swapper", &create_module<modules::elytra_swapper> },
        { "auto_tool", &create_module<modules::auto_tool> },
        { "auto_armor", &create_module<modules::auto_armor> },
        { "sprint", &create_module<modules::sprint> },
        { "no_jump_delay", &create_module<modules::no_jump_delay> },
        { "fast_stop", &create_module<modules::fast_stop> },
        { "strafe", &create_module<modules::strafe> },
        { "macro", &create_module<modules::macro> },
        { "inventory_profile", &create_module<modules::inventory_profile> },
        { "hotbar_optimizer", &create_module<modules::hotbar_optimizer> },
        { "freecam", &create_module<modules::freecam> },
        { "fly", &create_module<modules::fly> },
        { "inv_walk", &create_module<modules::inv_walk> },
        { "trajectories", &create_module<modules::trajectories> },
        { "bridge_assist", &create_module<modules::bridge_assist> },
        { "fast_place", &create_module<modules::fast_place> },
        { "fast_exp", &create_module<modules::fast_exp> },
        { "pot_refill", &create_module<modules::pot_refill> },
        { "mouse_tweaks", &create_module<modules::mouse_tweaks> },
    };
}

void modules::register_default_modules()
{
    for (const descriptor& entry : default_modules)
    {
        module* instance = entry.create();
        if (!instance || std::string_view(instance->get_id()) != entry.stable_id)
        {
            delete instance;
            continue;
        }
        register_module(instance);
    }
}
