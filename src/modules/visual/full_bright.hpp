#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "../../platform/adapter/target_version.hpp"
#include "settings/full_bright_settings.hpp"

class _jobject;

namespace modules
{
class full_bright : public module
	{
	public:
		full_bright() : module("full bright", "Visual") {}

		void run(::cache& cache) override;
		void on_disable(::cache& cache) override;
        void maintenance(::cache&) override;
        void on_worker_shutdown(::cache&) override;
        void render_overlay() override;
        void render_options() override;
        void on_render_shutdown() override;
        bool render_when_disabled() const override { return mc::target.build_id == 12111; }
        bool has_pending_render_cleanup() const override { return reset_requested_.load(std::memory_order_acquire); }
        float get_options_height() override { return 64.0f; }
        void visit_config(config_visitor& v) override { settings_.visit(v, module_settings::full_bright::schema()); }

	private:
        _jobject* gamma_option_ = nullptr; // Worker-owned global ref.
        _jobject* nv_player_ = nullptr;    // Worker-owned global ref.
        _jobject* nv_world_ = nullptr;     // Worker-owned global ref.
        void restore_gamma(bool final);
        void restore_night_vision(bool final);
		double original_gamma = 0.5;
		bool original_gamma_captured = false;
        modules::settings::store<module_settings::full_bright> settings_;
        std::atomic_bool native_fallback_{false};
        std::atomic_bool reset_requested_{false};
	};
}
