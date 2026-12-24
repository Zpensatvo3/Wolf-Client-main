#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "gui.hpp"
#include "brand_mark.hpp"
#include "control_draw.hpp"
#include "hook_transaction.hpp"
#include "ui_state.hpp"
#include "watermark_draw.hpp"
#include "../ui/hud_editor_layout.hpp"
#include "ui_typography.hpp"
#include "theme_palette.hpp"
#include "surface_style.hpp"
#include "widgets.hpp"
#include "menu_blur.hpp"
#include "../ui/grim_ui.hpp"
#include "../ui/hud_editor.hpp"
#include "../ui/config_page.hpp"
#include "../ui/themes_page.hpp"
#include <Windows.h>
#include <gl/GL.h>
#include <wincodec.h>
#include "../imgui/imgui_impl_opengl3.h"
#include "../imgui/imgui_impl_win32.h"
#include "../modules/core/module_registry.hpp"
#include "../modules/combat/mace_swap.hpp"
#include "../modules/combat/shield_breaker.hpp"
#include "../modules/combat/anchor_macro.hpp"
#include "../modules/combat/safe_anchor.hpp"
#include "../modules/combat/auto_totem.hpp"
#include "../modules/combat/jump_reset.hpp"
#include "../modules/combat/hit_crystal.hpp"
#include "../modules/combat/crystal_aura.hpp"
#include "../modules/combat/triggerbot.hpp"
#include "../modules/misc/fast_exp.hpp"
#include "../modules/misc/inv_walk.hpp"
#include "../friends/friends.hpp"
#include "../loader/loader_ui.hpp"
#include "../platform/jni/client_dispatcher.hpp"
#include "../platform/input/key_codes.hpp"
#include "../services/input/input_service.hpp"
#include "../services/game/menu_input.hpp"
#include "../services/game/menu_input_policy.hpp"
#include "../services/game/render_frame_cache.hpp"
#include "../../resource.h"
#include <MinHook.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cfloat>
#include <array>
#include <cstdint>
#include <limits>
#include <thread>
#include <unordered_map>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")

namespace
{
	typedef BOOL(WINAPI* wglSwapBuffers_t)(HDC);

	wglSwapBuffers_t wglSwapBuffers = nullptr;
	wglSwapBuffers_t original_wglSwapBuffers = nullptr;
	WNDPROC original_WndProc = nullptr;

	std::atomic<HWND> window{nullptr};
	ImGuiContext* imGuiContext = nullptr;
	HGLRC original_context = nullptr;
	HGLRC new_context = nullptr;

	std::atomic_bool request_shutdown{ false };
	std::atomic_bool shut_down{ false };
	std::atomic_bool focus_reset_pending{ false };
	bool renderer_initialized = false; // Render-thread initialization state.
    bool opengl_backend_ready=false, win32_backend_ready=false;
    gui::menu_blur backdrop_blur;
    bool hook_engine_owned=false, swap_hook_owned=false;

	int last_pressed_key = 0;
	ImVector<ImWchar> text_glyph_ranges{};
	ImVector<ImWchar> icon_glyph_ranges{};
	std::vector<unsigned char> ui_font_data{};
	std::vector<unsigned char> ui_bold_font_data{};
	std::vector<unsigned char> icon_font_data{};
	std::array<GLuint, static_cast<size_t>(gui::icon_asset::count)> icon_textures{};
	std::array<bool, static_cast<size_t>(gui::icon_asset::count)> icon_texture_attempted{};

	int icon_resource(gui::icon_asset asset)
	{
		switch (asset)
		{
		case gui::icon_asset::check: return IDR_ICON_CHECK;
		case gui::icon_asset::cross: return IDR_ICON_CROSS;
		default: return 0;
		}
	}

	HMODULE current_module()
	{
		HMODULE module = nullptr;
		GetModuleHandleExW(
			GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
			reinterpret_cast<LPCWSTR>(&gui::get_icon_texture),
			&module);
		return module;
	}

	bool read_resource_bytes(int resource_id, std::vector<unsigned char>& output)
	{
		output.clear();
		const HMODULE module = current_module();
		const HRSRC resource = module && resource_id
			? FindResourceW(module, MAKEINTRESOURCEW(resource_id), RT_RCDATA)
			: nullptr;
		if (!resource) return false;
		const DWORD size = SizeofResource(module, resource);
		const HGLOBAL loaded = LoadResource(module, resource);
		const void* data = loaded ? LockResource(loaded) : nullptr;
		if (!data || size == 0 || size > 16u * 1024u * 1024u) return false;
		const auto* begin = static_cast<const unsigned char*>(data);
		output.assign(begin, begin + size);
		return true;
	}

	bool load_image_texture(const void* encoded_data, std::size_t encoded_size, GLuint& texture)
	{
		IWICImagingFactory* factory = nullptr;
		IWICStream* stream = nullptr;
		IWICBitmapDecoder* decoder = nullptr;
		IWICBitmapFrameDecode* frame = nullptr;
		IWICFormatConverter* converter = nullptr;
		UINT width = 0;
		UINT height = 0;
		GLint maximum_texture_size = 0;
		GLint uploaded_width = 0;
		GUID container{};
		std::vector<BYTE> pixels;
		bool success = false;
		const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

		if (!encoded_data || encoded_size == 0 || encoded_size > static_cast<std::size_t>((std::numeric_limits<DWORD>::max)()))
			goto cleanup;
		if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
			IID_PPV_ARGS(&factory))) || !factory)
			goto cleanup;
		if (FAILED(factory->CreateStream(&stream)) || !stream ||
			FAILED(stream->InitializeFromMemory(
				const_cast<BYTE*>(static_cast<const BYTE*>(encoded_data)), static_cast<DWORD>(encoded_size))))
			goto cleanup;
		if (FAILED(factory->CreateDecoderFromStream(stream, nullptr,
			WICDecodeMetadataCacheOnLoad, &decoder)) || !decoder)
			goto cleanup;
		if (FAILED(decoder->GetContainerFormat(&container)) ||
			(!IsEqualGUID(container, GUID_ContainerFormatPng) && !IsEqualGUID(container, GUID_ContainerFormatJpeg)))
			goto cleanup;
		if (FAILED(decoder->GetFrame(0, &frame)) || !frame ||
			FAILED(factory->CreateFormatConverter(&converter)) || !converter ||
			FAILED(converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
				nullptr, 0.0, WICBitmapPaletteTypeCustom)))
			goto cleanup;

		if (FAILED(converter->GetSize(&width, &height)) || width == 0 || height == 0 ||
			width > 8192u || height > 8192u ||
			static_cast<std::uint64_t>(width) * height > 16u * 1024u * 1024u)
			goto cleanup;
		glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maximum_texture_size);
		if (width > static_cast<UINT>(maximum_texture_size) || height > static_cast<UINT>(maximum_texture_size))
			goto cleanup;

		pixels.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4u);
		if (FAILED(converter->CopyPixels(nullptr, width * 4u, static_cast<UINT>(pixels.size()), pixels.data())))
			goto cleanup;

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_LINEAR_MIPMAP_LINEAR
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#endif

		glGenTextures(1, &texture);
		if (!texture) goto cleanup;
		glBindTexture(GL_TEXTURE_2D, texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, static_cast<GLsizei>(width), static_cast<GLsizei>(height),
			0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
		glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &uploaded_width);
		if (!texture || uploaded_width != static_cast<GLint>(width))
		{
			if (texture) glDeleteTextures(1, &texture);
			texture = 0;
			glBindTexture(GL_TEXTURE_2D, 0);
			goto cleanup;
		}

		typedef void (APIENTRY* PFNGLGENERATEMIPMAPPROC)(GLenum target);
		static PFNGLGENERATEMIPMAPPROC pfn_glGenerateMipmap = nullptr;
		static bool pfn_resolved = false;
		if (!pfn_resolved)
		{
			pfn_glGenerateMipmap = reinterpret_cast<PFNGLGENERATEMIPMAPPROC>(wglGetProcAddress("glGenerateMipmap"));
			pfn_resolved = true;
		}

		if (pfn_glGenerateMipmap)
		{
			pfn_glGenerateMipmap(GL_TEXTURE_2D);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		}
		else
		{
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		}

		glBindTexture(GL_TEXTURE_2D, 0);
		success = texture != 0;

	cleanup:
		if (converter) converter->Release();
		if (frame) frame->Release();
		if (decoder) decoder->Release();
		if (stream) stream->Release();
		if (factory) factory->Release();
		if (SUCCEEDED(com)) CoUninitialize();
		return success;
	}

	bool panel_was_open = false;

	void sync_panel_input()
	{
		static HCURSOR arrow_cursor = LoadCursorW(nullptr, IDC_ARROW);
		const bool open = gui::draw;
		const bool focused = window && GetForegroundWindow() == window && !IsIconic(window);
		const bool opening = open && !panel_was_open;
		if (open != panel_was_open)
		{
			services::input::reset_physical_buttons();
			modules::fast_exp::notify_manual_right_click(false);
			panel_was_open = open;
		}
		services::game::menu_input::update(open, focused, !gui::should_unload);
		// Use the zero-latency native hardware cursor instead of a software-drawn cursor.
		ImGui::GetIO().MouseDrawCursor = false;
		if (!open || !focused) return;
		if (opening)
		{
			ClipCursor(nullptr);
			SetCursor(arrow_cursor);
			RECT client{};
			if (GetClientRect(window, &client))
			{
				POINT point{client.right / 2, client.bottom / 2};
				if (ClientToScreen(window, &point)) SetCursorPos(point.x, point.y);
			}
		}
	}

	void focus_minecraft_window(HWND minecraft_window)
	{
		if (!minecraft_window || !IsWindow(minecraft_window))
			return;

		if (IsIconic(minecraft_window))
			ShowWindow(minecraft_window, SW_RESTORE);

		const HWND foreground_window = GetForegroundWindow();
		const DWORD current_thread = GetCurrentThreadId();
		const DWORD foreground_thread = foreground_window
			? GetWindowThreadProcessId(foreground_window, nullptr)
			: 0;
		const bool attached = foreground_thread != 0 && foreground_thread != current_thread &&
			AttachThreadInput(current_thread, foreground_thread, TRUE) != FALSE;

		BringWindowToTop(minecraft_window);
		SetForegroundWindow(minecraft_window);
		SetActiveWindow(minecraft_window);
		SetFocus(minecraft_window);

		if (attached)
			AttachThreadInput(current_thread, foreground_thread, FALSE);
	}



} // Closing anonymous namespace

