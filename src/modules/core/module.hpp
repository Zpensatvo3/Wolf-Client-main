#pragma once

#include "../../utils/utils.hpp"
#include <cstdint>
#include <atomic>
#include <random>
#include <string>
#include "config_fields.hpp"
#include "module_runtime_state.hpp"

class cache;

namespace modules
{
    inline std::atomic_uint64_t keybind_revision{0};
    inline constexpr std::uintptr_t synthetic_mouse_tag = 0x574F4C46434C4943ULL;

    // Shared module contract. Gameplay modules only implement behaviour; the
    // registry, UI and config layers use this stable surface.
    class module
    {
    public:
        module(const char* name = "no name", const char* category = "Combat", const char* id = nullptr);
        virtual ~module() = default;

        virtual void run(::cache& cache);
        virtual void render_options();
        virtual void render_overlay() {};
        virtual bool render_when_disabled() const { return false; }
        // Render-thread cleanup before the swap hook and client JNI go away.
        virtual void on_render_shutdown() {}
        // Worker-thread maintenance and final native/JNI cleanup. These do not
        // imply a valid game world; implementations must check what they use.
        virtual void maintenance(::cache&) {}
        virtual void on_worker_shutdown(::cache&) {}
        virtual void on_enable(::cache& cache);
        virtual void on_disable(::cache& cache);

        std::string export_config_settings() const;
        bool validate_config_settings(const std::string& object) const;
        bool apply_config_settings(const std::string& object);
        virtual void visit_config(config_visitor&) {}

        hotkeys bindings() const { return bindings_.read(); }
        void set_bindings(const hotkeys& keys) {
            if (bindings_.write(keys)) keybind_revision.fetch_add(1, std::memory_order_release);
        }
        int get_keybind() const;
        void set_keybind(int value);
        virtual bool supports_keybind() const { return true; }
        const char* get_id() const;
        const char* get_name() const;
        const char* get_category() const;
        virtual const char* get_mode_tag() const { return nullptr; }
        virtual void key_bind_selector(float width = 132.f);
        void begin_keybind_capture();
        void cancel_keybind_capture() { scanning = false; }
        virtual bool is_keybind_capture_active() const { return scanning; }

        bool display_options = false;
        float display_options_progress = 0.0f;
        // Requested state is shared by UI, worker and render callbacks.
        std::atomic_bool enabled{false};
        void toggle_enabled()
        {
            toggle_requested_state(enabled);
        }
        bool prev_enabled = false;
        bool render_cleanup_pending = false;
        virtual bool has_pending_render_cleanup() const { return false; }
        virtual float get_options_height() { return 45.0f; }
        // Legacy height describes custom controls; informational-only panels
        // explicitly opt out without changing their renderer or gameplay.
        virtual bool has_custom_options() { return get_options_height() > 45.0f; }

    protected:
        hotkey_store bindings_;
        std::random_device rd{};
        std::mt19937_64 gen{ rd() };

    private:
        utils::null_string keycode_to_string(int keycode) const;
        static std::string make_stable_id(const char* name);

        bool scanning = false;
        std::string id_storage;
        const char* name = "no name";
        const char* category = "Combat";
    };
}
