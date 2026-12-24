#include "module_registry.hpp"
#include "module_runtime_state.hpp"
#include "../../cache/cache.hpp"
#include <algorithm>
#include <unordered_map>

namespace
{
    std::vector<modules::module*> registered_modules;
    // Preserve registration order for ticks and UI, index stable IDs for lookups.
    std::unordered_map<std::string, modules::module*> modules_by_id;
}

bool modules::register_module(module* entry)
{
    if (!entry)
        return false;

    if (!modules_by_id.emplace(entry->get_id(), entry).second)
    {
        delete entry;
        return false;
    }

    registered_modules.push_back(entry);
    return true;
}

void modules::clear_modules(::cache& cache)
{
    for (module* current : registered_modules)
    {
        if (current && (current->enabled || current->prev_enabled) && cache.is_valid())
            stop_module(*current, cache);
        if (current)
            current->on_worker_shutdown(cache);
        modules_by_id.erase(current->get_id());
        delete current;
    }
    registered_modules.clear();
}

const std::vector<modules::module*>& modules::get_modules() { return registered_modules; }

modules::module* modules::find_module_by_id(const std::string& id)
{
    const auto found = modules_by_id.find(id);
    return found == modules_by_id.end() ? nullptr : found->second;
}

int modules::enabled_module_count()
{
    return static_cast<int>(std::count_if(registered_modules.begin(), registered_modules.end(), [](module* current)
    {
        return current && current->enabled;
    }));
}
