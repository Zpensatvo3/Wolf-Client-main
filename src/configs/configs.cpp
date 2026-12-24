#include "configs.hpp"
#include "cloud.hpp"

#include "../modules/core/config_json.hpp"
#include <algorithm>
#include <chrono>
#include <limits>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    namespace json = modules::config_json;


    struct stored_entry
    {
        configs::public_config info;
        std::string payload;
    };

    std::mutex state_mutex;
    std::vector<stored_entry> library;
    configs::snapshot state;
    std::string pending_payload, pending_name;
    bool running = false;

    std::string json_string(const std::string& value) { return "\"" + json::escape(value) + "\""; }

    std::string field(const json::value& value, const char* key)
    {
        const auto* found = value.find(key);
        if (!found || found->type != json::kind::string) throw std::runtime_error("Invalid profile metadata.");
        return found->text;
    }

    std::string serialize_entry(const stored_entry& entry)
    {
        return "{\"id\":" + std::to_string(entry.info.id) +
            ",\"name\":" + json_string(entry.info.name) +
            ",\"description\":" + json_string(entry.info.description) +
            ",\"author_name\":" + json_string(entry.info.author_name) +
            ",\"created_at\":" + json_string(entry.info.created_at) +
            ",\"updated_at\":" + json_string(entry.info.updated_at) +
            ",\"module_count\":" + std::to_string(entry.info.module_count) +
            ",\"payload\":" + json_string(entry.payload) + "}";
    }

    std::string serialize_entries(const std::vector<stored_entry>& entries)
    {
        std::string array = "[";
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            if (i > 0) array += ',';
            array += serialize_entry(entries[i]);
        }
        array += ']';
        return array;
    }


    void replace_library(std::vector<stored_entry> entries)
    {
        std::lock_guard lock(state_mutex);
        state.entries.clear();
        pending_payload.clear();
        pending_name.clear();
        for (const auto& entry : entries) state.entries.push_back(entry.info);
        library = std::move(entries);
    }

    void complete(bool success, std::string status)
    {
        std::lock_guard lock(state_mutex);
        state.success = success;
        state.status = std::move(status);
        state.busy = false;
        ++state.revision;
    }

    template<class Work> void operation(Work work)
    {
        {
            std::lock_guard lock(state_mutex);
            if (!running || state.busy) return;
            state.busy = true;
        }
        if (!configs::cloud::enqueue([work] {
            try { complete(true, work()); }
            catch (const std::exception& e) { complete(false, e.what()); }
            catch (...) { complete(false, "Cloud request failed"); }
        })) complete(false, "Cloud busy - please retry");
    }

    void commit_library(std::vector<stored_entry> entries)
    {
        configs::cloud::commit(serialize_entries(entries));
        replace_library(std::move(entries));
    }

    int save_profile(int id, const std::string& name, const std::string& description,
        const std::string& author_name, const std::string& payload, int module_count)
    {
        const auto parsed = json::parse(payload);
        const auto clean_payload = json::without_keybinds(payload);
        const auto* list = parsed ? parsed->find("modules") : nullptr;
        if (!clean_payload || !list || list->type != json::kind::array || name.empty() || name.size() > 128 ||
            description.size() > 4096 || author_name.size() > 128 || module_count < 0 || module_count > 128)
            throw std::runtime_error("Invalid cloud profile.");

        auto stored = library;
        std::string created;
        std::size_t target_index = stored.size();
        if (id > 0)
        {
            for (std::size_t i = 0; i < stored.size(); ++i)
            {
                if (stored[i].info.id == id)
                {
                    target_index = i;
                    created = stored[i].info.created_at;
                    break;
                }
            }
            if (target_index == stored.size()) throw std::runtime_error("Profile not found.");
        }
        else
        {
            if (id < 0) throw std::runtime_error("Invalid profile ID.");
            id = 1;
            for (const auto& entry : stored)
            {
                if (entry.info.id == std::numeric_limits<int>::max()) throw std::runtime_error("Profile ID limit reached.");
                id = (std::max)(id, entry.info.id + 1);
            }
        }

        const std::chrono::year_month_day date(std::chrono::floor<std::chrono::days>(std::chrono::system_clock::now()));
        const auto two = [](unsigned n) { return (n < 10 ? "0" : "") + std::to_string(n); };
        const auto stamp = std::to_string(int(date.year())) + "-" + two(unsigned(date.month())) + "-" + two(unsigned(date.day()));
        if (created.empty()) created = stamp;

        stored_entry updated;
        updated.info.id = id;
        updated.info.name = name;
        updated.info.description = description;
        updated.info.author_name = author_name;
        updated.info.created_at = created;
        updated.info.updated_at = stamp;
        updated.info.module_count = module_count;
        updated.info.mine = true;
        updated.payload = *clean_payload;

        if (target_index < stored.size()) stored[target_index] = std::move(updated);
        else stored.push_back(std::move(updated));


        commit_library(std::move(stored));
        return id;
    }
}

