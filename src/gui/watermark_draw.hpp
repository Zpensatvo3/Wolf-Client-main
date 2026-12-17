#pragma once
#include "gui.hpp"
#include "hud_settings.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>

namespace gui::watermark_draw
{
    namespace detail
    {
        // Exact vector outlines extracted verbatim from assets/icons/onestep.svg
        // (viewBox="-39 -730 4489 984").
        // Split verified at M2297 10:
        //   - one_path : 'o' (outer + hole), 'n', 'e' (X in [21, 2012]) -> pure white
        //   - step_path: 's' (begins at M2297 10), 't' (stem + bar), 'e', 'p' (outer + stem + hole)
        //                (X in [2049, 4390]) -> theme dynamic color
        inline constexpr const char* one_path =
            "M339 10Q246 10 174.5 -26.5Q103 -63 62 -127Q21 -191 21 -274Q21 -357 62 -421Q103 -485 174.5 -521"
            "Q246 -557 339 -557Q432 -557 504 -521Q576 -485 616.5 -421Q657 -357 657 -274Q657 -191 616.5 -127"
            "Q576 -63 504 -26.5Q432 10 339 10Z"
            "M339 -166Q364 -166 384 -178Q404 -190 416 -214.5Q428 -239 428 -274Q428 -310 416 -333.5Q404 -357 384 -369"
            "Q364 -381 339 -381Q314 -381 294 -369Q274 -357 262 -333.5Q250 -310 250 -274Q250 -239 262 -214.5"
            "Q274 -190 294 -178Q314 -166 339 -166Z "
            "M728 0V-547H943V-387L900 -433Q932 -495 986.5 -526Q1041 -557 1108 -557Q1171 -557 1222 -531.5"
            "Q1273 -506 1302.5 -452Q1332 -398 1332 -312V0H1106V-273Q1106 -324 1088 -345.5Q1070 -367 1039 -367"
            "Q1016 -367 996.5 -356.5Q977 -346 965.5 -322Q954 -298 954 -257V0Z "
            "M1732 10Q1632 10 1557.5 -27Q1483 -64 1442 -128.5Q1401 -193 1401 -274Q1401 -357 1441.5 -421"
            "Q1482 -485 1552.5 -521Q1623 -557 1711 -557Q1792 -557 1860.5 -525Q1929 -493 1970.5 -430Q2012 -367 2012 -274"
            "Q2012 -262 2011 -247.5Q2010 -233 2009 -221H1588V-330H1889L1804 -301Q1804 -333 1792.5 -355.5"
            "Q1781 -378 1761 -390.5Q1741 -403 1713 -403Q1685 -403 1664.5 -390.5Q1644 -378 1633 -355.5"
            "Q1622 -333 1622 -301V-267Q1622 -232 1636 -207Q1650 -182 1676 -169.5Q1702 -157 1739 -157"
            "Q1777 -157 1801.5 -167Q1826 -177 1853 -197L1971 -78Q1931 -35 1872.5 -12.5Q1814 10 1732 10Z";

