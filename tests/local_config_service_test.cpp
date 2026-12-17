#include "../src/configs/configs.hpp"
#include "../src/configs/local_profile_store.hpp"
#include <cassert>
#include <fstream>
#include <optional>

int main(int argc, char** argv)
{
    assert(argc == 2);
    const std::filesystem::path directory(argv[1]);
    const auto profile_file = directory / "profile.json";
    const std::string payload = R"({"modules":[]})";
    configs::initialize(directory);
    assert(configs::get_snapshot().success && configs::get_snapshot().entries.empty());
    configs::publish(0, "Test profile", "Unicode: Türkçe", "Player", payload, 0);
    auto snapshot = configs::get_snapshot();
    assert(snapshot.success && snapshot.entries.size() == 1 && snapshot.entries[0].mine);
    const int id = snapshot.entries[0].id;
    configs::load(id);
    std::string loaded, name;
    assert(configs::consume_pending_payload(loaded, name) && loaded == payload && name == "Test profile");
    assert(!configs::consume_pending_payload(loaded, name));
    configs::publish(id, "Updated", "", "Player", payload, 0);
    assert(configs::get_snapshot().success && configs::get_snapshot().entries.size() == 1);
    configs::shutdown(); configs::initialize(directory);
    assert(configs::get_snapshot().entries[0].name == "Updated");
    configs::publish(id, "Invalid", "", "", "bad JSON", 0);
    assert(!configs::get_snapshot().success);
    configs::load(id);
    assert(configs::consume_pending_payload(loaded, name) && name == "Updated");
    configs::load(-1);
    assert(!configs::get_snapshot().success && !configs::consume_pending_payload(loaded, name));
    configs::remove(id);
    assert(configs::get_snapshot().success && configs::get_snapshot().entries.empty());
    configs::shutdown();
    const std::string with_binding = R"({"modules":[{"id":"click_aim_assist","enabled":true,"keybind":65,"settings":{"mode":1}}]})";
    configs::initialize(directory);
    configs::publish(0, "Private", "", "Player", with_binding, 1);
    assert(configs::get_snapshot().success);
    configs::load(configs::get_snapshot().entries[0].id);
    assert(configs::consume_pending_payload(loaded, name));
    assert(loaded.find("\"keybind\":0") != std::string::npos && loaded.find("\"keybind\":65") == std::string::npos);
    configs::shutdown();
    assert(std::filesystem::exists(profile_file));
    std::string stored;
    { std::ifstream input(profile_file); stored.assign(std::istreambuf_iterator<char>(input), {}); }
    const std::string zero_binding = "\\\"keybind\\\":0";
    const auto offset = stored.find(zero_binding);
    assert(offset != std::string::npos);
    stored.replace(offset, zero_binding.size(), "\\\"keybind\\\":65");
    { std::ofstream output(profile_file); output << stored; }
    configs::initialize(directory);
    assert(configs::get_snapshot().success);
    { std::ifstream input(profile_file); stored.assign(std::istreambuf_iterator<char>(input), {}); }
    assert(stored.find("\\\"keybind\\\":65") == std::string::npos);

    // Coexistence of configs, friends, and keybinds in the same profile.json
    std::string store_error;
    assert(configs::local_profile_store::update_section(profile_file, "friends", R"(["Steve","Alex"])", store_error));
    assert(configs::local_profile_store::update_section(profile_file, "keybinds", R"({"modules":[{"id":"triggerbot","keybind":66}]})", store_error));
    std::optional<std::string> friends_raw, keybinds_raw, configs_raw;
    assert(configs::local_profile_store::read_section(profile_file, "friends", friends_raw, store_error) && friends_raw && friends_raw->find("Steve") != std::string::npos);
    assert(configs::local_profile_store::read_section(profile_file, "keybinds", keybinds_raw, store_error) && keybinds_raw && keybinds_raw->find("triggerbot") != std::string::npos);
    assert(configs::local_profile_store::read_section(profile_file, "configs", configs_raw, store_error) && configs_raw && configs_raw->find("Private") != std::string::npos);
    // Removing keybinds must preserve configs and friends
    assert(configs::local_profile_store::remove_section(profile_file, "keybinds", store_error));
    assert(std::filesystem::exists(profile_file));
    assert(configs::local_profile_store::read_section(profile_file, "keybinds", keybinds_raw, store_error) && !keybinds_raw);
    assert(configs::local_profile_store::read_section(profile_file, "friends", friends_raw, store_error) && friends_raw);
    assert(configs::local_profile_store::read_section(profile_file, "configs", configs_raw, store_error) && configs_raw);
    configs::shutdown();

    const auto blocked = directory / "blocked";
    { std::ofstream stream(blocked); stream << "not a directory"; }
    configs::initialize(blocked);
    assert(!configs::get_snapshot().success);
    configs::shutdown();
}