void gui::render_menu_key_selector(float width)
{
	const std::string key_label = gui::menu_key == VK_INSERT
		? std::string("Insert")
		: platform::keys::label(gui::menu_key);
	const char* display = gui::menu_key_scanning ? "..." : key_label.c_str();
	const ImVec2 button_size(std::max(1.f, width), 28.f);
	const ImVec2 button_min = ImGui::GetCursorScreenPos();
	ImGui::PushID("click_gui_menu_key");
	ImGui::InvisibleButton("##menu_keybind", button_size);
	const bool hovered = ImGui::IsItemHovered();
	const bool held = ImGui::IsItemActive();
	const bool pressed = ImGui::IsItemClicked();
	ImDrawList* draw_list = ImGui::GetWindowDrawList();
	const ImVec4 tint = gui::themes_page::ui_accent().Value;
	draw_list->AddRectFilled(button_min, ImVec2(button_min.x + button_size.x, button_min.y + button_size.y),
		gui::menu_key_scanning
			? ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, 0.24f))
			: ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : (hovered ? ImGuiCol_ButtonHovered : ImGuiCol_Button)),
		8.0f);
	if (gui::menu_key_scanning)
	{
		draw_list->AddRect(button_min, ImVec2(button_min.x + button_size.x, button_min.y + button_size.y),
			ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, 0.65f)), 8.0f);
	}
	ImFont* label_font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
	gui::control_draw::centered_label(draw_list, label_font, 14.5f, button_min,
		ImVec2(button_min.x + button_size.x, button_min.y + button_size.y),
		ImGui::GetColorU32(ImGuiCol_Text), display);
	ImGui::PopID();

	if (pressed)
	{
		gui::menu_key_scanning = !gui::menu_key_scanning;
		gui::reset_last_pressed_key();
	}
	if (gui::menu_key_scanning)
	{
		const int last_pressed = gui::get_last_pressed_key();
		if (!last_pressed) return;
		gui::reset_last_pressed_key();
		if (last_pressed == VK_ESCAPE)
		{
			gui::menu_key_scanning = false;
			return;
		}
		if (!platform::keys::menu_key_allowed(last_pressed)) return;
		gui::menu_key = last_pressed;
		gui::menu_key_scanning = false;
		gui::suppress_menu_key_until_release = true;
		gui::ui_state::mark_preferences_dirty();
	}
}

void gui::render_click_gui_options()
{
	gui::typography::scoped_font readable(gui::ui_font, 15.f);
	constexpr float inset = 10.f;
	const float avail_w = std::max(120.f, ImGui::GetContentRegionAvail().x - inset * 2.f);

	ImGui::SetCursorPosX(inset);
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + avail_w);
	ImGui::TextDisabled("Click the Keybind button above and press any key to change the menu shortcut. Press Esc to cancel.");
	ImGui::PopTextWrapPos();

	ImGui::Dummy(ImVec2(0.f, 4.f));
	ImGui::SetCursorPosX(inset);
	ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7.f);
	ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.f, 1.f, 1.f, 0.055f));
	ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.f, 1.f, 1.f, 0.11f));
	ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1.f, 1.f, 1.f, 0.17f));
	ImGui::BeginDisabled(gui::menu_key == VK_INSERT && !gui::menu_key_scanning);
	if (ImGui::Button("Reset to Insert", ImVec2(avail_w, 28.f)))
	{
		gui::menu_key = VK_INSERT;
		gui::menu_key_scanning = false;
		gui::reset_last_pressed_key();
		gui::ui_state::mark_preferences_dirty();
	}
	ImGui::EndDisabled();
	ImGui::PopStyleColor(3);
	ImGui::PopStyleVar();

	gui::option_section("Performance");
	auto& prefs = gui::ui_state::get_preferences();
	if (gui::option_toggle("Module Frame Profiler", &prefs.show_profiler))
		gui::ui_state::mark_preferences_dirty();
	gui::option_tooltip("Displays live overlay frame time (ms) and the top 5 slowest active modules in microseconds.");
}

void gui::hud_editor::draw_stat(int index, ImDrawList* draw, ImVec2 canvas, ImVec2 origin, ImVec2& position, ImVec2& size)
{
    const auto& placement = ui_state::get_preferences().hud_layout[index];
    // Both readouts use the same player sample, including in the HUD editor.
    static double last = -1, px = 0, pz = 0, speed = 0;
    static char location[96]{};
    const double now = ImGui::GetTime();
    if (now < last || now - last >= .12) {
        const double dt = now - last;
        const bool previous = location[0] != 0;
        location[0] = 0;
        speed = 0;
        if (platform::jni_context::bind_current_thread()) {
            jni::frame frame{64};
            services::game::client_context context;
            if (services::game::capture_client_context(context, true, false)) {
                const auto pos = context.player.get_position();
                if (previous && dt > 0 && dt < .35) speed = std::hypot(pos.x - px, pos.z - pz) / dt;
                px = pos.x;
                pz = pos.z;
                const float yaw = context.player.yaw.get();
                constexpr const char* directions[] = {"S","SW","W","NW","N","NE","E","SE"};
                const int facing = int(std::floor(yaw / 45.f + .5f)) & 7;
                std::snprintf(location, sizeof location, "%.0f %.0f %.0f XYZ    \xC2\xB7    %s Facing",
                    std::floor(pos.x), std::floor(pos.y), std::floor(pos.z), directions[facing]);
            }
        }
        last = now;
    }
    char stats[64];
    const char* text = location;
    if (index == ui_state::performance) {
        std::snprintf(stats, sizeof stats, "%d FPS    \xC2\xB7    %.1f BPS", watermark_draw::sampled_fps(), speed);
        text = stats;
    } else if (!location[0]) {
        if (!hud_editor_active) return;
        text = "Coordinates";
    }
    const float scale = placement.scale;
    const float radius = 17.f * scale;
    size = {ui_bold_font->CalcTextSizeA(16 * scale, FLT_MAX, 0, text).x + 2 * radius, 2 * radius};
    const auto bounded = hud_editor_layout::clamp({canvas.x - placement.x - size.x, placement.y * (canvas.y - size.y)},
        {size.x, size.y}, {canvas.x, canvas.y});
    position = {bounded.x, bounded.y};
    const float x = origin.x + position.x, y = origin.y + position.y;
    draw->AddRectFilled({x, y}, {x + size.x, y + size.y}, IM_COL32(10,10,12,202), radius);
    draw->AddText(ui_bold_font, 16 * scale, {x + radius, y + 8 * scale}, IM_COL32_WHITE, text);
}

