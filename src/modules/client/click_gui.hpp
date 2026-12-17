#pragma once

#include "../module_support.hpp"

namespace modules
{
class click_gui : public module
	{
	public:
		click_gui() : module("click gui", "Client") {}
		void render_options() override;
		bool supports_keybind() const override { return false; } // Dedicated menu shortcut.
		void key_bind_selector(float width = 132.f) override;
		bool is_keybind_capture_active() const override;
		float get_options_height() override { return 105.0f; }
	};
}
