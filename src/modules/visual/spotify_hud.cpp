#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

#include <windows.h>
#include <gl/GL.h>
#include <imgui/imgui.h>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#ifndef GL_LINEAR_MIPMAP_LINEAR
#define GL_LINEAR_MIPMAP_LINEAR 0x2703
#endif

#include "spotify_hud.hpp"
#include "spotify_palette.hpp"
#include "visual_effects_logic.hpp"
#include "../../ui/settings_renderer.hpp"
#include "spotify_source.hpp"
#include "../ui_redirect.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/ui_state.hpp"

namespace
{
    // Owned exclusively by the render thread, including disable/unload cleanup.
    GLuint artwork_texture = 0;
    std::uint64_t artwork_texture_revision = static_cast<std::uint64_t>(-1);
    modules::spotify_palette::animator track_palette_animator{};
    void release_artwork_texture()
    {
        if (artwork_texture) glDeleteTextures(1, &artwork_texture);
        artwork_texture = 0;
        artwork_texture_revision = static_cast<std::uint64_t>(-1);
    }

    ImU32 to_u32(const modules::spotify_palette::rgb& color, float alpha = 1.0f)
    {
        return ImGui::ColorConvertFloat4ToU32(ImVec4(
            std::clamp(color.r, 0.0f, 1.0f),
            std::clamp(color.g, 0.0f, 1.0f),
            std::clamp(color.b, 0.0f, 1.0f),
            std::clamp(alpha, 0.0f, 1.0f)));
    }

	constexpr ImU32 color_title = IM_COL32(252, 253, 255, 255);
	constexpr ImU32 color_artist = IM_COL32(182, 188, 202, 240);
	constexpr ImU32 color_status = IM_COL32(142, 148, 164, 215);
	constexpr ImU32 color_time = IM_COL32(156, 162, 176, 220);
	constexpr ImU32 color_next_lyric = IM_COL32(166, 172, 188, 148);

	float effective_scale(float display_w)
	{
		const float base = modules::spotify_hud::fixed_scale;
		if (display_w > 0.0f && display_w < 960.0f)
			return std::clamp(base * (display_w / 960.0f), 0.72f, base);
		return base;
	}

	struct card_layout
	{
		float width;
		float height;
		float radius;
		float pad;
		float art_size;
		float art_radius;
		float text_left;
		float text_right;
		float title_y;
		float artist_y;
		float status_y;
		float bar_y;
		float bar_height;
		float time_y;
		float text_block_h;
		float header_content_h;
		float divider_y;
		float lyric_pill_y;
		float lyric_pill_h;
		float lyric_next_y;
		float brand_radius;
		float title_font;
		float artist_font;
		float status_font;
		float time_font;
		float lyric_font;
		float next_lyric_font;
	};

	card_layout compute_layout(float size_scale, bool show_artwork, bool show_progress, bool show_lyrics)
	{
		card_layout l{};
		size_scale = std::clamp(size_scale, 0.72f, modules::spotify_hud::fixed_scale);
		l.width = std::round(320.0f * size_scale);
		l.pad = std::round(12.0f * size_scale);
		l.radius = std::round(13.5f * size_scale);

		// Non-linear typography scaling curve so fonts stay crisp at every viewport size.
		const float font_scale = 0.35f + 0.65f * size_scale;
		l.title_font = std::round(14.5f * font_scale);
		l.artist_font = std::round(11.4f * font_scale);
		l.status_font = std::round(9.8f * font_scale);
		l.time_font = std::round(9.6f * font_scale);
		l.lyric_font = std::round(12.0f * font_scale);
		l.next_lyric_font = std::round(10.0f * font_scale);

		l.art_size = show_artwork ? std::round(55.0f * size_scale) : 0.0f;
		l.art_radius = std::round(7.5f * size_scale);

		l.text_left = show_artwork
			? std::round(l.pad + l.art_size + 11.5f * size_scale)
			: l.pad;
		l.text_right = l.width - l.pad;

		// Header text stack: bold white title, artist, then "Playing on Spotify".
		float cur_y = l.pad + std::round(2.5f * size_scale);
		l.title_y = cur_y;
		cur_y += l.title_font + std::round(4.5f * size_scale);

		l.artist_y = cur_y;
		cur_y += l.artist_font + std::round(6.5f * size_scale);

		l.status_y = cur_y;
		cur_y += l.status_font;
		l.text_block_h = cur_y - l.pad;
		l.header_content_h = (std::max)(l.art_size, l.text_block_h);

		l.brand_radius = std::round((std::max)(9.5f, 11.2f * size_scale));

		float section_bottom = l.pad + l.header_content_h;
		if (show_progress)
		{
			l.bar_y = section_bottom + std::round(11.0f * size_scale);
			l.bar_height = (std::max)(3.0f, 3.6f * size_scale);
			l.time_y = l.bar_y + std::round(8.0f * size_scale);
			section_bottom = l.time_y + l.time_font + std::round(8.5f * size_scale);
		}
		else
		{
			l.bar_y = section_bottom;
			l.bar_height = 0.0f;
			l.time_y = section_bottom;
			section_bottom += std::round(10.0f * size_scale);
		}

		if (show_lyrics)
		{
			l.divider_y = section_bottom;
			l.lyric_pill_y = l.divider_y + std::round(9.0f * size_scale);
			l.lyric_pill_h = l.lyric_font + std::round(9.5f * size_scale);
			l.lyric_next_y = l.lyric_pill_y + l.lyric_pill_h + std::round(5.0f * size_scale);
			l.height = std::round(l.lyric_next_y + l.next_lyric_font + std::round(9.5f * size_scale));
		}
		else
		{
			l.divider_y = section_bottom;
			l.lyric_pill_y = section_bottom;
			l.lyric_pill_h = 0.0f;
			l.lyric_next_y = section_bottom;
			l.height = std::round(section_bottom + std::round(2.0f * size_scale));
		}

		return l;
	}