        inline constexpr const char* step_path =
            "M2297 10Q2227 10 2159 -5Q2091 -20 2049 -44L2111 -193Q2150 -170 2201.5 -157Q2253 -144 2302 -144"
            "Q2343 -144 2357.5 -151Q2372 -158 2372 -170Q2372 -182 2355 -187.5Q2338 -193 2310 -196Q2282 -199 2248.5 -203.5"
            "Q2215 -208 2181 -217Q2147 -226 2119 -244Q2091 -262 2074 -292.5Q2057 -323 2057 -370Q2057 -422 2088.5 -464"
            "Q2120 -506 2182.5 -531.5Q2245 -557 2337 -557Q2397 -557 2457 -546Q2517 -535 2560 -512L2498 -363"
            "Q2456 -386 2415.5 -394.5Q2375 -403 2340 -403Q2297 -403 2281.5 -395Q2266 -387 2266 -377Q2266 -365 2283 -359"
            "Q2300 -353 2328 -350Q2356 -347 2389.5 -342.5Q2423 -338 2456.5 -328.5Q2490 -319 2518 -301Q2546 -283 2563 -252.5"
            "Q2580 -222 2580 -175Q2580 -126 2549 -83.5Q2518 -41 2455 -15.5Q2392 10 2297 10Z "
            "M2912 10Q2799 10 2736 -44.5Q2673 -99 2673 -212V-670H2899V-214Q2899 -189 2912.5 -175Q2926 -161 2946 -161"
            "Q2975 -161 2997 -176L3051 -19Q3025 -4 2988.5 3Q2952 10 2912 10Z"
            "M2598 -382V-547H3011V-382Z "
            "M3410 10Q3310 10 3235.5 -27Q3161 -64 3120 -128.5Q3079 -193 3079 -274Q3079 -357 3119.5 -421"
            "Q3160 -485 3230.5 -521Q3301 -557 3389 -557Q3470 -557 3538.5 -525Q3607 -493 3648.5 -430Q3690 -367 3690 -274"
            "Q3690 -262 3689 -247.5Q3688 -233 3687 -221H3266V-330H3567L3482 -301Q3482 -333 3470.5 -355.5"
            "Q3459 -378 3439 -390.5Q3419 -403 3391 -403Q3363 -403 3342.5 -390.5Q3322 -378 3311 -355.5"
            "Q3300 -333 3300 -301V-267Q3300 -232 3314 -207Q3328 -182 3354 -169.5Q3380 -157 3417 -157"
            "Q3455 -157 3479.5 -167Q3504 -177 3531 -197L3649 -78Q3609 -35 3550.5 -12.5Q3492 10 3410 10Z "
            "M4126 10Q4055 10 4008.5 -20.5Q3962 -51 3940 -113.5Q3918 -176 3918 -273Q3918 -372 3938.5 -434.5"
            "Q3959 -497 4005 -527Q4051 -557 4126 -557Q4198 -557 4258 -522.5Q4318 -488 4354 -424.5Q4390 -361 4390 -273"
            "Q4390 -185 4354 -121.5Q4318 -58 4258 -24Q4198 10 4126 10Z"
            "M3761 194V-547H3976V-473L3977 -273L3987 -73V194Z"
            "M4072 -166Q4097 -166 4117 -178Q4137 -190 4149 -214Q4161 -238 4161 -273Q4161 -309 4149 -333"
            "Q4137 -357 4117 -369Q4097 -381 4072 -381Q4047 -381 4027 -369Q4007 -357 3995 -333Q3983 -309 3983 -273"
            "Q3983 -238 3995 -214Q4007 -190 4027 -178Q4047 -166 4072 -166Z";

        inline constexpr float svg_min_x = 21.0f;
        inline constexpr float svg_min_y = -670.0f;
        inline constexpr float svg_width = 4369.0f;  // 4390 - 21
        inline constexpr float svg_height = 864.0f;  // 194 - (-670)
        inline constexpr float base_ink_height = 28.0f;

        struct segment
        {
            float x0 = 0.0f;
            float y0 = 0.0f;
            float x1 = 0.0f;
            float y1 = 0.0f;
        };

        struct scan_edge
        {
            float y0 = 0.0f;
            float y1 = 0.0f;
            float x0 = 0.0f;
            float inv_slope = 0.0f;
            int dir = 0;
        };

        struct mask_span
        {
            std::uint16_t x0 = 0;
            std::uint16_t x1 = 0;
            std::uint16_t y0 = 0;
            std::uint16_t y1 = 0;
            std::uint8_t alpha = 0;
        };

        inline void flatten_quad(std::vector<segment>& out,
            float x0, float y0, float cx, float cy, float x1, float y1, int depth = 0)
        {
            const float mx = 0.5f * (x0 + x1);
            const float my = 0.5f * (y0 + y1);
            const float dx = cx - mx;
            const float dy = cy - my;
            // Exact maximum deviation of quadratic Bezier from chord is 0.5 * |c - m|.
            constexpr float tol = 0.35f;
            if (depth >= 8 || 0.25f * (dx * dx + dy * dy) <= tol * tol)
            {
                if (x0 != x1 || y0 != y1)
                    out.push_back({ x0, y0, x1, y1 });
                return;
            }
            const float x01 = 0.5f * (x0 + cx), y01 = 0.5f * (y0 + cy);
            const float x12 = 0.5f * (cx + x1), y12 = 0.5f * (cy + y1);
            const float x012 = 0.5f * (x01 + x12), y012 = 0.5f * (y01 + y12);
            flatten_quad(out, x0, y0, x01, y01, x012, y012, depth + 1);
            flatten_quad(out, x012, y012, x12, y12, x1, y1, depth + 1);
        }

