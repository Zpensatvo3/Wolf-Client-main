#pragma once

#include "../module_support.hpp"
#include "../core/settings_store.hpp"
#include "settings/player_esp_settings.hpp"
#include <cstdint>

namespace modules
{
class player_esp : public module
	{
	public:
		player_esp() : module("player esp", "Visual") {}

		void render_overlay() override;
		void on_disable(::cache& cache) override;
		void on_render_shutdown() override;
		void render_options() override;
		float get_options_height() override { return 420.0f; }
		const char* get_mode_tag() const override
		{
			const int m = settings_.read().esp_mode;
			return m == 0 ? "2D" : (m == 1 ? "Corner" : (m == 2 ? "3D" : nullptr));
		}

		void visit_config(config_visitor& v) override
		{ settings_.visit(v, module_settings::player_esp::schema()); }

	private:
        modules::settings::store<module_settings::player_esp> settings_;
	};
}