	float hash_unit(std::string_view value)
	{
		std::uint32_t hash = 2166136261u;
		for (const unsigned char character : value)
		{
			hash ^= character;
			hash *= 16777619u;
		}
		return static_cast<float>(hash & 0xFFFFu) / 65535.0f;
	}

	std::string format_clock(double seconds)
	{
		const bool negative = seconds < 0.0;
		const long long total = std::llround(negative ? -seconds : seconds);
		const long long hours = static_cast<long long>(total / 3600.0);
		const long long minutes = static_cast<long long>((total % 3600) / 60);
		const long long remainder = static_cast<long long>(total % 60);

		char buffer[32]{};
		if (hours > 0)
			sprintf_s(buffer, "%lld:%02lld:%02lld", hours, minutes, remainder);
		else
			sprintf_s(buffer, "%lld:%02lld", minutes, remainder);

		return (negative ? std::string("-") : std::string()) + buffer;
	}

	std::string fit_text(const ImFont* font, float font_size, std::string_view text, float max_width)
	{
		if (!font || max_width <= 0.0f || text.empty()) return {};
		if (font->CalcTextSizeA(font_size, FLT_MAX, 0.0f,
			text.data(), text.data() + text.size()).x <= max_width)
			return std::string(text);

		std::size_t keep = text.size();
		while (keep > 0)
		{
			keep -= keep > 3 ? 1 : keep;
			// Avoid slicing across multi-byte UTF-8 sequence
			while (keep > 0 && (static_cast<unsigned char>(text[keep]) & 0xC0) == 0x80)
			{
				--keep;
			}
			std::string candidate(text.substr(0, keep));
			candidate.append("...");
			if (font->CalcTextSizeA(font_size, FLT_MAX, 0.0f,
				candidate.c_str(), candidate.c_str() + candidate.size()).x <= max_width)
				return candidate;
			if (keep == 0) break;
		}
		return {};
	}

	void draw_glass_panel(ImDrawList* draw, const ImVec2& minimum, const ImVec2& maximum,
		float radius, float opacity, const modules::spotify_palette::track_palette& palette, bool is_idle)
	{
		using modules::spotify_palette::mix_rgb;
		using modules::spotify_palette::rgb;
		const float width = (std::max)(1.0f, maximum.x - minimum.x);
		const float height = (std::max)(1.0f, maximum.y - minimum.y);
		const float clamped_op = std::clamp(opacity, 0.20f, 1.0f);

		// 1. Soft grounded drop shadow
		draw->AddRectFilled(
			ImVec2(minimum.x, minimum.y + 2.5f),
			ImVec2(maximum.x, maximum.y + 5.0f),
			IM_COL32(0, 0, 0, static_cast<int>(76.0f * clamped_op)), radius + 1.5f);

		// 2. Translucent frosted charcoal body with subtle diffuse album-tinted gradient
		const int glass_alpha = std::clamp(static_cast<int>(88.0f + 132.0f * clamped_op), 72, 232);
		const int first_body_vtx = draw->VtxBuffer.Size;
		draw->AddRectFilled(minimum, maximum, IM_COL32(255, 255, 255, glass_alpha), radius);

		const rgb charcoal_top{ 0.132f, 0.136f, 0.156f };
		const rgb charcoal_bottom{ 0.088f, 0.092f, 0.106f };
		const rgb surface_top = mix_rgb(charcoal_top, palette.surface_top, is_idle ? 0.18f : 0.32f);
		const rgb surface_bottom = mix_rgb(charcoal_bottom, palette.surface_bottom, is_idle ? 0.14f : 0.26f);
		const rgb diffuse_tint = mix_rgb(palette.glow_tint, palette.accent, 0.24f);
		const float wash_strength = is_idle ? 0.10f : 0.22f;

		for (int vertex = first_body_vtx; vertex < draw->VtxBuffer.Size; ++vertex)
		{
			ImDrawVert& v = draw->VtxBuffer[vertex];
			const float tx = std::clamp((v.pos.x - minimum.x) / width, 0.0f, 1.0f);
			const float ty = std::clamp((v.pos.y - minimum.y) / height, 0.0f, 1.0f);
			auto shaded = mix_rgb(surface_top, surface_bottom, ty * 0.80f + tx * 0.20f);
			// Diffuse album-colored wash radiating softly from the cover quadrant
			const float left_glow = std::pow(1.0f - tx, 1.65f) * (1.0f - ty * 0.42f);
			const float ambient_mid = (1.0f - std::fabs(tx - 0.35f) * 1.1f) * (1.0f - ty * 0.55f);
			const float wash = std::clamp(left_glow * 0.78f + (std::max)(0.0f, ambient_mid) * 0.22f, 0.0f, 1.0f);
			shaded = mix_rgb(shaded, diffuse_tint, wash * wash_strength);
			// Subtle frosted top sheen
			const float frost = std::pow(1.0f - ty, 2.6f) * 0.045f;
			shaded = mix_rgb(shaded, { 0.94f, 0.96f, 1.0f }, frost);
			const ImU32 rgb_u32 = to_u32(shaded, 1.0f);
			v.col = (v.col & IM_COL32_A_MASK) | (rgb_u32 & ~IM_COL32_A_MASK);
		}

		// 3. Thin pale rim around the rounded card
		const int first_border_vtx = draw->VtxBuffer.Size;
		draw->AddRect(minimum, maximum, IM_COL32(255, 255, 255, 255), radius, 0, 1.15f);
		const rgb pale_rim = mix_rgb(palette.rim, { 0.93f, 0.95f, 0.99f }, 0.68f);
		for (int vertex = first_border_vtx; vertex < draw->VtxBuffer.Size; ++vertex)
		{
			ImDrawVert& v = draw->VtxBuffer[vertex];
			const float ty = std::clamp((v.pos.y - minimum.y) / height, 0.0f, 1.0f);
			const float rim_alpha = (0.28f - 0.07f * ty) * (0.55f + 0.45f * clamped_op);
			v.col = to_u32(pale_rim, rim_alpha);
		}
	}