        inline std::vector<segment> parse_svg_path(const char* d)
        {
            std::vector<segment> segs;
            if (!d) return segs;
            segs.reserve(256);

            auto skip_ws = [&](const char*& p) {
                while (*p && (std::isspace(static_cast<unsigned char>(*p)) || *p == ',')) ++p;
            };
            auto read_num = [&](const char*& p, float& out_val) -> bool {
                skip_ws(p);
                if (!*p) return false;
                char* end = nullptr;
                const float v = std::strtof(p, &end);
                if (end == p) return false;
                p = end;
                out_val = v;
                return true;
            };

            const char* p = d;
            char cmd = 0;
            float cx = 0.0f, cy = 0.0f;
            float sx = 0.0f, sy = 0.0f;

            while (*p)
            {
                skip_ws(p);
                if (!*p) break;
                if (std::isalpha(static_cast<unsigned char>(*p)))
                {
                    cmd = *p++;
                    if (cmd == 'Z' || cmd == 'z')
                    {
                        if (cx != sx || cy != sy)
                            segs.push_back({ cx, cy, sx, sy });
                        cx = sx;
                        cy = sy;
                        cmd = 0;
                    }
                    continue;
                }

                if (cmd == 'M')
                {
                    float nx = 0.0f, ny = 0.0f;
                    if (!read_num(p, nx) || !read_num(p, ny)) break;
                    cx = sx = nx;
                    cy = sy = ny;
                    cmd = 'L';
                }
                else if (cmd == 'L')
                {
                    float nx = 0.0f, ny = 0.0f;
                    if (!read_num(p, nx) || !read_num(p, ny)) break;
                    if (cx != nx || cy != ny) segs.push_back({ cx, cy, nx, ny });
                    cx = nx;
                    cy = ny;
                }
                else if (cmd == 'H')
                {
                    float nx = 0.0f;
                    if (!read_num(p, nx)) break;
                    if (cx != nx) segs.push_back({ cx, cy, nx, cy });
                    cx = nx;
                }
                else if (cmd == 'V')
                {
                    float ny = 0.0f;
                    if (!read_num(p, ny)) break;
                    if (cy != ny) segs.push_back({ cx, cy, cx, ny });
                    cy = ny;
                }
                else if (cmd == 'Q')
                {
                    float qx = 0.0f, qy = 0.0f, nx = 0.0f, ny = 0.0f;
                    if (!read_num(p, qx) || !read_num(p, qy) || !read_num(p, nx) || !read_num(p, ny)) break;
                    flatten_quad(segs, cx, cy, qx, qy, nx, ny);
                    cx = nx;
                    cy = ny;
                }
                else
                {
                    ++p;
                }
            }
            return segs;
        }

        struct parsed_geometry
        {
            std::vector<segment> one_segs;
            std::vector<segment> step_segs;
        };

        inline const parsed_geometry& geometry()
        {
            static const parsed_geometry geom = [] {
                parsed_geometry g;
                g.one_segs = parse_svg_path(one_path);
                g.step_segs = parse_svg_path(step_path);
                return g;
            }();
            return geom;
        }

