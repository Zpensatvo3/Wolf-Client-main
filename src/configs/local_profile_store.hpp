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

    inline std::filesystem::path identity_path()
    {
#ifdef _WIN32
        wchar_t directory[32768]{};
        const auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", directory, 32768);
        if (length && length < 32768)
            return std::filesystem::path(directory) / L"onestep" / L"sync.dpapi";
#else
        if (const char* directory = std::getenv("LOCALAPPDATA"); directory && *directory)
            return std::filesystem::path(directory) / "onestep" / "sync.dpapi";
#endif
        return {};
    }

    namespace detail
    {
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

}
