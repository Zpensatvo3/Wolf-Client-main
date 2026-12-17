#pragma once
#include <mutex>
#include <functional>
#include <string>

namespace configs::cloud {
    // Protect read-modify-write operations while installing a remote snapshot.
    inline std::recursive_mutex changes;
    enum class action { sync, restore, keep_local, use_cloud, share, revoke, import_code };
    struct view {
        std::string status, share_code;
        bool busy = false, conflict = false;
        int generation = 0;
    };
    void start();
    void stop();
    bool enqueue(std::function<void()> operation);
    void commit(const std::string& configs);
    void request(action task, std::string code = {}, int id = 0);
    view snapshot();
    std::string recovery_code();
}