        // Exact non-zero winding scanline rasterizer with 8x vertical stratified sampling
        // and exact analytical horizontal pixel coverage, compacted into vertically merged
        // antialiased spans for minimal draw-list geometry and zero seams.
        inline std::vector<mask_span> rasterize_spans(const std::vector<segment>& segs,
            float pixel_scale, float pad_px, int raster_w, int raster_h)
        {
            std::vector<scan_edge> edges;
            edges.reserve(segs.size());
            for (const auto& s : segs)
            {
                float x0 = pad_px + (s.x0 - svg_min_x) * pixel_scale;
                float y0 = pad_px + (s.y0 - svg_min_y) * pixel_scale;
                float x1 = pad_px + (s.x1 - svg_min_x) * pixel_scale;
                float y1 = pad_px + (s.y1 - svg_min_y) * pixel_scale;
                if (std::fabs(y1 - y0) < 1e-6f) continue;
                int dir = 1;
                if (y0 > y1)
                {
                    std::swap(x0, x1);
                    std::swap(y0, y1);
                    dir = -1;
                }
                edges.push_back({ y0, y1, x0, (x1 - x0) / (y1 - y0), dir });
            }

            constexpr int sub_samples = 8;
            constexpr float inv_samples = 1.0f / static_cast<float>(sub_samples);
            struct crossing { float x; int dir; };
            std::vector<crossing> hits;
            hits.reserve(32);
            std::vector<float> row_cov(static_cast<std::size_t>(raster_w), 0.0f);

            std::vector<mask_span> finished;
            std::vector<mask_span> active_prev;
            std::vector<mask_span> active_cur;
            finished.reserve(static_cast<std::size_t>(raster_h) * 14u);

            for (int py = 0; py < raster_h; ++py)
            {
                std::fill(row_cov.begin(), row_cov.end(), 0.0f);
                for (int s = 0; s < sub_samples; ++s)
                {
                    const float sy = static_cast<float>(py) + (static_cast<float>(s) + 0.5f) * inv_samples;
                    hits.clear();
                    for (const auto& e : edges)
                    {
                        if (e.y0 <= sy && sy < e.y1)
                            hits.push_back({ e.x0 + (sy - e.y0) * e.inv_slope, e.dir });
                    }
                    if (hits.size() < 2) continue;
                    std::sort(hits.begin(), hits.end(),
                        [](const crossing& a, const crossing& b) { return a.x < b.x; });

                    int winding = 0;
                    float span_start = 0.0f;
                    for (const auto& h : hits)
                    {
                        const int prev_w = winding;
                        winding += h.dir;
                        if (prev_w == 0 && winding != 0)
                        {
                            span_start = h.x;
                        }
                        else if (prev_w != 0 && winding == 0)
                        {
                            const float a = (std::max)(0.0f, span_start);
                            const float b = (std::min)(static_cast<float>(raster_w), h.x);
                            if (b <= a) continue;
                            const int px_start = static_cast<int>(std::floor(a));
                            const int px_end = (std::min)(raster_w - 1, static_cast<int>(std::floor(b)));
                            for (int px = px_start; px <= px_end; ++px)
                            {
                                const float left = (std::max)(a, static_cast<float>(px));
                                const float right = (std::min)(b, static_cast<float>(px + 1));
                                if (right > left)
                                    row_cov[static_cast<std::size_t>(px)] += (right - left) * inv_samples;
                            }
                        }
                    }
                }

                // Compact row into horizontal uniform-alpha spans and merge vertically with previous row.
                active_cur.clear();
                int px = 0;
                while (px < raster_w)
                {
                    const int a_int = std::clamp(
                        static_cast<int>(std::lround(row_cov[static_cast<std::size_t>(px)] * 255.0f)), 0, 255);
                    if (a_int <= 0)
                    {
                        ++px;
                        continue;
                    }
                    const std::uint8_t alpha = static_cast<std::uint8_t>(a_int);
                    const int start_x = px++;
                    while (px < raster_w)
                    {
                        const int next_a = std::clamp(
                            static_cast<int>(std::lround(row_cov[static_cast<std::size_t>(px)] * 255.0f)), 0, 255);
                        if (next_a != a_int) break;
                        ++px;
                    }

                    const auto x0 = static_cast<std::uint16_t>(start_x);
                    const auto x1 = static_cast<std::uint16_t>(px);
                    const auto y0 = static_cast<std::uint16_t>(py);
                    const auto y1 = static_cast<std::uint16_t>(py + 1);

                    bool merged = false;
                    for (auto& prev : active_prev)
                    {
                        if (prev.alpha != 0 && prev.x0 == x0 && prev.x1 == x1 && prev.alpha == alpha && prev.y1 == y0)
                        {
                            prev.y1 = y1;
                            active_cur.push_back(prev);
                            prev.alpha = 0; // Claimed by active_cur
                            merged = true;
                            break;
                        }
                    }
                    if (!merged)
                        active_cur.push_back({ x0, x1, y0, y1, alpha });
                }

                for (const auto& prev : active_prev)
                {
                    if (prev.alpha != 0)
                        finished.push_back(prev);
                }
                active_prev.swap(active_cur);
            }

            for (const auto& prev : active_prev)
            {
                if (prev.alpha != 0)
                    finished.push_back(prev);
            }
            return finished;
        }

