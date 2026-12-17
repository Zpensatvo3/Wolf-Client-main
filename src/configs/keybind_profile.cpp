#include "keybind_profile.hpp"
#include "local_profile_store.hpp"
#include "../modules/core/module_registry.hpp"
#include "../modules/core/public_config.hpp"
#include <chrono>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>

namespace {
    namespace store = configs::local_profile_store;

    std::filesystem::path destination;
    std::uint64_t observed = 0;
    bool dirty = false, success = true;
    configs::keybind_profile::consent choice = configs::keybind_profile::consent::pending;
    std::string message;
    std::chrono::steady_clock::time_point changed_at{};

    bool fail(const char* text) { message = text; success = false; return false; }
    bool fail_str(const std::string& text) { message = text; success = false; return false; }
    std::filesystem::path consent_path() { auto path = destination; path += ".consent"; return path; }
    bool load_profile();
}

bool configs::keybind_profile::initialize(std::filesystem::path path)
{
    destination = path.empty() ? store::default_path() : std::move(path);
    dirty = false; success = true; message = "Keybind profile ready.";
    choice = consent::pending;
    observed = modules::keybind_revision.load(std::memory_order_acquire);
    if (destination.empty()) return fail("Local app data is unavailable; keybinds cannot be saved.");
    std::error_code error;
    const auto parent = destination.parent_path();
    if (!parent.empty()) {
        const bool parent_exists = std::filesystem::exists(parent, error);
        if (error || (parent_exists && !std::filesystem::is_directory(parent, error)) || error)
            return fail("Cannot access the local profile directory.");
    }
    // An existing keybind file is not permission. Read only the separate choice.
    const auto decision_bytes = std::filesystem::file_size(consent_path(), error);
    const bool bounded_choice = !error && decision_bytes <= 16;
    error.clear();
    std::ifstream saved_choice;
    if (bounded_choice) saved_choice.open(consent_path(), std::ios::binary);
    std::string decision;
    if (saved_choice) std::getline(saved_choice, decision);
    saved_choice.close(); // Release the Windows handle before a remembered denial rewrites it.
    if (decision == "accepted") choice = consent::accepted;
    if (decision == "declined") choice = consent::declined;
    if (choice == consent::declined) return set_storage_consent(false);
    if (choice != consent::accepted) {
        message = choice == consent::pending ? "Choose whether to save keybinds locally." : "Keybinds are used for this session only.";
        return true;
    }
    return load_profile();
}

namespace {
bool load_profile()
{
    std::optional<std::string> raw_keybinds;
    std::string io_error;
    if (!store::read_section(destination, "keybinds", raw_keybinds, io_error))
        return fail("Invalid local keybind profile; existing file preserved.");

    std::string payload;
    if (raw_keybinds) {
        payload = std::move(*raw_keybinds);
    } else {
        std::optional<std::string> legacy_modules;
        if (!store::read_section(destination, "modules", legacy_modules, io_error))
            return fail("Invalid local keybind profile; existing file preserved.");
        if (!legacy_modules) return true;
        std::ifstream input(destination, std::ios::binary);
        if (!input) return fail("Cannot read the local keybind profile.");
        payload.assign((std::istreambuf_iterator<char>(input)), {});
        if (input.bad()) return fail("Cannot read the local keybind profile.");
    }

    if (!modules::apply_keybind_config(payload, message)) {
        observed = modules::keybind_revision.load(std::memory_order_acquire);
        return fail("Invalid local keybind profile; existing file preserved.");
    }
    observed = modules::keybind_revision.load(std::memory_order_acquire);
    return true;
}
}

configs::keybind_profile::consent configs::keybind_profile::storage_consent() { return choice; }

bool configs::keybind_profile::set_storage_consent(bool accepted)
{
    const bool edited = modules::keybind_revision.load(std::memory_order_acquire) != observed || dirty;
    choice = accepted ? consent::accepted : consent::declined;
    dirty = false;
    observed = modules::keybind_revision.load(std::memory_order_acquire);
    success = true;
    if (destination.empty()) return fail("Local app data is unavailable; the preference cannot be saved.");
    std::error_code error;
    if (!accepted) {
        // Revoke the persisted grant even if removing the keybinds section later fails.
        std::filesystem::remove(consent_path(), error);
        if (error) return fail("Cannot revoke the saved keybind preference.");
        std::string remove_error;
        if (!store::remove_section(destination, "keybinds", remove_error))
            return fail_str(remove_error);
    }
    if (!destination.parent_path().empty()) std::filesystem::create_directories(destination.parent_path(), error);
    if (error) return fail("Cannot save the local keybind preference.");
    auto marker = consent_path(); marker += ".tmp";
    {
        std::ofstream output(marker, std::ios::binary | std::ios::trunc);
        output << (accepted ? "accepted\n" : "declined\n"); output.close();
        if (!output) return fail("Cannot save the local keybind preference.");
    }
#ifdef _WIN32
    const bool replaced = MoveFileExW(marker.c_str(), consent_path().c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
#else
    std::filesystem::rename(marker, consent_path(), error);
    const bool replaced = !error;
#endif
    if (!replaced) { std::filesystem::remove(marker, error); return fail("Cannot save the local keybind preference."); }
    if (accepted) {
        if (!edited && !load_profile()) return false;
        dirty = true;
        return flush(true);
    }
    message = "Keybinds are used for this session only; saved bindings removed.";
    return true;
}

bool configs::keybind_profile::flush(bool force)
{
    const auto revision = modules::keybind_revision.load(std::memory_order_acquire);
    if (choice != consent::accepted) {
        dirty = false;
        // Keep the original revision while permission is pending, so accepting
        // cannot overwrite bindings the user has already edited this session.
        return success;
    }
    const auto now = std::chrono::steady_clock::now();
    if (revision != observed) { observed = revision; dirty = true; changed_at = now; }
    if (!dirty) return success;
    if (!force && now - changed_at < std::chrono::milliseconds(400)) return success;
    changed_at = now; // Bound retries after an I/O failure.
    if (destination.empty()) return fail("Local app data is unavailable; keybinds cannot be saved.");

    const auto payload = modules::export_keybind_config();
    std::string io_error;
    if (!store::update_section(destination, "keybinds", payload, io_error))
        return fail("Keybind save failed; previous profile preserved.");

    dirty = false; success = true; message = "Keybinds saved locally.";
    return true;
}

const std::string& configs::keybind_profile::status() { return message; }
bool configs::keybind_profile::healthy() { return success; }
