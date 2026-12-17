#define main existing_config_fields_round_trip_test
#include "config_fields_test.cpp"
#undef main
#include "../src/modules/combat/jump_reset_config.hpp"
#include <cassert>
#include <initializer_list>

class jump_fixture final : public modules::module
{
public:
    jump_fixture() : module("jump_reset") {}
    jump_reset_config::config settings;
    int revisions = 0;
    void visit_config(modules::config_visitor& v) override
    {
        if (jump_reset_config::visit_config(v, settings)) ++revisions;
    }
};

int main()
{
    using namespace jump_reset_config;
    jump_fixture fixture;
    const auto initial = fixture.export_config_settings();
    assert(initial.find("profile") == std::string::npos);
    assert(fixture.validate_config_settings(initial) && fixture.revisions == 0);
    assert(fixture.apply_config_settings(initial) && fixture.revisions == 1);
    assert(fixture.settings.damage == 1 && fixture.settings.chance == 100 && fixture.settings.jump_delay_ms == 0);
    assert(initial.find("\"mode\"") == std::string::npos);
    assert(fixture.apply_config_settings(R"({"mode":1,"chance":75,"jump_delay_ms":25,"only_combat":false})"));
    assert(fixture.settings.chance == 75 && fixture.settings.jump_delay_ms == 25 && fixture.settings.damage == 0);

    assert(!fixture.settings.simulate_jump && fixture.settings.cooldown_ms == 140);
    assert(fixture.apply_config_settings(R"({"simulate_jump":true,"hold_ms":99,"cooldown_ms":600,"only_combat":true,"players_only":true})"));
    assert(fixture.settings.simulate_jump && fixture.settings.hold_ms == 99 && fixture.settings.cooldown_ms == 600 && fixture.settings.damage == 2);
    const auto saved = fixture.export_config_settings();
    const int revisions = fixture.revisions;
    for (const auto* invalid : {R"({"damage":3})", R"({"mode":-1})", R"({"mode":2})", R"({"mode":"bad"})",
        R"({"chance":1e999})", R"({"chance":20,"only_combat":"bad"})", R"({"jump_delay_ms":"bad"})"}) {
        assert(!fixture.validate_config_settings(invalid));
        assert(!fixture.apply_config_settings(invalid));
        assert(fixture.export_config_settings() == saved && fixture.revisions == revisions);
    }
    assert(fixture.apply_config_settings(R"({"chance":-5,"jump_delay_ms":150})"));
    assert(fixture.settings.chance == 0 && fixture.settings.jump_delay_ms == 100 && fixture.settings.damage == 2);
    assert(fixture.apply_config_settings("{}") && fixture.revisions == revisions + 2);
    assert(fixture.apply_config_settings(R"({"damage":1,"players_only":true})"));
    assert(fixture.settings.damage == 1);
    assert(fixture.apply_config_settings(saved) && fixture.settings.damage == 2);
    config defaults;
    assert(defaults.damage == 1 && defaults.chance == 100 && defaults.jump_delay_ms == 0);
    assert(!schema().back().condition(defaults) && schema().back().condition(fixture.settings));
    std::cout << "Jump settings migration, conditional controls and atomic import passed.\n";
}
