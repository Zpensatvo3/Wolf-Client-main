#pragma once
#include <atomic>
#include <Windows.h>
#include <imgui/imgui.h>
#include "widgets.hpp"

namespace gui
{
	enum class icon_asset
	{
		spotify,
        check, cross,
        wing_dragon, wing_angel, wing_butterfly, cape_phoenix, cape_astral,
        count
	};

	inline std::atomic_bool draw{false};
	inline std::atomic_bool should_unload{false};
	inline std::atomic_bool loader_visible{true};
	// Configurable Click GUI menu toggle shortcut (defaults to Insert).
	inline std::atomic_int menu_key{VK_INSERT};
	inline bool menu_key_scanning = false;
	inline bool suppress_menu_key_until_release = false;
	inline std::atomic_bool suppress_escape_until_release{false};
	inline int active_theme = 0; // 0: onestep, 1: Crimson, 2: Emerald, 3: Ocean, 4: Rose, 5: Cyber, 6: Sunset, 7: Mono
	inline bool hud_editor_active = false;
	inline bool hud_layout_editor_active = false;
	inline ImFont* arraylist_font = nullptr;
	inline ImFont* icon_font = nullptr;
	inline ImFont* ui_font = nullptr;
	inline ImFont* ui_bold_font = nullptr;
	inline ImFont* watermark_font = nullptr;

	bool init();
	void shutdown();

	int get_last_pressed_key();
	void reset_last_pressed_key();
	HWND get_window();

	ImColor get_dynamic_color(int offset = 0);
	ImTextureID get_icon_texture(icon_asset asset);
	void render_menu_key_selector(float width);
	void render_click_gui_options();
	void render_theme_selection();
	void request_panic();
}