	void draw_progress_bar(ImDrawList* draw, float left, float right, float center_y,
		float progress, float bar_height, float size_scale, const modules::spotify_palette::track_palette& palette)
	{
		using modules::spotify_palette::mix_rgb;
		const float width = right - left;
		if (!draw || width <= 8.0f) return;
		progress = std::clamp(progress, 0.0f, 1.0f);
		const float fill_x = left + width * progress;
		const float half_height = (std::max)(1.4f, bar_height * 0.5f);

		// Translucent slate track across full card width
		draw->AddRectFilled(
			ImVec2(left, center_y - half_height),
			ImVec2(right, center_y + half_height),
			IM_COL32(255, 255, 255, 46),
			half_height);

		if (fill_x > left + 0.5f)
		{
			const auto fill_left = mix_rgb(palette.accent, palette.accent_bright, 0.14f);
			const auto fill_right = mix_rgb(palette.accent, palette.accent_bright, 0.48f);
			const int first_fill_vtx = draw->VtxBuffer.Size;
			draw->AddRectFilled(
				ImVec2(left, center_y - half_height),
				ImVec2(fill_x, center_y + half_height),
				to_u32(fill_left, 1.0f),
				half_height);
			const float fill_span = (std::max)(1.0f, fill_x - left);
			for (int vtx = first_fill_vtx; vtx < draw->VtxBuffer.Size; ++vtx)
			{
				auto& v = draw->VtxBuffer[vtx];
				const float tx = std::clamp((v.pos.x - left) / fill_span, 0.0f, 1.0f);
				const ImU32 grad = to_u32(mix_rgb(fill_left, fill_right, tx), 1.0f);
				v.col = (v.col & IM_COL32_A_MASK) | (grad & ~IM_COL32_A_MASK);
			}
		}

		// Crisp white circular thumb with soft ambient halo
		const ImVec2 marker(fill_x, center_y);
		draw->AddCircleFilled(marker, 6.2f * size_scale, to_u32(palette.accent_bright, 0.22f), 20);
		draw->AddCircleFilled(marker, 3.8f * size_scale, IM_COL32(255, 255, 255, 255), 20);
	}

	void draw_visualizer(ImDrawList* draw, float right_edge, float center_y,
		const modules::spotify::now_playing& info, float size_scale,
		const modules::spotify_palette::track_palette& palette, float& out_left_edge)
	{
		using modules::spotify_palette::mix_rgb;
		constexpr int bar_count = 9;
		const float bar_w = (std::max)(2.0f, 2.5f * size_scale);
		const float bar_gap = (std::max)(1.8f, 2.2f * size_scale);
		const float total_w = bar_count * bar_w + (bar_count - 1) * bar_gap;
		const float left = std::round(right_edge - total_w);
		out_left_edge = left;
		if (!draw) return;

		const bool reduce_motion = gui::ui_state::get_preferences().reduce_motion;
		// Continuous ImGui clock independent of SMTC snapshot frequency so waves never freeze.
		const double now = ImGui::GetTime();
		static double last_time = -1.0;
		static float play_energy = 0.0f;
		static bool energy_initialized = false;
		if (!energy_initialized || now < last_time)
		{
			play_energy = info.playing ? 1.0f : 0.0f;
			energy_initialized = true;
			last_time = now;
		}
		else if (now > last_time)
		{
			const double elapsed = (std::min)(now - last_time, 0.10);
			last_time = now;
			const float target = info.playing ? 1.0f : 0.0f;
			if (reduce_motion)
			{
				play_energy = target;
			}
			else
			{
				// Graceful settle on pause, responsive lift on resume.
				const double speed = info.playing ? 9.5 : 5.2;
				play_energy += (target - play_energy) * visual_effects_logic::response(elapsed, speed);
				if (std::fabs(target - play_energy) < 0.002f)
					play_energy = target;
			}
		}

		// Bell-shaped 9-bar profile matching the reference silhouette with rich independent motion.
		static constexpr std::array<float, bar_count> bell_envelope{{
			0.34f, 0.48f, 0.66f, 0.84f, 1.00f, 0.83f, 0.65f, 0.47f, 0.34f
		}};
		static constexpr std::array<float, bar_count> freq_primary{{
			4.8f, 6.3f, 5.4f, 7.4f, 6.7f, 7.9f, 5.9f, 6.6f, 5.1f
		}};
		static constexpr std::array<float, bar_count> freq_secondary{{
			10.1f, 12.6f, 11.2f, 14.4f, 11.9f, 14.9f, 10.6f, 13.1f, 9.5f
		}};
		static constexpr std::array<float, bar_count> phase_offset{{
			0.25f, 1.55f, 2.95f, 0.85f, 3.75f, 2.15f, 4.85f, 1.15f, 5.45f
		}};
		static constexpr std::array<float, bar_count> static_profile{{
			0.42f, 0.56f, 0.64f, 0.82f, 1.00f, 0.78f, 0.62f, 0.52f, 0.40f
		}};

		const double seed = static_cast<double>(hash_unit(info.title + "\n" + info.artist)) * 6.283185307179586;
		const double beat_wave = 0.5 + 0.5 * std::sin(now * 3.25 + seed);
		const float beat_boost = static_cast<float>(0.74 + 0.26 * (beat_wave * beat_wave));

		const float resting_half = (std::max)(1.4f, 1.55f * size_scale);
		const float min_active_half = (std::max)(2.0f, 2.15f * size_scale);
		const float max_active_half = (std::max)(7.5f, 9.4f * size_scale);

		for (int i = 0; i < bar_count; ++i)
		{
			float half = resting_half;
			if (reduce_motion)
			{
				half = info.playing
					? (min_active_half + (max_active_half - min_active_half) * static_profile[i] * 0.76f)
					: resting_half;
			}
			else
			{
				const double p_off = static_cast<double>(phase_offset[i]);
				const double w1 = 0.5 + 0.5 * std::sin(now * static_cast<double>(freq_primary[i]) + p_off + seed);
				const double w2 = 0.5 + 0.5 * std::sin(now * static_cast<double>(freq_secondary[i]) - p_off * 1.27 + seed * 1.63);
				const double w3 = 0.5 + 0.5 * std::cos(now * (2.3 + static_cast<double>(i) * 0.37) + seed * 0.55);
				const float combined = static_cast<float>(0.52 * w1 + 0.30 * w2 + 0.18 * w3);
				const float shaped = 0.16f + 0.84f * std::pow(combined, 1.22f);
				const float active_half = min_active_half +
					(max_active_half - min_active_half) * bell_envelope[i] * shaped * beat_boost;
				half = resting_half + (active_half - resting_half) * play_energy;
			}

			const float bx = left + static_cast<float>(i) * (bar_w + bar_gap);
			const float center_weight = 1.0f - std::fabs(static_cast<float>(i) - 4.0f) * 0.22f;
			const auto bar_rgb = mix_rgb(palette.accent, palette.accent_bright, 0.22f + 0.40f * center_weight);
			const float bar_alpha = 0.45f + 0.55f * play_energy;
			const float glow_alpha = (0.08f + 0.12f * center_weight) * play_energy;

			if (glow_alpha > 0.01f)
			{
				const float pad_g = 1.1f * size_scale;
				draw->AddRectFilled(
					ImVec2(bx - pad_g, center_y - half - pad_g),
					ImVec2(bx + bar_w + pad_g, center_y + half + pad_g),
					to_u32(palette.accent, glow_alpha), bar_w);
			}
			draw->AddRectFilled(
				ImVec2(bx, center_y - half),
				ImVec2(bx + bar_w, center_y + half),
				to_u32(bar_rgb, bar_alpha), bar_w * 0.5f);
		}
	}

