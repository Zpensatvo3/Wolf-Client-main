#pragma once

#include "../modules/render/settings/watermark_settings.hpp"
#include "../modules/render/settings/arraylist_settings.hpp"

namespace gui
{
	// Render-thread preferences; reference aliases keep the HUD editor API stable.
	inline module_settings::watermark watermark_settings{};
	inline module_settings::arraylist arraylist_settings{};
	inline float& hud_scale = watermark_settings.scale;
	inline float& arraylist_scale = arraylist_settings.scale;
	inline float& hud_pos_x = watermark_settings.position_x;
	inline float& hud_pos_y = watermark_settings.position_y;
	inline float& arraylist_pos_x = arraylist_settings.position_x;
	inline float& arraylist_pos_y = arraylist_settings.position_y;
}
