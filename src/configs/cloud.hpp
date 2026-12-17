#pragma once
#include <mutex>
#include <functional>
#include <string>

namespace configs::cloud {
    enum class action { sync, create, sign_out, restore, share, revoke, import_code };
    struct view {
        std::string status, share_code;
        bool busy = false, signed_in = false, needs_backup = false;
        int generation = 0;
    };
    void start();
    void stop();
    bool enqueue(std::function<void()> operation);
    void commit(const std::string& configs);
    void commit_friends(const std::string& names);
    void request(action task, std::string code = {}, int id = 0);
    view snapshot();
    std::string recovery_code();
}
