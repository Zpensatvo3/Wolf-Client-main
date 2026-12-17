#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "cosmetic_renderer.hpp"
#include "chams_model.hpp"
#include "block_highlight_bindings.hpp"
#include "visual_effects_logic.hpp"
#include "cape_design.hpp"
#include "cosmetic_physics.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/ui_state.hpp"
#include "../../platform/adapter/game_adapter.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/client_context.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../services/game/target_service.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <initializer_list>
#include <span>
#include <vector>
#include <memory_resource>
#include <mutex>

namespace
{
    constexpr double pi = 3.14159265358979323846;
    struct point { double x = 0, y = 0, z = 0; };
    point operator+(point a, point b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
    point operator-(point a, point b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
    point operator*(point a, double s) { return {a.x*s, a.y*s, a.z*s}; }
    double dot(point a, point b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
    point cross(point a, point b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
    bool finite(point p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
    point from(maths::vector3d p) { return {p.x,p.y,p.z}; }
    struct basis
    {
        point right, up, forward;
        point apply(point p) const { return right*p.x + up*p.y + forward*p.z; }
    };
    basis player_basis(double yaw, double pitch = 0)
    {
        yaw *= pi/180.; pitch *= pi/180.;
        const point right{std::cos(yaw),0,std::sin(yaw)}, forward{-std::sin(yaw),0,std::cos(yaw)};
        return {right, point{0,std::cos(pitch),0}+forward*std::sin(pitch),
            point{0,-std::sin(pitch),0}+forward*std::cos(pitch)};
    }
    struct plane
    {
        point normal;
        double offset;
        double distance(point p) const { return dot(normal,p)+offset; }
    };
    using polygon = std::pmr::vector<point>;
    using shadow = std::vector<plane>;
    struct triangle {
        std::array<point,3> vertices; ImVec4 color;
        ImTextureID texture=nullptr; std::array<ImVec2,3> uv{};
    };
    struct edge { point a,b; ImVec4 color; };
    struct mesh { std::vector<triangle> faces; std::vector<edge> edges; };
    struct scene
    {
        services::game::client_context context;
        point position, head_center, camera;
        basis body, head, view;
        bool crouching = false;
        double height = 1.8, focal = 1, tangent_x = 1, tangent_y = 1;
        ImVec2 origin, size;
        std::vector<shadow> occluders;
        point body_point(point p) const
        {
            // Crouching bends around the waist, with a small downward root shift.
            return position + point{0,.85-(crouching ? .125 : 0.),0} + body.apply(p-point{0,.85,0});
        }
        point to_view(point p) const
        {
            p = p-camera;
            return {dot(p,view.right),dot(p,view.up),dot(p,view.forward)};
        }
        ImVec2 project(point p) const
        {
            return {static_cast<float>(origin.x+size.x*.5+p.x*focal/p.z),
                static_cast<float>(origin.y+size.y*.5-p.y*focal/p.z)};
        }
    };

    polygon clip(const polygon& input, plane boundary, bool inside = true)
    {
        polygon output(input.get_allocator().resource());
        if (input.empty()) return output;
        output.reserve(input.size()+1);
        point a = input.back();
        double da = boundary.distance(a)*(inside ? 1. : -1.);
        for (point b : input)
        {
            const double db = boundary.distance(b)*(inside ? 1. : -1.);
            if ((da >= 0) != (db >= 0)) output.push_back(a+(b-a)*(da/(da-db)));
            if (db >= 0) output.push_back(b);
            a=b; da=db;
        }
        return output;
    }

    struct texture_vertex { point position; ImVec2 uv; };
    using texture_polygon=std::pmr::vector<texture_vertex>;
    texture_polygon clip_texture(const texture_polygon& input,plane boundary,bool inside=true)
    {
        texture_polygon output(input.get_allocator().resource()); if (input.empty()) return output;
        output.reserve(input.size()+1); auto a=input.back();
        double da=boundary.distance(a.position)*(inside ? 1. : -1.);
        for (const auto& b:input) {
            const double db=boundary.distance(b.position)*(inside ? 1. : -1.);
            if ((da>=0)!=(db>=0)) {
                const double t=da/(da-db);
                output.push_back({a.position+(b.position-a.position)*t,
                    {float(a.uv.x+(b.uv.x-a.uv.x)*t),float(a.uv.y+(b.uv.y-a.uv.y)*t)}});
            }
            if (db>=0) output.push_back(b);
            a=b; da=db;
        }
        return output;
    }
    std::pmr::vector<texture_polygon> unoccluded_texture(texture_polygon input,const scene& s)
    {
        auto* memory=input.get_allocator().resource();
        std::pmr::vector<texture_polygon> pieces(memory); pieces.push_back(std::move(input));
        for (const auto& volume:s.occluders) {
            std::pmr::vector<texture_polygon> next(memory);
            for (auto& p:pieces) {
                bool separate=false;
                for (const auto& plane:volume)
                    if (std::all_of(p.begin(),p.end(),[&](const auto& v) { return plane.distance(v.position)<0; })) { separate=true; break; }
                if (separate) { next.push_back(std::move(p)); continue; }
                for (const auto& plane:volume) {
                    auto outside=clip_texture(p,plane,false);
                    if (outside.size()>=3) next.push_back(std::move(outside));
                    p=clip_texture(p,plane); if (p.size()<3) break;
                }
            }
            pieces=std::move(next); if (pieces.empty() || pieces.size()>256) break;
        }
        if (pieces.size()>256) pieces.clear();
        return pieces;
    }

    // A convex box casts a convex shadow from the camera. Subtracting these
    // volumes keeps cosmetics behind the character/solid blocks without altering GL state.
    void append_box(scene& s, point center, basis axes, point half)
    {
        std::array<point,8> corners;
        const point local[] = {{-half.x,-half.y,-half.z},{half.x,-half.y,-half.z},
            {half.x,half.y,-half.z},{-half.x,half.y,-half.z},{-half.x,-half.y,half.z},
            {half.x,-half.y,half.z},{half.x,half.y,half.z},{-half.x,half.y,half.z}};
        for (int i=0;i<8;++i) corners[i]=center+axes.apply(local[i]);
        constexpr int sides[6][4]{{0,3,2,1},{4,5,6,7},{0,1,5,4},{1,2,6,5},{3,7,6,2},{0,4,7,3}};
        std::array<bool,6> visible{};
        shadow volume;
        for (int i=0;i<6;++i)
        {
            const auto& side=sides[i];
            point normal=cross(corners[side[1]]-corners[side[0]],corners[side[2]]-corners[side[0]]);
            const double length=std::sqrt(dot(normal,normal));
            if (length<1e-9) return;
            normal=normal*(1./length);
            visible[i]=dot(normal,s.camera-corners[side[0]])>1e-7;
            if (visible[i]) volume.push_back({normal*-1.,dot(normal,corners[side[0]])});
        }
        if (volume.empty()) return;
        constexpr int edges[12][4]{{0,1,0,2},{1,2,0,3},{2,3,0,4},{3,0,0,5},
            {4,5,1,2},{5,6,1,3},{6,7,1,4},{7,4,1,5},
            {0,4,2,5},{1,5,2,3},{2,6,3,4},{3,7,4,5}};
        for (const auto& e:edges)
        {
            if (visible[e[2]]==visible[e[3]]) continue;
            point normal=cross(corners[e[0]]-s.camera,corners[e[1]]-s.camera);
            const double length=std::sqrt(dot(normal,normal));
            if (length<1e-9) continue;
            normal=normal*(1./length);
            if (dot(normal,center-s.camera)<0) normal=normal*-1.;
            volume.push_back({normal,-dot(normal,s.camera)});
        }
        s.occluders.push_back(std::move(volume));
    }

    std::pmr::vector<polygon> unoccluded(polygon input, const scene& s)
    {
        auto* memory=input.get_allocator().resource();
        std::pmr::vector<polygon> pieces(memory); pieces.push_back(std::move(input));
        for (const auto& volume:s.occluders)
        {
            std::pmr::vector<polygon> next(memory);
            for (auto& p:pieces)
            {
                bool separate=false;
                for (const auto& plane:volume)
                    if (std::all_of(p.begin(),p.end(),[&](point v) { return plane.distance(v)<0; })) { separate=true; break; }
                if (separate) { next.push_back(std::move(p)); continue; }
                for (const auto& plane:volume)
                {
                    auto outside=clip(p,plane,false);
                    if (outside.size()>=3) next.push_back(std::move(outside));
                    p=clip(p,plane);
                    if (p.size()<3) break;
                }
            }
            pieces=std::move(next);
            if (pieces.empty() || pieces.size()>256) break;
        }
        if (pieces.size()>256) pieces.clear();
        return pieces;
    }

    std::array<plane,5> frustum(const scene& s)
    {
        return {{{{0,0,1},-.05},{{1,0,s.tangent_x},0},{{-1,0,s.tangent_x},0},
            {{0,1,s.tangent_y},0},{{0,-1,s.tangent_y},0}}};
    }
    bool clip_segment(point& a, point& b, const auto& planes)
    {
        for (const auto& plane:planes)
        {
            const double da=plane.distance(a), db=plane.distance(b);
            if (da<0 && db<0) return false;
            if ((da<0)!=(db<0))
            {
                const point intersection=a+(b-a)*(da/(da-db));
                if (da<0) a=intersection; else b=intersection;
            }
        }
        return true;
    }

    std::pmr::vector<std::pair<point,point>> unoccluded_edge(point a, point b, const scene& s, std::pmr::memory_resource* memory)
    {
        std::pmr::vector<std::pair<point,point>> pieces(memory); pieces.push_back({a,b});
        for (const auto& volume:s.occluders)
        {
            std::pmr::vector<std::pair<point,point>> next(memory);
            for (const auto& [start,end]:pieces)
            {
                double enter=0, leave=1;
                bool intersects=true;
                for (const auto& plane:volume)
                {
                    const double da=plane.distance(start), db=plane.distance(end);
                    if (da<0 && db<0) { intersects=false; break; }
                    if ((da<0)!=(db<0))
                    {
                        const double t=da/(da-db);
                        if (da<0) enter=std::max(enter,t); else leave=std::min(leave,t);
                    }
                    if (enter>leave) { intersects=false; break; }
                }
                if (!intersects) next.push_back({start,end});
                else
                {
                    if (enter>1e-5) next.push_back({start,start+(end-start)*enter});
                    if (leave<1.-1e-5) next.push_back({start+(end-start)*leave,end});
                }
            }
            pieces=std::move(next);
            if (pieces.empty() || pieces.size()>128) break;
        }
        if (pieces.size()>128) pieces.clear();
        return pieces;
    }

    bool capture(scene& s,bool only_third_person=true,bool cosmetic_pose=true)
    {
        using platform::jni_context::clear_exception;
        if (gui::draw || gui::loader_visible || gui::hud_editor_active || gui::should_unload ||
            !services::game::capture_client_context(s.context,true,false) || s.context.screen) return false;
        auto renderer=s.context.instance.gameRenderer.get();
        if (clear_exception() || !renderer) return false;
        auto camera=renderer.getCamera.call();
        if (clear_exception() || !camera) return false;
        const bool third_person=camera.isThirdPerson.call()==JNI_TRUE;
        if (clear_exception() || (only_third_person && !third_person)) return false;
        const auto& player=s.context.player;
        if (!player.isAlive.call() || player.isSpectator.call() || clear_exception()) return false;
        if (cosmetic_pose && (player.isInvisible.call() || player.isSleeping.call() ||
            player.isFallFlying.call() || player.isSwimming.call() || player.hasVehicle.call() || clear_exception())) return false;
        auto& adapter=platform::adapter::get();
        const float delta=std::clamp(adapter.get_tick_delta(s.context.instance),0.f,1.f);
        if (!std::isfinite(delta) || clear_exception()) return false;
        const auto data=adapter.get_camera_data(s.context.instance,player,delta);
        if (clear_exception() || !data.valid || !finite(from(data.pos)) || !std::isfinite(data.yaw) ||
            !std::isfinite(data.pitch) || !std::isfinite(data.fov) || data.fov<=1 || data.fov>=179) return false;
        auto position=player.getLerpedPos.call(delta);
        if (clear_exception() || !position) return false;
        s.position=from(position.to_vector3d());
        auto box=player.boundingBox.get();
        if (clear_exception() || !box || !finite(s.position)) return false;
        s.height=box.maxY.get()-box.minY.get();
        chams_model::Living pose(player.object_instance,false);
        const float body_previous=pose.prevBodyYaw.get(), body_current=pose.bodyYaw.get();
        const float head_previous=pose.prevHeadYaw.get(), head_current=pose.headYaw.get();
        const float pitch_previous=player.prevPitch.get(), pitch_current=player.pitch.get();
        s.crouching=pose.isInSneakingPose.call()==JNI_TRUE;
        if (clear_exception() || !std::isfinite(s.height) || s.height<1 || s.height>3 ||
            !std::isfinite(body_previous) || !std::isfinite(body_current) || !std::isfinite(head_previous) ||
            !std::isfinite(head_current) || !std::isfinite(pitch_previous) || !std::isfinite(pitch_current)) return false;
        const double body=body_previous+std::remainder(body_current-body_previous,360.f)*delta;
        const double head=head_previous+std::remainder(head_current-head_previous,360.f)*delta;
        s.body=player_basis(body,s.crouching ? 24. : 0.);
        s.head=player_basis(head,pitch_previous+(pitch_current-pitch_previous)*delta);
        s.head_center=s.position+point{0,s.height-.25,0};
        s.camera=from(data.pos);
        const double yaw=data.yaw*pi/180., pitch=data.pitch*pi/180.;
        s.view={{-std::cos(yaw),0,-std::sin(yaw)},
            {-std::sin(yaw)*std::sin(pitch),std::cos(pitch),std::cos(yaw)*std::sin(pitch)},
            {-std::sin(yaw)*std::cos(pitch),-std::sin(pitch),std::cos(yaw)*std::cos(pitch)}};
        const auto* viewport=ImGui::GetMainViewport();
        s.origin=viewport->Pos; s.size=viewport->Size;
        if (s.size.x<=0 || s.size.y<=0) return false;
        s.tangent_y=std::tan(data.fov*pi/360.); s.tangent_x=s.tangent_y*s.size.x/s.size.y;
        s.focal=s.size.y/(2*s.tangent_y);
        if (third_person)
        {
        append_box(s,s.head_center,s.head,{.27,.27,.27});
        append_box(s,s.body_point({0,1.05,0}),s.body,{.25,.36,.15});
        for (int side:{-1,1})
        {
            append_box(s,s.body_point({side*.375,1.05,0}),s.body,{.125,.35,.15});
            append_box(s,s.position+player_basis(body).apply({side*.13,.36,0}),player_basis(body),{.12,.36,.13});
        }
        }
        return true;
    }

    // Bound the read cost to the cosmetic's nearby blocks; all JNI references
    // stay on the render thread and inside the caller's local frame.
    bool block_shadows(scene& s, const mesh& m)
    {
        point low=s.camera, high=s.camera;
        for (const auto& f:m.faces) for (const auto& p:f.vertices)
        {
            low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
            high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
        }
        if (!finite(low) || !finite(high)) return false;
        if (std::abs(low.x)>30000064 || std::abs(high.x)>30000064 || std::abs(low.z)>30000064 ||
            std::abs(high.z)>30000064 || std::abs(low.y)>30000064 || std::abs(high.y)>30000064) return false;
        if (high.x-low.x>16 || high.y-low.y>16 || high.z-low.z>16) return false;
        const int min_x=static_cast<int>(std::floor(low.x)), max_x=static_cast<int>(std::floor(high.x));
        const int min_y=static_cast<int>(std::floor(low.y)), max_y=static_cast<int>(std::floor(high.y));
        const int min_z=static_cast<int>(std::floor(low.z)), max_z=static_cast<int>(std::floor(high.z));
        if ((max_x-min_x+1)*(max_y-min_y+1)*(max_z-min_z+1)>512) return false;
        const basis axes{{1,0,0},{0,1,0},{0,0,1}};
        for (int x=min_x;x<=max_x;++x) for (int y=min_y;y<=max_y;++y) for (int z=min_z;z<=max_z;++z)
        {
            jni::frame block_frame{16};
            auto position=maps::BlockPos::new_object(&maps::BlockPos::constructor,
                static_cast<jint>(x),static_cast<jint>(y),static_cast<jint>(z));
            if (platform::jni_context::clear_exception() || !position) return false;
            auto block=s.context.world.getBlockState.call(position);
            if (platform::jni_context::clear_exception() || !block) return false;
            const bool opaque=block.isOpaque.call()==JNI_TRUE;
            if (platform::jni_context::clear_exception()) return false;
            if (opaque) append_box(s,{x+.5,y+.5,z+.5},axes,{.5,.5,.5});
        }
        return true;
    }

    ImVec4 tint(bool theme, const float* custom, float opacity, int offset=0)
    {
        ImVec4 c=theme ? gui::get_dynamic_color(offset).Value : ImVec4(custom[0],custom[1],custom[2],custom[3]);
        c.w*=opacity;
        const auto component=[](float value) { return std::isfinite(value) ? std::clamp(value,0.f,1.f) : 0.f; };
        c.x=component(c.x); c.y=component(c.y); c.z=component(c.z); c.w=component(c.w);
        return c;
    }
    ImVec4 effect_tint(ImVec4& color, bool theme, const float* custom, int offset=0)
    {
        const auto current=tint(theme,custom,1.f,offset);
        const float blend=gui::ui_state::get_preferences().reduce_motion ? 1.f
            : visual_effects_logic::response(ImGui::GetIO().DeltaTime,10.);
        color={color.x+(current.x-color.x)*blend, color.y+(current.y-color.y)*blend,
            color.z+(current.z-color.z)*blend, color.w+(current.w-color.w)*blend};
        return color;
    }
    void render(const scene& s, const mesh& m, bool glow)
    {
        // One fixed buffer per DLL, not a large static TLS block on every JVM
        // thread. Overflow lives only until ImGui has copied the vertices.
        static std::mutex scratch_mutex;
        std::lock_guard scratch_lock(scratch_mutex);
        alignas(std::max_align_t) static std::array<std::byte,256*1024> storage;
        std::pmr::monotonic_buffer_resource backing(storage.data(),storage.size());
        std::pmr::unsynchronized_pool_resource arena(std::pmr::pool_options{32,4096},&backing);
        struct face {
            std::pmr::vector<ImVec2> vertices; ImU32 color; double depth;
            ImTextureID texture=nullptr; std::pmr::vector<ImVec2> uv;
        };
        struct line { ImVec2 a,b; ImVec4 color; };
        std::pmr::vector<face> faces(&arena);
        std::pmr::vector<line> lines(&arena);
        faces.reserve(m.faces.size()*2); lines.reserve(m.edges.size()*2);
        const auto planes=frustum(s);
        for (const auto& triangle:m.faces) {
            if (triangle.texture) {
                texture_polygon source(&arena); source.reserve(3);
                for (int i=0;i<3;++i) source.push_back({triangle.vertices[i],triangle.uv[i]});
                for (auto&& polygon:unoccluded_texture(std::move(source),s)) {
                    for (auto& p:polygon) p.position=s.to_view(p.position);
                    for (const auto& plane:planes) polygon=clip_texture(polygon,plane);
                    if (polygon.size()<3) continue;
                    face f{std::pmr::vector<ImVec2>(&arena),ImGui::ColorConvertFloat4ToU32(triangle.color),0,triangle.texture,std::pmr::vector<ImVec2>(&arena)};
                    f.vertices.reserve(polygon.size()); f.uv.reserve(polygon.size());
                    for (const auto& p:polygon) { f.vertices.push_back(s.project(p.position)); f.uv.push_back(p.uv); f.depth+=p.position.z; }
                    f.depth/=polygon.size(); faces.push_back(std::move(f));
                }
                continue;
            }
            polygon source(triangle.vertices.begin(),triangle.vertices.end(),&arena);
            for (auto&& polygon:unoccluded(std::move(source),s))
            {
                for (auto& p:polygon) p=s.to_view(p);
                for (const auto& plane:planes) polygon=clip(polygon,plane);
                if (polygon.size()<3) continue;
                face f{std::pmr::vector<ImVec2>(&arena),ImGui::ColorConvertFloat4ToU32(triangle.color),0,nullptr,std::pmr::vector<ImVec2>(&arena)};
                for (const auto& p:polygon) { f.vertices.push_back(s.project(p)); f.depth+=p.z; }
                f.depth/=polygon.size();
                double area=0;
                for (std::size_t i=0;i<f.vertices.size();++i)
                {
                    const auto a=f.vertices[i], b=f.vertices[(i+1)%f.vertices.size()];
                    area+=static_cast<double>(a.x)*b.y-static_cast<double>(b.x)*a.y;
                }
                if (std::abs(area)<.01) continue;
                if (area<0) std::reverse(f.vertices.begin(),f.vertices.end());
                faces.push_back(std::move(f));
            }
        }
        for (const auto& edge:m.edges)
            for (auto [a,b]:unoccluded_edge(edge.a,edge.b,s,&arena))
            {
                a=s.to_view(a); b=s.to_view(b);
                if (clip_segment(a,b,planes)) lines.push_back({s.project(a),s.project(b),edge.color});
            }
        struct stroke { std::size_t first; int count; ImVec4 color; bool closed=false; };
        std::pmr::vector<stroke> strokes(&arena);
        std::pmr::vector<ImVec2> stroke_points(&arena);
        strokes.reserve(lines.size());
        stroke_points.reserve(lines.size()*2);
        const auto adjacent=[](ImVec2 a,ImVec2 b) {
            const float x=a.x-b.x,y=a.y-b.y; return x*x+y*y<=.0001f;
        };
        for (const auto& line:lines) {
            if (!strokes.empty()) {
                auto& path=strokes.back(); const auto c=path.color;
                if (!path.closed && adjacent(stroke_points.back(),line.a) &&
                    c.x==line.color.x && c.y==line.color.y && c.z==line.color.z && c.w==line.color.w) {
                    stroke_points.push_back(line.b); ++path.count;
                    if (path.count>3 && adjacent(stroke_points[path.first],line.b)) {
                        stroke_points.pop_back(); --path.count; path.closed=true;
                    }
                    continue;
                }
            }
            strokes.push_back({stroke_points.size(),2,line.color});
            stroke_points.push_back(line.a); stroke_points.push_back(line.b);
        }
        std::sort(faces.begin(),faces.end(),[](const auto& a,const auto& b) { return a.depth>b.depth; });
        auto* draw=ImGui::GetBackgroundDrawList();
        // Adjacent mesh triangles must share a solid edge. ImGui's per-polygon
        // AA fringe creates a visible transparent grid between those triangles.
        const auto fill_flags=draw->Flags;
        draw->Flags &= ~ImDrawListFlags_AntiAliasedFill;
        draw->Flags |= ImDrawListFlags_AntiAliasedLines;
        draw->PushClipRect(s.origin,ImVec2(s.origin.x+s.size.x,s.origin.y+s.size.y),true);
        const auto image_face=[&](const face& f,ImVec2 offset,ImU32 color) {
            draw->PushTextureID(f.texture);
            const int count=static_cast<int>(f.vertices.size()-2)*3; draw->PrimReserve(count,count);
            for (std::size_t i=1;i+1<f.vertices.size();++i) for (const auto index:{std::size_t(0),i,i+1}) {
                const auto p=f.vertices[index]; draw->PrimVtx({p.x+offset.x,p.y+offset.y},f.uv[index],color);
            }
            draw->PopTextureID();
        };
        if (glow) for (int layer=2;layer>0;--layer) for (const auto& f:faces) if (f.texture) {
            auto c=ImGui::ColorConvertU32ToFloat4(f.color); c.w*=.045f;
            const auto color=ImGui::ColorConvertFloat4ToU32(c); const float distance=layer*1.5f;
            for (const auto offset:{ImVec2(-distance,0),ImVec2(distance,0),ImVec2(0,-distance),ImVec2(0,distance)}) image_face(f,offset,color);
        }
        const auto draw_stroke=[&](const stroke& path,ImVec4 color,float width) {
            draw->AddPolyline(stroke_points.data()+path.first,path.count,
                ImGui::ColorConvertFloat4ToU32(color),path.closed ? ImDrawFlags_Closed : 0,width);
        };
        // Joined outlines avoid bright overlapping line caps at every ring segment.
        if (glow) for (int layer=4;layer>0;--layer) for (const auto& path:strokes)
        {
            ImVec4 c=path.color; c.w*=.09f*std::exp(-.45f*layer);
            draw_stroke(path,c,1.25f+layer*1.75f);
        }
        for (const auto& face:faces) {
            if (face.texture) image_face(face,{0,0},face.color);
            else draw->AddConvexPolyFilled(face.vertices.data(),static_cast<int>(face.vertices.size()),face.color);
        }
        for (const auto& path:strokes) draw_stroke(path,path.color,1.25f);
        draw->PopClipRect();
        draw->Flags=fill_flags;
    }

    template<class Generate>
    bool draw_cosmetic(Generate generate, bool glow)
    {
        if (!platform::jni_context::bind_current_thread()) return false;
        struct clear_on_exit { ~clear_on_exit() { platform::jni_context::clear_exception(); } } cleanup;
        jni::frame frame{128};
        try
        {
            scene s;
            if (!capture(s)) return false;
            mesh m; generate(s,m);
            if (m.faces.empty() || !block_shadows(s,m)) return false;
            render(s,m,glow);
            return true;
        }
        catch (...) { platform::jni_context::clear_exception(); }
        return false;
    }

    // Triangulate in the wing's local plane before folding it into world space.
    // Scalloped outlines and feather notches cannot use a fan from the shoulder.
    template<class Transform>
    void wing_panel(mesh& m, polygon outline, const Transform& transform, ImVec4 color)
    {
        if (outline.size()<3) return;
        const auto turn=[](point a,point b,point c) {
            return (b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
        };
        double area=0;
        for (std::size_t i=0;i<outline.size();++i)
        {
            const auto a=outline[i],b=outline[(i+1)%outline.size()];
            area+=a.x*b.y-b.x*a.y;
        }
        if (std::abs(area)<1e-9) return;
        if (area<0) std::reverse(outline.begin(),outline.end());
        polygon remaining=outline;
        std::vector<triangle> faces;
        while (remaining.size()>3)
        {
            bool found=false;
            for (std::size_t i=0;i<remaining.size();++i)
            {
                const auto prev=(i+remaining.size()-1)%remaining.size(),next=(i+1)%remaining.size();
                const point a=remaining[prev],b=remaining[i],c=remaining[next];
                if (turn(a,b,c)<=1e-10) continue;
                bool occupied=false;
                for (std::size_t j=0;j<remaining.size();++j)
                {
                    if (j==prev || j==i || j==next) continue;
                    const auto p=remaining[j];
                    if (turn(a,b,p)>=-1e-10 && turn(b,c,p)>=-1e-10 && turn(c,a,p)>=-1e-10)
                    { occupied=true; break; }
                }
                if (occupied) continue;
                faces.push_back({{transform(a),transform(b),transform(c)},color});
                remaining.erase(remaining.begin()+i);
                found=true; break;
            }
            if (!found) return;
        }
        faces.push_back({{transform(remaining[0]),transform(remaining[1]),transform(remaining[2])},color});
        m.faces.insert(m.faces.end(),faces.begin(),faces.end());
    }

    void curve_to(polygon& path,point control,point end,int steps=6)
    {
        const point start=path.back();
        for (int i=1;i<=steps;++i)
        {
            const double t=static_cast<double>(i)/steps;
            path.push_back(start*((1-t)*(1-t))+control*(2*(1-t)*t)+end*(t*t));
        }
    }

    struct trail_ray { bool blocked=false,top=false; point position; };
    bool cast_trail_ray(const scene& s,point a,point b,trail_ray& result,bool ground=false)
    {
        using platform::jni_context::clear_exception;
        jni::frame frame{24};
        result={};
        auto start=maps::Vec3d::new_object(&maps::Vec3d::constructor,a.x,a.y,a.z);
        if (clear_exception() || !start) return false;
        auto end=maps::Vec3d::new_object(&maps::Vec3d::constructor,b.x,b.y,b.z);
        if (clear_exception() || !end) return false;
        auto shape=maps::RaycastContext$ShapeType{}.COLLIDER.get();
        if (clear_exception() || !shape) return false;
        auto fluid=maps::RaycastContext$FluidHandling{}.NONE.get();
        if (clear_exception() || !fluid) return false;
        auto context=maps::RaycastContext::new_object(&maps::RaycastContext::constructor,start,end,shape,fluid,
            maps::Entity(s.context.player.object_instance,false));
        if (clear_exception() || !context) return false;
        auto hit=s.context.world.raycast.call(context);
        if (clear_exception() || !hit) return false;
        maps::HitResult view(hit.object_instance,false);
        auto type=view.getType.call();
        if (clear_exception() || !type) return false;
        auto block=maps::HitResult$Type{}.BLOCK.get();
        if (clear_exception() || !block) return false;
        result.blocked=type.is_same_object(block);
        if (clear_exception()) return false;
        if (result.blocked && ground)
        {
            auto pos=view.getPos.call();
            if (clear_exception() || !pos) return false;
            result.position=from(pos.to_vector3d());
            if (clear_exception() || !finite(result.position)) return false;
            auto side=hit.getSide.call();
            if (clear_exception() || !side) return false;
            auto up=maps::Direction{}.UP.get();
            if (clear_exception() || !up) return false;
            result.top=side.is_same_object(up);
            if (clear_exception()) return false;
        }
        return true;
    }

    struct trail_particle
    {
        point origin,velocity;
        ImVec4 color;
        int color_offset=0;
        double born=0,radius=.025,next_visibility=0;
        bool visible=false;
        point position(double age) const { return origin+velocity*age+point{0,-.045*age*age,0}; }
    };
    struct footprint
    {
        point position;
        ImVec4 color;
        int color_offset=0;
        double born=0,yaw=0,next_visibility=0;
        bool visible=false;
    };
}

struct cosmetics::trail_state::runtime
{
    services::game::overlay_session session;
    std::deque<trail_particle> particles;
    std::deque<footprint> feet;
    point previous;
    double time=0,particle_distance=0,foot_distance=0;
    bool initialized=false,left=false;
    int mode=-1,age=0;
    std::size_t visibility_cursor=0;
    std::uint32_t random=0x58a9c12du;
    double noise()
    {
        random^=random<<13; random^=random>>17; random^=random<<5;
        return static_cast<double>(random)/4294967295.;
    }
    void clear_motion()
    {
        particles.clear(); feet.clear(); initialized=left=false;
        particle_distance=foot_distance=time=0; visibility_cursor=0;
    }
};
cosmetics::trail_state::trail_state() : state_(std::make_unique<runtime>()) {}
cosmetics::trail_state::~trail_state() = default;
void cosmetics::trail_state::clear() { state_->clear_motion(); state_->session.reset(); }

#include "cosmetic_effects.inl"