        struct cached_mask
        {
            int key_h = -1;
            int key_d = -1;
            float density = 1.0f;
            float logical_w = 0.0f;
            float logical_h = 0.0f;
            std::vector<mask_span> one_spans;
            std::vector<mask_span> step_spans;
        };

        inline const cached_mask& resolve_mask()
        {
            static cached_mask cache{};
            const float scale = std::clamp(hud_scale, 0.5f, 2.0f);
            const float ink_h = base_ink_height * scale;
            const float logical_scale = ink_h / svg_height;
            const float logical_w = std::ceil(svg_width * logical_scale) + 2.0f;
            const float logical_h = std::ceil(ink_h) + 2.0f;

            const float fb_scale = ImGui::GetCurrentContext()
                ? std::clamp(ImGui::GetIO().DisplayFramebufferScale.x, 1.0f, 2.0f)
                : 1.0f;
            // Cap raster height so HiDPI + max scale remains compact and fast.
            const float max_density = (std::max)(1.0f, 72.0f / (std::max)(1.0f, ink_h));
            const float density = std::clamp(fb_scale, 1.0f, max_density);

            const int key_h = static_cast<int>(std::lround(ink_h * 4.0f));
            const int key_d = static_cast<int>(std::lround(density * 8.0f));
            if (cache.key_h != key_h || cache.key_d != key_d)
            {
                const float pixel_scale = logical_scale * density;
                const float pad_px = density;
                const int raster_w = (std::max)(2, static_cast<int>(std::ceil(logical_w * density)));
                const int raster_h = (std::max)(2, static_cast<int>(std::ceil(logical_h * density)));
                const auto& geom = geometry();
                cache.one_spans = rasterize_spans(geom.one_segs, pixel_scale, pad_px, raster_w, raster_h);
                cache.step_spans = rasterize_spans(geom.step_segs, pixel_scale, pad_px, raster_w, raster_h);
                cache.density = density;
                cache.logical_w = logical_w;
                cache.logical_h = logical_h;
                cache.key_h = key_h;
                cache.key_d = key_d;
            }
            return cache;
        }
    }

    inline ImVec2 size()
    {
        const float scale = std::clamp(hud_scale, 0.5f, 2.0f);
        const float ink_h = detail::base_ink_height * scale;
        const float logical_scale = ink_h / detail::svg_height;
        return {
            std::ceil(detail::svg_width * logical_scale) + 2.0f,
            std::ceil(ink_h) + 2.0f
        };
    }

    inline void draw(ImDrawList* list, float x, float y)
    {
        if (!list) return;
        const auto& mask = detail::resolve_mask();
        const ImVec2 origin(std::round(x), std::round(y));
        const float inv_d = 1.0f / mask.density;

        auto emit = [&](const std::vector<detail::mask_span>& spans, ImU32 rgb_mask) {
            for (const auto& sp : spans)
            {
                const ImU32 col = rgb_mask | (static_cast<ImU32>(sp.alpha) << IM_COL32_A_SHIFT);
                const ImVec2 a(
                    origin.x + static_cast<float>(sp.x0) * inv_d,
                    origin.y + static_cast<float>(sp.y0) * inv_d);
                const ImVec2 b(
                    origin.x + static_cast<float>(sp.x1) * inv_d,
                    origin.y + static_cast<float>(sp.y1) * inv_d);
                list->PrimReserve(6, 4);
                list->PrimRect(a, b, col);
            }
        };

        // Exact SVG outlines only: pure white "one", theme dynamic color "step".
        emit(mask.one_spans, IM_COL32(255, 255, 255, 0));
        const ImU32 dynamic_rgb = static_cast<ImU32>(gui::get_dynamic_color()) & ~IM_COL32_A_MASK;
        emit(mask.step_spans, dynamic_rgb);
    }
}