	void draw_music_note_glyph(ImDrawList* draw, const ImVec2& pos, float size, ImU32 color)
	{
		if (!draw || size < 4.0f) return;
		const float r = size * 0.19f;
		const ImVec2 head(pos.x + r * 1.4f, pos.y + size * 0.78f);
		draw->AddCircleFilled(head, r, color, 10);
		const float stem_x = head.x + r * 0.72f;
		const float stem_top = pos.y + size * 0.14f;
		draw->AddLine(ImVec2(stem_x, head.y), ImVec2(stem_x, stem_top), color, (std::max)(1.1f, size * 0.11f));
		draw->AddLine(ImVec2(stem_x, stem_top), ImVec2(stem_x + size * 0.34f, stem_top + size * 0.16f),
			color, (std::max)(1.2f, size * 0.13f));
	}

	void draw_spotify_logo(ImDrawList* draw, const ImVec2& center, float mark_radius)
	{
		if (!draw) return;
		const ImVec2 minimum(std::round(center.x - mark_radius), std::round(center.y - mark_radius));
		const float diameter = std::round(mark_radius * 2.f);
        // Use the supplied PNG with its original alpha and colors. No vector
        // approximation, black backing disc or generated cutout fill.
        if (const auto texture = gui::get_icon_texture(gui::icon_asset::spotify))
            draw->AddImage(texture, minimum, ImVec2(minimum.x + diameter, minimum.y + diameter));
	}

