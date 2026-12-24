#include "public_config.hpp"
#include "module_registry.hpp"
#include "config_json.hpp"
#include "anchor_config_migration.hpp"
#include "totem_config_migration.hpp"
#include "click_aim_config_migration.hpp"
#include "../../platform/input/key_codes.hpp"
#include <set>
#include <vector>

std::string modules::export_public_config()
{
    std::string output = "{\"modules\":[";
    bool first = true;
    for (const module* current : get_modules()) {
        if (!current) continue;
        if (!first) output += ',';
        first = false;
        output += "{\"id\":\"" + config_json::escape(current->get_id()) + "\",\"enabled\":" +
            (current->enabled ? "true" : "false") + ",\"keybind\":" + std::to_string(current->get_keybind()) +
            ",\"settings\":" + current->export_config_settings() + "}";
    }
    return output + "]}";
}

bool modules::apply_public_config(const std::string& payload, std::string& message, bool restore_keybinds)
{
    using config_json::kind;
    const auto document = config_json::parse(payload);
    if (!document || document->type != kind::object) {
        message = "Invalid config JSON (check syntax, duplicate fields and the 96 KB limit).";
        return false;
    }
    // Read old documents without making a version field part of new configs.
    if (const auto* legacy = document->find("version"); legacy && legacy->integer() != 3) {
        message = "Unsupported legacy config format."; return false;
    }
    const auto* list = document->find("modules");
    if (!list || list->type != kind::array || list->items.size() > 128) {
        message = "Config must contain a modules list with at most 128 entries."; return false;
    }
    struct pending_module {
        module* target;
        bool enabled;
        int keybind;
        std::string settings, previous;
    };
    std::vector<pending_module> pending;
    std::set<std::string> seen;
    const config_json::value* old_anchor = nullptr;
    const config_json::value* old_blatant = nullptr;
    const config_json::value* old_totem = nullptr;
    const config_json::value* old_legit_totem = nullptr;
    const config_json::value *click_modern = nullptr, *click_legit = nullptr, *click_blatant = nullptr;
    for (const auto& entry : list->items) {
        if (entry.type != kind::object) { message = "Config module entry must be an object."; return false; }
        const auto* id = entry.find("id");
        const auto* enabled = entry.find("enabled");
        const auto* keybind = entry.find("keybind");
        const auto* settings = entry.find("settings");
        if (!id || id->type != kind::string || id->text.empty() || id->text.size() > 128) {
            message = "Config module ID is missing or invalid."; return false;
        }
        if (!seen.insert(id->text).second) { message = id->text + ": duplicate module ID."; return false; }
        const auto binding = keybind ? keybind->integer() : std::nullopt;
        if (!enabled || enabled->type != kind::boolean || !binding || !platform::keys::valid(*binding) ||
            !settings || settings->type != kind::object) {
            message = id->text + ": expected enabled (bool), a valid keybind and settings (object).";
            return false;
        }
        const bool anchor_alias = id->text == "anchor_macro" || id->text == "blatant_anchor_macro";
        const bool totem_alias = id->text == "auto_totem" || id->text == "legit_auto_totem";
        const bool click_alias = id->text == "click_aim_assist" || id->text == "legit_click_aim_assist" || id->text == "blatant_click_aim_assist";
        module* current = find_module_by_id(click_alias ? "click_aim_assist" : anchor_alias ? "anchor_macro" : totem_alias ? "auto_totem" : id->text);
        if (!current) continue; // Removed/unavailable modules do not block compatible ones.
        if (click_alias) {
            const bool modern = id->text == "click_aim_assist";
            const bool blatant = id->text == "blatant_click_aim_assist";
            const auto converted = modern ? std::string(settings->raw) : config_migration::encode(config_migration::click_aim_fields(*settings, blatant));
            if (!current->validate_config_settings(converted)) {
                message = id->text + ": " + config_validation_error(*current, converted); return false;
            }
            (modern ? click_modern : blatant ? click_blatant : click_legit) = &entry;
            continue;
        }
        if (anchor_alias)
        {
            const bool blatant = id->text == "blatant_anchor_macro";
            const auto converted = config_migration::encode(config_migration::anchor_fields(*settings,blatant,
                !blatant && config_migration::unified_anchor(*settings)));
            if (!current->validate_config_settings(converted)) {
                message = id->text + ": " + config_validation_error(*current,converted); return false;
            }
            (blatant ? old_blatant : old_anchor) = &entry;
            continue;
        }
        if (totem_alias)
        {
            const bool legit = id->text == "legit_auto_totem";
            const auto converted = config_migration::encode(config_migration::totem_fields(*settings, legit));
            if (!current->validate_config_settings(converted)) {
                message = id->text + ": " + config_validation_error(*current, converted); return false;
            }
            (legit ? old_legit_totem : old_totem) = &entry;
            continue;
        }
        const std::string fields(settings->raw);
        if (!current->validate_config_settings(fields)) {
            message = id->text + ": " + config_validation_error(*current, fields); return false;
        }
        pending.push_back({current, enabled->boolean, *binding, fields, current->export_config_settings()});
    }
    if (old_anchor || old_blatant)
    {
        auto* target = find_module_by_id("anchor_macro");
        const auto merged = config_migration::merge_anchor(old_anchor,old_blatant);
        if (!target->validate_config_settings(merged.settings)) {
            message = "anchor_macro: " + config_validation_error(*target,merged.settings); return false;
        }
        pending.push_back({target,merged.enabled,merged.keybind,merged.settings,target->export_config_settings()});
    }
    if (old_totem || old_legit_totem)
    {
        auto* target = find_module_by_id("auto_totem");
        const auto merged = config_migration::merge_totem(old_totem, old_legit_totem);
        if (!target->validate_config_settings(merged.settings)) {
            message = "auto_totem: " + config_validation_error(*target, merged.settings); return false;
        }
        pending.push_back({target, merged.enabled, merged.keybind, merged.settings, target->export_config_settings()});
    }
    if (click_modern || click_legit || click_blatant) {
        auto* target = find_module_by_id("click_aim_assist");
        const auto merged = config_migration::merge_click_aim(click_modern, click_legit, click_blatant);
        if (!target->validate_config_settings(merged.settings)) {
            message = "click_aim_assist: " + config_validation_error(*target, merged.settings); return false;
        }
        pending.push_back({target, merged.enabled, merged.keybind, merged.settings, target->export_config_settings()});
    }
    if (pending.empty()) { message = "This config has no compatible modules."; return false; }
    // Every entry is checked before any mutation. Restore earlier settings if an
    // unexpected application failure occurs; enabled/keybinds publish only last.
    for (std::size_t i = 0; i < pending.size(); ++i) {
        if (pending[i].target->apply_config_settings(pending[i].settings)) continue;
        bool restored = true;
        for (std::size_t j = 0; j <= i; ++j)
            if (!pending[j].target->apply_config_settings(pending[j].previous)) restored = false;
        message = std::string(pending[i].target->get_id()) +
            (restored ? ": could not apply config; previous settings restored." :
                ": could not apply config; some previous settings could not be restored.");
        return false;
    }
    for (const auto& item : pending) {
        item.target->enabled = item.enabled;
        if (restore_keybinds) item.target->set_keybind(platform::keys::binding_allowed(item.keybind) ? item.keybind : 0);
    }
    message = std::to_string(pending.size()) + " module settings loaded.";
    return true;
}

