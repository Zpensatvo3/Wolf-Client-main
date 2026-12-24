#include "keybind_profile.hpp"
#include "../gui/gui.hpp"
#include "../modules/core/config_json.hpp"
#include "../modules/core/public_config.hpp"
#include "../modules/core/module_registry.hpp"
#include <algorithm>
#include "../platform/input/key_codes.hpp"

std::string configs::keybind_profile::capture(bool extended)
{
    auto keys = modules::export_keybind_config(extended);
    keys.pop_back();
    return keys + ",\"menu_key\":" + std::to_string(gui::menu_key.load()) + "}";
}

bool configs::keybind_profile::apply(const std::string& payload)
{
    const auto doc = modules::config_json::parse(payload);
    const auto* menu = doc ? doc->find("menu_key") : nullptr;
    const int key = menu ? menu->integer().value_or(-1) : -1;
    if (!platform::keys::menu_key_allowed(key)) return false;
    std::string message;
    if (!modules::apply_keybind_config(payload,message)) return false;
    // An account switch must not inherit bindings absent from the new account.
    const auto& rows=doc->find("modules")->items;
    for (auto* mod : modules::get_modules()) {
        if (!mod || !mod->supports_keybind()) continue;
        const bool present=std::any_of(rows.begin(),rows.end(),[mod](const auto& row){
            return row.find("id")->text==mod->get_id();
        });
        if (!present) mod->set_keybind(0);
    }
    gui::menu_key.store(key);
    return true;
}