	void draw_card(ImDrawList* draw, float x, float y, float size_scale,
		float background_opacity, bool show_artwork, bool show_progress,
		bool show_visualizer, bool show_brand, bool show_lyrics,
		const modules::spotify::now_playing& info, bool is_idle)
	{
		if (!draw) return;
		size_scale = std::clamp(size_scale, 0.72f, modules::spotify_hud::fixed_scale);
        if (is_idle || !show_artwork) release_artwork_texture();

		const ImFont* regular_font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
		const ImFont* bold_font = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
		const ImFont* small_font = gui::arraylist_font ? gui::arraylist_font : regular_font;
		if (!regular_font || !bold_font || !small_font) return;

		const bool reduce_motion_pref = gui::ui_state::get_preferences().reduce_motion;
		const unsigned char* art_pixels = (!is_idle && !info.artwork.empty() &&
			info.artwork_width > 0 && info.artwork_height > 0 &&
			info.artwork.size() >= static_cast<std::size_t>(info.artwork_width) * static_cast<std::size_t>(info.artwork_height) * 4u)
			? info.artwork.data() : nullptr;
		const auto& palette = track_palette_animator.update(
			ImGui::GetFrameCount(), ImGui::GetIO().DeltaTime, reduce_motion_pref, is_idle,
			info.title, info.artist, info.album,
			art_pixels, info.artwork_width, info.artwork_height, info.artwork_revision);

		if (is_idle)
		{
			// Compact frosted charcoal idle card matching the main Spotify card aesthetic
			const float idle_w = std::round(210.0f * size_scale);
			const float idle_h = std::round(46.0f * size_scale);
			const ImVec2 cmin(std::round(x), std::round(y));
			const ImVec2 cmax(std::round(x + idle_w), std::round(y + idle_h));
			const float radius = std::round((std::max)(9.0f, 12.0f * size_scale));
			draw_glass_panel(draw, cmin, cmax, radius, background_opacity, palette, true);

			const float logo_r = std::round((std::max)(9.0f, 11.5f * size_scale));
			const ImVec2 logo_center(std::round(cmin.x + (std::max)(18.0f, 23.0f * size_scale)), std::round(cmin.y + idle_h * 0.5f));
			if (show_brand) draw_spotify_logo(draw, logo_center, logo_r);

			const float t_x = std::round(cmin.x + (show_brand
				? (std::max)(36.0f, 44.0f * size_scale) : (std::max)(12.0f, 14.0f * size_scale)));
			const float font_scale = 0.35f + 0.65f * size_scale;
			const float title_sz = std::round((std::max)(11.5f, 13.5f * font_scale));
			const float sub_sz = std::round((std::max)(9.5f, 10.5f * font_scale));
			draw->AddText(bold_font, title_sz, ImVec2(t_x, std::round(cmin.y + (idle_h * 0.5f - title_sz * 0.95f))),
				color_title, "Spotify");
			const std::string idle_text = fit_text(small_font, sub_sz,
				"No track playing", cmax.x - t_x - 12.0f);
			draw->AddText(small_font, sub_sz, ImVec2(t_x, std::round(cmin.y + (idle_h * 0.5f + 1.5f))),
				color_artist, idle_text.c_str());
			return;
		}

		const auto layout = compute_layout(size_scale, show_artwork, show_progress, show_lyrics);
		const ImVec2 card_min(std::round(x), std::round(y));
		const ImVec2 card_max(std::round(x + layout.width), std::round(y + layout.height));
		draw_glass_panel(draw, card_min, card_max, layout.radius, background_opacity, palette, false);

		// ---- Square album cover on the left -----------------------------------
		if (show_artwork)
		{
			const float art_top = std::round(card_min.y + layout.pad +
				((layout.header_content_h > layout.art_size) ? (layout.header_content_h - layout.art_size) * 0.5f : 0.0f));
			const ImVec2 art_min(std::round(card_min.x + layout.pad), art_top);
			const ImVec2 art_max(std::round(art_min.x + layout.art_size), std::round(art_top + layout.art_size));

			draw->AddRectFilled(
				ImVec2(art_min.x - 1.0f, art_min.y + 1.5f),
				ImVec2(art_max.x + 1.0f, art_max.y + (std::max)(2.0f, 3.0f * size_scale)),
				IM_COL32(0, 0, 0, 74), layout.art_radius + 1.0f);

			draw->AddRectFilled(art_min, art_max, to_u32(palette.surface_bottom, 1.0f), layout.art_radius);

			auto& texture = artwork_texture;
			auto& texture_revision = artwork_texture_revision;

			if (!info.artwork.empty() && info.artwork_width > 0 && info.artwork_height > 0)
			{
				if (texture_revision != info.artwork_revision)
				{
					if (!texture) glGenTextures(1, &texture);
					if (texture)
					{
                        GLint previous_texture=0, previous_alignment=0;
                        glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous_texture);
                        glGetIntegerv(GL_UNPACK_ALIGNMENT,&previous_alignment);
						glBindTexture(GL_TEXTURE_2D, texture);
						glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
						glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
						glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
						glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, info.artwork_width, info.artwork_height,
							0, GL_RGBA, GL_UNSIGNED_BYTE, info.artwork.data());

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
						glPixelStorei(GL_UNPACK_ALIGNMENT,previous_alignment);
						glBindTexture(GL_TEXTURE_2D,static_cast<GLuint>(previous_texture));
						texture_revision = info.artwork_revision;
					}
				}
			}
			else if (texture)
			{
                release_artwork_texture();
			}

