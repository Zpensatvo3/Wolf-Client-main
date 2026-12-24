#pragma once
#include <mutex>
#include <thread>
#include <functional>
#include <string>
#include <vector>

namespace configs::cloud {
    enum class action { sync, create, sign_out, restore, share, revoke, import_code, browse, publish };
    struct listing { std::string code, name, description; };
    struct view {
        std::vector<listing> community;
        int page = 0;
        bool more = false;
        std::string status, share_code;
        bool busy = false, signed_in = false, needs_backup = false;
        int generation = 0;
    };
    void start(std::thread& worker);
    void stop(std::thread& worker);
    bool enqueue(std::function<void()> operation);
    // Called by the cloud worker immediately after committing a profile.
    std::string share_saved(int id, bool listed);
    void commit(const std::string& configs);
    void commit_friends(const std::string& names);
    void request(action task, std::string code = {}, int id = 0);
    view snapshot();
    std::string recovery_code();
}
