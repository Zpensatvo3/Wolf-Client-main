#pragma once
#include "v421_catalog.hpp"
#include <array>
#include <iterator>

namespace modules::v421
{
    struct control
    {
        const char* key{};
        const char* label{};
        int initial{}, low{}, high{};
        int scale = 1;
        const char* format = "%d";
        const char* const* choices = nullptr;
    };

    constexpr control toggle(const char* key, const char* title, bool initial = false)
    {
        return {key, title, initial, 0, 1};
    }
    constexpr control chance{"chance","Chance",100,0,100,1,"%d%%"};
    constexpr control range{"range","Range",35,10,60,10,"%.1f m"};
    constexpr control fov{"fov","FOV",90,5,360,1,"%d deg"};
    constexpr control min_cps{"min_cps","Minimum CPS",8,1,20};
    constexpr control max_cps{"max_cps","Maximum CPS",12,1,20};
    constexpr control cooldown{"cooldown","Attack cooldown",100,10,100,1,"%d%%"};
    constexpr control swap_back{"swap_back","Swap back delay",2,1,10,1,"%d ticks"};
    constexpr control delay(const char* key, const char* label, int value, int maximum = 500)
    {
        return {key,label,value,0,maximum,1,"%d ms"};
    }
    inline constexpr const char* random_modes[]{"Normal","Extra","Extra+"};
    inline constexpr const char* priority[]{"Yaw","Distance","Armor","Threat","Health"};
    inline constexpr const char* areas[]{"Center","Closest"};
    inline constexpr const char* rotation[]{"Simple","Adaptive"};
    inline constexpr const char* reach_modes[]{"Advanced","Normal"};
    inline constexpr const char* select_modes[]{"Pause","Active"};
    inline constexpr const char* block_modes[]{"Manual","Predict","Auto","Lag"};
    inline constexpr const char* items[]{"All","Swords","Axes","Maces","Weapons","Blocks","Custom"};
    inline constexpr const char* mace_modes[]{"Manual","Auto"};
    inline constexpr const char* enchantments[]{"Density","Breach"};
    inline constexpr const char* anchor_modes[]{"On bind","On place"};
    inline constexpr const char* optimizations[]{"None","Rapid fire","Predict"};
    inline constexpr const char* crystal_modes[]{"Auto","Manual"};
    inline constexpr const char* explosion_items[]{"Totem of Undying","Mace","Sword","Axe","Custom"};
    template<size_t N>
    constexpr control choice(const char* key,const char* title,const char* const (&labels)[N],int initial=0)
    {
        return {key,title,initial,0,int(N)-1,1,"%d",labels};
    }
    constexpr auto held = choice("items","Allowed items",items);
    constexpr auto mouse = toggle("mouse","Require mouse down");
    constexpr auto target = choice("priority","Target mode",priority);
    constexpr auto area = choice("area","Target area",areas);
    constexpr auto shield = toggle("shield","Shield check");
    constexpr auto jitter = toggle("jitter","Jitter");
    constexpr auto hold = toggle("hold","Hold to click",true);
    constexpr auto randomize = choice("randomization","Randomization",random_modes,1);
    constexpr int width = 24;
    struct settings_row { const char* name; control fields[width]; };
    inline constexpr settings_row controls[]{
        {"AimAssist",{{"range","Distance",50,10,80,10,"%.1f m"},{"fov","Max angle",180,1,360,1,"%d deg"},
            {"speed","Horizontal speed",5,1,25},toggle("click","Require mouse down",true),
            toggle("vertical","Aim vertically"),{"vertical_speed","Vertical speed",5,1,10},
            toggle("strafe","Strafe increase"),toggle("breaking","Check block break"),target,area,
            choice("mode","Mode",rotation),held,toggle("break_filter","Break blocks whitelist")}},
        {"AutoClicker",{{"min_cps","Minimum CPS",6,1,20},{"max_cps","Maximum CPS",13,1,20},
            delay("start","Start delay",0,1000),randomize,hold,jitter,toggle("trigger","Trigger mode"),
            toggle("break","Break blocks"),delay("break_delay","Break blocks delay",10,2000),held,toggle("break_filter","Break blocks whitelist")}},
        {"AutoMace",{{"fall","Fall distance",15,0,60,10,"%.1f m"},swap_back,toggle("smash","Smash only",true),
            toggle("stun","Stun slam"),chance,toggle("aim","Aim"),{"aim_range","Aim range",60,20,100,10,"%.1f m"},
            toggle("attack","Attack"),{"extra_min","Minimum extra delay",0,-200,200,10,"%.1f ticks"},held,
            choice("selection","Mace selection",mace_modes),choice("mace_type","Mace type",enchantments),
            toggle("unequip","Auto unequip Elytra"),toggle("reequip","Re-equip Elytra"),toggle("silent_aim","Silent aim"),
            {"extra_max","Maximum extra delay",0,-200,200,10,"%.1f ticks"}}},
        {"BlockHit",{delay("duration","Block duration",100),chance,toggle("mouse","Require mouse down",true),
            toggle("manual","Ignore manual block",true),{"angle","Angle",90,0,360,1,"%d deg"},
            {"distance","Distance",50,0,60,10,"%.1f m"},choice("mode","Mode",block_modes),
            delay("lag_min","Minimum delay",50),delay("lag_max","Maximum delay",100)}},
        {"CrystalAura",{{"range","Range",45,0,60,10,"%.1f m"},delay("additional_delay","Additional delay",0),choice("crystal_mode","Mode",crystal_modes),
            {"health","Minimum health",0,0,20},toggle("anti_suicide","Anti suicide",true),
            {"max_damage","Max self damage",19,0,20},toggle("auto_obsidian","Auto obsidian"),
            {"angle","Max angle",120,1,360,1,"%d deg"},{"efficiency","Min efficiency",50,0,100,1,"%d%%"},
            toggle("predict","Predict attack velocity",true),choice("priority","Target mode",priority,1),
            delay("delay_min","Minimum delay",50),delay("delay_max","Maximum delay",150),
            {"aim_speed","Aim speed",45,10,100,10,"%.1f"},choice("optimization","Optimization",optimizations),
            {"rapid_efficiency","Rapid min efficiency",50,0,100,1,"%d%%"}}},
        {"HitFlick",{{"angle","Angle",90,0,360,1,"%d deg"},chance,delay("delay","Flick delay",250,2000),
            toggle("random_offset","Randomize offset"),{"offset","Offset range",0,0,180,1,"%d deg"},
            toggle("invert","Strafe invert"),toggle("select","Select hits",true),held,toggle("blink","Blink")}},
        {"HitSelect",{{"chance","Chance",90,0,100,1,"%d%%"},choice("mode","Mode",select_modes)}},
        {"JumpReset",{{"chance","Chance",40,0,100,1,"%d%%"},{"accuracy","Minimum accuracy",40,0,100,1,"%d%%"},
            toggle("target","Only when targeting"),toggle("water","Water check"),{"max_accuracy","Maximum accuracy",60,0,100,1,"%d%%"}}},
        {"Reach",{{"range","Maximum range",310,300,400,100,"%.2f m"},toggle("sprint","Sprinting only"),
            {"chance","Chance",50,0,100,1,"%d%%"},toggle("water","Disable in water"),
            {"min_range","Minimum range",300,300,400,100,"%.2f m"},choice("mode","Chance mode",reach_modes),
            toggle("vertical","Vertical check"),toggle("misplace","Misplace"),toggle("disadvantage","Disadvantage")}},
        {"RightClicker",{{"min_cps","Minimum CPS",7,1,20},{"max_cps","Maximum CPS",13,1,20},
            delay("start","Start delay",0,1000),choice("randomization","Randomization",random_modes,2),hold,jitter,held}},
        {"ShieldBreaker",{swap_back,{"swap_delay","Swap delay",0,0,10,1,"%d ticks"},toggle("double","Double click"),held}},
        {"SilentAura",{{"attack_range","Attack range",30,10,60,10,"%.1f m"},{"fov","Max angle",120,1,360,1,"%d deg"},
            {"strength","Minimum attack strength",0,0,100,1,"%d%%"},
            delay("attack_delay","Attack delay",0),mouse,shield,toggle("switch","Switch"),choice("priority","Target mode",priority,1),
            {"aps_min","Minimum APS",6,1,20},{"aps_max","Maximum APS",13,1,20},toggle("perfect","Perfect swing"),
            toggle("break","Break blocks"),delay("break_delay","Break blocks delay",10,2000),held,
            toggle("death","Disable on death"),{"aim_speed","Aim speed",70,10,100,10,"%.1f"},area,
            {"extra_distance","Extra swing distance",10,0,30,10,"%.1f m"},toggle("break_filter","Break blocks whitelist")}},
        {"Sprint",{toggle("cancel_invisible","Cancel invis")}},
        {"Triggerbot",{delay("hover","Mouse over delay",0,200),mouse,shield,cooldown,
            toggle("first","Select first hit"),toggle("ignore","Ignore activation click"),toggle("crits","Air crits"),
            {"extra_min","Minimum extra delay",0,-200,200,10,"%.1f ticks"},
            {"extra_max","Maximum extra delay",0,-200,200,10,"%.1f ticks"},
            {"early","Early hit chance",0,0,100,1,"%d%%"},{"miss","Target miss chance",0,0,100,1,"%d%%"},
            delay("hover_max","Maximum hover delay",0,200),held}},
        {"WTap",{{"chance","Chance",90,0,100,1,"%d%%"},delay("release","Release delay",0),
            delay("repress","Re-press delay",0),toggle("select","Select hits",true)}},
        {"AutoAnchor",{delay("place","Minimum delay",50),delay("charge","Maximum delay",100),toggle("explode","Detonate",true),
            choice("anchor_mode","Mode",anchor_modes),toggle("double","Double anchor"),toggle("safe","Safe anchor"),
            toggle("aim","Aim assist",true),{"aim_speed","Aim speed",120,10,150,10,"%.1f"},
            {"explosion_slot","Explosion slot",0,0,9},toggle("silent_aim","Silent aim",true),
            toggle("explosion_whitelist","Explosion item whitelist"),choice("explosion_item","Explosion item",explosion_items)}},
        {"AutoTotem",{delay("min_delay","Minimum delay",100),delay("max_delay","Maximum delay",120),
            toggle("open","Open inventory",true),toggle("random_slot","Random slot",true),
            toggle("close","Close inventory",true),toggle("inventory","Inventory only"),
            toggle("extra","Extra randomization",true),toggle("count","Show totem count"),toggle("silent","Silent open"),
            delay("move_min","Silent move min",100,200),delay("move_max","Silent move max",120,200)}}
    };
    static_assert(std::size(controls) == std::size(catalog));
    using values = std::array<int, width>;
}
