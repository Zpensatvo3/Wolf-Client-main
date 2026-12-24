#include "../../ui/settings_renderer.hpp"
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "watermark.hpp"
#include "../../gui/watermark_draw.hpp"
#include "../ui_redirect.hpp"

#include <algorithm>
#include <cmath>

void modules::watermark::render_overlay()
{
	if (gui::draw || gui::hud_editor_active) return;
	const ImVec2 size = gui::watermark_draw::size();
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	const float x = std::clamp(std::round(gui::hud_pos_x), 8.f, std::max(8.f, display.x - size.x - 8.f));
	const float y = std::clamp(std::round(gui::hud_pos_y), 8.f, std::max(8.f, display.y - size.y - 8.f));
	gui::watermark_draw::draw(ImGui::GetForegroundDrawList(), x, y);
}

void modules::watermark::render_options()
{
    ImGui::TextDisabled("%s", "Displays onestep logo watermark");
    ImGui::Spacing();
    gui::settings::render(gui::watermark_settings, module_settings::watermark::schema());
}