			if (texture)
			{
				draw->AddImageRounded(reinterpret_cast<ImTextureID>(static_cast<intptr_t>(texture)),
					art_min, art_max, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
					IM_COL32(255, 255, 255, 255), layout.art_radius);
			}
			else
			{
				const ImVec2 art_center((art_min.x + art_max.x) * 0.5f, (art_min.y + art_max.y) * 0.5f);
				const float record_radius = layout.art_size * 0.30f;
				draw->AddCircleFilled(art_center, record_radius, IM_COL32(20, 22, 28, 255), 24);
				draw->AddCircle(art_center, record_radius * 0.76f, to_u32(palette.rim, 0.22f), 24, 1.0f);
				draw->AddCircle(art_center, record_radius * 0.50f, IM_COL32(255, 255, 255, 18), 20, 1.0f);
				draw->AddCircleFilled(art_center, record_radius * 0.24f, to_u32(palette.accent, 1.0f), 16);
				draw->AddCircleFilled(art_center, record_radius * 0.09f, IM_COL32(14, 15, 20, 255), 12);
			}
			draw->AddRect(art_min, art_max, IM_COL32(255, 255, 255, 34), layout.art_radius, 0, 1.0f);
		}

		// ---- Top-right Spotify icon + 9-bar equalizer directly below it -------
		const float right_edge = card_max.x - layout.pad;
		const float logo_left = show_brand ? (right_edge - layout.brand_radius * 2.0f) : right_edge;
		if (show_brand)
		{
			const ImVec2 brand_center(
				std::round(right_edge - layout.brand_radius),
				std::round(card_min.y + layout.pad + layout.brand_radius));
			draw_spotify_logo(draw, brand_center, layout.brand_radius);
		}

		float visualizer_left = right_edge;
		if (show_visualizer)
		{
			const float vis_center_y = std::round(card_min.y + layout.status_y + layout.status_font * 0.5f);
			draw_visualizer(draw, right_edge, vis_center_y, info, size_scale, palette, visualizer_left);
		}

		// ---- Title, Artist, and "Playing on Spotify" stack --------------------
		const float text_x = std::round(card_min.x + layout.text_left);
		const float title_right_limit = show_brand ? (logo_left - 10.0f * size_scale) : right_edge;
		const float title_max_w = (std::max)(24.0f, title_right_limit - text_x);
		const std::string title = fit_text(bold_font, layout.title_font, info.title, title_max_w);
		draw->AddText(bold_font, layout.title_font,
			ImVec2(text_x, std::round(card_min.y + layout.title_y)),
			color_title, title.c_str());

		if (!info.artist.empty())
		{
			const float artist_right_limit = show_brand ? (logo_left - 8.0f * size_scale) : right_edge;
			const float artist_max_w = (std::max)(24.0f, artist_right_limit - text_x);
			const std::string artist = fit_text(regular_font, layout.artist_font, info.artist, artist_max_w);
			draw->AddText(regular_font, layout.artist_font,
				ImVec2(text_x, std::round(card_min.y + layout.artist_y)),
				color_artist, artist.c_str());
		}

		const float status_right_limit = show_visualizer ? (visualizer_left - 10.0f * size_scale) : right_edge;
		const float status_max_w = (std::max)(24.0f, status_right_limit - text_x);
		const std::string status_label = fit_text(regular_font, layout.status_font,
			info.playing ? "Playing on Spotify" : "Paused on Spotify", status_max_w);
		draw->AddText(regular_font, layout.status_font,
			ImVec2(text_x, std::round(card_min.y + layout.status_y)),
			color_status, status_label.c_str());

		// ---- Full-width progress bar with white thumb + m:ss endpoints below --
		const bool reduce_motion = reduce_motion_pref;
		if (show_progress)
		{
			const double duration = info.duration;
			const double raw_progress = duration > 0.0
				? std::clamp(info.position / duration, 0.0, 1.0)
				: 0.0;

			static float visual_progress = 0.0f;
			static std::string active_track_key;
			static double active_duration = -1.0;
			static int progress_frame = -1;
			const std::string track_key = info.title + "\n" + info.artist;
			if (active_track_key != track_key || active_duration != duration)
			{
				active_track_key = track_key;
				active_duration = duration;
				visual_progress = static_cast<float>(raw_progress);
				progress_frame = ImGui::GetFrameCount();
			}
			else if (progress_frame != ImGui::GetFrameCount())
			{
				progress_frame = ImGui::GetFrameCount();
				const float target = static_cast<float>(raw_progress);
				const float dt = ImGui::GetIO().DeltaTime;
				if (reduce_motion || std::abs(target - visual_progress) > 0.15f)
				{
					visual_progress = target;
				}
				else if (!info.playing || target >= visual_progress || (visual_progress - target) > 0.02f)
				{
					visual_progress += (target - visual_progress) * visual_effects_logic::response(dt, 14.0);
				}
			}
			visual_progress = std::clamp(visual_progress, 0.0f, 1.0f);

			const float bar_left = std::round(card_min.x + layout.pad);
			const float bar_right = std::round(card_max.x - layout.pad);
			const float bar_center_y = std::round(card_min.y + layout.bar_y);
			draw_progress_bar(draw, bar_left, bar_right, bar_center_y,
				duration > 0.0 ? visual_progress : 0.0f, layout.bar_height, size_scale, palette);

			const std::string elapsed_text = format_clock((std::max)(0.0, info.position));
			const std::string total_text = duration > 0.0 ? format_clock(duration) : "--:--";
			const float total_width = small_font->CalcTextSizeA(layout.time_font, FLT_MAX, 0.0f, total_text.c_str()).x;
			const float times_y = std::round(card_min.y + layout.time_y);
			draw->AddText(small_font, layout.time_font, ImVec2(bar_left, times_y), color_time, elapsed_text.c_str());
			draw->AddText(small_font, layout.time_font, ImVec2(std::round(bar_right - total_width), times_y), color_time, total_text.c_str());
		}

		// ---- Thin divider + highlighted current lyric + dim next lyric --------
		if (show_lyrics)
		{
			const float divider_y = std::round(card_min.y + layout.divider_y);
			draw->AddLine(
				ImVec2(card_min.x + layout.pad, divider_y),
				ImVec2(card_max.x - layout.pad, divider_y),
				IM_COL32(255, 255, 255, 26), 1.0f);

			const int index = info.current_lyric();
			const bool has_line = index >= 0 && index < static_cast<int>(info.lyrics.size());
			const char* message = has_line ? info.lyrics[index].text.c_str()
				: (!info.lyrics_loaded ? "Searching lyrics..."
					: (!info.lyrics.empty() ? "Waiting for lyrics..."
						: "No lyrics available"));

			std::string next_line_text;
			if (has_line && index + 1 < static_cast<int>(info.lyrics.size()))
				next_line_text = info.lyrics[index + 1].text;
			else if (!has_line && !info.lyrics.empty())
				next_line_text = info.lyrics[0].text;

			const std::string lyric_track_key = info.title + "\n" + info.artist;
			const std::string identity = lyric_track_key + "\n" + std::to_string(index) + "\n" + message;
			static std::string last_lyric_track;
			static std::string last_identity;
			static std::string current_cached_text;
			static bool current_cached_has_line = false;
			static std::string outgoing_text;
			static bool outgoing_has_line = false;
			static double line_changed_at = -10.0;
			const double now = ImGui::GetTime();
			if (identity != last_identity)
			{
				if (lyric_track_key == last_lyric_track && !current_cached_text.empty())
				{
					outgoing_text = current_cached_text;
					outgoing_has_line = current_cached_has_line;
				}
				else
				{
					outgoing_text.clear();
					outgoing_has_line = false;
				}
				last_lyric_track = lyric_track_key;
				last_identity = identity;
				current_cached_text = message;
				current_cached_has_line = has_line;
				line_changed_at = now;
			}

			constexpr double transition_duration = 0.30;
			const float raw_t = reduce_motion
				? 1.0f
				: std::clamp(static_cast<float>((now - line_changed_at) / transition_duration), 0.0f, 1.0f);
			const float inv_t = 1.0f - raw_t;
			const float eased = 1.0f - inv_t * inv_t * inv_t;

			// Highlighted current lyric pill with short colored left accent stroke
			const ImVec2 pill_min(std::round(card_min.x + layout.pad), std::round(card_min.y + layout.lyric_pill_y));
			const ImVec2 pill_max(std::round(card_max.x - layout.pad), std::round(pill_min.y + layout.lyric_pill_h));
			const float pill_r = std::round(6.0f * size_scale);
			const float clamped_op = std::clamp(background_opacity, 0.20f, 1.0f);
			draw->AddRectFilled(pill_min, pill_max,
				to_u32(modules::spotify_palette::mix_rgb({ 0.14f, 0.14f, 0.16f }, palette.accent, 0.12f), 0.38f * clamped_op),
				pill_r);

			const float stroke_w = (std::max)(2.4f, 2.8f * size_scale);
			const float stroke_pad_y = (std::max)(2.5f, 3.0f * size_scale);
			const ImVec2 stroke_min(pill_min.x, pill_min.y + stroke_pad_y);
			const ImVec2 stroke_max(pill_min.x + stroke_w, pill_max.y - stroke_pad_y);
			const auto stroke_col = modules::spotify_palette::mix_rgb(palette.accent, palette.accent_bright, 0.24f);
			draw->AddRectFilled(stroke_min, stroke_max,
				to_u32(stroke_col, has_line ? 0.96f : 0.48f), stroke_w * 0.5f);

			const float text_left_x = std::round(pill_min.x + stroke_w + 8.0f * size_scale);
			const float text_max_w = (std::max)(24.0f, pill_max.x - text_left_x - 8.0f * size_scale);
			const float base_y = std::round(pill_min.y + (layout.lyric_pill_h - layout.lyric_font) * 0.5f);
			const float slide_dist = layout.lyric_font * 0.72f;

			const ImFont* line_font = has_line ? bold_font : regular_font;
			const std::string line = fit_text(line_font, layout.lyric_font, message, text_max_w);

			draw->PushClipRect(
				ImVec2(pill_min.x + stroke_w + 2.0f, pill_min.y + 1.0f),
				ImVec2(pill_max.x - 4.0f, pill_max.y - 1.0f), true);

			if (raw_t < 1.0f && !outgoing_text.empty())
			{
				const ImFont* out_font = outgoing_has_line ? bold_font : regular_font;
				const std::string out_fit = fit_text(out_font, layout.lyric_font, outgoing_text, text_max_w);
				const float out_y = base_y - eased * slide_dist;
				const float out_alpha = std::pow(1.0f - eased, 1.5f);
				if (out_alpha > 0.01f)
				{
					const ImU32 out_col = outgoing_has_line
						? IM_COL32(240, 244, 252, static_cast<int>(210.0f * out_alpha))
						: IM_COL32(174, 182, 198, static_cast<int>(165.0f * out_alpha));
					draw->AddText(out_font, layout.lyric_font, ImVec2(text_left_x, out_y), out_col, out_fit.c_str());
				}
			}

			const float in_y = base_y + (1.0f - eased) * slide_dist;
			const float in_alpha = 0.08f + 0.92f * eased;
			draw->AddText(line_font, layout.lyric_font, ImVec2(text_left_x, in_y),
				has_line ? IM_COL32(250, 251, 255, static_cast<int>(252.0f * in_alpha))
				         : IM_COL32(182, 190, 206, static_cast<int>(205.0f * in_alpha)),
				line.c_str());
			draw->PopClipRect();

			// Next lyric line dimmed beneath the active pill
			const float next_y = std::round(card_min.y + layout.lyric_next_y);
			if (!next_line_text.empty())
			{
				const std::string fitted_next = fit_text(regular_font, layout.next_lyric_font, next_line_text, text_max_w);
				draw->AddText(regular_font, layout.next_lyric_font, ImVec2(text_left_x, next_y),
					color_next_lyric, fitted_next.c_str());
			}
			else
			{
				draw_music_note_glyph(draw, ImVec2(text_left_x, next_y), layout.next_lyric_font, IM_COL32(150, 156, 172, 136));
			}
		}
	}
}

