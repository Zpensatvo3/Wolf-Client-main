#include "configs.hpp"
#include "cloud.hpp"
#include "local_profile_store.hpp"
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
    namespace store = configs::local_profile_store;

    struct stored_entry
    {
        configs::public_config info;
        std::string payload;
    };

    std::mutex state_mutex;
    std::filesystem::path profile_path;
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

    std::vector<stored_entry> load_stored_entries()
    {
        std::optional<std::string> raw_section;
        std::string error;
        if (!store::read_section(profile_path, "configs", raw_section, error))
            throw std::runtime_error(error);
        if (!raw_section) return {};

        const auto parsed = json::parse(*raw_section, store::maximum_bytes);
        if (!parsed || parsed->type != json::kind::array)
            throw std::runtime_error("Invalid local configs section.");

        std::vector<stored_entry> entries;
        bool sanitized = false;
        for (const auto& item : parsed->items)
        {
            if (item.type != json::kind::object) throw std::runtime_error("A local profile contains invalid JSON.");
            const auto original_payload = field(item, "payload");
            const auto clean_payload = json::without_keybinds(original_payload);
            if (!clean_payload) throw std::runtime_error("Invalid profile payload.");
            if (*clean_payload != original_payload) sanitized = true;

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

        if (sanitized)
        {
            if (!store::update_section(profile_path, "configs", serialize_entries(entries), error))
                throw std::runtime_error(error);
        }
        return entries;
    }

    void refresh_entries()
    {
        auto stored = load_stored_entries();
        std::vector<configs::public_config> entries;
        entries.reserve(stored.size());
        for (auto& entry : stored) entries.push_back(std::move(entry.info));
        state.entries = std::move(entries);
    }

    template<class Work> void operation(Work work)
    {
        std::lock_guard guard(configs::cloud::changes);
        std::lock_guard lock(state_mutex);
        if (!running) return;
        try { work(); state.success = true; }
        catch (const std::exception& error) { state.status = error.what(); state.success = false; }
        state.busy = false;
        ++state.revision;
    }
}

void configs::initialize(const std::filesystem::path& location)
{
    std::lock_guard lock(state_mutex);
    state = {};
    pending_payload.clear(); pending_name.clear();
    profile_path = store::resolve_path(location);
    running = true;
    try
    {
        if (profile_path.empty())
            throw std::runtime_error("LOCALAPPDATA is unavailable; local profiles cannot be opened.");
        if (!location.empty() && location.extension() != ".json")
            std::filesystem::create_directories(location);
        else if (!profile_path.parent_path().empty())
            std::filesystem::create_directories(profile_path.parent_path());
        refresh_entries();
        state.status = "Local profiles ready.";
    }
    catch (const std::exception& error) { running = false; state.success = false; state.status = error.what(); }
    ++state.revision;
}

void configs::shutdown()
{
    std::lock_guard lock(state_mutex);
    running = false;
    pending_payload.clear(); pending_name.clear();
}

configs::snapshot configs::get_snapshot() { std::lock_guard lock(state_mutex); return state; }
void configs::refresh() { operation([] { refresh_entries(); state.status = "Local profiles refreshed."; }); }

void configs::publish(int id, const std::string& name, const std::string& description,
    const std::string& author_name, const std::string& payload, int module_count)
{
    operation([&] {
        const auto parsed = json::parse(payload);
        const auto clean_payload = json::without_keybinds(payload);
        const auto* list = parsed ? parsed->find("modules") : nullptr;
        if (!clean_payload || !list || list->type != json::kind::array || name.empty() || name.size() > 128 ||
            description.size() > 4096 || author_name.size() > 128 || module_count < 0 || module_count > 128)
            throw std::runtime_error("Invalid local profile.");

        auto stored = load_stored_entries();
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

        std::string error;
        if (!store::update_section(profile_path, "configs", serialize_entries(stored), error))
            throw std::runtime_error(error);
        refresh_entries();
        state.status = "Local profile saved.";
    });
}

void configs::load(int id)
{
    operation([&] {
        pending_payload.clear(); pending_name.clear();
        if (id <= 0) throw std::runtime_error("Invalid profile ID.");
        const auto stored = load_stored_entries();
        for (const auto& entry : stored)
        {
            if (entry.info.id != id) continue;
            const auto parsed = json::parse(entry.payload);
            const auto* list = parsed ? parsed->find("modules") : nullptr;
            if (!list || list->type != json::kind::array) throw std::runtime_error("Invalid profile payload.");
            pending_name = entry.info.name;
            pending_payload = entry.payload;
            state.status = "Local profile loaded.";
            return;
        }
        throw std::runtime_error("Profile not found.");
    });
}

void configs::remove(int id)
{
    operation([&] {
        if (id <= 0) throw std::runtime_error("Invalid profile ID.");
        auto stored = load_stored_entries();
        const auto before = stored.size();
        stored.erase(std::remove_if(stored.begin(), stored.end(),
            [id](const stored_entry& entry) { return entry.info.id == id; }), stored.end());
        if (stored.size() == before) throw std::runtime_error("Profile not found.");

        std::string error;
        if (!store::update_section(profile_path, "configs", serialize_entries(stored), error))
            throw std::runtime_error(error);
        refresh_entries();
        state.status = "Local profile deleted.";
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
