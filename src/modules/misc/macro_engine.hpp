#pragma once

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace modules::macro_logic
{
    inline constexpr std::size_t kMaxChatLength = 256;

    struct entry
    {
        int key_code = 0;
        bool enabled = true;
        std::string text;
        bool operator==(const entry&) const = default;
    };

    enum class dispatch_kind
    {
        none = 0,
        chat_message = 1,
        chat_command = 2,
    };

    struct dispatch_action
    {
        dispatch_kind kind = dispatch_kind::none;
        std::string payload;
        std::size_t index = 0;
        bool operator==(const dispatch_action&) const = default;
    };

    inline std::string sanitize_text(std::string_view raw)
    {
        std::string out;
        out.reserve(std::min(raw.size(), kMaxChatLength));
        for (unsigned char ch : raw)
        {
            if (ch == '\r' || ch == '\n' || ch == '\0') continue;
            if (ch < 0x20 && ch != '\t') continue;
            out.push_back(ch == '\t' ? ' ' : static_cast<char>(ch));
            if (out.size() >= kMaxChatLength) break;
        }
        const auto first = out.find_first_not_of(' ');
        if (first == std::string::npos) return {};
        const auto last = out.find_last_not_of(' ');
        return out.substr(first, last - first + 1);
    }

    inline std::string encode_entry(const entry& item)
    {
        const int key = item.key_code < 0 ? 0 : item.key_code;
        return std::to_string(key) + "|" + (item.enabled ? "1" : "0") + "|" + sanitize_text(item.text);
    }

    inline std::optional<entry> decode_entry(std::string_view encoded)
    {
        const auto first_sep = encoded.find('|');
        if (first_sep == std::string_view::npos) return std::nullopt;
        int key = 0;
        const auto key_part = encoded.substr(0, first_sep);
        const auto parsed = std::from_chars(key_part.data(), key_part.data() + key_part.size(), key);
        if (parsed.ec != std::errc{} || parsed.ptr != key_part.data() + key_part.size() || key < 0)
            return std::nullopt;

        const auto rest = encoded.substr(first_sep + 1);
        const auto second_sep = rest.find('|');
        entry result;
        result.key_code = key;
        if (second_sep != std::string_view::npos && (rest.substr(0, second_sep) == "0" || rest.substr(0, second_sep) == "1"))
        {
            result.enabled = (rest[0] == '1');
            result.text = sanitize_text(rest.substr(second_sep + 1));
        }
        else
        {
            // Support concise legacy/manual format "<key>|<text>".
            result.enabled = true;
            result.text = sanitize_text(rest);
        }
        return result;
    }

    inline std::vector<entry> decode_entries(const std::vector<std::string>& raw_list)
    {
        std::vector<entry> out;
        out.reserve(raw_list.size());
        for (const auto& raw : raw_list)
        {
            if (auto item = decode_entry(raw))
                out.push_back(std::move(*item));
        }
        return out;
    }

    inline std::vector<std::string> encode_entries(const std::vector<entry>& items)
    {
        std::vector<std::string> out;
        out.reserve(items.size());
        for (const auto& item : items)
            out.push_back(encode_entry(item));
        return out;
    }

    inline dispatch_action classify_message(std::string_view raw, std::size_t index = 0)
    {
        const std::string clean = sanitize_text(raw);
        if (clean.empty()) return {};
        if (clean[0] == '/')
        {
            std::string_view cmd(clean);
            cmd.remove_prefix(1);
            const auto start = cmd.find_first_not_of(' ');
            if (start == std::string_view::npos) return {};
            return {dispatch_kind::chat_command, std::string(cmd.substr(start)), index};
        }
        return {dispatch_kind::chat_message, clean, index};
    }

    inline bool has_duplicate_key(const std::vector<entry>& entries, std::size_t index)
    {
        if (index >= entries.size()) return false;
        const auto& current = entries[index];
        if (!current.enabled || current.key_code <= 0) return false;
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            if (i != index && entries[i].enabled && entries[i].key_code == current.key_code)
                return true;
        }
        return false;
    }

    inline bool move_entry(std::vector<entry>& entries, std::size_t from, std::size_t to)
    {
        if (from >= entries.size() || to >= entries.size() || from == to) return false;
        std::swap(entries[from], entries[to]);
        return true;
    }

    struct frame_state
    {
        bool active = false;
        bool focused = false;
        bool screen_open = false;
        bool capturing_bind = false;
        bool block_in_menus = true;
        int cooldown_ms = 250;
        std::uint64_t now_ms = 0;
    };

    class engine
    {
    public:
        void reset()
        {
            prev_down_.clear();
            primed_ = false;
            last_sent_ms_ = 0;
            has_sent_ = false;
        }

        // Returns at most one dispatch per frame on a rising key edge.
        std::optional<dispatch_action> update(const frame_state& state,
            const std::vector<entry>& entries,
            const std::vector<bool>& key_down)
        {
            const std::size_t count = std::min(entries.size(), key_down.size());
            if (!state.active || !state.focused || state.capturing_bind ||
                (state.block_in_menus && state.screen_open))
            {
                sync_state(key_down, count);
                return std::nullopt;
            }

            if (!primed_ || prev_down_.size() != count)
            {
                // First observation after enable/reset/list resize: prime current key states
                // so already-held keys do not fire immediately.
                sync_state(key_down, count);
                return std::nullopt;
            }

            const std::uint64_t cooldown = static_cast<std::uint64_t>(std::clamp(state.cooldown_ms, 0, 5000));
            const bool cooldown_ready = !has_sent_ || (state.now_ms >= last_sent_ms_ && (state.now_ms - last_sent_ms_) >= cooldown);

            std::optional<dispatch_action> triggered;
            for (std::size_t i = 0; i < count; ++i)
            {
                const bool down = key_down[i];
                const bool rising_edge = down && !prev_down_[i];
                prev_down_[i] = down;

                if (triggered || !rising_edge || !cooldown_ready)
                    continue;

                const auto& item = entries[i];
                if (!item.enabled || item.key_code <= 0)
                    continue;

                const auto action = classify_message(item.text, i);
                if (action.kind != dispatch_kind::none)
                {
                    triggered = action;
                    last_sent_ms_ = state.now_ms;
                    has_sent_ = true;
                }
            }
            return triggered;
        }

    private:
        void sync_state(const std::vector<bool>& key_down, std::size_t count)
        {
            prev_down_.assign(key_down.begin(), key_down.begin() + static_cast<std::ptrdiff_t>(count));
            primed_ = true;
        }

        std::vector<bool> prev_down_;
        bool primed_ = false;
        std::uint64_t last_sent_ms_ = 0;
        bool has_sent_ = false;
    };
}