void modules::spotify_hud::run(::cache&)
{
    auto settings_snapshot = settings_.read();
	// Ensure background worker is active
	if (!spotify::source::instance().is_running())
	{
		applied_lyrics = settings_snapshot.show_lyrics && settings_snapshot.enable_lyrics;
		spotify::source::instance().start(applied_lyrics);
	}

	const bool wants_lyrics = settings_snapshot.show_lyrics && settings_snapshot.enable_lyrics;
	if (applied_lyrics != wants_lyrics)
	{
		applied_lyrics = wants_lyrics;
		spotify::source::instance().set_lyrics_enabled(applied_lyrics);
	}
}

void modules::spotify_hud::on_enable(::cache&)
{
    auto settings_snapshot = settings_.read();
	applied_lyrics = settings_snapshot.show_lyrics && settings_snapshot.enable_lyrics;
	spotify::source::instance().start(applied_lyrics);
}

void modules::spotify_hud::on_disable(::cache&)
{
	spotify::source::instance().stop();
}

void modules::spotify_hud::on_render_shutdown()
{
    release_artwork_texture();
    track_palette_animator.reset();
}

modules::spotify_hud::bounds modules::spotify_hud::get_bounds(float display_w, float display_h) const
{
    auto settings_snapshot = settings_.read();
	const float size_scale = effective_scale(display_w);
	const spotify::now_playing info = spotify::source::instance().snapshot();
	const bool is_idle_state = (!info.active || info.title.empty()) && !gui::draw;

	float width = 0.0f;
	float height = 0.0f;
	if (is_idle_state && settings_snapshot.show_when_idle)
	{
		width = std::round(210.0f * size_scale);
		height = std::round(46.0f * size_scale);
	}
	else
	{
		const auto layout = compute_layout(size_scale, settings_snapshot.show_artwork, settings_snapshot.show_progress, settings_snapshot.show_lyrics);
		width = layout.width;
		height = layout.height;
	}

	const float x = std::round(std::clamp(settings_snapshot.position_x, 4.0f, (std::max)(4.0f, display_w - width - 4.0f)));
	const float y = std::round(std::clamp(settings_snapshot.position_y, 4.0f, (std::max)(4.0f, display_h - height - 4.0f)));
	return { x, y, width, height };
}