void configs::accept_cloud(const std::string& array)
{
    const auto parsed = json::parse(array, 512 * 1024);
    if (!parsed || parsed->type != json::kind::array) throw std::runtime_error("Invalid cloud profiles");
    std::vector<stored_entry> entries;
    for (const auto& item : parsed->items)
    {
        if (item.type != json::kind::object) throw std::runtime_error("A cloud profile contains invalid JSON.");
        const auto original_payload = field(item, "payload");
        const auto clean_payload = json::without_keybinds(original_payload);
        if (!clean_payload) throw std::runtime_error("Invalid profile payload.");


        const auto* id = item.find("id");
        const auto number = id ? id->integer() : std::nullopt;
        if (!number || *number <= 0) throw std::runtime_error("Invalid profile ID.");

        stored_entry entry;
        entry.info.id = *number;
        entry.info.name = field(item, "name");
        entry.info.description = field(item, "description");
        entry.info.author_name = field(item, "author_name");
        entry.info.created_at = field(item, "created_at");
        entry.info.updated_at = field(item, "updated_at");
        const auto* count = item.find("module_count");
        entry.info.module_count = count ? count->integer().value_or(0) : 0;
        entry.info.mine = true;
        entry.payload = *clean_payload;
        entries.push_back(std::move(entry));
    }

    replace_library(std::move(entries));
}

void configs::initialize()
{
    std::lock_guard lock(state_mutex);
    state = {};
    running = true;
    library.clear();
}

void configs::shutdown()
{
    std::lock_guard lock(state_mutex);
    running = false;
    library.clear(); state.entries.clear();
    pending_payload.clear(); pending_name.clear();
}

configs::snapshot configs::get_snapshot() { std::lock_guard lock(state_mutex); return state; }
void configs::refresh() { cloud::request(cloud::action::sync); }

void configs::import_shared(const std::string& name, const std::string& description,
    const std::string& payload, int count)
{
    save_profile(0,name,description,"Shared",payload,count);
}

void configs::publish(int id, const std::string& name, const std::string& description,
    const std::string& author_name, const std::string& payload, int module_count, visibility access)
{
    operation([=]() -> std::string {
        const int saved = save_profile(id,name,description,author_name,payload,module_count);
        if (access != visibility::private_only) {
            try { return cloud::share_saved(saved, access == visibility::listed); }
            catch (...) { return "Saved. Sharing could not be confirmed. Check the config before retrying."; }
        }
        return "Cloud profile saved.";
    });
}

void configs::load(int id)
{
    {
        std::lock_guard lock(state_mutex);
        pending_name.clear();
        pending_payload.clear();
    }
    operation([id] {
        for (const auto& entry : library) {
            if (entry.info.id != id) continue;
            std::lock_guard lock(state_mutex);
            pending_name = entry.info.name;
            pending_payload = entry.payload;
            return "Cloud profile loaded.";
        }
        throw std::runtime_error("Profile not found.");
    });
}

void configs::remove(int id)
{
    operation([id] {
        auto stored = library;
        const auto before = stored.size();
        std::erase_if(stored,[id](const auto& e){return e.info.id==id;});
        if (stored.size()==before) throw std::runtime_error("Profile not found.");
        commit_library(std::move(stored));
        return "Cloud profile deleted.";
    });
}

bool configs::consume_pending_payload(std::string& payload, std::string& name)
{
    std::lock_guard lock(state_mutex);
    if (pending_payload.empty()) return false;
    payload = std::move(pending_payload); name = std::move(pending_name);
    pending_payload.clear(); pending_name.clear();
    return true;
}