void gui::request_panic()
{
	for (modules::module* module : modules::get_modules())
		module->enabled = false;
	gui::draw = false;
	gui::should_unload = true;
}

extern LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

static void release_panel_mouse(HWND hWnd)
{
	if (ImGui::GetCurrentContext())
	{
		// Reset the backend's button mask as well as ImGui's state. These are
		// internal UI messages, never SendInput events or game button releases.
		for (const UINT message : {WM_LBUTTONUP, WM_RBUTTONUP, WM_MBUTTONUP})
			ImGui_ImplWin32_WndProcHandler(hWnd, message, 0, 0);
		ImGui_ImplWin32_WndProcHandler(hWnd, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON1), 0);
		ImGui_ImplWin32_WndProcHandler(hWnd, WM_XBUTTONUP, MAKEWPARAM(0, XBUTTON2), 0);
		auto& io = ImGui::GetIO();
		io.AddFocusEvent(false);
		io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
		io.MouseDrawCursor = false;
	}
	if (GetCapture() == hWnd) ReleaseCapture();
	ClipCursor(nullptr);
}
static LRESULT CALLBACK detour_WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	static HCURSOR arrow_cursor = LoadCursorW(nullptr, IDC_ARROW);
	static bool physical_left_down = false;
	static bool physical_right_down = false;
	static bool prev_gui_draw = false;

	if (prev_gui_draw != gui::draw)
	{
		prev_gui_draw = gui::draw;
		physical_left_down = physical_right_down = false;
		services::input::reset_physical_buttons();
	}

	auto update_physical_button = [&](bool left, bool pressed)
	{
		bool& previous = left ? physical_left_down : physical_right_down;
		if (previous == pressed)
			return;
		previous = pressed;
		services::input::observe_physical(left ? services::input::mouse_button::left : services::input::mouse_button::right, pressed);

		if (left)
		{
			if (pressed)
			{
				// Shield Breaker has priority when the crosshair is on a blocking
				// player. The slot swap happens before this input reaches GLFW, so
				// Minecraft processes the original physical click with the axe.
				if (!modules::shield_breaker::gate_left_click())
					modules::mace_swap::gate_left_click();
			}
		}
		else
		{
			modules::fast_exp::notify_manual_right_click(pressed);
		}
	};

	// GLFW commonly receives hardware mouse buttons through raw input. Reading
	// WM_INPUT here keeps manual clicks separate from our tagged SendInput pulses.
	const bool focus_lost = msg == WM_KILLFOCUS || (msg == WM_ACTIVATEAPP && !wParam) ||
		(msg == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE);
	if (focus_lost)
	{
		focus_reset_pending.store(true, std::memory_order_release);
		physical_left_down = physical_right_down = false;
		services::input::reset_physical_buttons();
		if (auto* aura = dynamic_cast<modules::crystal_aura*>(modules::find_module_by_id("crystal_aura")))
			aura->cancel_on_client_thread();
		if (auto* anchor = dynamic_cast<modules::anchor_macro*>(modules::find_module_by_id("anchor_macro")))
			anchor->cancel_on_client_thread();
		if (auto* safe = dynamic_cast<modules::safe_anchor*>(modules::find_module_by_id("safe_anchor")))
			safe->cancel_on_client_thread();
        if (auto* totem = dynamic_cast<modules::auto_totem*>(modules::find_module_by_id("auto_totem")))
            totem->cancel_on_client_thread();
		if (auto* jump = dynamic_cast<modules::jump_reset*>(modules::find_module_by_id("jump_reset")))
			jump->cancel_on_client_thread();
		if (auto* walk = dynamic_cast<modules::inv_walk*>(modules::find_module_by_id("inv_walk")))
			walk->cancel_on_client_thread();
		if (gui::draw) release_panel_mouse(hWnd);
	}
	if (msg == WM_SETFOCUS)
		services::input::reset_physical_keys();
	if (focus_lost || msg == WM_SETFOCUS)
	{
		if (ImGui::GetCurrentContext()) ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
		return CallWindowProcA(original_WndProc, hWnd, msg, wParam, lParam);
	}
	if (msg == WM_INPUT)
	{
		RAWINPUT raw{};
		UINT raw_size = sizeof(raw);
		const UINT read_bytes = GetRawInputData(reinterpret_cast<HRAWINPUT>(lParam), RID_INPUT,
			&raw, &raw_size, sizeof(RAWINPUTHEADER));
		if (read_bytes != static_cast<UINT>(-1) &&
			read_bytes >= sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE) &&
			raw.header.dwType == RIM_TYPEMOUSE)
		{
			const USHORT flags = raw.data.mouse.usButtonFlags;
			const auto tag = static_cast<std::uintptr_t>(raw.data.mouse.ulExtraInformation);
			if (!gui::draw && !services::input::is_synthetic_tag(tag))
			{
				if (flags & RI_MOUSE_LEFT_BUTTON_DOWN) update_physical_button(true, true);
				if (flags & RI_MOUSE_LEFT_BUTTON_UP) update_physical_button(true, false);
				if (flags & RI_MOUSE_RIGHT_BUTTON_DOWN) update_physical_button(false, true);
				if (flags & RI_MOUSE_RIGHT_BUTTON_UP) update_physical_button(false, false);
			}
		}
	}
	const auto mouse_tag = static_cast<std::uintptr_t>(GetMessageExtraInfo());
	const bool key_down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
	const bool key_up = msg == WM_KEYUP || msg == WM_SYSKEYUP;
    if (gui::draw && gui::capturing_hotkey && !services::input::is_synthetic_tag(mouse_tag))
    {
        // Consume the assignment click before ImGui can close the popup or activate another row.
        int button = 0;
        if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) button = VK_LBUTTON;
        if (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONDBLCLK) button = VK_RBUTTON;
        if (msg == WM_MBUTTONDOWN || msg == WM_MBUTTONDBLCLK) button = VK_MBUTTON;
        if (msg == WM_XBUTTONDOWN || msg == WM_XBUTTONDBLCLK)
            button = GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;
        if (button) { last_pressed_key = button; return TRUE; }
        if (key_up && wParam == VK_SNAPSHOT) last_pressed_key = VK_SNAPSHOT;
    }
	if (gui::draw && (key_down || key_up) && services::game::menu_input::system_shortcut(
		static_cast<unsigned>(wParam), msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP || (lParam & (1LL << 29))))
		return CallWindowProcA(original_WndProc, hWnd, msg, wParam, lParam);
	if ((key_down || key_up) && !services::input::is_synthetic_tag(mouse_tag))
		services::input::observe_physical_key(static_cast<unsigned>(wParam), static_cast<unsigned>((lParam >> 16) & 0x1ff), key_down);
	if (!services::input::is_synthetic_tag(mouse_tag))
	{
		if (msg == WM_MBUTTONDOWN || msg == WM_MBUTTONUP)
			services::input::observe_physical_key(VK_MBUTTON, 0, msg == WM_MBUTTONDOWN && !gui::draw);
		if (msg == WM_XBUTTONDOWN || msg == WM_XBUTTONUP)
			services::input::observe_physical_key(GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2,
				0, msg == WM_XBUTTONDOWN && !gui::draw);
	}
	if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && !services::input::is_synthetic_tag(mouse_tag))
		last_pressed_key = platform::keys::from_message(static_cast<int>(wParam), static_cast<unsigned>((lParam >> 16) & 0x1ff));
	else if (msg == WM_MBUTTONDOWN)
		last_pressed_key = VK_MBUTTON;
	else if (msg == WM_XBUTTONDOWN)
		last_pressed_key = GET_XBUTTON_WPARAM(wParam) == XBUTTON1 ? VK_XBUTTON1 : VK_XBUTTON2;

	// Consume the complete closing Escape gesture, including autorepeat. It
	// must not also open Minecraft's pause menu after the ClickGUI disappears.
	if ((key_down || key_up) && wParam == VK_ESCAPE &&
		gui::suppress_escape_until_release.load(std::memory_order_acquire))
	{
		if (ImGui::GetCurrentContext()) ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
		if (key_up) gui::suppress_escape_until_release.store(false, std::memory_order_release);
		return 0;
	}

	if (gui::draw)
	{
		// Consume raw input without forwarding it to GLFW, but still perform
		// Windows' required raw-input cleanup after the tracking above.
		if (msg == WM_INPUT) return DefWindowProcA(hWnd, msg, wParam, lParam);
		const bool focused = GetForegroundWindow() == hWnd;
		if (msg == WM_SETCURSOR && focused && LOWORD(lParam) == HTCLIENT)
		{
			SetCursor(ImGui::GetIO().MouseDrawCursor ? nullptr : arrow_cursor);
			return TRUE;
		}

		// Do not swallow OS window switching/closing shortcuts. Ordinary game
		// keys and mouse clicks still stay inside the panel.
		if (ImGui::GetCurrentContext()) ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam);
		const bool keyboard_message = (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || msg == WM_IME_CHAR;
		const bool mouse_message = (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || msg == WM_MOUSELEAVE;
		// Forward releases exactly once so GLFW cannot retain a pre-menu hold.
		if (key_up) return CallWindowProcA(original_WndProc, hWnd, msg, wParam, lParam);
		if (keyboard_message || mouse_message) return 0;
		// Focus, activation and resize still belong to GLFW/the game window.
		return CallWindowProcA(original_WndProc, hWnd, msg, wParam, lParam);
	}

	// Legacy mouse messages remain as a fallback. The transition guard above
	// prevents a raw-input + legacy-input pair from firing the modules twice.
	if ((msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) &&
		!services::input::is_synthetic_tag(mouse_tag))
	{
		update_physical_button(true, msg == WM_LBUTTONDOWN);
	}
	if ((msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP) &&
		!services::input::is_synthetic_tag(mouse_tag))
	{
		update_physical_button(false, msg == WM_RBUTTONDOWN);
	}

	// Stop inventory movement before GLFW dispatches the original click/close.
	if (auto* walk=dynamic_cast<modules::inv_walk*>(modules::find_module_by_id("inv_walk"));
		walk && walk->gate_inventory_input(msg,wParam,lParam))
		return msg==WM_INPUT ? DefWindowProcA(hWnd,msg,wParam,lParam) : 0;
	return CallWindowProcA(original_WndProc, hWnd, msg, wParam, lParam);
}

