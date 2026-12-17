#include "glow_esp.hpp"
#include "chams_model.hpp"
#include "../../services/game/anti_bot_service.hpp"
#include "../../services/game/client_bridge.hpp"
#include "../../services/game/client_context.hpp"
#include "../../services/game/render_frame_cache.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../cache/cache.hpp"
#include "../../platform/adapter/game_adapter.hpp"
#include "../../friends/friends.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/ui_state.hpp"
#include "../../ui/settings_renderer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <vector>

namespace glow_detail
{
    constexpr double pi = 3.14159265358979323846;
    struct point { double x, y, z; };
    point operator+(point a, point b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    point operator-(point a, point b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    point operator*(point a, double s) { return {a.x * s, a.y * s, a.z * s}; }
    double dot(point a, point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    point cross(point a, point b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    bool finite(point p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
    float lerp_angle(float a, float b, float t) { return a + std::remainder(b - a, 360.f) * t; }

    point rotate(point p, double x, double y, double z)
    {
        p = {p.x, p.y * std::cos(x) - p.z * std::sin(x), p.y * std::sin(x) + p.z * std::cos(x)};
        p = {p.x * std::cos(y) + p.z * std::sin(y), p.y, -p.x * std::sin(y) + p.z * std::cos(y)};
        return {p.x * std::cos(z) - p.y * std::sin(z), p.x * std::sin(z) + p.y * std::cos(z), p.z};
    }

    ImVec4 lerp_color(const ImVec4& a, const ImVec4& b, float t)
    {
        t = std::clamp(t, 0.f, 1.f);
        return {
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
            a.w + (b.w - a.w) * t
        };
    }

    ImVec4 health_color(float ratio)
    {
        ratio = std::clamp(ratio, 0.f, 1.f);
        const ImVec4 low(0.96f, 0.25f, 0.36f, 1.f);
        const ImVec4 mid(0.98f, 0.78f, 0.22f, 1.f);
        const ImVec4 high(0.20f, 0.90f, 0.48f, 1.f);
        return ratio < 0.5f ? lerp_color(low, mid, ratio * 2.f) : lerp_color(mid, high, (ratio - 0.5f) * 2.f);
    }

    struct cuboid { point low, high; };
    struct part
    {
        chams_model::Part object{nullptr, true};
        std::vector<cuboid> boxes;
    };
    struct model
    {
        chams_model::Model object{nullptr, true};
#if ONESTEP_MINECRAFT_VERSION >= 12104
        chams_model::RenderState pose{nullptr, true};
#endif
        std::array<part, 6> parts;
    };
    struct face
    {
        std::vector<ImVec2> vertices;
        double depth = 0.0;
        ImU32 color = 0;
    };
    struct silhouette_edge
    {
        ImVec2 a, b;
        ImVec4 color;
        float radius = 10.f;
        float pulse = 1.f;
    };
    struct runtime
    {
        jni::object_wrapper resource_map{nullptr, true};
        std::array<model, 2> models;
        std::vector<face> faces;
        std::vector<silhouette_edge> edges;
        bool vanilla_bridge_active = false;
        void clear()
        {
            models = {};
            resource_map.clear_ref();
            faces.clear();
            edges.clear();
        }
    };

    float cross2(ImVec2 a, ImVec2 b) { return a.x * b.y - a.y * b.x; }
    ImVec2 subtract(ImVec2 a, ImVec2 b) { return {a.x - b.x, a.y - b.y}; }
    bool inside(const std::vector<ImVec2>& polygon, ImVec2 p)
    {
        for (std::size_t i = 0; i < polygon.size(); ++i)
        {
            const auto a = polygon[i], b = polygon[(i + 1) % polygon.size()];
            if (cross2(subtract(b, a), subtract(p, a)) < -.001f) return false;
        }
        return true;
    }
    bool close(ImVec2 a, ImVec2 b)
    {
        const auto d = subtract(a, b);
        return d.x * d.x + d.y * d.y < .04f;
    }

    void append_silhouette(runtime& state, std::size_t first,
        const ImVec4& top_color, const ImVec4& bottom_color,
        float radius, float pulse, const ImGuiViewport& viewport)
    {
        const std::size_t end = state.faces.size();
        const std::size_t first_edge = state.edges.size();
        if (first == end) return;

        float low = viewport.Pos.y + viewport.Size.y;
        float high = viewport.Pos.y;
        for (std::size_t i = first; i < end; ++i)
            for (const auto p : state.faces[i].vertices) { low = std::min(low, p.y); high = std::max(high, p.y); }

        const float span = std::max(1.f, high - low);
        // Scale glow spread down for distant players so they stay crisp.
        radius = std::min(radius, std::max(1.5f, span * 0.10f));

        for (std::size_t i = first; i < end; ++i)
        {
            const auto& polygon = state.faces[i].vertices;
            for (std::size_t edge = 0; edge < polygon.size(); ++edge)
            {
                const ImVec2 a = polygon[edge], b = polygon[(edge + 1) % polygon.size()];
                const auto direction = subtract(b, a);
                const float length = std::hypot(direction.x, direction.y);
                if (length < .25f) continue;

                // Ignore edges lying on the clipped viewport boundary.
                if ((std::abs(a.x - viewport.Pos.x) < .1f && std::abs(b.x - viewport.Pos.x) < .1f) ||
                    (std::abs(a.x - viewport.Pos.x - viewport.Size.x) < .1f && std::abs(b.x - viewport.Pos.x - viewport.Size.x) < .1f) ||
                    (std::abs(a.y - viewport.Pos.y) < .1f && std::abs(b.y - viewport.Pos.y) < .1f) ||
                    (std::abs(a.y - viewport.Pos.y - viewport.Size.y) < .1f && std::abs(b.y - viewport.Pos.y - viewport.Size.y) < .1f))
                    continue;

                std::vector<float> splits{0.f, 1.f};
                for (std::size_t j = first; j < end; ++j)
                {
                    if (j == i) continue;
                    const auto& other = state.faces[j].vertices;
                    for (std::size_t k = 0; k < other.size(); ++k)
                    {
                        const auto c = other[k], s = subtract(other[(k + 1) % other.size()], c);
                        const float denominator = cross2(direction, s);
                        if (std::abs(denominator) < .0001f) continue;
                        const auto offset = subtract(c, a);
                        const float t = cross2(offset, s) / denominator;
                        const float u = cross2(offset, direction) / denominator;
                        if (t > .0001f && t < .9999f && u >= 0.f && u <= 1.f) splits.push_back(t);
                    }
                }
                std::sort(splits.begin(), splits.end());
                splits.erase(std::unique(splits.begin(), splits.end(),
                    [](float x, float y) { return std::abs(x - y) < .0001f; }), splits.end());

                for (std::size_t k = 1; k < splits.size(); ++k)
                {
                    const float t = (splits[k - 1] + splits[k]) * .5f;
                    const ImVec2 probe(
                        a.x + direction.x * t + direction.y / length * .35f,
                        a.y + direction.y * t - direction.x / length * .35f);
                    bool covered = false;
                    for (std::size_t j = first; j < end && !covered; ++j)
                        if (j != i) covered = inside(state.faces[j].vertices, probe);
                    if (covered) continue;

                    const ImVec2 p(a.x + direction.x * splits[k - 1], a.y + direction.y * splits[k - 1]);
                    const ImVec2 q(a.x + direction.x * splits[k], a.y + direction.y * splits[k]);
                    if (close(p, q)) continue;

                    bool duplicate = false;
                    for (std::size_t j = first_edge; j < state.edges.size() && !duplicate; ++j)
                    {
                        const auto& previous = state.edges[j];
                        duplicate = (close(previous.a, p) && close(previous.b, q)) ||
                                    (close(previous.a, q) && close(previous.b, p));
                    }
                    if (!duplicate)
                    {
                        const float mid_y = (p.y + q.y) * 0.5f;
                        const float grad_t = std::clamp((mid_y - low) / span, 0.f, 1.f);
                        state.edges.push_back({p, q, lerp_color(top_color, bottom_color, grad_t), radius, pulse});
                    }
                }
            }
        }
    }

    void draw_styled_glow(ImDrawList& draw, const std::vector<silhouette_edge>& edges,
        float strength, float outline_width)
    {
        // Multi-layer exponential falloff outer neon aura (shader-independent).
        constexpr int layers = 10;
        for (int layer = layers; layer >= 1; --layer)
        {
            const float t = static_cast<float>(layer) / static_cast<float>(layers);
            const float falloff = (1.f - t) * (1.f - t);
            for (const auto& edge : edges)
            {
                ImVec4 c = edge.color;
                c.w *= strength * edge.pulse * (0.015f + 0.115f * falloff);
                draw.AddLine(edge.a, edge.b, ImGui::ColorConvertFloat4ToU32(c),
                    outline_width + 2.2f * edge.radius * t);
            }
        }
        // Luminous core rim blended slightly toward white for crisp GrimUI bloom.
        const ImVec4 white(1.f, 1.f, 1.f, 1.f);
        for (const auto& edge : edges)
        {
            ImVec4 core = lerp_color(edge.color, white, 0.28f);
            core.w = std::clamp(edge.color.w * strength * (0.72f + 0.28f * edge.pulse), 0.f, 1.f);
            draw.AddLine(edge.a, edge.b, ImGui::ColorConvertFloat4ToU32(core), outline_width);
        }
    }

    bool bake(model& output, const chams_model::Loader& loader, bool slim)
    {
        model candidate;
        auto layer = slim ? chams_model::Layers{}.PLAYER_SLIM.get() : chams_model::Layers{}.PLAYER.get();
        auto root = layer ? loader.getModelPart.call(layer) : chams_model::Part{};
        if (platform::jni_context::clear_exception() || !root || !root.getChild.is_valid()) return false;
        chams_model::Model empty;
        if (!empty.constructor.is_valid()) return false;
        const jboolean thin = slim ? JNI_TRUE : JNI_FALSE;
        candidate.object = chams_model::Model::new_object(&chams_model::Model::constructor, root, thin);
        if (platform::jni_context::clear_exception() || !candidate.object || !candidate.object.setAngles.is_valid()) return false;
#if ONESTEP_MINECRAFT_VERSION < 12104
        if (!candidate.object.animateModel.is_valid() ||
            !candidate.object.sneaking.is_valid() || !candidate.object.handSwingProgress.is_valid() ||
            !candidate.object.child.is_valid() || !candidate.object.riding.is_valid()) return false;
#endif
        const char* names[]{"head", "body", "right_arm", "left_arm", "right_leg", "left_leg"};
        for (int index = 0; index < 6; ++index)
        {
            jni::frame frame{48};
            auto& part = candidate.parts[index];
            part.object = root.getChild.call(maps::String::create(names[index]));
            if (platform::jni_context::clear_exception() || !part.object || !part.object.cuboids.is_valid() ||
                !part.object.pivotX.is_valid() || !part.object.pivotY.is_valid() || !part.object.pivotZ.is_valid() ||
                !part.object.pitch.is_valid() || !part.object.yaw.is_valid() || !part.object.roll.is_valid()) return false;
            auto boxes = part.object.cuboids.get();
            auto array = boxes ? boxes.toArray.call() : jni::array<maps::Object>{nullptr};
            if (platform::jni_context::clear_exception() || !array) return false;
            for (const auto& box : array.to_vector())
            {
                chams_model::Cuboid c(box.object_instance, false);
                if (!c.minX.is_valid() || !c.minY.is_valid() || !c.minZ.is_valid() ||
                    !c.maxX.is_valid() || !c.maxY.is_valid() || !c.maxZ.is_valid()) return false;
                cuboid b{{c.minX.get(), c.minY.get(), c.minZ.get()}, {c.maxX.get(), c.maxY.get(), c.maxZ.get()}};
                if (platform::jni_context::clear_exception() || !finite(b.low) || !finite(b.high)) return false;
                part.boxes.push_back(b);
            }
        }
        output = std::move(candidate);
        return true;
    }

    template <typename Distance>
    std::vector<point> clip(const std::vector<point>& input, Distance distance)
    {
        std::vector<point> out;
        if (input.empty()) return out;
        out.reserve(input.size() + 1);
        point a = input.back();
        double da = distance(a);
        for (point b : input)
        {
            const double db = distance(b);
            if ((da >= 0) != (db >= 0)) out.push_back(a + (b - a) * (da / (da - db)));
            if (db >= 0) out.push_back(b);
            a = b;
            da = db;
        }
        return out;
    }

    struct camera
    {
        point position, right, up, forward;
        ImVec2 origin, size;
        double focal;
        point view(point p) const { const auto d = p - position; return {dot(d, right), dot(d, up), dot(d, forward)}; }
    };

    void append_box(runtime& state, const std::array<point, 8>& world, const camera& cam,
        const ImVec4& tint_color)
    {
        constexpr int sides[6][4]{{0, 3, 2, 1}, {4, 5, 6, 7}, {0, 4, 7, 3}, {1, 2, 6, 5}, {0, 1, 5, 4}, {3, 7, 6, 2}};
        for (const auto& side : sides)
        {
            const auto a = world[side[0]], b = world[side[1]], c = world[side[2]];
            auto normal = cross(b - a, c - a);
            const double length = std::sqrt(dot(normal, normal));
            if (length < 1e-9 || dot(normal, cam.position - a) <= 0) continue;
            normal = normal * (1. / length);
            std::vector<point> polygon;
            for (int index : side) polygon.push_back(cam.view(world[index]));
            polygon = clip(polygon, [](point p) { return p.z - .05; });
            if (polygon.size() < 3) continue;
            double depth = 0;
            for (auto& p : polygon)
            {
                depth += p.z;
                p = {cam.origin.x + cam.size.x * .5 + p.x * cam.focal / p.z,
                     cam.origin.y + cam.size.y * .5 - p.y * cam.focal / p.z, p.z};
            }
            depth /= polygon.size();
            polygon = clip(polygon, [&](point p) { return p.x - cam.origin.x; });
            polygon = clip(polygon, [&](point p) { return cam.origin.x + cam.size.x - p.x; });
            polygon = clip(polygon, [&](point p) { return p.y - cam.origin.y; });
            polygon = clip(polygon, [&](point p) { return cam.origin.y + cam.size.y - p.y; });
            if (polygon.size() < 3) continue;

            face output;
            output.depth = depth;
            double area = 0;
            for (std::size_t i = 0; i < polygon.size(); ++i)
            {
                const auto p = polygon[i], q = polygon[(i + 1) % polygon.size()];
                if (!finite(p)) return;
                area += p.x * q.y - q.x * p.y;
                output.vertices.emplace_back(static_cast<float>(p.x), static_cast<float>(p.y));
            }
            if (std::abs(area) < .1) continue;
            if (area < 0) std::reverse(output.vertices.begin(), output.vertices.end());
            const float shade = static_cast<float>(.82 + .18 * std::max(0., dot(normal, point{-.4, .8, -.25})));
            output.color = ImGui::ColorConvertFloat4ToU32({tint_color.x * shade, tint_color.y * shade, tint_color.z * shade, tint_color.w});
            state.faces.push_back(std::move(output));
        }
    }

    void append_model(runtime& state, model& mdl, point position, float body_yaw, const camera& cam,
        const ImVec4& tint_color)
    {
        for (const auto& part : mdl.parts)
        {
            point pivot{part.object.pivotX.get(), part.object.pivotY.get(), part.object.pivotZ.get()};
            const double pitch = part.object.pitch.get(), yaw = part.object.yaw.get(), roll = part.object.roll.get();
            if (platform::jni_context::clear_exception() || !finite(pivot) ||
                !std::isfinite(pitch) || !std::isfinite(yaw) || !std::isfinite(roll)) continue;
            for (const auto& box : part.boxes)
            {
                std::array<point, 8> vertices{{
                    {box.low.x, box.low.y, box.low.z}, {box.high.x, box.low.y, box.low.z},
                    {box.high.x, box.high.y, box.low.z}, {box.low.x, box.high.y, box.low.z},
                    {box.low.x, box.low.y, box.high.z}, {box.high.x, box.low.y, box.high.z},
                    {box.high.x, box.high.y, box.high.z}, {box.low.x, box.high.y, box.high.z}}};
                for (auto& p : vertices)
                {
                    p = (rotate(p, pitch, yaw, roll) + pivot) * (1. / 16.);
                    p = {-p.x * .9375, (1.501 - p.y) * .9375, p.z * .9375};
                    p = rotate(p, 0, (180. - body_yaw) * pi / 180., 0) + position;
                }
                append_box(state, vertices, cam, tint_color);
            }
        }
    }

    void append_fallback_bounds(runtime& state, const maps::Entity& entity, point lerped_pos,
        const camera& cam, const ImVec4& tint_color)
    {
        maps::Box bb = entity.get_bounding_box();
        if (!bb || platform::jni_context::clear_exception()) return;
        const auto cur = entity.get_position();
        const point shift{lerped_pos.x - cur.x, lerped_pos.y - cur.y, lerped_pos.z - cur.z};
        const point lo{bb.minX.get() + shift.x, bb.minY.get() + shift.y, bb.minZ.get() + shift.z};
        const point hi{bb.maxX.get() + shift.x, bb.maxY.get() + shift.y, bb.maxZ.get() + shift.z};
        if (platform::jni_context::clear_exception() || !finite(lo) || !finite(hi)) return;
        std::array<point, 8> vertices{{
            {lo.x, lo.y, lo.z}, {hi.x, lo.y, lo.z},
            {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z},
            {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z},
            {hi.x, hi.y, hi.z}, {lo.x, hi.y, hi.z}}};
        append_box(state, vertices, cam, tint_color);
    }
}

namespace {
    struct glow_record {
        jobject entity=nullptr;
        jboolean original=JNI_FALSE, written=JNI_TRUE;
        bool applied=false;
        std::uint64_t seen=0;
    };
    // IDs are scoped by glow_world; Java identity also guards ID reuse.
    std::map<int,glow_record> glow_records;
    jobject glow_world=nullptr;
    std::uint64_t glow_generation=0;
    bool restore_native_glow(glow_record& record,bool restore)
    {
        if (!restore || !record.applied) return true;
        try {
            maps::Entity entity(record.entity,false);
            auto current=entity.getFlag(6);
            if (platform::jni_context::clear_exception()) return false;
            if (current==record.written) entity.setFlag(6,record.original);
            return !platform::jni_context::clear_exception();
        } catch (...) { platform::jni_context::clear_exception(); return false; }
    }
    void release_native_glow(bool restore,bool final)
    {
        auto* env=jni::get_env(); if (!env) return;
        jni::frame frame{};
        for (auto it=glow_records.begin();it!=glow_records.end();) {
            if (restore_native_glow(it->second,restore) || final) {
                env->DeleteGlobalRef(it->second.entity); it=glow_records.erase(it);
            } else ++it;
        }
        if (glow_records.empty() && glow_world) { env->DeleteGlobalRef(glow_world); glow_world=nullptr; }
    }
}

modules::glow_esp::glow_esp() : module("glow esp", "Visual"), state_(std::make_unique<glow_detail::runtime>()) {}
modules::glow_esp::~glow_esp() = default;

void modules::glow_esp::run(::cache& cache)
{
    if constexpr (mc::target.build_id==12111)
        if (!native_fallback_.load(std::memory_order_acquire)) return;
    auto* env=jni::get_env();
    if (!env || !cache.is_valid() || !cache.world || !cache.player) return;
    jni::frame frame{};
    try {
        if (glow_world && !env->IsSameObject(glow_world,cache.world.object_instance))
            release_native_glow(false,true);
        if (!glow_world) glow_world=env->NewGlobalRef(cache.world.object_instance);
        if (!glow_world || platform::jni_context::clear_exception()) return;
        auto iterable=platform::adapter::get().get_players(cache.world);
        if (!iterable) return;
        maps::Iterable collection(iterable.object_instance,false);
        auto iterator=collection.iterator.call();
        if (!iterator || platform::jni_context::clear_exception()) return;
        if (++glow_generation==0) { // Avoid a generation collision after wrap.
            for (auto& [id,record]:glow_records) record.seen=0;
            ++glow_generation;
        }
        while (iterator.hasNext.call()==JNI_TRUE) {
            auto object=iterator.next.call();
            if (platform::jni_context::clear_exception()) return; // Incomplete scan cannot retire owners.
            maps::Entity entity(object.object_instance,false);
            if (!entity || entity.is_same_object(cache.player) ||
                !entity.is_instance_of<maps::PlayerEntity>() || entity.isAlive.call()==JNI_FALSE ||
                services::anti_bot::is_bot(entity)) continue;
            const int id=entity.getId.call();
            if (platform::jni_context::clear_exception()) return;
            auto found=glow_records.find(id);
            if (found!=glow_records.end() && !env->IsSameObject(found->second.entity,entity.object_instance)) {
                // Reused numeric ID: finish the old object's undo before ownership changes.
                if (!restore_native_glow(found->second,true)) { found->second.seen=glow_generation; continue; }
                env->DeleteGlobalRef(found->second.entity); glow_records.erase(found); found=glow_records.end();
            }
            if (found==glow_records.end()) {
                const auto original=entity.getFlag(6);
                if (platform::jni_context::clear_exception() || original==JNI_TRUE) continue;
                auto owned=env->NewGlobalRef(entity.object_instance);
                if (!owned || platform::jni_context::clear_exception()) continue;
                try { found=glow_records.emplace(id,glow_record{owned,original,JNI_TRUE,false,0}).first; }
                catch (...) { env->DeleteGlobalRef(owned); throw; }
            }
            auto& record=found->second; record.seen=glow_generation;
            if (record.applied) continue;
            // A failed first write is retried. If someone else enabled glow
            // before retry, leave that value alone and abandon our pending owner.
            if (entity.getFlag(6)==JNI_TRUE) {
                if (platform::jni_context::clear_exception()) continue;
                env->DeleteGlobalRef(record.entity); glow_records.erase(found); continue;
            }
            if (platform::jni_context::clear_exception()) continue;
            entity.setFlag(6,JNI_TRUE);
            record.applied=!platform::jni_context::clear_exception();
        }
        if (platform::jni_context::clear_exception()) return;
        for (auto it=glow_records.begin();it!=glow_records.end();) {
            if (it->second.seen==glow_generation || !restore_native_glow(it->second,true)) { ++it; continue; }
            env->DeleteGlobalRef(it->second.entity); it=glow_records.erase(it);
        }
    } catch (...) { platform::jni_context::clear_exception(); }
}

void modules::glow_esp::on_disable(::cache&)
{
    reset_requested_.store(true,std::memory_order_release);
    release_native_glow(true,false);
}
void modules::glow_esp::maintenance(::cache&)
{
    if (!enabled || settings_.read().mode == 0)
        release_native_glow(true,false);
}
void modules::glow_esp::on_worker_shutdown(::cache&) { release_native_glow(true,true); }

void modules::glow_esp::render_overlay()
{
    if (!platform::jni_context::bind_current_thread()) return;
    namespace bridge = services::game::client_bridge;
    struct clear_on_exit { ~clear_on_exit() { platform::jni_context::clear_exception(); } } cleanup;

    const auto config = settings_.read();
    if (reset_requested_.exchange(false, std::memory_order_acq_rel) || !enabled || gui::loader_visible || gui::should_unload)
    {
        state_->clear();
        if constexpr (mc::target.build_id == 12111)
        {
            if (state_->vanilla_bridge_active)
            {
                if (!bridge::release_glow()) { reset_requested_.store(true, std::memory_order_release); return; }
                state_->vanilla_bridge_active = false;
            }
        }
        if (!enabled || gui::loader_visible || gui::should_unload) return;
    }

    // Mode 1: Classic Minecraft spectral white outline via ClientBridge (1.21.11) or native worker fallback.
    if (config.mode == 1)
    {
        state_->clear();
        if constexpr (mc::target.build_id != 12111) return;
        if (native_fallback_.load(std::memory_order_acquire)) return;
        try {
            jni::frame frame{80};
            bridge::glow_snapshot observed;
            const auto backend = bridge::capture_glow(observed);
            if (backend == services::game::hybrid::result::native_fallback) { native_fallback_.store(true, std::memory_order_release); return; }
            if (backend != services::game::hybrid::result::ready) { bridge::release_glow(); state_->vanilla_bridge_active = false; return; }
            std::vector<bool> allowed(observed.count, false);
            for (int i = 0; i < observed.count; ++i) {
                jni::frame candidate_frame{16};
                auto raw = jni::get_env()->GetObjectArrayElement(observed.players, i);
                if (platform::jni_context::clear_exception()) { bridge::release_glow(); state_->vanilla_bridge_active = false; return; }
                maps::Entity entity(raw, false);
                allowed[i] = entity && !services::anti_bot::is_bot(entity);
            }
            if (bridge::apply_glow(observed, allowed)) state_->vanilla_bridge_active = true;
            else { bridge::release_glow(); state_->vanilla_bridge_active = false; }
        } catch (...) { platform::jni_context::clear_exception(); bridge::release_glow(); state_->vanilla_bridge_active = false; }
        return;
    }

    // Mode 0: OneStep / GrimUI Styled 3D Silhouette Glow ESP (theme, custom, health, friend colors).
    if constexpr (mc::target.build_id == 12111)
    {
        native_fallback_.store(false, std::memory_order_release);
        if (state_->vanilla_bridge_active)
        {
            if (bridge::release_glow()) state_->vanilla_bridge_active = false;
        }
    }

    using namespace glow_detail;
    try
    {
        jni::frame frame{128};
        services::game::client_context context;
        if (!services::game::capture_client_context(context, true, false)) { state_->clear(); return; }
        if (context.screen) return;

        if (!std::isfinite(config.glow_strength) || !std::isfinite(config.glow_radius) ||
            !std::isfinite(config.outline_width) || !std::isfinite(config.inner_tint))
            return;

        const float glow_strength = std::clamp(config.glow_strength, 0.15f, 1.0f);
        const float glow_radius = std::clamp(config.glow_radius, 3.0f, 24.0f);
        const float outline_width = std::clamp(config.outline_width, 0.8f, 3.0f);
        const float inner_tint = std::clamp(config.inner_tint, 0.0f, 0.45f);
        const bool reduce_motion = gui::ui_state::get_preferences().reduce_motion;
        const double now_sec = ImGui::GetTime();

        auto& adapter = platform::adapter::get();
        const auto& cam_snap = services::game::render_frame_cache::get_camera(context);
        const float delta = std::clamp(cam_snap.tick_delta, 0.f, 1.f);
        const auto& source = cam_snap.camera;
        if (!source.valid || !std::isfinite(source.fov) || source.fov <= 1 || source.fov >= 179 ||
            !std::isfinite(source.yaw) || !std::isfinite(source.pitch))
            return;

        const auto* viewport = ImGui::GetMainViewport();
        if (!viewport || viewport->Size.y <= 0 || !std::isfinite(delta)) return;

        const double yaw = source.yaw * pi / 180., pitch = source.pitch * pi / 180.;
        camera cam{{source.pos.x, source.pos.y, source.pos.z},
            {-std::cos(yaw), 0, -std::sin(yaw)},
            {-std::sin(yaw) * std::sin(pitch), std::cos(pitch), std::cos(yaw) * std::sin(pitch)},
            {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), std::cos(yaw) * std::cos(pitch)},
            viewport->Pos, viewport->Size, viewport->Size.y / (2 * std::tan(source.fov * pi / 360.))};
        if (!finite(cam.position)) return;

        auto loader = chams_model::Client(context.instance.object_instance, false).getEntityModelLoader.call();
        auto resource_map = loader ? loader.modelParts.get() : chams_model::Map{};
        if (!platform::jni_context::clear_exception() && loader && resource_map)
        {
            if (!state_->resource_map || !state_->resource_map.is_same_object(resource_map))
            {
                state_->clear();
                state_->resource_map = resource_map;
            }
        }
        else
        {
            platform::jni_context::clear_exception();
        }

        auto players = adapter.get_players(context.world);
        auto array = players ? players.toArray.call() : jni::array<maps::Object>{nullptr};
        if (platform::jni_context::clear_exception() || !array) return;

        state_->faces.clear();
        state_->edges.clear();
        const int count = std::min<int>(array.get_length(), 256);
        for (int index = 0, drawn = 0; index < count && drawn < 64; ++index)
        {
            jni::frame entity_frame{96};
            maps::Entity entity(jni::get_env()->GetObjectArrayElement(static_cast<jobjectArray>(array.object_instance), index), false);
            if (!entity || entity.is_same_object(context.player) || !entity.is_instance_of<maps::PlayerEntity>() ||
                entity.isAlive.call() != JNI_TRUE ||
                (!config.show_invisible && entity.isInvisible.call() == JNI_TRUE) ||
                platform::jni_context::clear_exception())
            {
                platform::jni_context::clear_exception();
                continue;
            }

            const bool is_friend = friends::is_friend(entity);
            if (config.ignore_friends && is_friend) continue;
            if (services::anti_bot::is_bot(entity)) continue;

            auto lerped = entity.getLerpedPos.call(delta);
            if (!lerped || platform::jni_context::clear_exception()) continue;
            const auto p = lerped.to_vector3d();
            point position{p.x, p.y, p.z};
            if (!finite(position)) continue;

            chams_model::Living local(context.player.object_instance, false);
            bool visible = true;
            if (local.canSee.is_valid())
            {
                visible = local.canSee.call(entity) == JNI_TRUE;
                if (platform::jni_context::clear_exception()) continue;
            }
            if (!visible && !config.through_walls) continue;

            // Resolve top & bottom gradient colors according to mode / friend / visibility.
            ImVec4 top_col, bot_col;
            if (is_friend && config.friend_color_enabled)
            {
                top_col = {config.friend_color[0], config.friend_color[1], config.friend_color[2], config.friend_color[3]};
                bot_col = lerp_color(top_col, ImVec4(0.15f, 0.55f, 1.0f, top_col.w), 0.25f);
            }
            else if (config.color_mode == 0) // GrimUI Live Theme Gradient
            {
                top_col = gui::get_dynamic_color(index * 16).Value;
                bot_col = gui::get_dynamic_color(index * 16 + 48).Value;
                if (!visible)
                {
                    top_col.w *= 0.78f;
                    bot_col.w *= 0.78f;
                }
            }
            else if (config.color_mode == 2) // Health Gradient
            {
                maps::LivingEntity living_hp(entity.object_instance, false);
                float ratio = 1.f;
                if (living_hp.getHealth.is_valid() && living_hp.getMaxHealth.is_valid())
                {
                    const float hp = living_hp.getHealth.call();
                    const float max_hp = living_hp.getMaxHealth.call();
                    if (!platform::jni_context::clear_exception() && std::isfinite(hp) && std::isfinite(max_hp) && max_hp > 0.f)
                        ratio = std::clamp(hp / max_hp, 0.f, 1.f);
                }
                platform::jni_context::clear_exception();
                top_col = health_color(ratio);
                bot_col = lerp_color(top_col, ImVec4(top_col.x * 0.72f, top_col.y * 0.72f, top_col.z * 0.72f, 1.f), 0.35f);
                if (!visible) { top_col.w *= 0.78f; bot_col.w *= 0.78f; }
            }
            else // Custom Color
            {
                const auto* src = visible ? config.visible_color : config.hidden_color;
                top_col = {src[0], src[1], src[2], src[3]};
                bot_col = {src[0] * 0.82f, src[1] * 0.82f, src[2] * 0.88f, src[3]};
            }

            if (!std::isfinite(top_col.x) || !std::isfinite(top_col.y) || !std::isfinite(top_col.z) || !std::isfinite(top_col.w))
                continue;
            top_col.x = std::clamp(top_col.x, 0.f, 1.f); top_col.y = std::clamp(top_col.y, 0.f, 1.f);
            top_col.z = std::clamp(top_col.z, 0.f, 1.f); top_col.w = std::clamp(top_col.w, 0.f, 1.f);
            bot_col.x = std::clamp(bot_col.x, 0.f, 1.f); bot_col.y = std::clamp(bot_col.y, 0.f, 1.f);
            bot_col.z = std::clamp(bot_col.z, 0.f, 1.f); bot_col.w = std::clamp(bot_col.w, 0.f, 1.f);

            const float pulse_factor = (config.pulse && !reduce_motion)
                ? (0.80f + 0.20f * static_cast<float>(std::sin(now_sec * 2.6 + static_cast<double>(index) * 0.7)))
                : 1.0f;

            ImVec4 face_tint = lerp_color(top_col, bot_col, 0.5f);
            face_tint.w *= inner_tint * (visible ? 1.0f : 0.75f);

            maps::LivingEntity living(entity.object_instance, false);
            const bool special_pose = living.isFallFlying.call() || entity.isSwimming.call() ||
                                      living.isSleeping.call() || entity.hasVehicle.call();
            if (platform::jni_context::clear_exception()) continue;

            const auto first_face = state_->faces.size();
            bool modeled = false;
            if (!special_pose && loader && resource_map)
            {
                bool slim = false;
                auto skin = chams_model::PlayerSkin(entity.object_instance, false).getSkinTextures.call();
                auto skin_model = skin ? skin.model.call() : chams_model::SkinModel{};
                auto name = skin_model ? skin_model.name.call() : maps::String{};
                if (name) slim = name.to_string() == "SLIM";
                platform::jni_context::clear_exception();

                auto& mdl = state_->models[slim ? 1 : 0];
                if (mdl.object || bake(mdl, loader, slim))
                {
                    chams_model::Living pose(entity.object_instance, false);
                    if (pose.bodyYaw.is_valid() && pose.prevBodyYaw.is_valid() && pose.headYaw.is_valid() &&
                        pose.prevHeadYaw.is_valid() && pose.limbAnimator.is_valid() &&
                        pose.isInSneakingPose.is_valid() && pose.getHandSwingProgress.is_valid())
                    {
                        auto limb = pose.limbAnimator.get();
                        if (limb && limb.getPos.is_valid() && limb.getSpeed.is_valid())
                        {
                            const float body = lerp_angle(pose.prevBodyYaw.get(), pose.bodyYaw.get(), delta);
                            const float head = lerp_angle(pose.prevHeadYaw.get(), pose.headYaw.get(), delta);
                            const float head_pitch = entity.prevPitch.get() + (entity.pitch.get() - entity.prevPitch.get()) * delta;
                            const float limb_pos = limb.getPos.call(delta);
                            const float speed = std::clamp(limb.getSpeed.call(delta), 0.f, 1.f);
                            const float age = static_cast<float>(entity.age.get()) + delta;
                            const jboolean crouching = pose.isInSneakingPose.call();
                            if (!platform::jni_context::clear_exception() && std::isfinite(body) &&
                                std::isfinite(head) && std::isfinite(head_pitch) &&
                                std::isfinite(limb_pos) && std::isfinite(speed))
                            {
#if ONESTEP_MINECRAFT_VERSION >= 12104
                                auto dispatcher = context.instance.entityRenderDispatcher.get();
                                auto renderer = chams_model::Dispatcher(dispatcher.object_instance, false).getRenderer.call(entity);
                                if (renderer && !platform::jni_context::clear_exception())
                                {
                                    if (!mdl.pose) mdl.pose = renderer.createRenderState.call();
                                    if (mdl.pose && !platform::jni_context::clear_exception())
                                    {
                                        renderer.updateRenderState.call(entity, mdl.pose, delta);
                                        if (!platform::jni_context::clear_exception())
                                        {
                                            mdl.object.setAngles.call(chams_model::PlayerPose(mdl.pose.object_instance, false));
                                            modeled = !platform::jni_context::clear_exception();
                                        }
                                    }
                                }
#else
                                mdl.object.child.set(JNI_FALSE);
                                mdl.object.riding.set(JNI_FALSE);
                                mdl.object.sneaking.set(crouching);
                                mdl.object.handSwingProgress.set(pose.getHandSwingProgress.call(delta));
                                mdl.object.animateModel.call(living, limb_pos, speed, delta);
                                mdl.object.setAngles.call(living, limb_pos, speed, age, std::remainder(head - body, 360.f), head_pitch);
                                modeled = !platform::jni_context::clear_exception();
#endif
                                if (modeled)
                                {
                                    point model_pos = position;
                                    if (crouching == JNI_TRUE) model_pos.y -= .125;
                                    append_model(*state_, mdl, model_pos, body, cam, face_tint);
                                }
                            }
                        }
                    }
                }
                platform::jni_context::clear_exception();
            }

            if (!modeled)
                append_fallback_bounds(*state_, entity, position, cam, face_tint);

            append_silhouette(*state_, first_face, top_col, bot_col, glow_radius, pulse_factor, *viewport);
            ++drawn;
        }

        if (!enabled || reset_requested_.load(std::memory_order_acquire))
        {
            state_->faces.clear();
            state_->edges.clear();
            return;
        }

        auto* draw = ImGui::GetBackgroundDrawList();
        draw->PushClipRect(viewport->Pos, ImVec2(viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y), true);
        if (inner_tint > 0.001f && !state_->faces.empty())
        {
            std::sort(state_->faces.begin(), state_->faces.end(),
                [](const face& a, const face& b) { return a.depth > b.depth; });
            for (const auto& f : state_->faces)
                draw->AddConvexPolyFilled(f.vertices.data(), static_cast<int>(f.vertices.size()), f.color);
        }
        if (!state_->edges.empty())
            draw_styled_glow(*draw, state_->edges, glow_strength, outline_width);
        draw->PopClipRect();
    }
    catch (...)
    {
        platform::jni_context::clear_exception();
        state_->faces.clear();
        state_->edges.clear();
    }
}

void modules::glow_esp::render_options()
{
    gui::settings::render(settings_, module_settings::glow_esp::schema());
}

void modules::glow_esp::on_render_shutdown()
{
    if (state_) state_->clear();
    services::game::client_bridge::release_glow();
}
