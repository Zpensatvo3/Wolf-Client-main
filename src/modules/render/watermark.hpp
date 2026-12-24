#pragma once

#include "../module_support.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/hud_settings.hpp"

namespace modules
{
class watermark : public module
	{
	public:
		watermark() : module("watermark", "Visual") { enabled = true; } // enable by default

		void render_overlay() override;
		void render_options() override;
		float get_options_height() override { return 86.0f; }
		void visit_config(config_visitor& v) override
		{
            modules::settings::visit(v, gui::watermark_settings, module_settings::watermark::schema());
}

	};
}