static bool uninit(HDC device)
{
    // Module callbacks may own the game's context; run them before
    // switching to the UI context. Failed context acquisition keeps ownership
    // intact so a later compatible swap can complete cleanup safely.
    const HGLRC return_context=wglGetCurrentContext();
    const HDC return_device=wglGetCurrentDC();
    if (new_context) {
        if (!wglMakeCurrent(device,new_context)) {
            OutputDebugStringA("OneStep: renderer cleanup waiting for a compatible GL device\n");
            return false;
        }
        if (!wglMakeCurrent(return_device,return_context)) return false;
    }
    if (renderer_initialized) {
        services::game::menu_input::shutdown();
        panel_was_open=false;
        for (auto* module:modules::get_modules()) module->on_render_shutdown();
        if (auto* jump=dynamic_cast<modules::jump_reset*>(modules::find_module_by_id("jump_reset"))) jump->cancel_on_client_thread();
        if (auto* walk=dynamic_cast<modules::inv_walk*>(modules::find_module_by_id("inv_walk"))) walk->cancel_on_client_thread();
    }
    if (imGuiContext) ImGui::SetCurrentContext(imGuiContext);
    if (new_context) {
        if (!wglMakeCurrent(device,new_context)) return false;
        backdrop_blur.reset();
        for (GLuint& texture:icon_textures) {
            if (texture) glDeleteTextures(1,&texture);
            texture=0;
        }
        icon_texture_attempted.fill(false);
    }
    if (imGuiContext) {
        gui::grim::reset_runtime_state();
        gui::reset_widget_runtime_state();
        services::game::render_frame_cache::reset();
        if (opengl_backend_ready) ImGui_ImplOpenGL3_Shutdown();
        if (win32_backend_ready) ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext(imGuiContext); imGuiContext=nullptr;
    }
    opengl_backend_ready=win32_backend_ready=false;
    // Restore the saved proc on its owning HWND, never on the incoming swap's window.
    const HWND owner=window.load(std::memory_order_acquire);
    if (original_WndProc && owner && IsWindow(owner))
        SetWindowLongPtrA(owner,GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(original_WndProc));
    original_WndProc=nullptr;
    if (new_context) {
        wglMakeCurrent(return_device,return_context==new_context ? nullptr : return_context);
        wglDeleteContext(new_context); new_context=nullptr;
    }
    original_context=nullptr; window.store(nullptr,std::memory_order_release);
    renderer_initialized=false;
    return true;
}