void modules::spotify_hud::render_hud_preview(ImDrawList* draw, float x, float y)
{
    auto settings_snapshot = settings_.read();
	if (!draw) return;
	const float size_scale = effective_scale(ImGui::GetIO().DisplaySize.x);
	const spotify::now_playing info = spotify::source::instance().snapshot();
	if (info.active && !info.title.empty())
	{
		draw_card(draw, x, y, size_scale, settings_snapshot.background_opacity, settings_snapshot.show_artwork, settings_snapshot.show_progress,
			settings_snapshot.show_visualizer, settings_snapshot.show_brand, settings_snapshot.show_lyrics, info, false);
	}
	else
	{
		spotify::now_playing preview{};
		preview.active = true;
		preview.playing = true;
		preview.title = "Starboy";
		preview.artist = "The Weeknd, Daft Punk";
		preview.position = 74.0;
		preview.duration = 230.0;
		preview.lyrics_loaded = true;
		preview.lyrics = {
			{ 70.0, "I'm tryna put you in the worst mood, ah" },
			{ 74.0, "P1 cleaner than your church shoes, ah" },
			{ 78.0, "Milli point two just to hurt you, ah" }
		};
		draw_card(draw, x, y, size_scale, settings_snapshot.background_opacity, settings_snapshot.show_artwork, settings_snapshot.show_progress,
			settings_snapshot.show_visualizer, settings_snapshot.show_brand, settings_snapshot.show_lyrics, preview, false);
	}
}

void modules::spotify_hud::render_overlay()
{
	if (gui::hud_editor_active) return;
    if (!enabled) { release_artwork_texture(); return; }
    if (gui::draw) return;
    auto settings_snapshot = settings_.read();

	const ImVec2 display = ImGui::GetIO().DisplaySize;
	if (display.x < 40.0f || display.y < 40.0f) return;

	// The HUD editor draws its own preview separately.
	ImDrawList* draw = ImGui::GetForegroundDrawList();
	if (!draw) return;

	const spotify::now_playing info = spotify::source::instance().snapshot();
	const bool has_track = info.active && !info.title.empty();
    if (!has_track || !settings_snapshot.show_artwork) release_artwork_texture();
	const float size_scale = effective_scale(display.x);

	float width = 0.0f;
	float height = 0.0f;
	if (!has_track && settings_snapshot.show_when_idle)
	{
		width = std::round(210.0f * size_scale);
		height = std::round(46.0f * size_scale);
	}
	else
	{
		const auto layout = compute_layout(size_scale, settings_snapshot.show_artwork, settings_snapshot.show_progress, settings_snapshot.show_lyrics);
		width = layout.width;
		height = layout.height;
	}

	const float x = std::clamp(settings_snapshot.position_x, 4.0f, (std::max)(4.0f, display.x - width - 4.0f));
	const float y = std::clamp(settings_snapshot.position_y, 4.0f, (std::max)(4.0f, display.y - height - 4.0f));

	if (has_track)
	{
		draw_card(draw, x, y, size_scale, settings_snapshot.background_opacity, settings_snapshot.show_artwork, settings_snapshot.show_progress,
			settings_snapshot.show_visualizer, settings_snapshot.show_brand, settings_snapshot.show_lyrics, info, false);
	}
	else if (settings_snapshot.show_when_idle)
	{
		// In-game without active music: display compact idle badge
		draw_card(draw, x, y, size_scale, settings_snapshot.background_opacity, settings_snapshot.show_artwork, settings_snapshot.show_progress,
			settings_snapshot.show_visualizer, settings_snapshot.show_brand, settings_snapshot.show_lyrics, info, true);
	}
}

void modules::spotify_hud::render_options()
{
    gui::settings::edit(settings_, module_settings::spotify_hud::schema(), [&](auto& candidate) {
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	const float max_x = display.x > 100.0f ? display.x : 1920.0f;
	const float max_y = display.y > 100.0f ? display.y : 1080.0f;

	// All controls below are redirected to OneStep widgets via ui_redirect.hpp,
	// ensuring identical styling, colors, and animations with the rest of the client modules.
	ImGui::SliderFloat("Position X", &candidate.position_x, 0.0f, max_x, "%.0f px");
	ImGui::SliderFloat("Position Y", &candidate.position_y, 0.0f, max_y, "%.0f px");
    gui::settings::render(candidate, module_settings::spotify_hud::schema().subspan(2));

    });
}
