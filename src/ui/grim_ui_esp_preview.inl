// Interactive 3D Minecraft character Player ESP preview card rendered inside the fixed inspector.
    void render_player_preview(const ImVec2& position, modules::player_esp& preview)
    {
        if (ImGui::GetTime() - state.profile_refreshed_at >= 1.0) {
            modules::player_esp::refresh_local_skin_texture();
            state.cached_player_name = friends::local_player_name();
            state.profile_refreshed_at = ImGui::GetTime();
        }
        const ImVec2 size(ImGui::GetContentRegionAvail().x, 424.0f);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(position, ImVec2(position.x + size.x, position.y + size.y),
            IM_COL32(11, 11, 15, 255), 10.0f);
        draw->AddRect(position, ImVec2(position.x + size.x, position.y + size.y),
            IM_COL32(255, 255, 255, 18), 10.0f);

        const ImVec2 header_max(position.x + size.x, position.y + 42.0f);
        draw->AddRectFilled(position, header_max, IM_COL32(16, 16, 21, 255), 10.0f,
            ImDrawFlags_RoundCornersTop);
        draw->AddLine(ImVec2(position.x + 1.f, header_max.y), ImVec2(header_max.x - 1.f, header_max.y),
            IM_COL32(255, 255, 255, 14));
        icon(draw, "\xEF\x80\x87", ImVec2(position.x + 20.0f, position.y + 21.0f), accent_hover, 13.5f);
        draw_text(draw, gui::ui_bold_font, 13.5f, ImVec2(position.x + 34.0f, position.y + 13.5f), primary, "Live ESP Preview");

        // Interactive auto-spin toggle pill in the header
        ImFont* bold_font = gui::ui_bold_font ? gui::ui_bold_font : ImGui::GetFont();
        const ImVec2 spin_min(position.x + size.x - 58.0f, position.y + 10.0f);
        const ImVec2 spin_max(position.x + size.x - 10.0f, position.y + 32.0f);
        ImGui::PushID("player_preview_spin");
        ImGui::SetCursorScreenPos(spin_min);
        if (ImGui::InvisibleButton("##spin", ImVec2(spin_max.x - spin_min.x, spin_max.y - spin_min.y)))
            state.player_preview_auto_spin = !state.player_preview_auto_spin;
        const bool spin_hovered = ImGui::IsItemHovered();
        if (spin_hovered) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ImGui::PopID();
        draw->AddRectFilled(spin_min, spin_max,
            state.player_preview_auto_spin
                ? alpha(accent, spin_hovered ? 0.28f : 0.18f)
                : IM_COL32(255, 255, 255, spin_hovered ? 16 : 8),
            6.0f);
        draw->AddRect(spin_min, spin_max,
            state.player_preview_auto_spin ? alpha(accent, 0.55f) : IM_COL32(255, 255, 255, 18), 6.0f);
        gui::control_draw::centered_label(draw, bold_font, 11.0f, spin_min, spin_max,
            state.player_preview_auto_spin ? accent_hover : secondary, "SPIN", ImVec2(4.f, 2.f));

        const ImVec2 stage_min(position.x + 12.0f, position.y + 52.0f);
        const ImVec2 stage_max(position.x + size.x - 12.f, position.y + 324.0f);
        draw->AddRectFilledMultiColor(stage_min, stage_max,
            IM_COL32(9, 10, 14, 255), IM_COL32(9, 10, 14, 255),
            IM_COL32(5, 5, 8, 255), IM_COL32(5, 5, 8, 255));
        draw->AddRect(stage_min, stage_max, IM_COL32(255, 255, 255, 14), 8.0f);

        const auto settings = preview.get_preview_settings();
        const bool reduced = gui::ui_state::get_preferences().reduce_motion;

        // Orbit controls work in all ESP modes
        ImGui::PushID("player_preview_stage");
        ImGui::SetCursorScreenPos(stage_min);
        ImGui::InvisibleButton("##rotate", ImVec2(stage_max.x - stage_min.x, stage_max.y - stage_min.y));
        const bool stage_hovered = ImGui::IsItemHovered();
        const bool stage_dragging = ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left);
        if (stage_hovered || stage_dragging) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        if (stage_dragging)
        {
            state.player_preview_yaw += ImGui::GetIO().MouseDelta.x * 0.018f;
            state.player_preview_pitch = std::clamp(
                state.player_preview_pitch + ImGui::GetIO().MouseDelta.y * 0.012f, -0.52f, 0.58f);
        }
        else if (state.player_preview_auto_spin && !reduced)
        {
            state.player_preview_yaw += ImGui::GetIO().DeltaTime * 0.72f;
        }
        if (stage_hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        {
            state.player_preview_yaw = -0.38f;
            state.player_preview_pitch = 0.14f;
        }
        ImGui::PopID();

        // Colors matching in-game Player ESP
        ImVec4 top_vec = settings.use_theme_color
            ? gui::get_dynamic_color(0).Value
            : ImVec4(settings.esp_color[0], settings.esp_color[1], settings.esp_color[2], settings.esp_color[3]);
        top_vec.w = std::clamp(top_vec.w, 0.05f, 1.0f);

        ImVec4 bot_vec = settings.gradient_box
            ? (settings.use_theme_color
                ? gui::get_dynamic_color(120).Value
                : ImVec4(settings.esp_color_secondary[0], settings.esp_color_secondary[1],
                    settings.esp_color_secondary[2], top_vec.w))
            : top_vec;
        bot_vec.w = top_vec.w;

        const ImU32 col_top = ImGui::ColorConvertFloat4ToU32(top_vec);
        const ImU32 col_bot = ImGui::ColorConvertFloat4ToU32(bot_vec);

        const auto lerp_col = [](const ImVec4& a, const ImVec4& b, float t) -> ImU32 {
            return ImGui::ColorConvertFloat4ToU32(ImVec4(
                a.x + (b.x - a.x) * t,
                a.y + (b.y - a.y) * t,
                a.z + (b.z - a.z) * t,
                a.w + (b.w - a.w) * t));
        };
        const auto draw_gradient_line = [&](const ImVec2& p0, const ImVec2& p1, const ImVec4& c0, const ImVec4& c1, float thick) {
            constexpr int segs = 8;
            for (int s = 0; s < segs; ++s)
            {
                const float t0 = static_cast<float>(s) / static_cast<float>(segs);
                const float t1 = static_cast<float>(s + 1) / static_cast<float>(segs);
                draw->AddLine(
                    ImVec2(p0.x + (p1.x - p0.x) * t0, p0.y + (p1.y - p0.y) * t0),
                    ImVec2(p0.x + (p1.x - p0.x) * t1, p0.y + (p1.y - p0.y) * t1),
                    lerp_col(c0, c1, (t0 + t1) * 0.5f), thick);
            }
        };

        // 3D Software Projection for Real Textured Minecraft Character & ESP
        struct v3 { float x, y, z; };
        const float stage_cx = (stage_min.x + stage_max.x) * 0.5f;
        const float stage_cy = stage_min.y + (stage_max.y - stage_min.y) * 0.51f;
        const float cy_yaw = std::cos(state.player_preview_yaw);
        const float sy_yaw = std::sin(state.player_preview_yaw);
        const float cp = std::cos(state.player_preview_pitch);
        const float sp = std::sin(state.player_preview_pitch);
        constexpr float camera_dist = 84.0f;
        constexpr float focal = 465.0f;

        auto to_cam = [&](v3 p) -> v3 {
            const float px = p.x;
            const float py = p.y - 16.0f;
            const float pz = p.z;
            const float rx = px * cy_yaw + pz * sy_yaw;
            const float rz = -px * sy_yaw + pz * cy_yaw;
            return { rx, py * cp - rz * sp, py * sp + rz * cp };
        };
        auto to_cam_dir = [&](v3 d) -> v3 {
            const float rx = d.x * cy_yaw + d.z * sy_yaw;
            const float rz = -d.x * sy_yaw + d.z * cy_yaw;
            return { rx, d.y * cp - rz * sp, d.y * sp + rz * cp };
        };
        auto project_cam = [&](v3 c) -> ImVec2 {
            const float depth = std::max(8.0f, camera_dist - c.z);
            return ImVec2(stage_cx + (c.x * focal) / depth, stage_cy - (c.y * focal) / depth);
        };
        auto project = [&](v3 p) -> ImVec2 { return project_cam(to_cam(p)); };

        draw->PushClipRect(ImVec2(stage_min.x + 1.f, stage_min.y + 1.f),
            ImVec2(stage_max.x - 1.f, stage_max.y - 1.f), true);

        // 3D perspective floor pad & shadow
        {
            const ImVec2 floor_pts[4] = {
                project({ -13.f, -0.2f, -13.f }), project({ 13.f, -0.2f, -13.f }),
                project({ 13.f, -0.2f,  13.f }), project({ -13.f, -0.2f,  13.f })
            };
            draw->AddQuadFilled(floor_pts[0], floor_pts[1], floor_pts[2], floor_pts[3], IM_COL32(255, 255, 255, 6));
            draw->AddQuad(floor_pts[0], floor_pts[1], floor_pts[2], floor_pts[3], alpha(accent, 0.16f), 1.0f);
            for (int g = -6; g <= 6; g += 6)
            {
                draw->AddLine(project({ static_cast<float>(g), -0.2f, -13.f }),
                    project({ static_cast<float>(g), -0.2f, 13.f }), IM_COL32(255, 255, 255, 9), 1.0f);
                draw->AddLine(project({ -13.f, -0.2f, static_cast<float>(g) }),
                    project({ 13.f, -0.2f, static_cast<float>(g) }), IM_COL32(255, 255, 255, 9), 1.0f);
            }
            constexpr int ring_pts = 16;
            ImVec2 shadow_poly[ring_pts]{};
            for (int i = 0; i < ring_pts; ++i)
            {
                const float a = static_cast<float>(i) * 6.2831853f / static_cast<float>(ring_pts);
                shadow_poly[i] = project({ std::cos(a) * 8.2f, -0.1f, std::sin(a) * 5.6f });
            }
            draw->AddConvexPolyFilled(shadow_poly, ring_pts, IM_COL32(0, 0, 0, 115));
        }

        const v3 hb_world[8] = {
            { -9.2f, -0.3f, -5.6f }, {  9.2f, -0.3f, -5.6f },
            { -9.2f, 33.2f, -5.6f }, {  9.2f, 33.2f, -5.6f },
            { -9.2f, -0.3f,  5.6f }, {  9.2f, -0.3f,  5.6f },
            { -9.2f, 33.2f,  5.6f }, {  9.2f, 33.2f,  5.6f }
        };
        v3 hb_cam[8]{};
        ImVec2 hb_scr[8]{};
        float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
        for (int i = 0; i < 8; ++i)
        {
            hb_cam[i] = to_cam(hb_world[i]);
            hb_scr[i] = project_cam(hb_cam[i]);
            bx0 = std::min(bx0, hb_scr[i].x);
            by0 = std::min(by0, hb_scr[i].y);
            bx1 = std::max(bx1, hb_scr[i].x);
            by1 = std::max(by1, hb_scr[i].y);
        }
        const ImVec2 box_min(std::round(bx0), std::round(by0));
        const ImVec2 box_max(std::round(bx1), std::round(by1));

        const float bt = std::clamp(settings.box_thickness, 0.5f, 5.0f);
        const float fill_alpha = std::clamp(settings.fill_opacity, 0.0f, 0.65f);

        static constexpr int hb_edges[12][2] = {
            { 0, 1 }, { 1, 3 }, { 3, 2 }, { 2, 0 },
            { 4, 5 }, { 5, 7 }, { 7, 6 }, { 6, 4 },
            { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 }
        };
        static constexpr int hb_faces[6][4] = {
            { 0, 1, 3, 2 }, { 4, 5, 7, 6 },
            { 0, 2, 6, 4 }, { 1, 3, 7, 5 },
            { 0, 1, 5, 4 }, { 2, 3, 7, 6 }
        };
        auto is_top_v = [](int idx) { return idx == 2 || idx == 3 || idx == 6 || idx == 7; };

        auto draw_3d_box_half = [&](bool front_pass) {
            if (settings.esp_mode != 2) return;
            if (fill_alpha > 0.005f)
            {
                ImVec4 fv = top_vec;
                fv.w = fill_alpha * 0.72f;
                const ImU32 fcol = ImGui::ColorConvertFloat4ToU32(fv);
                for (const auto& f : hb_faces)
                {
                    const float fz = (hb_cam[f[0]].z + hb_cam[f[1]].z + hb_cam[f[2]].z + hb_cam[f[3]].z) * 0.25f;
                    if ((fz >= 0.0f) != front_pass) continue;
                    const ImVec2 pts[4] = { hb_scr[f[0]], hb_scr[f[1]], hb_scr[f[2]], hb_scr[f[3]] };
                    draw->AddConvexPolyFilled(pts, 4, fcol);
                }
            }
            if (settings.box_outline)
            {
                for (const auto& e : hb_edges)
                {
                    const float ez = (hb_cam[e[0]].z + hb_cam[e[1]].z) * 0.5f;
                    if ((ez >= 0.0f) != front_pass) continue;
                    draw->AddLine(hb_scr[e[0]], hb_scr[e[1]], IM_COL32(0, 0, 0, front_pass ? 185 : 115), bt + 1.8f);
                }
            }
            for (const auto& e : hb_edges)
            {
                const float ez = (hb_cam[e[0]].z + hb_cam[e[1]].z) * 0.5f;
                if ((ez >= 0.0f) != front_pass) continue;
                const bool t0 = is_top_v(e[0]);
                const bool t1 = is_top_v(e[1]);
                ImVec4 c0 = t0 ? top_vec : bot_vec;
                ImVec4 c1 = t1 ? top_vec : bot_vec;
                if (!front_pass) { c0.w *= 0.62f; c1.w *= 0.62f; }
                if (settings.gradient_box && t0 != t1)
                    draw_gradient_line(hb_scr[e[0]], hb_scr[e[1]], c0, c1, bt);
                else
                    draw->AddLine(hb_scr[e[0]], hb_scr[e[1]], ImGui::ColorConvertFloat4ToU32(c0), bt);
            }
        };

        if ((settings.esp_mode == 0 || settings.esp_mode == 1) && settings.box_fill && fill_alpha > 0.005f)
        {
            ImVec4 ft = top_vec; ft.w = fill_alpha;
            ImVec4 fb = bot_vec; fb.w = fill_alpha;
            if (settings.gradient_box)
                draw->AddRectFilledMultiColor(box_min, box_max,
                    ImGui::ColorConvertFloat4ToU32(ft), ImGui::ColorConvertFloat4ToU32(ft),
                    ImGui::ColorConvertFloat4ToU32(fb), ImGui::ColorConvertFloat4ToU32(fb));
            else
                draw->AddRectFilled(box_min, box_max, ImGui::ColorConvertFloat4ToU32(ft),
                    settings.esp_mode == 0 ? std::clamp(settings.box_rounding, 0.f, 10.f) : 0.f);
        }

        draw_3d_box_half(false);

        // Articulated 3D Minecraft character mesh
        const float t = reduced ? 0.0f : static_cast<float>(ImGui::GetTime());
        const float bob = std::sin(t * 2.1f) * 0.14f;
        const float arm_swing = std::sin(t * 1.85f) * 0.055f;
        const float head_yaw = std::sin(t * 0.95f) * 0.07f;
        const float head_pitch = std::cos(t * 1.25f) * 0.03f;

        struct quad_cmd
        {
            ImVec2 p[4];
            ImVec2 uv[4];
            ImU32 col;
            float depth;
            bool textured;
        };
        std::vector<quad_cmd> quads;
        quads.reserve(72);

        const std::uintptr_t skin_texture_value = modules::player_esp::local_skin_texture_id();
        const ImTextureID skin = reinterpret_cast<ImTextureID>(skin_texture_value);
        const float lx = 0.30f, ly = 0.56f, lz = 0.77f;

        auto add_box = [&](v3 bmin, v3 bmax, v3 pivot, float rx_ang, float ry_ang, float rz_ang,
            int tx, int ty, int tw, int th, int td, float depth_bias, ImU32 fallback_col, bool is_overlay)
        {
            if (is_overlay && !skin_texture_value) return;

            const float crx = std::cos(rx_ang), srx = std::sin(rx_ang);
            const float cry = std::cos(ry_ang), sry = std::sin(ry_ang);
            const float crz = std::cos(rz_ang), srz = std::sin(rz_ang);

            auto xform_pt = [&](v3 p) -> v3 {
                float x = p.x - pivot.x, y = p.y - pivot.y, z = p.z - pivot.z;
                float x1 = x * crz - y * srz, y1 = x * srz + y * crz, z1 = z;
                float y2 = y1 * crx - z1 * srx, z2 = y1 * srx + z1 * crx, x2 = x1;
                float x3 = x2 * cry + z2 * sry, z3 = -x2 * sry + z2 * cry, y3 = y2;
                return { x3 + pivot.x, y3 + pivot.y, z3 + pivot.z };
            };
            auto xform_dir = [&](v3 d) -> v3 {
                float x1 = d.x * crz - d.y * srz, y1 = d.x * srz + d.y * crz, z1 = d.z;
                float y2 = y1 * crx - z1 * srx, z2 = y1 * srx + z1 * crx, x2 = x1;
                return { x2 * cry + z2 * sry, y2, -x2 * sry + z2 * cry };
            };

            struct face_spec { v3 c[4]; v3 normal; int u0, v0, u1, v1; };
            const float x0 = bmin.x, y0 = bmin.y, z0 = bmin.z;
            const float x1 = bmax.x, y1 = bmax.y, z1 = bmax.z;
            const face_spec faces[6] = {
                { { {x0,y1,z1}, {x1,y1,z1}, {x1,y0,z1}, {x0,y0,z1} }, { 0, 0, 1}, tx + td,        ty + td, tx + td + tw,        ty + td + th },
                { { {x1,y1,z0}, {x0,y1,z0}, {x0,y0,z0}, {x1,y0,z0} }, { 0, 0,-1}, tx + 2*td + tw, ty + td, tx + 2*td + 2*tw,    ty + td + th },
                { { {x0,y1,z0}, {x0,y1,z1}, {x0,y0,z1}, {x0,y0,z0} }, {-1, 0, 0}, tx,             ty + td, tx + td,             ty + td + th },
                { { {x1,y1,z1}, {x1,y1,z0}, {x1,y0,z0}, {x1,y0,z1} }, { 1, 0, 0}, tx + td + tw,   ty + td, tx + 2*td + tw,      ty + td + th },
                { { {x0,y1,z0}, {x1,y1,z0}, {x1,y1,z1}, {x0,y1,z1} }, { 0, 1, 0}, tx + td,        ty,      tx + td + tw,        ty + td      },
                { { {x0,y0,z1}, {x1,y0,z1}, {x1,y0,z0}, {x0,y0,z0} }, { 0,-1, 0}, tx + td + tw,   ty,      tx + td + 2*tw,      ty + td      },
            };

            const ImVec4 base_rgba = ImGui::ColorConvertU32ToFloat4(fallback_col);
            for (const auto& f : faces)
            {
                v3 cam_p[4]{};
                ImVec2 scr_p[4]{};
                float avg_z = 0.0f;
                for (int i = 0; i < 4; ++i)
                {
                    cam_p[i] = to_cam(xform_pt(f.c[i]));
                    scr_p[i] = project_cam(cam_p[i]);
                    avg_z += cam_p[i].z;
                }
                avg_z *= 0.25f;

                const float e1x = scr_p[1].x - scr_p[0].x, e1y = scr_p[1].y - scr_p[0].y;
                const float e2x = scr_p[2].x - scr_p[0].x, e2y = scr_p[2].y - scr_p[0].y;
                if (e1x * e2y - e1y * e2x <= 0.0f) continue;

                const v3 cn = to_cam_dir(xform_dir(f.normal));
                const float ndl = std::max(0.0f, cn.x * lx + cn.y * ly + cn.z * lz);
                const float shade = std::clamp(0.56f + 0.44f * ndl, 0.45f, 1.0f);

                quad_cmd q{};
                for (int i = 0; i < 4; ++i) q.p[i] = scr_p[i];
                q.uv[0] = ImVec2(f.u0 / 64.0f, f.v0 / 64.0f);
                q.uv[1] = ImVec2(f.u1 / 64.0f, f.v0 / 64.0f);
                q.uv[2] = ImVec2(f.u1 / 64.0f, f.v1 / 64.0f);
                q.uv[3] = ImVec2(f.u0 / 64.0f, f.v1 / 64.0f);
                q.depth = avg_z + depth_bias;
                q.textured = skin_texture_value != 0;
                if (q.textured)
                {
                    const int s = static_cast<int>(std::round(shade * 255.0f));
                    q.col = IM_COL32(s, s, s, 255);
                }
                else
                {
                    q.col = ImGui::ColorConvertFloat4ToU32(ImVec4(
                        base_rgba.x * shade, base_rgba.y * shade, base_rgba.z * shade, base_rgba.w));
                }
                quads.push_back(q);
            }
        };

        const ImU32 fb_skin   = IM_COL32(214, 174, 146, 255);
        const ImU32 fb_shirt  = blend(IM_COL32(36, 44, 62, 255), accent, 0.34f);
        const ImU32 fb_sleeve = blend(IM_COL32(30, 36, 52, 255), accent, 0.26f);
        const ImU32 fb_pants  = IM_COL32(32, 37, 50, 255);

        add_box({-4.f,  0.f, -2.f}, { 0.f, 12.f, 2.f}, {-2.f, 12.f, 0.f}, 0.f, 0.f, 0.f,  0, 16, 4, 12, 4, 0.00f, fb_pants, false);
        add_box({-4.25f,-0.25f,-2.25f}, {0.25f,12.25f,2.25f}, {-2.f,12.f,0.f}, 0.f, 0.f, 0.f,  0, 32, 4, 12, 4, 0.14f, fb_pants, true);

        add_box({ 0.f,  0.f, -2.f}, { 4.f, 12.f, 2.f}, { 2.f, 12.f, 0.f}, 0.f, 0.f, 0.f, 16, 48, 4, 12, 4, 0.00f, fb_pants, false);
        add_box({-0.25f,-0.25f,-2.25f}, {4.25f,12.25f,2.25f}, { 2.f,12.f,0.f}, 0.f, 0.f, 0.f,  0, 48, 4, 12, 4, 0.14f, fb_pants, true);

        add_box({-4.f, 12.f + bob, -2.f}, { 4.f, 24.f + bob, 2.f}, {0.f, 18.f + bob, 0.f}, 0.f, 0.f, 0.f, 16, 16, 8, 12, 4, 0.00f, fb_shirt, false);
        add_box({-4.25f, 11.75f + bob, -2.25f}, {4.25f, 24.25f + bob, 2.25f}, {0.f, 18.f + bob, 0.f}, 0.f, 0.f, 0.f, 16, 32, 8, 12, 4, 0.14f, fb_shirt, true);

        add_box({-8.f, 12.f + bob, -2.f}, {-4.f, 24.f + bob, 2.f}, {-6.f, 22.f + bob, 0.f},  arm_swing, 0.f, -0.04f, 40, 16, 4, 12, 4, 0.00f, fb_sleeve, false);
        add_box({-8.25f,11.75f+bob,-2.25f}, {-3.75f,24.25f+bob,2.25f}, {-6.f,22.f+bob,0.f},  arm_swing, 0.f, -0.04f, 40, 32, 4, 12, 4, 0.14f, fb_sleeve, true);

        add_box({ 4.f, 12.f + bob, -2.f}, { 8.f, 24.f + bob, 2.f}, { 6.f, 22.f + bob, 0.f}, -arm_swing, 0.f,  0.04f, 32, 48, 4, 12, 4, 0.00f, fb_sleeve, false);
        add_box({ 3.75f,11.75f+bob,-2.25f}, { 8.25f,24.25f+bob,2.25f}, { 6.f,22.f+bob,0.f}, -arm_swing, 0.f,  0.04f, 48, 48, 4, 12, 4, 0.14f, fb_sleeve, true);

        add_box({-4.f, 24.f + bob, -4.f}, { 4.f, 32.f + bob, 4.f}, {0.f, 24.f + bob, 0.f}, head_pitch, head_yaw, 0.f,  0, 0, 8, 8, 8, 0.02f, fb_skin, false);
        add_box({-4.5f,23.5f+bob,-4.5f},  { 4.5f,32.5f+bob,4.5f},  {0.f, 24.f + bob, 0.f}, head_pitch, head_yaw, 0.f, 32, 0, 8, 8, 8, 0.20f, fb_skin, true);
        if (!skin_texture_value)
        {
            const ImU32 fb_hair = IM_COL32(52, 38, 30, 255);
            add_box({-4.15f, 29.8f + bob, -4.15f}, {4.15f, 32.15f + bob, 4.15f}, {0.f, 24.f + bob, 0.f},
                head_pitch, head_yaw, 0.f, 0, 0, 8, 2, 8, 0.16f, fb_hair, false);
        }

        std::sort(quads.begin(), quads.end(), [](const quad_cmd& a, const quad_cmd& b) {
            return a.depth < b.depth;
        });

        for (const auto& q : quads)
        {
            if (q.textured)
                draw->AddImageQuad(skin, q.p[0], q.p[1], q.p[2], q.p[3], q.uv[0], q.uv[1], q.uv[2], q.uv[3], q.col);
            else
            {
                draw->AddQuadFilled(q.p[0], q.p[1], q.p[2], q.p[3], q.col);
                draw->AddQuad(q.p[0], q.p[1], q.p[2], q.p[3], IM_COL32(0, 0, 0, 36), 1.0f);
            }
        }

        draw_3d_box_half(true);

        if (settings.esp_mode == 0)
        {
            const float r = std::clamp(settings.box_rounding, 0.0f, 10.0f);
            if (settings.box_outline)
                draw->AddRect(ImVec2(box_min.x - 1.2f, box_min.y - 1.2f), ImVec2(box_max.x + 1.2f, box_max.y + 1.2f),
                    IM_COL32(0, 0, 0, 175), r, 0, bt + 1.2f);
            if (settings.gradient_box)
            {
                draw->AddLine(box_min, ImVec2(box_max.x, box_min.y), col_top, bt);
                draw->AddLine(ImVec2(box_min.x, box_max.y), box_max, col_bot, bt);
                draw_gradient_line(box_min, ImVec2(box_min.x, box_max.y), top_vec, bot_vec, bt);
                draw_gradient_line(ImVec2(box_max.x, box_min.y), box_max, top_vec, bot_vec, bt);
            }
            else
            {
                draw->AddRect(box_min, box_max, col_top, r, 0, bt);
            }
            if (settings.box_outline)
                draw->AddRect(ImVec2(box_min.x + 1.0f, box_min.y + 1.0f), ImVec2(box_max.x - 1.0f, box_max.y - 1.0f),
                    IM_COL32(0, 0, 0, 110), std::max(0.f, r - 1.f), 0, 1.0f);
        }
        else if (settings.esp_mode == 1)
        {
            const float cl = std::clamp(settings.corner_length, 0.12f, 0.45f);
            const float lx_len = (box_max.x - box_min.x) * cl;
            const float ly_len = (box_max.y - box_min.y) * cl;
            const ImU32 sh = IM_COL32(0, 0, 0, 190);
            if (settings.box_outline)
            {
                draw->AddLine(ImVec2(box_min.x - 1.f, box_min.y), ImVec2(box_min.x + lx_len, box_min.y), sh, bt + 1.6f);
                draw->AddLine(ImVec2(box_min.x, box_min.y - 1.f), ImVec2(box_min.x, box_min.y + ly_len), sh, bt + 1.6f);
                draw->AddLine(ImVec2(box_max.x + 1.f, box_min.y), ImVec2(box_max.x - lx_len, box_min.y), sh, bt + 1.6f);
                draw->AddLine(ImVec2(box_max.x, box_min.y - 1.f), ImVec2(box_max.x, box_min.y + ly_len), sh, bt + 1.6f);
                draw->AddLine(ImVec2(box_min.x - 1.f, box_max.y), ImVec2(box_min.x + lx_len, box_max.y), sh, bt + 1.6f);
                draw->AddLine(ImVec2(box_min.x, box_max.y + 1.f), ImVec2(box_min.x, box_max.y - ly_len), sh, bt + 1.6f);
                draw->AddLine(ImVec2(box_max.x + 1.f, box_max.y), ImVec2(box_max.x - lx_len, box_max.y), sh, bt + 1.6f);
                draw->AddLine(ImVec2(box_max.x, box_max.y + 1.f), ImVec2(box_max.x, box_max.y - ly_len), sh, bt + 1.6f);
            }
            draw->AddLine(box_min, ImVec2(box_min.x + lx_len, box_min.y), col_top, bt);
            draw->AddLine(box_min, ImVec2(box_min.x, box_min.y + ly_len), col_top, bt);
            draw->AddLine(ImVec2(box_max.x, box_min.y), ImVec2(box_max.x - lx_len, box_min.y), col_top, bt);
            draw->AddLine(ImVec2(box_max.x, box_min.y), ImVec2(box_max.x, box_min.y + ly_len), col_top, bt);
            draw->AddLine(ImVec2(box_min.x, box_max.y), ImVec2(box_min.x + lx_len, box_max.y), col_bot, bt);
            draw->AddLine(ImVec2(box_min.x, box_max.y), ImVec2(box_min.x, box_max.y - ly_len), col_bot, bt);
            draw->AddLine(box_max, ImVec2(box_max.x - lx_len, box_max.y), col_bot, bt);
            draw->AddLine(box_max, ImVec2(box_max.x, box_max.y - ly_len), col_bot, bt);
        }

        if (settings.show_tracers)
        {
            const ImVec2 t_origin = settings.tracer_origin == 1
                ? ImVec2(stage_cx, (stage_min.y + stage_max.y) * 0.5f)
                : ImVec2(stage_cx, stage_max.y - 2.0f);
            const ImVec2 t_target((box_min.x + box_max.x) * 0.5f, box_max.y);
            if (settings.box_outline)
                draw->AddLine(t_origin, t_target, IM_COL32(0, 0, 0, 130), std::max(1.f, bt * 0.7f) + 1.4f);
            draw->AddLine(t_origin, t_target, col_top, std::max(1.f, bt * 0.75f));
        }

        float bottom_offset = 0.0f;
        if (settings.show_health)
        {
            constexpr float demo_ratio = 0.80f;
            ImU32 hp_col = IM_COL32(82, 228, 128, 255);
            if (settings.health_color_mode == 1)
                hp_col = ImGui::ColorConvertFloat4ToU32(ImVec4(
                    settings.health_custom_color[0], settings.health_custom_color[1],
                    settings.health_custom_color[2], std::clamp(settings.health_custom_color[3], 0.1f, 1.0f)));
            else if (settings.health_color_mode == 2)
                hp_col = gui::get_dynamic_color(0);

            if (settings.health_position == 2)
            {
                const float bar_y = box_max.y + 5.0f;
                const float bar_w = std::max(8.0f, box_max.x - box_min.x);
                draw->AddRectFilled(ImVec2(box_min.x - 1.f, bar_y - 1.f), ImVec2(box_max.x + 1.f, bar_y + 5.f),
                    IM_COL32(12, 14, 20, 215), 2.5f);
                draw->AddRectFilled(ImVec2(box_min.x, bar_y), ImVec2(box_min.x + bar_w * demo_ratio, bar_y + 4.f),
                    hp_col, 2.0f);
                if (settings.health_text)
                {
                    const ImVec2 hsz = bold_font->CalcTextSizeA(11.0f, FLT_MAX, 0.f, "16");
                    draw->AddText(bold_font, 11.0f,
                        ImVec2(box_min.x + bar_w * demo_ratio - hsz.x * 0.5f, bar_y + 5.5f), primary, "16");
                    bottom_offset = 19.0f;
                }
                else
                {
                    bottom_offset = 9.0f;
                }
            }
            else
            {
                const float bar_x = settings.health_position == 1 ? (box_max.x + 5.0f) : (box_min.x - 9.0f);
                const float bar_h = std::max(10.0f, box_max.y - box_min.y);
                const float fill_top = box_max.y - bar_h * demo_ratio;
                draw->AddRectFilled(ImVec2(bar_x - 1.f, box_min.y - 1.f), ImVec2(bar_x + 5.f, box_max.y + 1.f),
                    IM_COL32(12, 14, 20, 215), 2.5f);
                draw->AddRectFilled(ImVec2(bar_x, fill_top), ImVec2(bar_x + 4.f, box_max.y), hp_col, 2.0f);
                if (settings.health_text)
                {
                    const ImVec2 hsz = bold_font->CalcTextSizeA(11.0f, FLT_MAX, 0.f, "16");
                    const float hx = settings.health_position == 1 ? (bar_x + 7.f) : (bar_x - hsz.x - 3.f);
                    draw->AddText(bold_font, 11.0f, ImVec2(hx, fill_top - hsz.y * 0.45f), primary, "16");
                }
            }
        }

        if (settings.show_names)
        {
            const char* player_name = state.cached_player_name.empty() ? "Player" : state.cached_player_name.c_str();
            const ImVec2 extent = bold_font->CalcTextSizeA(12.5f, FLT_MAX, 0.0f, player_name);
            const float tx = (box_min.x + box_max.x) * 0.5f - extent.x * 0.5f;
            const float ty = box_min.y - extent.y - 6.0f;
            if (settings.name_background)
                draw->AddRectFilled(ImVec2(tx - 5.f, ty - 2.f), ImVec2(tx + extent.x + 5.f, ty + extent.y + 2.f),
                    IM_COL32(10, 12, 18, 205), 4.0f);
            else
                draw->AddText(bold_font, 12.5f, ImVec2(tx + 1.f, ty + 1.f), IM_COL32(0, 0, 0, 200), player_name);
            draw->AddText(bold_font, 12.5f, ImVec2(tx, ty), primary, player_name);
        }

        if (settings.show_distance)
        {
            const char* dist_txt = "4.2m";
            const ImVec2 ds = bold_font->CalcTextSizeA(11.5f, FLT_MAX, 0.0f, dist_txt);
            const float dx = (box_min.x + box_max.x) * 0.5f - ds.x * 0.5f;
            const float dy = box_max.y + 4.0f + bottom_offset;
            if (settings.name_background)
                draw->AddRectFilled(ImVec2(dx - 4.f, dy - 1.5f), ImVec2(dx + ds.x + 4.f, dy + ds.y + 1.5f),
                    IM_COL32(10, 12, 18, 190), 3.5f);
            else
                draw->AddText(bold_font, 11.5f, ImVec2(dx + 1.f, dy + 1.f), IM_COL32(0, 0, 0, 195), dist_txt);
            draw->AddText(bold_font, 11.5f, ImVec2(dx, dy), secondary, dist_txt);
        }

        if (stage_hovered && !stage_dragging)
        {
            const char* hint = "Drag to orbit  /  Double-click reset";
            constexpr float hint_size = 11.0f;
            const ImVec2 extent = bold_font->CalcTextSizeA(hint_size, FLT_MAX, 0.0f, hint);
            const ImVec2 pill_min(stage_cx - extent.x * 0.5f - 8.0f, stage_max.y - 24.0f);
            const ImVec2 pill_max(stage_cx + extent.x * 0.5f + 8.0f, stage_max.y - 6.0f);
            draw->AddRectFilled(pill_min, pill_max, IM_COL32(8, 8, 12, 224), 5.0f);
            gui::control_draw::centered_label(draw, bold_font, hint_size, pill_min, pill_max, secondary, hint, ImVec2(4.f, 2.f));
        }

        draw->PopClipRect();

        // Bottom summary chips
        const char* style_name = settings.esp_mode == 0 ? "2D Box"
            : (settings.esp_mode == 1 ? "Corners" : (settings.esp_mode == 2 ? "3D Box" : "None"));
        const char* hp_name = !settings.show_health ? "Hidden"
            : (settings.health_position == 0 ? "Left" : (settings.health_position == 1 ? "Right" : "Bottom"));
        const char* fx_name = settings.show_tracers ? "Tracers"
            : (settings.gradient_box ? "Gradient" : (settings.box_fill ? "Filled" : "Clean"));

        struct metric { const char* name; const char* value; };
        const metric metrics[] = {
            { "Style", style_name },
            { "Health", hp_name },
            { "Effects", fx_name }
        };
        float metric_x = position.x + 12.0f;
        const float chip_width = (size.x - 36.f) / 3.f;
        for (const metric& value : metrics)
        {
            const ImVec2 chip(metric_x, position.y + 334.0f);
            const ImVec2 chip_max(metric_x + chip_width, position.y + 382.0f);
            draw->AddRectFilled(chip, chip_max, IM_COL32(17, 17, 22, 255), 7.0f);
            draw->AddRect(chip, chip_max, IM_COL32(255, 255, 255, 14), 7.0f);
            const ImVec4 chip_clip(chip.x + 6.0f, chip.y + 4.0f, chip_max.x - 6.0f, chip_max.y - 4.0f);
            draw->AddText(bold_font, 11.0f, ImVec2(chip.x + 8.0f, chip.y + 7.0f), muted, value.name, nullptr, 0.0f, &chip_clip);
            draw->AddText(bold_font, 12.8f, ImVec2(chip.x + 8.0f, chip.y + 25.0f), primary, value.value, nullptr, 0.0f, &chip_clip);
            metric_x += chip_width + 6.f;
        }
        char footer[64]{};
        std::snprintf(footer, sizeof(footer), "Width %.1f  /  Opacity %d%%  /  Range %.0fm",
            settings.box_thickness, static_cast<int>(top_vec.w * 100.0f), settings.max_distance);
        const ImVec4 foot_clip(position.x + 12.0f, position.y + 392.0f, position.x + size.x - 12.f, position.y + 416.0f);
        draw->AddText(bold_font, 11.8f, ImVec2(position.x + 14.0f, position.y + 396.0f), muted, footer, nullptr, 0.0f, &foot_clip);
    }