static BOOL WINAPI detour_wglSwapBuffers(HDC device)
{
    HWND current_window=WindowFromDC(device);
    const HWND owner=window.load(std::memory_order_acquire);
    if (owner && owner!=current_window && IsWindow(owner))
        return original_wglSwapBuffers(device);

    if (request_shutdown.load(std::memory_order_acquire))
	{
        if (!uninit(device)) return original_wglSwapBuffers(device);
        request_shutdown.store(false,std::memory_order_release);
        MH_DisableHook(wglSwapBuffers);

		// Finish the current swap through MinHook's trampoline before telling
		// the worker thread that the render side is safe to remove. Signalling
		// before this call allowed the DLL to unload while this detour was active.
		const BOOL result = original_wglSwapBuffers
			? original_wglSwapBuffers(device)
			: TRUE;
		shut_down.store(true, std::memory_order_release);
		return result;
	}

    // A failed/aborted initialization must retain its partial resources until
    // the worker's shutdown request, never overwrite them on the next swap.
    if (gui::should_unload.load(std::memory_order_acquire)) return original_wglSwapBuffers(device);

	HGLRC last_context = wglGetCurrentContext();

	// if already init, and window changed, cleanup and reinit
	if (renderer_initialized && window != current_window)
	{
        // Auxiliary windows do not own this renderer or its input hook.
        if (IsWindow(window.load(std::memory_order_acquire))) return original_wglSwapBuffers(device);
        if (!uninit(device)) return original_wglSwapBuffers(device);
	}

	if (!renderer_initialized)
	{
		window = current_window;
        if (!window) {
            loader_ui::fail("Minecraft render window was not available");
            gui::should_unload=true;
            return original_wglSwapBuffers(device);
        }
		else
		{
			// Injection happens from another process, so explicitly return the
			// user to Minecraft before the first loader frame is presented.
			focus_minecraft_window(window);
		}

		original_context = last_context;
		new_context = wglCreateContext(device);
		if (last_context && new_context)
		{
			wglShareLists(last_context, new_context);
		}
        if (!new_context || !wglMakeCurrent(device,new_context)) {
            loader_ui::fail("Minecraft UI context initialization failed");
            gui::should_unload=true;
            return original_wglSwapBuffers(device);
        }

		original_WndProc = (WNDPROC)SetWindowLongPtrA(window, GWLP_WNDPROC, (LONG_PTR)detour_WndProc);
		if (!original_WndProc) {
            loader_ui::fail("Minecraft input window hook failed");
            gui::should_unload=true;
            wglMakeCurrent(device,last_context);
            return original_wglSwapBuffers(device);
        }

		imGuiContext = ImGui::CreateContext();
		ImGuiIO& io = ImGui::GetIO();
		// Do NOT set NavEnableKeyboard ÃƒÆ’Ã†â€™Ãƒâ€ Ã¢â‚¬â„¢ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã‚Â¡ÃƒÆ’Ã¢â‚¬Å¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã¢â‚¬Â¦ÃƒÂ¢Ã¢â€šÂ¬Ã…â€œ it intercepts every key including INSERT
		io.IniFilename = nullptr;
		io.LogFilename = nullptr;

		ImFontGlyphRangesBuilder text_range_builder;
		text_range_builder.AddRanges(io.Fonts->GetGlyphRangesDefault());
		// Keep extended Latin glyphs for player names and user-authored text.
		static constexpr ImWchar user_text_ranges[]{0x0100, 0x017f, 0};
		text_range_builder.AddRanges(user_text_ranges);
		text_range_builder.BuildRanges(&text_glyph_ranges);
		auto ui_font_config = gui::typography::font_config();
		ui_font_config.FontDataOwnedByAtlas = false;
		auto load_text_face = [&](int resource, std::vector<unsigned char>& bytes, float size) -> ImFont* {
			if (!read_resource_bytes(resource, bytes)) return nullptr;
			return io.Fonts->AddFontFromMemoryTTF(bytes.data(), static_cast<int>(bytes.size()),
				size, &ui_font_config, text_glyph_ranges.Data);
		};
		gui::ui_font = load_text_face(IDR_FONT_ROBOTO_SEMIBOLD, ui_font_data, 15.f);
		if (!gui::ui_font) gui::ui_font = io.Fonts->AddFontDefault();
		gui::ui_bold_font = load_text_face(IDR_FONT_ROBOTO_BOLD, ui_bold_font_data, 15.f);
		if (!gui::ui_bold_font)
			gui::ui_bold_font = gui::ui_font;
		io.FontDefault = gui::ui_font;

		auto icon_font_config = gui::typography::font_config(true);
		icon_font_config.FontDataOwnedByAtlas = false;
		ImFontGlyphRangesBuilder icon_range_builder;
		for (auto glyph : {0xF03A,0xF055,0xF0E2,0xF55A,0xF0B0,0xF0DC,0xF0FE,0xF0C1,0xF0C2,0xF8CC,0xF03E}) icon_range_builder.AddChar(ImWchar(glyph));
		icon_range_builder.AddChar(0xF05B);
		icon_range_builder.AddChar(0xF0E7); // Vape
		icon_range_builder.AddChar(0xF121);
		icon_range_builder.AddChar(0xE163);
		icon_range_builder.AddChar(0xF06E);
		icon_range_builder.AddChar(0xF0C0);
		icon_range_builder.AddChar(0xF07C);
		icon_range_builder.AddChar(0xF1DE);
		icon_range_builder.AddChar(0xF019);
		icon_range_builder.AddChar(0xF0C7);
		icon_range_builder.AddChar(0xF084); // Recovery key
		icon_range_builder.AddChar(0xF2F5); // Sign out
		icon_range_builder.AddChar(0xF304); // Edit config
		icon_range_builder.AddChar(0xF127); // Stop sharing
		icon_range_builder.AddChar(0xF00D);
		icon_range_builder.AddChar(0xF021);
		icon_range_builder.AddChar(0xF234);
		icon_range_builder.AddChar(0xF503);
		icon_range_builder.AddChar(0xF554);
		icon_range_builder.AddChar(0xF53F); // palette: Themes
		icon_range_builder.AddChar(0xF007);
		icon_range_builder.AddChar(0xF013);
		icon_range_builder.AddChar(0xF07B);
		icon_range_builder.AddChar(0xF108);
		icon_range_builder.AddChar(0xF11C); // keyboard: Keybinds
		icon_range_builder.AddChar(0xF005);
		icon_range_builder.AddChar(0x002B);
		icon_range_builder.BuildRanges(&icon_glyph_ranges);
		if (read_resource_bytes(IDR_FONT_FONTAWESOME_SOLID, icon_font_data))
			gui::icon_font = io.Fonts->AddFontFromMemoryTTF(
				icon_font_data.data(), static_cast<int>(icon_font_data.size()), 20.0f,
				&icon_font_config, icon_glyph_ranges.Data);

		gui::arraylist_font = ui_font_data.empty() ? nullptr : io.Fonts->AddFontFromMemoryTTF(
			ui_font_data.data(), static_cast<int>(ui_font_data.size()), 20.f,
			&ui_font_config, text_glyph_ranges.Data);
		if (!gui::arraylist_font) {
			gui::arraylist_font = gui::ui_font;
		}

        if (!gui::typography::build_font_atlas(*io.Fonts, gui::icon_font)) {
            loader_ui::fail("OneStep font atlas initialization failed");
            gui::should_unload = true;
            wglMakeCurrent(device, last_context);
            return original_wglSwapBuffers(device);
        }

		// Timewarp-inspired dark card theme.
		{
			auto& style = ImGui::GetStyle();
			ImVec4* colors = style.Colors;

			// Anti-aliased geometry with smooth curve tessellation
			gui::surface_style::configure(style);

			style.WindowRounding = 18.0f;
			style.FrameRounding = 8.0f;
			style.GrabRounding = 8.0f;
			style.PopupRounding = 10.0f;
			style.ChildRounding = 13.0f;
			style.ScrollbarRounding = 8.0f;
			style.ScrollbarSize = 0.0f;
			style.FramePadding = ImVec2(10, 7);
			style.WindowPadding = ImVec2(14, 14);
			style.ItemSpacing = ImVec2(10, 9);
			style.ItemInnerSpacing = ImVec2(8, 8);
			style.WindowBorderSize = 1.0f;
			style.ChildBorderSize = 1.0f;
			style.PopupBorderSize = 1.0f;
			style.FrameBorderSize = 0.0f;

			// Deep charcoal palette from the reference layout.
			colors[ImGuiCol_Text]                   = ImVec4(0.92f, 0.92f, 0.95f, 1.00f);
			colors[ImGuiCol_TextDisabled]           = ImVec4(0.62f, 0.63f, 0.69f, 1.00f);
			colors[ImGuiCol_WindowBg]               = ImVec4(0.015f, 0.015f, 0.021f, 0.74f);
			colors[ImGuiCol_ChildBg]                = ImVec4(0.024f, 0.024f, 0.032f, 0.60f);
			colors[ImGuiCol_PopupBg]                = ImVec4(0.020f, 0.018f, 0.027f, 0.92f);
			colors[ImGuiCol_Border]                 = ImVec4(0.62f, 0.32f, 1.00f, 0.12f);
			colors[ImGuiCol_BorderShadow]           = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);

			colors[ImGuiCol_FrameBg]                = ImVec4(0.055f, 0.052f, 0.068f, 0.68f);
			colors[ImGuiCol_FrameBgHovered]         = ImVec4(0.090f, 0.082f, 0.110f, 0.80f);
			colors[ImGuiCol_FrameBgActive]          = ImVec4(0.120f, 0.105f, 0.150f, 0.88f);

			colors[ImGuiCol_TitleBg]                = ImVec4(0.08f, 0.08f, 0.09f, 1.00f);
			colors[ImGuiCol_TitleBgActive]          = ImVec4(0.08f, 0.08f, 0.09f, 1.00f);
			colors[ImGuiCol_TitleBgCollapsed]       = ImVec4(0.08f, 0.08f, 0.09f, 1.00f);

			colors[ImGuiCol_ScrollbarBg]            = ImVec4(0.08f, 0.08f, 0.09f, 0.00f);
			colors[ImGuiCol_ScrollbarGrab]          = ImVec4(0.0f, 0.0f, 0.0f, 0.00f);
			colors[ImGuiCol_ScrollbarGrabHovered]   = ImVec4(0.0f, 0.0f, 0.0f, 0.00f);
			colors[ImGuiCol_ScrollbarGrabActive]    = ImVec4(0.0f, 0.0f, 0.0f, 0.00f);

			// Rose accent used by the selected navigation pill.
			colors[ImGuiCol_CheckMark]              = ImVec4(0.62f, 0.30f, 1.00f, 1.00f);
			colors[ImGuiCol_SliderGrab]             = ImVec4(0.62f, 0.30f, 1.00f, 1.00f);
			colors[ImGuiCol_SliderGrabActive]       = ImVec4(0.76f, 0.47f, 1.00f, 1.00f);

			colors[ImGuiCol_Button]                 = ImVec4(0.085f, 0.050f, 0.120f, 0.72f);
			colors[ImGuiCol_ButtonHovered]          = ImVec4(0.66f, 0.36f, 0.96f, 0.85f);
			colors[ImGuiCol_ButtonActive]           = ImVec4(0.66f, 0.36f, 0.96f, 1.00f);

			colors[ImGuiCol_Header]                 = ImVec4(0.16f, 0.09f, 0.23f, 0.72f);
			colors[ImGuiCol_HeaderHovered]          = ImVec4(0.66f, 0.36f, 0.96f, 0.40f);
			colors[ImGuiCol_HeaderActive]           = ImVec4(0.66f, 0.36f, 0.96f, 0.80f);

			colors[ImGuiCol_Separator]              = ImVec4(0.18f, 0.17f, 0.22f, 1.00f);
			colors[ImGuiCol_SeparatorHovered]       = ImVec4(0.66f, 0.36f, 0.96f, 0.80f);
			colors[ImGuiCol_SeparatorActive]        = ImVec4(0.66f, 0.36f, 0.96f, 1.00f);

			colors[ImGuiCol_Tab]                    = ImVec4(0.11f, 0.11f, 0.13f, 1.00f);
			colors[ImGuiCol_TabHovered]             = ImVec4(0.66f, 0.36f, 0.96f, 0.80f);
			colors[ImGuiCol_TabActive]              = ImVec4(0.16f, 0.15f, 0.20f, 1.00f);
			colors[ImGuiCol_TabUnfocused]           = ImVec4(0.11f, 0.11f, 0.13f, 1.00f);
			colors[ImGuiCol_TabUnfocusedActive]     = ImVec4(0.16f, 0.15f, 0.20f, 1.00f);
		}

        opengl_backend_ready=ImGui_ImplOpenGL3_Init();
        win32_backend_ready=opengl_backend_ready && ImGui_ImplWin32_Init(window);
        if (!opengl_backend_ready || !win32_backend_ready) {
            loader_ui::fail("Minecraft UI backend initialization failed");
            gui::should_unload=true;
            wglMakeCurrent(device,last_context);
            return original_wglSwapBuffers(device);
        }
        renderer_initialized=true;
	}

	wglMakeCurrent(device, new_context);

	const bool focus_interrupted = focus_reset_pending.exchange(false, std::memory_order_acq_rel);

	// The extended Insert scan distinguishes it from NumPad 0 with NumLock off.
	{
		static services::game::menu_input::focused_shortcut menu_shortcut;
		static int tracked_menu_key = VK_INSERT;
		if (gui::menu_key != tracked_menu_key)
		{
			tracked_menu_key = gui::menu_key;
			menu_shortcut.pressed(false, false);
		}
		if (focus_interrupted) menu_shortcut.pressed(false, false);
		const bool focused = window && GetForegroundWindow() == window;
		auto is_menu_key_down = [](int key) -> bool {
			if (key <= 0) return false;
			if (key == VK_SPACE)
				return services::input::physical_key_down(VK_SPACE);
			if (const unsigned scan = platform::keys::scan_for(key))
				return services::input::physical_scan_down(scan);
			if (key <= 255)
				return (GetAsyncKeyState(key) & 0x8000) != 0;
			return false;
		};
		const bool current_menu_key = is_menu_key_down(gui::menu_key);
		const bool shortcut_pressed = menu_shortcut.pressed(focused, current_menu_key);
		const bool typing_in_menu = gui::draw && ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput &&
			gui::menu_key != VK_INSERT && gui::menu_key != VK_RSHIFT && gui::menu_key != VK_LSHIFT &&
			!(gui::menu_key >= VK_F1 && gui::menu_key <= VK_F12);
		if (gui::suppress_menu_key_until_release)
		{
			if (!current_menu_key)
				gui::suppress_menu_key_until_release = false;
		}
		else if (shortcut_pressed && !typing_in_menu && !gui::menu_key_scanning && !gui::capturing_hotkey &&
			!std::any_of(modules::get_modules().begin(), modules::get_modules().end(),
				[](const modules::module* entry) { return entry->is_keybind_capture_active(); }) &&
			!gui::should_unload && !gui::loader_visible)
		{
			gui::draw = !gui::draw;
		}
	}
	if (gui::suppress_escape_until_release.load(std::memory_order_acquire) && (GetAsyncKeyState(VK_ESCAPE) & 0x8000) == 0)
		gui::suppress_escape_until_release.store(false, std::memory_order_release);

	sync_panel_input();
	// Keep the font atlas on the backend's GL_LINEAR filter. Mipmaps blur small text.
	ImGui_ImplOpenGL3_NewFrame();
	ImGui_ImplWin32_NewFrame();
	static services::game::menu_input::focused_pointer panel_pointer;
	if (focus_interrupted) panel_pointer.accepts(false, false);
	const bool panel_open = gui::draw;
	const bool pointer_focused = services::game::menu_input::accepts_panel_pointer(panel_open, panel_open && window && GetForegroundWindow() == window);
	const bool left_down = pointer_focused && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
	const bool right_down = pointer_focused && (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
	const bool accept_buttons = panel_pointer.accepts(pointer_focused, left_down || right_down);
	if (pointer_focused)
	{
		POINT mouse_pos{};
		if (GetCursorPos(&mouse_pos) && ScreenToClient(window, &mouse_pos))
		{
			ImGui::GetIO().AddMousePosEvent((float)mouse_pos.x, (float)mouse_pos.y);
		}
		ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, accept_buttons && left_down);
		ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, accept_buttons && right_down);
	}
	ImGui::NewFrame();
	platform::client_dispatcher::drain();


	// Update dynamic accent colors in style only when the accent color changes
	{
		static ImU32 last_style_accent = 0;
		ImColor accent = gui::themes_page::ui_accent();
		const ImU32 accent_u32 = static_cast<ImU32>(accent);
		if (accent_u32 != last_style_accent)
		{
			last_style_accent = accent_u32;
			auto& style = ImGui::GetStyle();
			const ImVec4 base = accent.Value;
			ImColor accent_hover(base.x + (1.0f - base.x) * 0.14f, base.y + (1.0f - base.y) * 0.14f,
				base.z + (1.0f - base.z) * 0.14f, 1.0f);
			ImColor accent_active(base.x * 0.84f, base.y * 0.84f, base.z * 0.84f, 1.0f);

			style.Colors[ImGuiCol_CheckMark]        = accent;
			style.Colors[ImGuiCol_SliderGrab]       = accent;
			style.Colors[ImGuiCol_SliderGrabActive] = accent_active;
			style.Colors[ImGuiCol_ButtonHovered]    = ImVec4(accent_hover.Value.x, accent_hover.Value.y, accent_hover.Value.z, 0.85f);
			style.Colors[ImGuiCol_ButtonActive]     = accent_active;
			style.Colors[ImGuiCol_HeaderHovered]    = ImVec4(accent_hover.Value.x, accent_hover.Value.y, accent_hover.Value.z, 0.40f);
			style.Colors[ImGuiCol_HeaderActive]     = ImVec4(accent.Value.x, accent.Value.y, accent.Value.z, 0.80f);
			style.Colors[ImGuiCol_TabHovered]       = ImVec4(accent_hover.Value.x, accent_hover.Value.y, accent_hover.Value.z, 0.80f);
			style.Colors[ImGuiCol_Header]           = ImVec4(base.x, base.y, base.z, 0.20f);
			style.Colors[ImGuiCol_TextSelectedBg]   = ImVec4(base.x, base.y, base.z, 0.30f);
			style.Colors[ImGuiCol_NavHighlight]     = accent;
			style.Colors[ImGuiCol_Border]           = ImVec4(base.x, base.y, base.z, 0.12f);
			style.Colors[ImGuiCol_FrameBgHovered]   = ImVec4(0.05f + base.x * 0.07f, 0.05f + base.y * 0.07f, 0.06f + base.z * 0.07f, 0.80f);
			style.Colors[ImGuiCol_FrameBgActive]    = ImVec4(0.05f + base.x * 0.12f, 0.05f + base.y * 0.12f, 0.06f + base.z * 0.12f, 0.88f);
			style.Colors[ImGuiCol_Button]           = ImVec4(0.04f + base.x * 0.06f, 0.04f + base.y * 0.06f, 0.05f + base.z * 0.06f, 0.72f);
			style.Colors[ImGuiCol_SeparatorHovered] = accent_hover;
			style.Colors[ImGuiCol_SeparatorActive]  = accent_active;
			style.Colors[ImGuiCol_ScrollbarGrab]    = ImVec4(0.72f, 0.74f, 0.80f, 0.18f);
			style.Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(base.x, base.y, base.z, 0.55f);
			style.Colors[ImGuiCol_ScrollbarGrabActive] = accent;
		}
	}

	// Runtime initialization controls readiness.
	// While initializing, show a compact Obsidian brand badge with live stage progress.
	if (gui::loader_visible)
	{
		const loader_ui::state loader_state = loader_ui::snapshot();
		if (loader_state.completed || loader_state.closing)
			gui::loader_visible = false;
		else if (loader_state.failed)
		{
			gui::loader_visible = false;
			gui::should_unload = true;
		}
		else if (ImDrawList* dl = ImGui::GetForegroundDrawList())
		{
			const ImVec2 display = ImGui::GetIO().DisplaySize;
			if (display.x >= 320.f && display.y >= 160.f)
			{
				const float card_w = (std::min)(336.f, display.x - 32.f);
				const float card_h = 84.f;
				const ImVec2 pmin(std::floor((display.x - card_w) * 0.5f), std::floor((display.y - card_h) * 0.5f));
				const ImVec2 pmax(pmin.x + card_w, pmin.y + card_h);
				const ImU32 acc = gui::themes_page::ui_accent();
				const ImVec4 acc_v = ImGui::ColorConvertU32ToFloat4(acc);
				const ImU32 acc_hi = ImGui::ColorConvertFloat4ToU32(ImVec4(
					acc_v.x + (1.0f - acc_v.x) * 0.24f,
					acc_v.y + (1.0f - acc_v.y) * 0.24f,
					acc_v.z + (1.0f - acc_v.z) * 0.24f, 1.0f));

				dl->AddRectFilled(ImVec2(pmin.x - 2.f, pmin.y + 4.f), ImVec2(pmax.x + 2.f, pmax.y + 8.f), IM_COL32(0, 0, 0, 108), 12.f);
				dl->AddRectFilled(pmin, pmax, IM_COL32(8, 8, 11, 246), 10.f);
				dl->AddRect(pmin, pmax, IM_COL32(255, 255, 255, 24), 10.f, 0, 1.0f);

				gui::brand_mark::draw_badge(dl, ImVec2(pmin.x + 32.f, pmin.y + 38.f), 17.f, acc, acc_hi);

				ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
				ImFont* regular = gui::ui_font ? gui::ui_font : bold;
				const ImVec4 clip(pmin.x + 58.f, pmin.y + 12.f, pmax.x - 14.f, pmax.y - 16.f);
				dl->AddText(bold, 15.f, ImVec2(pmin.x + 60.f, pmin.y + 18.f), IM_COL32(244, 244, 248, 255), "ONESTEP", nullptr, 0.f, &clip);
				dl->AddText(regular, 14.f, ImVec2(pmin.x + 60.f, pmin.y + 38.f), IM_COL32(181, 183, 198, 255),
					loader_state.detail.empty() ? "Initializing..." : loader_state.detail.c_str(), nullptr, 0.f, &clip);

			}
		}
	}

	if (!gui::draw)
	{
		if (gui::hud_layout_editor_active) gui::hud_editor::close();
		gui::hud_editor_active = false;
		gui::hud_layout_editor_active = false;
	}

	// Render HUD and ArrayList overlays
	gui::hud_editor::restore_saved_layout();
	gui::hud_editor_active = gui::draw && gui::hud_layout_editor_active;
	services::game::render_frame_cache::begin_frame();
	const bool profile_active = gui::ui_state::get_preferences().show_profiler && !gui::loader_visible && !gui::draw;
	static std::unordered_map<const modules::module*, double> s_profiler_ema_us;
	static double s_profiler_total_ema_ms = 0.0;
	if (!profile_active && !s_profiler_ema_us.empty())
	{
		s_profiler_ema_us.clear();
		s_profiler_total_ema_ms = 0.0;
	}
	if (!gui::loader_visible)
	{
        if (!gui::draw && !gui::hud_editor_active) {
            const auto& viewport = *ImGui::GetMainViewport();
            const auto& layout = gui::ui_state::get_preferences().hud_layout;
            for (int index : {gui::ui_state::performance, gui::ui_state::coordinates}) {
                if (!layout[index].visible) continue;
                ImVec2 position, size;
                gui::hud_editor::draw_stat(index, ImGui::GetBackgroundDrawList(), viewport.Size,
                    viewport.Pos, position, size);
            }
        }
		double frame_overlay_us = 0.0;
		for (modules::module* module : modules::get_modules())
		{
			if (module->enabled)
			{
				module->render_cleanup_pending = module->render_when_disabled();
				if (profile_active)
				{
					const auto t0 = std::chrono::steady_clock::now();
					module->render_overlay();
					const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
					frame_overlay_us += us;
					double& ema = s_profiler_ema_us[module];
					ema = ema <= 0.0 ? us : (ema * 0.88 + us * 0.12);
				}
				else
				{
					module->render_overlay();
				}
			}
			else if (module->render_cleanup_pending || module->has_pending_render_cleanup())
			{
				module->render_cleanup_pending = false;
				module->render_overlay();
			}
			else if (profile_active)
			{
				s_profiler_ema_us.erase(module);
			}
		}
		if (profile_active)
		{
			const double frame_ms = frame_overlay_us / 1000.0;
			s_profiler_total_ema_ms = s_profiler_total_ema_ms <= 0.0 ? frame_ms : (s_profiler_total_ema_ms * 0.88 + frame_ms * 0.12);
			ImDrawList* dl = ImGui::GetForegroundDrawList();
			const ImVec2 display = ImGui::GetIO().DisplaySize;
			if (dl && display.x > 260.f && display.y > 180.f)
			{
				std::vector<std::pair<const char*, double>> ranked;
				ranked.reserve(s_profiler_ema_us.size());
				for (const auto& [mod, us] : s_profiler_ema_us)
					if (mod && mod->get_name()) ranked.emplace_back(mod->get_name(), us);
				std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
				if (ranked.size() > 5) ranked.resize(5);

				const float card_w = 236.f;
				const float row_h = 20.f;
				const float card_h = 34.f + static_cast<float>(std::max<std::size_t>(1, ranked.size())) * row_h + 10.f;
				const ImVec2 pmin(12.f, std::floor(display.y - card_h - 12.f));
				const ImVec2 pmax(pmin.x + card_w, pmin.y + card_h);
				const ImVec4 accent = gui::themes_page::ui_accent().Value;
				gui::surface_style::hud::draw_glass_panel(dl, pmin, pmax, 8.f, 0.90f, accent);

				ImFont* bold = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
				ImFont* regular = gui::ui_font ? gui::ui_font : bold;
				char hdr[64]{};
				std::snprintf(hdr, sizeof(hdr), "Profiler   %.2f ms", s_profiler_total_ema_ms);
				dl->AddText(bold, 14.f, ImVec2(pmin.x + 10.f, pmin.y + 9.f), gui::surface_style::hud::text_primary, hdr);
				char fps[24]{};
				std::snprintf(fps, sizeof(fps), "%.0f FPS", std::clamp(ImGui::GetIO().Framerate, 0.f, 9999.f));
				const ImVec2 fsz = regular->CalcTextSizeA(13.f, FLT_MAX, 0.f, fps);
				dl->AddText(regular, 13.f, ImVec2(pmax.x - 10.f - fsz.x, pmin.y + 10.f), gui::surface_style::hud::text_secondary, fps);
				dl->AddLine(ImVec2(pmin.x + 10.f, pmin.y + 28.f), ImVec2(pmax.x - 10.f, pmin.y + 28.f), IM_COL32(255, 255, 255, 18), 1.f);

				float ry = pmin.y + 33.f;
				if (ranked.empty())
				{
					dl->AddText(regular, 13.f, ImVec2(pmin.x + 10.f, ry), gui::surface_style::hud::text_muted, "No active modules");
				}
				else
				{
					const double max_us = std::max(50.0, ranked.front().second);
					for (const auto& [name, us] : ranked)
					{
						const float frac = static_cast<float>(std::clamp(us / max_us, 0.04, 1.0));
						dl->AddRectFilled(ImVec2(pmin.x + 10.f, ry + 1.f),
							ImVec2(pmin.x + 10.f + (card_w - 20.f) * frac, ry + row_h - 3.f),
							ImGui::ColorConvertFloat4ToU32(ImVec4(accent.x, accent.y, accent.z, 0.16f)), 3.f);
						char us_buf[24]{};
						std::snprintf(us_buf, sizeof(us_buf), "%.0f us", us);
						const ImVec2 usz = bold->CalcTextSizeA(13.f, FLT_MAX, 0.f, us_buf);
						const ImVec4 name_clip(pmin.x, ry, pmax.x - 22.f - usz.x, ry + row_h);
						dl->AddText(regular, 13.f, ImVec2(pmin.x + 14.f, ry + 1.f), gui::surface_style::hud::text_primary, name, nullptr, 0.f, &name_clip);
						dl->AddText(bold, 13.f, ImVec2(pmax.x - 12.f - usz.x, ry + 1.5f),
							us > 400.0 ? IM_COL32(255, 152, 92, 255) : gui::surface_style::hud::text_secondary, us_buf);
						ry += row_h;
					}
				}
			}
		}
	}
	else
	{
		if (auto* aura = dynamic_cast<modules::crystal_aura*>(modules::find_module_by_id("crystal_aura")))
			aura->cancel_on_client_thread();
		if (auto* anchor = dynamic_cast<modules::anchor_macro*>(modules::find_module_by_id("anchor_macro")))
			anchor->cancel_on_client_thread();
		if (auto* safe = dynamic_cast<modules::safe_anchor*>(modules::find_module_by_id("safe_anchor")))
			safe->cancel_on_client_thread();
        if (auto* totem = dynamic_cast<modules::auto_totem*>(modules::find_module_by_id("auto_totem")))
            totem->cancel_on_client_thread();
		if (auto* jump = dynamic_cast<modules::jump_reset*>(modules::find_module_by_id("jump_reset")))
			jump->cancel_on_client_thread();
		if (auto* walk = dynamic_cast<modules::inv_walk*>(modules::find_module_by_id("inv_walk")))
			walk->cancel_on_client_thread();
        if (auto* crystal = dynamic_cast<modules::hit_crystal*>(modules::find_module_by_id("hit_crystal")))
            crystal->cancel_on_client_thread();
        if (auto* trigger = dynamic_cast<modules::triggerbot*>(modules::find_module_by_id("triggerbot")))
            trigger->cancel_on_client_thread();
	}

	if (gui::draw && !gui::loader_visible)
	{
		const ImGuiViewport* reference_viewport = ImGui::GetMainViewport();

		gui::grim::page_callbacks callbacks{};
		callbacks.friends = []() { friends::render_manager(true); };
		callbacks.configs = []() { gui::config_page::render(true); };
        ImTextureID blurred_scene = nullptr;
        if (!gui::hud_layout_editor_active && gui::ui_state::get_preferences().backdrop_blur) {
            const auto& io = ImGui::GetIO();
            const GLuint texture = backdrop_blur.capture(static_cast<int>(io.DisplaySize.x * io.DisplayFramebufferScale.x),
                static_cast<int>(io.DisplaySize.y * io.DisplayFramebufferScale.y));
            blurred_scene = reinterpret_cast<ImTextureID>(static_cast<std::uintptr_t>(texture));
        }
        gui::grim::render(reference_viewport, callbacks, blurred_scene);


	}
	gui::render_notifications();
	// Escape can close the panel inside the UI render. Restore capture on
	// that same frame and neutralize any input written by earlier callbacks.
	if (gui::draw != panel_was_open)
		sync_panel_input();
	ImGui::EndFrame();
	ImGui::Render();
	if (auto* data = ImGui::GetDrawData(); data && data->CmdListsCount > 0)
		ImGui_ImplOpenGL3_RenderDrawData(data);

	if (last_context)
	{
		wglMakeCurrent(device, last_context);
	}
	else if (original_context)
	{
		wglMakeCurrent(device, original_context);
	}
	return original_wglSwapBuffers(device);
}

