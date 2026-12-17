#pragma once

#include "../modules/core/config_json.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#endif

namespace configs::local_profile_store
{
    inline constexpr std::size_t maximum_bytes = 512 * 1024;

    inline std::mutex& io_mutex()
    {
        static std::mutex mutex;
        return mutex;
    }

    inline std::filesystem::path default_path()
    {
#ifdef _WIN32
        wchar_t directory[32768]{};
        const auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", directory, 32768);
        if (length && length < 32768)
            return std::filesystem::path(directory) / L"onestep" / L"profile.json";
#else
        if (const char* directory = std::getenv("LOCALAPPDATA"); directory && *directory)
            return std::filesystem::path(directory) / "onestep" / "profile.json";
#endif
        return {};
    }

    inline std::filesystem::path resolve_path(const std::filesystem::path& location)
    {
        if (location.empty()) return default_path();
        if (location.extension() == ".json") return location;
        return location / "profile.json";
    }

    namespace detail
    {
        inline bool read_object(const std::filesystem::path& path,
            std::optional<std::string>& storage,
            std::optional<modules::config_json::value>& document,
            std::string& error)
        {
            std::error_code ec;
            const bool exists = std::filesystem::exists(path, ec);
            if (ec) { error = "Cannot access the local profile."; return false; }
            if (!exists) return true;
            if (std::filesystem::is_directory(path, ec) || ec ||
                std::filesystem::is_symlink(path, ec) || ec ||
                !std::filesystem::is_regular_file(path, ec) || ec)
            {
                error = "Invalid local profile path.";
                return false;
            }
            const auto bytes = std::filesystem::file_size(path, ec);
            if (ec || bytes > maximum_bytes)
            {
                error = "Local profile exceeds size limit.";
                return false;
            }
            std::ifstream input(path, std::ios::binary);
            if (!input) { error = "Cannot read the local profile."; return false; }
            std::string text((std::istreambuf_iterator<char>(input)), {});
            if (input.bad()) { error = "Cannot read the local profile."; return false; }
            storage = std::move(text);
            document = modules::config_json::parse(*storage, maximum_bytes);
            if (!document || document->type != modules::config_json::kind::object)
            {
                error = "Invalid local profile JSON.";
                return false;
            }
            return true;
        }

        inline bool write_atomic(const std::filesystem::path& path, std::string_view text, std::string& error)
        {
            if (text.size() > maximum_bytes)
            {
                error = "Local profile exceeds the 512 KB limit.";
                return false;
            }
            std::error_code ec;
            if (!path.parent_path().empty())
            {
                std::filesystem::create_directories(path.parent_path(), ec);
                if (ec) { error = "Cannot create the local profile directory."; return false; }
            }
            auto temporary = path;
            temporary += ".tmp";
            const bool tmp_exists = std::filesystem::exists(temporary, ec);
            if (ec || (tmp_exists && (std::filesystem::is_symlink(temporary, ec) || ec || std::filesystem::is_directory(temporary, ec) || ec)))
            {
                error = "Invalid temporary profile path.";
                return false;
            }
            {
                std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
                if (!output) { error = "Cannot write the local profile."; return false; }
                output.write(text.data(), static_cast<std::streamsize>(text.size()));
                output.close();
                if (output.fail())
                {
                    std::filesystem::remove(temporary, ec);
                    error = "Local profile save failed; previous profile preserved.";
                    return false;
                }
            }
#ifdef _WIN32
            const bool replaced = MoveFileExW(temporary.c_str(), path.c_str(),
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
#else
            std::filesystem::rename(temporary, path, ec);
            const bool replaced = !ec;
#endif
            if (!replaced)
            {
                std::filesystem::remove(temporary, ec);
                error = "Local profile save failed; previous profile preserved.";
                return false;
            }
            return true;
        }
    }

    inline bool read_section(const std::filesystem::path& path,
        std::string_view section,
        std::optional<std::string>& out_raw_json,
        std::string& error)
    {
        out_raw_json.reset();
        if (path.empty()) { error = "Local profile path is unavailable."; return false; }
        std::lock_guard lock(io_mutex());
        std::optional<std::string> storage;
        std::optional<modules::config_json::value> document;
        if (!detail::read_object(path, storage, document, error)) return false;
        if (!document) return true;
        if (const auto* found = document->find(section))
            out_raw_json = std::string(found->raw);
        return true;
    }

    inline bool update_section(const std::filesystem::path& path,
        std::string_view section,
        std::string_view raw_json_value,
        std::string& error)
    {
        if (path.empty()) { error = "Local profile path is unavailable."; return false; }
        std::lock_guard lock(io_mutex());
        std::optional<std::string> storage;
        std::optional<modules::config_json::value> document;
        if (!detail::read_object(path, storage, document, error)) return false;

        std::string output = "{";
        bool first = true;
        if (document)
        {
            for (const auto& [key, value] : document->members)
            {
                if (key == section) continue;
                // Upgrade legacy standalone keybind file if another section is written first.
                if (key == "modules" && section != "keybinds" && !document->find("keybinds")) continue;
                if (!first) output += ',';
                first = false;
                output += '"' + modules::config_json::escape(key) + "\":" + std::string(value.raw);
            }
            if (section != "keybinds" && document->find("modules") && !document->find("keybinds"))
            {
                if (!first) output += ',';
                first = false;
                output += "\"keybinds\":" + *storage;
            }
        }
        if (!first) output += ',';
        output += '"' + modules::config_json::escape(section) + "\":";
        output.append(raw_json_value);
        output += '}';
        return detail::write_atomic(path, output, error);
    }

    inline bool remove_section(const std::filesystem::path& path,
        std::string_view section,
        std::string& error)
    {
        if (path.empty()) { error = "Local profile path is unavailable."; return false; }
        std::lock_guard lock(io_mutex());
        std::error_code ec;
        auto temporary = path;
        temporary += ".tmp";
        for (const auto& candidate : {path, temporary})
        {
            const bool cand_exists = std::filesystem::exists(candidate, ec);
            if (ec) { error = "Cannot access local profile."; return false; }
            if (cand_exists && std::filesystem::is_directory(candidate, ec))
            {
                error = "Cannot update local profile: the path is a directory.";
                return false;
            }
            if (ec) { error = "Cannot access local profile."; return false; }
        }
        std::filesystem::remove(temporary, ec);
        if (ec) { error = "Cannot clean up temporary profile."; return false; }

        const bool exists = std::filesystem::exists(path, ec);
        if (ec) { error = "Cannot access local profile."; return false; }
        if (!exists) return true;

        std::optional<std::string> storage;
        std::optional<modules::config_json::value> document;
        if (!detail::read_object(path, storage, document, error)) return false;
        if (!document) return true;

        std::string output = "{";
        bool first = true;
        bool has_remaining = false;
        for (const auto& [key, value] : document->members)
        {
            if (key == section) continue;
            if (section == "keybinds" && key == "modules") continue;
            if (!first) output += ',';
            first = false;
            has_remaining = true;
            output += '"' + modules::config_json::escape(key) + "\":" + std::string(value.raw);
        }
        output += '}';

        if (!has_remaining)
        {
            std::filesystem::remove(path, ec);
            if (ec) { error = "Cannot remove empty local profile."; return false; }
            return true;
        }
        return detail::write_atomic(path, output, error);
    }
}
