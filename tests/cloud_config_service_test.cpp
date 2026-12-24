#include "../src/configs/configs.hpp"
#include "../src/configs/cloud.hpp"
#include <cassert>
#include <stdexcept>

namespace configs::cloud {
    std::string remote = "[]";
    int shared_id = 0;
    std::string share_saved(int id,bool listed) {
        shared_id = listed ? id : -id;
        return "Shared";
    }
    bool offline = false;
    bool enqueue(std::function<void()> op) { op(); return true; }
    void request(action, std::string, int) { configs::accept_cloud(remote); }
    void commit(const std::string& data) {
        if (offline) throw std::runtime_error("offline");
        remote = data;
    }
}

int main()
{
    const std::string payload = R"({"modules":[]})";
    configs::initialize(); configs::refresh();
    assert(configs::get_snapshot().success && configs::get_snapshot().entries.empty());
    configs::publish(0, "Test profile", "Unicode: Türkçe", "Player", payload, 0);
    auto snapshot = configs::get_snapshot();
    assert(snapshot.success && snapshot.entries.size() == 1 && snapshot.entries[0].mine);
    const int id = snapshot.entries[0].id;
    assert(configs::cloud::shared_id == 0);
    configs::publish(id,"Test profile","","Player",payload,0,configs::visibility::listed);
    assert(configs::cloud::shared_id == id);
    configs::publish(id,"Test profile","","Player",payload,0,configs::visibility::unlisted);
    assert(configs::cloud::shared_id == -id);
    configs::load(id);
    std::string loaded, name;
    assert(configs::consume_pending_payload(loaded, name) && loaded == payload && name == "Test profile");
    assert(!configs::consume_pending_payload(loaded, name));
    configs::publish(id, "Updated", "", "Player", payload, 0);
    assert(configs::get_snapshot().success && configs::get_snapshot().entries.size() == 1);
    configs::shutdown(); configs::initialize(); configs::refresh();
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
    configs::initialize(); configs::refresh();
    configs::publish(0, "Private", "", "Player", with_binding, 1);
    assert(configs::get_snapshot().success);
    configs::load(configs::get_snapshot().entries[0].id);
    assert(configs::consume_pending_payload(loaded, name));
    assert(loaded.find("\"keybind\":0") != std::string::npos && loaded.find("\"keybind\":65") == std::string::npos);
    configs::shutdown();

    configs::initialize();
    assert(configs::get_snapshot().entries.empty());
    configs::refresh();
    assert(configs::get_snapshot().entries.size()==1);
    configs::cloud::offline=true;
    configs::remove(1);
    assert(!configs::get_snapshot().success && configs::get_snapshot().entries.size()==1);
    configs::publish(0,"Offline","","Player",payload,0);
    assert(!configs::get_snapshot().success && configs::get_snapshot().entries.size()==1);
    configs::shutdown();
}