bool gui::init()
{
	gui::ui_state::load_preferences();
	HMODULE opengl = GetModuleHandleA("opengl32.dll");
	if (!opengl)
	{
		loader_ui::fail("OpenGL runtime was not loaded");
		return false;
	}
	wglSwapBuffers = (wglSwapBuffers_t)GetProcAddress(opengl, "wglSwapBuffers");

	if (!wglSwapBuffers)
	{
		loader_ui::fail("wglSwapBuffers export was not found");
		return false;
	}

    struct hook_operations {
        bool initialize() { return MH_Initialize()==MH_OK; }
        bool create() { return MH_CreateHook(wglSwapBuffers,detour_wglSwapBuffers,reinterpret_cast<void**>(&original_wglSwapBuffers))==MH_OK; }
        bool enable() { return MH_EnableHook(wglSwapBuffers)==MH_OK; }
        void remove() { MH_RemoveHook(wglSwapBuffers); original_wglSwapBuffers=nullptr; }
        void uninitialize() { MH_Uninitialize(); }
    } operations;
    gui::hook_transaction transaction(operations);
    if (!transaction.initialize()) { loader_ui::fail("Native hook engine initialization failed"); return false; }
    if (!transaction.create()) { loader_ui::fail("OpenGL hook creation failed"); return false; }
    if (!transaction.enable()) { loader_ui::fail("OpenGL hook activation failed"); return false; }
    hook_engine_owned=swap_hook_owned=true;
    request_shutdown=false; shut_down=false;
    transaction.commit();
	return true;
}