std::string modules::export_keybind_config(bool extended)
{
    std::string output = "{\"modules\":[";
    bool first = true;
    for (const auto* entry : get_modules()) {
        if (!entry || !entry->supports_keybind()) continue;
        if (!first) output += ',';
        first = false;
        const auto bindings = entry->bindings();
        output += "{\"id\":\"" + config_json::escape(entry->get_id()) + "\",\"keybind\":" +
            std::to_string(bindings[0].code);
        if (extended && (bindings[0].pack() != bindings[0].code || bindings[1].code)) {
            output += ",\"hotkeys\":[";
            bool comma = false;
            for (const auto& key : bindings) {
                if (!key.code) continue;
                if (comma) output += ',';
                output += std::to_string(key.pack());
                comma = true;
            }
            output += ']';
        }
        output += '}';
    }
    return output + "]}";
}

bool modules::apply_keybind_config(const std::string& payload, std::string& message)
{
    using config_json::kind;
    const auto document = config_json::parse(payload);
    const auto* list = document && document->type == kind::object ? document->find("modules") : nullptr;
    if (!list || list->type != kind::array || list->items.size() > 128) {
        message = "Invalid keybind profile."; return false;
    }
    std::set<std::string> seen;
    std::vector<std::pair<module*, hotkeys>> pending;
    auto decode = [](const config_json::value& row, hotkeys& keys) {
        const int primary = *row.find("keybind")->integer();
        keys[0].code = platform::keys::binding_allowed(primary) ? primary : 0;
        auto* list = row.find("hotkeys");
        if (!list) return true;
        if (list->type != kind::array || list->items.empty() || list->items.size() > keys.size()) return false;
        std::set<int> codes;
        int index = 0;
        for (const auto& item : list->items) {
            const int bits = item.integer().value_or(-1);
            if (bits < 1 || bits > 8191) return false;
            auto k = hotkey::unpack(bits);
            if (!k.code || !platform::keys::binding_allowed(k.code) || int(k.mode)>2 || !codes.insert(k.code).second) return false;
            keys[index++] = k;
        }
        return keys[0].code == primary;
    };
    const config_json::value *click_modern = nullptr, *click_legit = nullptr, *click_blatant = nullptr;
    for (const auto& entry : list->items) {
        const auto* id = entry.type == kind::object ? entry.find("id") : nullptr;
        const auto* binding = entry.find("keybind");
        const auto value = binding ? binding->integer() : std::nullopt;
        if (!id || id->type != kind::string || id->text.empty() || id->text.size() > 128 ||
            !seen.insert(id->text).second || !value || !platform::keys::valid(*value)) {
            message = "Invalid or duplicate keybind entry; no changes applied."; return false;
        }
        hotkeys keys{};
        if (!decode(entry, keys)) { message = "Invalid hotkey list."; return false; }
        if (id->text == "click_aim_assist") { click_modern = &entry; continue; }
        if (id->text == "legit_click_aim_assist") { click_legit = &entry; continue; }
        if (id->text == "blatant_click_aim_assist") { click_blatant = &entry; continue; }
        if (auto* target = find_module_by_id(id->text); target && target->supports_keybind())
            pending.emplace_back(target, keys);
    }
    // Modern binding wins; otherwise the nonzero Legit binding wins ties.
    const auto* selected = click_modern ? click_modern : click_legit;
    if (!selected || (!click_modern && *selected->find("keybind")->integer() == 0)) selected = click_blatant ? click_blatant : selected;
    if (selected) if (auto* target = find_module_by_id("click_aim_assist")) {
        hotkeys keys{};
        decode(*selected, keys);
        pending.emplace_back(target, keys);
    }
    for (const auto& [target, keys] : pending) target->set_bindings(keys);
    message = "Keybinds loaded.";
    return true;
}