ImTextureID gui::get_icon_texture(icon_asset asset)
{
	const size_t index = static_cast<size_t>(asset);
	if (index >= icon_textures.size())
		return nullptr;

	if (!icon_texture_attempted[index])
	{
		icon_texture_attempted[index] = true;
		std::vector<unsigned char> encoded_icon;
		if (read_resource_bytes(icon_resource(asset), encoded_icon))
			load_image_texture(encoded_icon.data(), encoded_icon.size(), icon_textures[index]);
	}

	return reinterpret_cast<ImTextureID>(static_cast<intptr_t>(icon_textures[index]));
}

void gui::shutdown()
{
	request_shutdown.store(true, std::memory_order_release);
    auto next_report=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    if (window) RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE);
    while (!shut_down.load(std::memory_order_acquire)) {
        if (std::chrono::steady_clock::now()>=next_report) {
            OutputDebugStringA("OneStep: unload pending; waiting for render context cleanup\n");
            if (window) RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE);
            next_report=std::chrono::steady_clock::now()+std::chrono::seconds(5);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

	// Give the detour epilogue time to return completely before MinHook data
	// and the DLL image can be released by the worker thread.
	std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (swap_hook_owned) { MH_RemoveHook(wglSwapBuffers); swap_hook_owned=false; }
    if (hook_engine_owned) { MH_Uninitialize(); hook_engine_owned=false; }
}

int gui::get_last_pressed_key()
{
	return last_pressed_key;
}

void gui::reset_last_pressed_key()
{
	last_pressed_key = 0;
}

HWND gui::get_window()
{
	return window;
}

ImColor gui::get_dynamic_color(int offset)
{
	if(themes_page::colors[themes_page::accent]!=themes_page::defaults[themes_page::accent])
        return ImColor(themes_page::colors[themes_page::accent]);
    static gui::theme::transition animation;
	const double time = ImGui::GetCurrentContext() ? ImGui::GetTime()
		: static_cast<double>(GetTickCount64()) / 1000.0;
	const auto& prefs = gui::ui_state::get_preferences();
	const auto color = animation.evaluate(active_theme, time, offset, prefs.reduce_motion,
		static_cast<double>(prefs.accent_speed));
	return ImColor(color.r, color.g, color.b, 1.0f);
}
