// Per-module cosmetic and world effect renderers (hat, wings, cape, trails, particles, circles, highlight).
void cosmetics::draw_hat(const module_settings::china_hat& config)
{
    draw_cosmetic([&](const scene& s,mesh& m)
    {
        if (!std::isfinite(config.radius) || !std::isfinite(config.height) || !std::isfinite(config.offset)) return;
        const double radius=std::clamp(config.radius,.35f,1.f), height=std::clamp(config.height,.15f,.65f);
        const point root=s.head_center+s.head.up*(.28+std::clamp(config.offset,0.f,.25f));
        const double phase=cosmetic_physics::hat_phase(ImGui::GetTime(),config.animate,
            gui::ui_state::get_preferences().reduce_motion,config.animation_speed);
        constexpr int segments=96;
        // A revolved profile gives each hat its own silhouette while keeping the
        // same head attachment, width/height controls and occlusion handling.
        const auto roof=[&](std::initializer_list<point> profile,int color_offset)
        {
            const auto rings=std::span<const point>(profile.begin(),profile.size());
            const auto vertex=[&](point ring,double angle) {
                return root+s.head.apply({std::cos(angle)*radius*ring.x,height*ring.y,
                    std::sin(angle)*radius*ring.x});
            };
            for (std::size_t band=1;band<rings.size();++band) for (int i=0;i<segments;++i)
            {
                const double a=i*2*pi/segments,b=(i+1)*2*pi/segments;
                const point p=vertex(rings[band-1],a),q=vertex(rings[band-1],b);
                const point r=vertex(rings[band],a),t=vertex(rings[band],b);
                ImVec4 c=tint(config.theme_color,config.color,config.opacity,color_offset+i*3);
                const float shimmer=static_cast<float>(std::pow(.5+.5*std::cos(a-phase),12));
                const float shade=.76f+.16f*static_cast<float>(.5+.5*std::cos(a))+.08f*shimmer;
                c.x*=shade; c.y*=shade; c.z*=shade;
                // An inlaid highlight on the brim is part of the surface, not
                // a radial wire overlay or a separate floating ring.
                if (band+1==rings.size()) {
                    const float accent=.10f+(config.glow ? .32f : .12f)*shimmer;
                    c.x=c.x*(1-accent)+accent;
                    c.y=c.y*(1-accent)+accent;
                    c.z=c.z*(1-accent)+accent;
                }
                if (rings[band-1].x>0) m.faces.push_back({{p,r,q},c});
                m.faces.push_back({{q,r,t},c});
            }
        };
        switch (config.style)
        {
        case 1: // Low crown, curved brim and a lifted outer edge.
            roof({{0,1,0},{.28,.84,0},{.78,.08,0},{.97,.15,0},{1,.16,0}},0);
            break;
        case 2: // Two overlapping roofs with inlaid eaves.
            roof({{0,.70,0},{.56,.23,0},{.97,.01,0},{1,0,0}},28);
            roof({{0,1,0},{.25,.79,0},{.64,.55,0},{.67,.55,0}},0);
            break;
        default:
            roof({{0,1,0},{.97,.03,0},{1,0,0}},0);
            break;
        }
    },config.glow);
}

struct cosmetics::cape_motion::runtime
{
    services::game::overlay_session session;
    cosmetic_physics::signal signal;
    cosmetic_physics::wing_rig wings;
    cosmetic_physics::cloth cloth;
    bool observe(const scene& s,bool animate,double speed=1)
    {
        const int entity=s.context.player.getId.call(),age=s.context.player.age.get();
        if (platform::jni_context::clear_exception()) return false;
        if (session.observe({s.context.world,s.context.player})) { signal.clear(); cloth.initialized=false; wings.reset(); }
        const bool reset=signal.observe({{s.position.x,s.position.y,s.position.z},ImGui::GetTime(),
            std::atan2(s.body.right.z,s.body.right.x),entity,age},animate,speed);
        if (reset) { cloth.initialized=false; wings.reset(); }
        return signal.initialized;
    }
};
cosmetics::cape_motion::cape_motion() : state_(std::make_unique<runtime>()) {}
cosmetics::cape_motion::~cape_motion() = default;
void cosmetics::cape_motion::clear()
{
    state_->signal.clear(); state_->cloth.initialized=false; state_->wings.reset();
    if (jni::get_env()) state_->session.reset(); else state_->session.invalidate();
}

void cosmetics::draw_wings(const module_settings::wings& config,cape_motion& motion)
{
    const bool rendered=draw_cosmetic([&](const scene& s,mesh& m)
    {
        if (!std::isfinite(config.size) || !std::isfinite(config.speed) || !std::isfinite(config.physics)) return;
        const double size=std::clamp(config.size,.5f,1.6f);
        const bool animate=config.animate && !gui::ui_state::get_preferences().reduce_motion;
        auto& rig=*motion.state_;
        if (!rig.observe(s,animate,std::clamp(config.speed,.25f,2.f))) return;
        rig.wings.advance(rig.signal,rig.signal.steps(),config.physics);
        const auto asset=config.style==1 ? gui::icon_asset::wing_angel : config.style==2 ? gui::icon_asset::wing_butterfly : gui::icon_asset::wing_dragon;
        const auto image=config.detailed_art ? gui::get_icon_texture(asset) : nullptr;
        m.faces.reserve(image ? 576 : 384);
        for (int side:{-1,1})
        {
            const int joint=side<0 ? 0 : 1;
            const double angle=animate ? rig.wings.shoulder[joint].position : .38;
            const double flex=animate ? (rig.wings.tip[joint].position-angle)*std::clamp(config.physics,0.f,1.5f) : 0.;
            const auto transform=[&](point p)
            {
                const double span=std::clamp(p.x/1.45,0.,1.),fold=angle+flex*span*span;
                return s.body_point({side*(.11+p.x*size*std::cos(fold)),
                    1.25+p.y*size,cosmetic_physics::cape_back-p.x*size*std::sin(fold)+p.z*size});
            };
            const auto color=[&](int offset=0) { return tint(config.theme_color,config.color,config.opacity,offset); };
            const auto rib=[&](point a,point b,int offset=0,float alpha=1.1f) {
                auto c=color(offset); c.w=std::min(1.f,c.w*alpha);
                const auto d=b-a;
                const double length=std::hypot(d.x,d.y);
                if (length<1e-6) return;
                const point n{-d.y/length*.008,d.x/length*.008,0};
                m.faces.push_back({{transform(a+n),transform(a-n),transform(b+n)},c});
                m.faces.push_back({{transform(b+n),transform(a-n),transform(b-n)},c});
            };
            if (image) {
                constexpr int columns=12,rows=12;
                const double root=config.style==0 ? .64 : config.style==1 ? .49 : .50;
                const auto vertex=[&](float u,float v) { return transform({u*1.45,(root-v)*1.75,0}); };
                const auto ink=config.tint_art ? color() : ImVec4(1,1,1,config.opacity);
                for (int y=0;y<rows;++y) for (int x=0;x<columns;++x) {
                    const float u=float(x)/columns,v=float(y)/rows,a=float(x+1)/columns,b=float(y+1)/rows;
                    const auto p=vertex(u,v),q=vertex(a,v),r=vertex(u,b),t=vertex(a,b);
                    m.faces.push_back({{p,r,q},ink,image,{{{u,v},{u,b},{a,v}}}});
                    m.faces.push_back({{q,r,t},ink,image,{{{a,v},{u,b},{a,b}}}});
                }
                continue;
            }
            if (config.style==1)
            {
                // Long, curved feathers fan down from a rounded shoulder cover.
                for (int i=0;i<8;++i)
                {
                    const double t=i/7.;
                    const point base{.20+.39*t,.32-.54*t,-.012};
                    const point tip{1.27-.44*t,.58-1.43*t,-.012};
                    const point direction=tip-base;
                    const double length=std::sqrt(dot(direction,direction));
                    const point normal{-direction.y/length,direction.x/length,0};
                    const point bend=base+direction*.56+normal*.075;
                    polygon feather{base+normal*.045};
                    curve_to(feather,bend+normal*.105,tip,5);
                    curve_to(feather,bend-normal*.105,base-normal*.045,5);
                    wing_panel(m,std::move(feather),transform,color(i*17));
                    rib(base,tip,i*17,.55f);
                }
                polygon cover{{0,.14,0}};
                curve_to(cover,{.42,.62,0},{.88,.48,0});
                curve_to(cover,{.66,.10,0},{.40,-.40,0});
                curve_to(cover,{.12,-.40,0},{0,-.28,0},4);
                wing_panel(m,std::move(cover),transform,color(10));
            }
            else if (config.style==2)
            {
                // Separate rounded upper/lower lobes, with scallops and inlaid
                // eye-shaped markings that follow the wing rather than the camera.
                polygon upper{{0,.06,0}};
                curve_to(upper,{.22,.80,0},{.87,.91,0});
                curve_to(upper,{1.48,.93,0},{1.24,.39,0});
                curve_to(upper,{1.13,.44,0},{1.06,.21,0},4);
                curve_to(upper,{.94,.31,0},{.85,.09,0},4);
                curve_to(upper,{.70,.19,0},{.57,-.06,0},4);
                curve_to(upper,{.22,-.13,0},{0,-.12,0},4);
                wing_panel(m,std::move(upper),transform,color(0));
                polygon lower{{0,-.14,0}};
                curve_to(lower,{.68,.10,0},{.98,-.24,0});
                curve_to(lower,{1.02,-.56,0},{.59,-.79,0});
                curve_to(lower,{.47,-.58,0},{.34,-.65,0},4);
                curve_to(lower,{.11,-.54,0},{0,-.28,0},4);
                wing_panel(m,std::move(lower),transform,color(85));
                for (const point end: {point{.87,.91,0},point{1.24,.39,0},point{.85,.09,0},point{.59,-.79,0}})
                    rib({.02,-.08,0},end,25,.7f);
                const auto marking=[&](point center,double rx,double ry,int offset) {
                    polygon ring;
                    for (int i=0;i<16;++i)
                    {
                        const double a=i*2*pi/16;
                        ring.push_back(center+point{std::cos(a)*rx,std::sin(a)*ry,0});
                    }
                    auto c=color(offset); c.x*=.55f; c.y*=.55f; c.z*=.55f; c.w*=.8f;
                    wing_panel(m,std::move(ring),transform,c);
                };
                marking({.83,.52,-.008},.16,.22,45);
                marking({.55,-.42,-.008},.12,.15,100);
            }
            else
            {
                const polygon outline{{0,.14,0},{.36,.45,0},{1.12,.68,0},{.83,.20,0},
                    {1.14,.10,0},{.73,-.05,0},{.93,-.45,0},{.48,-.28,0},{.48,-.72,0},{0,-.30,0}};
                wing_panel(m,outline,transform,color());
                for (int i:{2,4,6,8}) rib({0,0,0},outline[i],i*14,1.35f);
            }
        }
    },config.glow);
    if (!rendered) motion.clear();
}

void cosmetics::draw_cape(const module_settings::cape& config,cape_motion& motion)
{
    const bool rendered=draw_cosmetic([&](const scene& s,mesh& m)
    {
        if (!std::isfinite(config.length) || !std::isfinite(config.width) ||
            !std::isfinite(config.depth) || !std::isfinite(config.shading) ||
            !std::isfinite(config.motion) || !std::isfinite(config.physics)) return;
        const double length=std::clamp(config.length,.65f,1.30f),width=std::clamp(config.width,.45f,.95f);
        const double depth=std::clamp(static_cast<double>(config.depth),.015,.10);
        const float light_strength=std::clamp(config.shading,0.f,1.5f);
        const bool animate=config.animate && config.physics>0 && !gui::ui_state::get_preferences().reduce_motion;
        auto& rig=*motion.state_;
        if (!rig.observe(s,animate)) return;
        if (!rig.cloth.initialized || std::abs(rig.cloth.width-width)>1e-5 || std::abs(rig.cloth.length-length)>1e-5)
            rig.cloth.reset(width,length);
        if (animate) rig.cloth.advance(rig.signal,rig.signal.steps(),config.motion*config.physics);
        const auto image=config.style==8 ? gui::get_icon_texture(gui::icon_asset::cape_phoenix) :
            config.style==9 ? gui::get_icon_texture(gui::icon_asset::cape_astral) : nullptr;
        const double wave_phase=animate ? rig.signal.phase : 0.;

        // Sculpted 3D inner-base cloth position: wraps gently around shoulders and forms tactile
        // vertical folds that deepen along the hem without ever clipping into the player's torso.
        const auto base_surface=[&](double u,double v)
        {
            const auto p=rig.cloth.at(u,v);
            const double edge_u=u*2.-1.;
            const double shoulder_wrap=.016*(1.-v*.35)*(edge_u*edge_u);
            const double pleats=.014*std::sin(edge_u*2.5*pi+wave_phase*.85+v*2.2)*v*(1.-.18*v);
            const double billow=-.010*std::sin(v*pi)*(1.-.35*edge_u*edge_u);
            return s.body_point({p.x,p.y,p.z+shoulder_wrap+pleats+billow});
        };
        const auto normalize_vec=[](point v,point fallback) -> point {
            const double len=std::sqrt(dot(v,v));
            return len>1e-9 ? v*(1./len) : fallback;
        };

        constexpr int columns=10,rows=14;
        const auto u_at=[](int i) { return i==0 ? 0. : i==columns ? 1. : .055+(i-1)*.89/(columns-2); };
        const auto v_at=[](int i) { return i==0 ? 0. : i==rows ? 1. : .045+(i-1)*.91/(rows-2); };

        std::array<std::array<point,columns+1>,rows+1> back{},front{},normals{};
        for (int y=0;y<=rows;++y) for (int x=0;x<=columns;++x)
            back[y][x]=base_surface(u_at(x),v_at(y));

        const point default_out=s.body.forward*-1.;
        for (int y=0;y<=rows;++y) for (int x=0;x<=columns;++x)
        {
            const point du=back[y][std::min(x+1,columns)]-back[y][std::max(x-1,0)];
            const point dv=back[std::min(y+1,rows)][x]-back[std::max(y-1,0)][x];
            point n=normalize_vec(cross(du,dv),default_out);
            if (y==0 && dot(n,default_out)<0) n=n*-1.;
            normals[y][x]=n;
            // Subtle sleek taper right at the shoulder yoke, full 3D thickness down the body & hem.
            const double local_t=depth*(y==0 ? .76 : (y==rows ? 1.06 : 1.));
            front[y][x]=back[y][x]+n*local_t;
        }

        // World-space directional sunlight + sky/ground hemisphere + view Fresnel sheen.
        const point sun_dir=normalize_vec({.42,.82,.39},{0,1,0});
        const auto shade_color=[&](ImVec4 base,point n,point center,double v_coord,bool is_art,bool is_lining,bool is_rim) -> ImVec4
        {
            const point view_dir=normalize_vec(s.camera-center,n);
            const double ndotl=std::clamp(dot(n,sun_dir),-1.,1.);
            const double ndotv=std::clamp(dot(n,view_dir),0.,1.);
            const double wrap_diff=.58+.42*ndotl;
            const double hemi=.06*n.y;
            const point half_vec=normalize_vec(sun_dir+view_dir,n);
            const double spec=std::pow(std::max(0.,dot(n,half_vec)),is_rim ? 10. : 16.)*(is_rim ? .30 : (is_lining ? .07 : .18));
            const double fresnel=std::pow(1.-ndotv,2.5)*(is_lining ? .10 : (is_rim ? .26 : .20));
            const double collar_ao=1.-.10*std::exp(-v_coord*14.);
            double lit=1.+(wrap_diff-1.+hemi)*light_strength;
            if (is_art) lit=.74+.26*lit; // Preserve rich artwork saturation while clearly showing 3D folds.
            lit=std::clamp(lit*collar_ao,is_art ? .66 : .48,1.16);
            const float factor=static_cast<float>(lit);
            const float lift=static_cast<float>((spec+fresnel)*light_strength*(is_art ? .55 : .85));
            ImVec4 out=base;
            out.x=std::clamp(out.x*factor+lift,0.f,1.f);
            out.y=std::clamp(out.y*factor+lift,0.f,1.f);
            out.z=std::clamp(out.z*factor+lift,0.f,1.f);
            return out;
        };

        auto accent_color=tint(config.theme_color,config.color,config.opacity);
        if (image && !config.tint_art)
            accent_color=config.style==8 ? ImVec4(.96f,.62f,.22f,config.opacity) : ImVec4(.60f,.78f,1.f,config.opacity);
        ImVec4 lining_base=accent_color;
        if (image && !config.tint_art)
            lining_base=config.style==8 ? ImVec4(.24f,.09f,.07f,config.opacity) : ImVec4(.10f,.14f,.28f,config.opacity);
        else { lining_base.x*=.34f; lining_base.y*=.34f; lining_base.z*=.38f; }
        ImVec4 rim_base=accent_color;
        if (config.trim) {
            rim_base.x=std::clamp(rim_base.x*.65f+.28f,0.f,1.f);
            rim_base.y=std::clamp(rim_base.y*.65f+.28f,0.f,1.f);
            rim_base.z=std::clamp(rim_base.z*.65f+.28f,0.f,1.f);
        } else {
            rim_base.x*=.72f; rim_base.y*=.72f; rim_base.z*=.72f;
        }

        // Camera-facing quad emitter: only submits front-facing surfaces of the closed 3D shell,
        // preventing translucent double-bleed and keeping triangle count lean.
        const auto emit_quad=[&](point p0,point p1,point p2,point p3,ImVec4 col,bool is_art,bool is_lining,bool is_rim,
            double v_coord,ImTextureID tex=nullptr,std::array<ImVec2,4> uvs={})
        {
            const point center=(p0+p1+p2+p3)*.25;
            const point fn=normalize_vec(cross(p1-p0,p3-p0),default_out);
            if (dot(fn,s.camera-center)<=0.) return;
            const ImVec4 lit=shade_color(col,fn,center,v_coord,is_art,is_lining,is_rim);
            m.faces.push_back({{p0,p3,p1},lit,tex,std::array<ImVec2,3>{uvs[0],uvs[3],uvs[1]}});
            m.faces.push_back({{p1,p3,p2},lit,tex,std::array<ImVec2,3>{uvs[1],uvs[3],uvs[2]}});
        };

        m.faces.reserve(columns*rows*2+128);

        // 1) Outer sculpted artwork / fabric face + Inner dark velvet lining face.
        for (int y=0;y<rows;++y) for (int x=0;x<columns;++x)
        {
            const double u=(u_at(x)+u_at(x+1))*.5,v=(v_at(y)+v_at(y+1))*.5;
            const float u0=float(u_at(x)),u1=float(u_at(x+1)),v0=float(v_at(y)),v1=float(v_at(y+1));
            auto c=image && !config.tint_art ? ImVec4(1,1,1,config.opacity) :
                tint(config.theme_color,config.color,config.opacity,static_cast<int>(v*100+u*20));
            const bool border=(config.style==1 || config.style==2 || config.style==3 || config.style==6) &&
                (x==0 || x==columns-1 || y==0 || y==rows-1);
            const auto pattern=cape_design::sample(config.style,u,v);
            c.x*=pattern.shade; c.y*=pattern.shade; c.z*=pattern.shade;
            if (pattern.ember>0) {
                const float blend=pattern.ember*.85f;
                c.x=c.x*(1-blend)+blend;
                c.y=c.y*(1-blend)+blend*(.12f+pattern.ember*.55f);
                c.z=c.z*(1-blend)+blend*.035f;
            }
            if (border) { c.x=c.x*.45f+.50f; c.y=c.y*.45f+.50f; c.z=c.z*.45f+.50f; }

            // Outer face (outward normal = cross(front_b - front_a, front_d - front_a) = -forward).
            emit_quad(front[y][x],front[y][x+1],front[y+1][x+1],front[y+1][x],
                c,image!=nullptr,false,false,v,image,{{{u0,v0},{u1,v0},{u1,v1},{u0,v1}}});

            // Inner lining face (outward normal = cross(back_d - back_a, back_b - back_a) = +forward).
            ImVec4 inner=lining_base;
            if (border || (config.trim && (x==0 || x==columns-1 || y==rows-1))) {
                inner.x=inner.x*.65f+rim_base.x*.35f;
                inner.y=inner.y*.65f+rim_base.y*.35f;
                inner.z=inner.z*.65f+rim_base.z*.35f;
            }
            emit_quad(back[y][x],back[y+1][x],back[y+1][x+1],back[y][x+1],
                inner,false,true,false,v);
        }

        // 2) Solid 3D extruded perimeter walls (left, right, bottom hem, top shoulder collar).
        for (int y=0;y<rows;++y)
        {
            const double v=(v_at(y)+v_at(y+1))*.5;
            ImVec4 side_col=config.trim ? rim_base : tint(config.theme_color,config.color,config.opacity,static_cast<int>(v*100));
            if (!config.trim && image && !config.tint_art) side_col=rim_base;
            // Left wall (outward -right) and Right wall (outward +right).
            emit_quad(front[y][0],front[y+1][0],back[y+1][0],back[y][0],side_col,false,false,true,v);
            emit_quad(front[y][columns],back[y][columns],back[y+1][columns],front[y+1][columns],side_col,false,false,true,v);
        }
        for (int x=0;x<columns;++x)
        {
            const double u=(u_at(x)+u_at(x+1))*.5;
            ImVec4 cap_col=config.trim ? rim_base : tint(config.theme_color,config.color,config.opacity,static_cast<int>(u*25));
            if (!config.trim && image && !config.tint_art) cap_col=rim_base;
            // Bottom hem (outward -up) and Top collar yoke (outward +up).
            emit_quad(front[rows][x],front[rows][x+1],back[rows][x+1],back[rows][x],cap_col,false,false,true,1.);
            emit_quad(front[0][x],back[0][x],back[0][x+1],front[0][x+1],cap_col,false,false,true,0.);
        }

        // 3) Crisp outer silhouette bevel trim (only emitted when outer surface faces camera).
        if (config.trim || config.glow)
        {
            ImVec4 bevel=rim_base;
            bevel.w=std::min(1.f,config.opacity*(config.trim ? .82f : .42f));
            const auto emit_bevel=[&](point a,point b,point na,point nb) {
                const point mid=(a+b)*.5;
                if (dot(na+nb,s.camera-mid)<=0.) return;
                m.edges.push_back({a,b,bevel});
            };
            for (int y=0;y<rows;++y) {
                emit_bevel(front[y][0],front[y+1][0],normals[y][0],normals[y+1][0]);
                emit_bevel(front[y][columns],front[y+1][columns],normals[y][columns],normals[y+1][columns]);
            }
            for (int x=0;x<columns;++x) {
                emit_bevel(front[rows][x],front[rows][x+1],normals[rows][x],normals[rows][x+1]);
                emit_bevel(front[0][x],front[0][x+1],normals[0][x],normals[0][x+1]);
            }
        }

        // 4) Raised 3D embroidery strips sitting cleanly above the outer cloth face.
        const auto design=cape_design::strokes(config.style);
        if (!design.empty() || config.style==4)
        {
            auto emblem=accent_color;
            emblem.x=emblem.x*.25f+.72f; emblem.y=emblem.y*.25f+.72f; emblem.z=emblem.z*.25f+.72f;
            emblem.w=std::min(1.f,emblem.w*1.15f);
            const auto sample_outer=[&](double u,double v,point& out_normal) -> point
            {
                u=std::clamp(u,0.,1.); v=std::clamp(v,0.,1.);
                int ix=0,iy=0;
                while (ix+1<columns && u_at(ix+1)<u) ++ix;
                while (iy+1<rows && v_at(iy+1)<v) ++iy;
                const double ux0=u_at(ix),ux1=u_at(ix+1),vy0=v_at(iy),vy1=v_at(iy+1);
                const double ax=(ux1>ux0) ? std::clamp((u-ux0)/(ux1-ux0),0.,1.) : 0.;
                const double ay=(vy1>vy0) ? std::clamp((v-vy0)/(vy1-vy0),0.,1.) : 0.;
                const auto bilerp=[&](const auto& grid) {
                    return (grid[iy][ix]*(1-ax)+grid[iy][ix+1]*ax)*(1-ay)+
                        (grid[iy+1][ix]*(1-ax)+grid[iy+1][ix+1]*ax)*ay;
                };
                out_normal=normalize_vec(bilerp(normals),default_out);
                return bilerp(front)+out_normal*.004;
            };
            const auto stroke=[&](cape_design::uv a,cape_design::uv b)
            {
                constexpr int steps=10;
                const double dx=b.x-a.x,dy=b.y-a.y,len=std::hypot(dx,dy);
                if (len<1e-6) return;
                const double nx=-dy/len*.0035,ny=dx/len*.0035;
                for (int i=1;i<=steps;++i)
                {
                    const double t0=double(i-1)/steps,t1=double(i)/steps;
                    point n0{},n1{},n2{},n3{};
                    const auto p=sample_outer(std::clamp(a.x+dx*t0+nx,0.,1.),std::clamp(a.y+dy*t0+ny,0.,1.),n0);
                    const auto q=sample_outer(std::clamp(a.x+dx*t0-nx,0.,1.),std::clamp(a.y+dy*t0-ny,0.,1.),n1);
                    const auto r=sample_outer(std::clamp(a.x+dx*t1+nx,0.,1.),std::clamp(a.y+dy*t1+ny,0.,1.),n2);
                    const auto t=sample_outer(std::clamp(a.x+dx*t1-nx,0.,1.),std::clamp(a.y+dy*t1-ny,0.,1.),n3);
                    const point center=(p+q+r+t)*.25;
                    const point n=normalize_vec(n0+n1+n2+n3,default_out);
                    if (dot(n,s.camera-center)<=0.) continue;
                    const ImVec4 lit=shade_color(emblem,n,center,(a.y+b.y)*.5,false,false,true);
                    m.faces.push_back({{p,q,r},lit}); m.faces.push_back({{r,q,t},lit});
                }
            };
            for (const auto& line:design) stroke(line.a,line.b);
            if (config.style==4) {
                emblem={1.f,.48f,.12f,emblem.w};
                for (int i=0;i<24;++i) {
                    const auto flame=[](double u) {
                        return cape_design::uv{static_cast<float>(u),
                            static_cast<float>(.45+.22*std::sin(u*19.)+.12*std::cos(u*31.))};
                    };
                    stroke(flame(.06+i*.88/24),flame(.06+(i+1)*.88/24));
                }
            }
        }
    },config.glow);
    if (!rendered) motion.clear();
}

void cosmetics::draw_trails(const module_settings::trails& config,trail_state& storage)
{
    if (!platform::jni_context::bind_current_thread()) return;
    struct cleanup { ~cleanup() { platform::jni_context::clear_exception(); } } clear_on_exit;
    jni::frame frame{128};
    auto& state=*storage.state_;
    try
    {
        scene s;
        if (!capture(s,false)) { storage.clear(); return; }
        if (!std::isfinite(config.lifetime) || !std::isfinite(config.density) || !std::isfinite(config.size))
        { storage.clear(); return; }
        const services::game::overlay_identity identity(s.context.world,s.context.player);
        if (state.session.observe(identity) || state.mode!=config.mode) state.clear_motion();
        state.mode=config.mode;
        const int age=static_cast<int>(s.context.player.age.get());
        if (platform::jni_context::clear_exception()) { storage.clear(); return; }
        const double now=ImGui::GetTime();
        const point delta=s.position-state.previous;
        const double elapsed=now-state.time;
        if (!state.initialized || age<state.age || elapsed<0 || elapsed>.25 || dot(delta,delta)>9.)
        {
            state.clear_motion(); state.initialized=true; state.previous=s.position;
            state.time=now; state.age=age;
        }
        else
        {
            const double distance=std::hypot(delta.x,delta.z);
            const bool grounded=s.context.player.isOnGround.call()==JNI_TRUE;
            if (platform::jni_context::clear_exception()) { storage.clear(); return; }
            const bool water=s.context.player.isTouchingWater.call()==JNI_TRUE;
            if (platform::jni_context::clear_exception()) { storage.clear(); return; }
            const bool lava=s.context.player.isInLava.call()==JNI_TRUE;
            if (platform::jni_context::clear_exception()) { storage.clear(); return; }
            const bool reduced=gui::ui_state::get_preferences().reduce_motion;
            const bool particles=config.mode!=1 && !water && !lava;
            const bool feet=config.mode!=0 && grounded && !water && !lava;
            const auto emission=[&](double& carry,double spacing,const auto& emit)
            {
                if (distance<1e-5) return;
                const double first=spacing-carry;
                int emitted=0;
                for (double d=first;d<=distance && emitted<8;d+=spacing,++emitted)
                    emit(state.previous+delta*(d/distance));
                carry=std::fmod(carry+distance,spacing);
            };
            if (particles) emission(state.particle_distance,
                (reduced ? .32 : .14)/std::clamp(config.density,.5f,2.f),[&](point at)
            {
                trail_particle particle;
                particle.origin=at+point{(state.noise()-.5)*.24,.12+state.noise()*.24,(state.noise()-.5)*.24};
                particle.velocity=reduced ? point{} : point{(state.noise()-.5)*.12,.12+state.noise()*.18,(state.noise()-.5)*.12};
                particle.radius=.025*(.7+state.noise()*.6);
                particle.color_offset=static_cast<int>(now*65);
                particle.color=tint(config.theme_color,config.color,1.f,particle.color_offset);
                particle.born=now; state.particles.push_back(particle);
                if (state.particles.size()>96) state.particles.pop_front();
            });
            else state.particle_distance=0;
            if (feet) emission(state.foot_distance,.46,[&](point at)
            {
                const double sign=state.left ? -1. : 1.;
                at=at+s.body.right*(sign*.11);
                trail_ray ground;
                if (!cast_trail_ray(s,at+point{0,.3,0},at-point{0,1.2,0},ground,true) || !ground.blocked || !ground.top) return;
                footprint foot;
                foot.position=ground.position+point{0,.015,0};
                foot.yaw=std::atan2(s.body.right.z,s.body.right.x)+sign*.09;
                foot.color_offset=static_cast<int>(now*65);
                foot.color=tint(config.theme_color,config.color,1.f,foot.color_offset);
                foot.born=now; state.feet.push_back(foot); state.left=!state.left;
                if (state.feet.size()>48) state.feet.pop_front();
            });
            else state.foot_distance=0;
            state.previous=s.position; state.time=now; state.age=age;
        }
        const double lifetime=std::clamp(config.lifetime,.5f,5.f);
        const double particle_lifetime=std::min(lifetime,2.5);
        std::erase_if(state.particles,[&](const auto& p) { return now-p.born>=particle_lifetime; });
        std::erase_if(state.feet,[&](const auto& p) { return now-p.born>=lifetime; });

        // Rotate a bounded ray budget across both lists. Full collision shapes
        // (including slabs/stairs) decide visibility; no depth-buffer guessing.
        const auto count=state.feet.size()+state.particles.size();
        int budget=12;
        for (std::size_t scanned=0;scanned<count && budget>0;++scanned)
        {
            const auto index=state.visibility_cursor++%count;
            auto check=[&](auto& sample,point position)
            {
                if (sample.next_visibility>now) return;
                --budget;
                trail_ray ray;
                sample.visible=cast_trail_ray(s,s.camera,position,ray) && !ray.blocked;
                sample.next_visibility=now+.20;
            };
            if (index<state.feet.size()) check(state.feet[index],state.feet[index].position);
            else
            {
                auto& p=state.particles[index-state.feet.size()];
                check(p,p.position(now-p.born));
            }
        }
        mesh m;
        const double size=std::clamp(config.size,.5f,1.5f);
        const auto quad=[&](point a,point b,point c,point d,ImVec4 color)
        {
            m.faces.push_back({{a,b,c},color}); m.faces.push_back({{a,c,d},color});
            for (const auto& e: {std::pair{a,b},std::pair{b,c},std::pair{c,d},std::pair{d,a}})
                m.edges.push_back({e.first,e.second,color});
        };
        for (auto& foot:state.feet)
        {
            if (!foot.visible || dot(foot.position-s.camera,foot.position-s.camera)>1600) continue;
            const double age=std::clamp((now-foot.born)/lifetime,0.,1.);
            auto c=effect_tint(foot.color,config.theme_color,config.color,foot.color_offset);
            c.w*=config.opacity*static_cast<float>(visual_effects_logic::envelope(age,.06));
            const basis axes=player_basis(foot.yaw*180./pi);
            const auto vertex=[&](double x,double z) { return foot.position+axes.apply({x*size,0,z*size}); };
            quad(vertex(-.060,-.035),vertex(.060,-.035),vertex(.048,.13),vertex(-.048,.13),c);
            quad(vertex(-.045,-.14),vertex(.045,-.14),vertex(.050,-.065),vertex(-.050,-.065),c);
        }
        for (auto& p:state.particles)
        {
            if (!p.visible) continue;
            const double age=now-p.born;
            const point center=p.position(age);
            if (dot(center-s.camera,center-s.camera)>1600) continue;
            const double t=std::clamp(age/particle_lifetime,0.,1.);
            auto c=effect_tint(p.color,config.theme_color,config.color,p.color_offset);
            c.w*=config.opacity*static_cast<float>(visual_effects_logic::envelope(t));
            const bool reduced=gui::ui_state::get_preferences().reduce_motion;
            const double radius=p.radius*size*(reduced ? 1. : (.65+.35*visual_effects_logic::ease_out(t/.15))*(1.-t*.35));
            quad(center+s.view.up*radius,center+s.view.right*radius,
                center-s.view.up*radius,center-s.view.right*radius,c);
        }
        if (!m.faces.empty()) render(s,m,config.glow);
    }
    catch (...) { platform::jni_context::clear_exception(); storage.clear(); }
}

struct cosmetics::visual_effect_state::runtime
{
    services::game::overlay_session session;
    std::deque<trail_particle> particles;
    std::deque<footprint> circles;
    std::vector<std::array<point,2>> boxes;
    maps::LivingEntity target{nullptr,true};
    visual_effects_logic::hit_detector hits;
    visual_effects_logic::jump_detector jumps;
    point previous{}, block{};
    double time = -1, next_shape = 0, target_seen = -1, block_started = 0;
    int age = -1;
    bool block_valid = false;
    std::uint32_t random = 0x91bd235fu;
    std::size_t visibility_cursor = 0;
    double noise() { random ^= random<<13; random ^= random>>17; random ^= random<<5; return random/4294967295.; }
    void reset()
    {
        particles.clear(); circles.clear(); boxes.clear(); target.clear_ref();
        hits.reset(); jumps.reset(); previous = {}; time = -1; age = -1;
        next_shape = block_started = 0; target_seen = -1; block_valid = false; visibility_cursor = 0;
    }
    bool observe(const scene& s, double now)
    {
        const int current_age = s.context.player.age.get();
        if (platform::jni_context::clear_exception()) return false;
        if (session.observe({s.context.world,s.context.player}) || now < time || now-time > .5 ||
            current_age < age || (time >= 0 && dot(s.position-previous,s.position-previous) > 9.)) reset();
        age = current_age; return true;
    }
    void advance(const scene& s, double now) { previous = s.position; time = now; }
};
cosmetics::visual_effect_state::visual_effect_state() : state_(std::make_unique<runtime>()) {}
cosmetics::visual_effect_state::~visual_effect_state() = default;
void cosmetics::visual_effect_state::clear() { state_->reset(); state_->session.reset(); }

namespace
{
    int effect_segments(const scene& s, point center, double radius)
    {
        const auto framebuffer=ImGui::GetIO().DisplayFramebufferScale;
        const double pixels=radius*s.focal/std::max(.05,s.to_view(center).z-radius)
            *std::max(framebuffer.x,framebuffer.y);
        return visual_effects_logic::circle_segments(pixels);
    }
    void effect_ring(mesh& m, point center, point right, point up, double radius, ImVec4 color, int segments,
        double phase=0., double sweep=1.)
    {
        for (int i=0;i<segments;++i) {
            const double a=phase+2*pi*sweep*i/segments,b=phase+2*pi*sweep*(i+1)/segments;
            m.edges.push_back({center+(right*std::cos(a)+up*std::sin(a))*radius,
                center+(right*std::cos(b)+up*std::sin(b))*radius,color});
        }
    }
    bool effect_visible(const scene& s, point p)
    {
        trail_ray ray;
        return cast_trail_ray(s,s.camera,p,ray) && !ray.blocked;
    }
    struct effect_cleanup { ~effect_cleanup() { platform::jni_context::clear_exception(); } };
}

void cosmetics::draw_hit_particles(const module_settings::hit_particles& config, visual_effect_state& storage)
{
    if (!platform::jni_context::bind_current_thread()) return;
    effect_cleanup cleanup; jni::frame frame{128};
    auto& state=*storage.state_;
    try {
        scene s; const double now=ImGui::GetTime();
        if (!capture(s,false,false) || !state.observe(s,now)) { storage.clear(); return; }
        const int ticks=s.context.player.lastAttackedTicks.get();
        if (platform::jni_context::clear_exception()) { storage.clear(); return; }
        // Arm BEFORE refreshing the crosshair. Knockback can move the attacked
        // entity out of the crosshair on the very frame the cooldown resets.
        state.hits.observe_attack(ticks,now);
        // Briefly retain the same target during acknowledgement; a quick
        // crosshair exit must not turn this into particles on another entity.
        if (!state.hits.pending(now)) {
            // A cosmetic follows vanilla's living target, not combat filters
            // (friends/AntiBot must not suppress actual visible hit effects).
            auto target=services::target::crosshair_entity(s.context.instance);
            if (platform::jni_context::clear_exception()) { storage.clear(); return; }
            const bool valid=target && target.is_instance_of<maps::LivingEntity>() &&
                !target.is_same_object(s.context.player) && target.isAlive.call()==JNI_TRUE;
            if (platform::jni_context::clear_exception()) { storage.clear(); return; }
            if (valid) {
                state.target_seen=now;
                if (!state.target.is_same_object(target)) state.target=maps::LivingEntity(target.object_instance,false);
            } else if (now-state.target_seen>.12) state.target.clear_ref();
        }
        if (state.target) {
            auto position=state.target.getLerpedPos.call(std::clamp(platform::adapter::get().get_tick_delta(s.context.instance),0.f,1.f));
            const int id=state.target.getId.call(),hurt=state.target.hurtTime.get();
            const float health=state.target.getHealth.call();
            const double height=state.target.getHeight.call();
            if (platform::jni_context::clear_exception() || !position) { storage.clear(); return; }
            const point center=from(position.to_vector3d())+point{0,height*.6,0};
            if (platform::jni_context::clear_exception() || !finite(center) || !std::isfinite(height) || height<=0) { storage.clear(); return; }
            const bool hit=state.hits.sample(ticks,id,hurt,health,now);
            if (hit && dot(center-s.camera,center-s.camera)<144. && effect_visible(s,center)) {
                const int count=gui::ui_state::get_preferences().reduce_motion ? 4 : std::clamp(config.count,4,24);
                for (int i=0;i<count;++i) {
                    while (state.particles.size()>=visual_effects_logic::max_particles) state.particles.pop_front();
                    trail_particle p;
                    const double theta = state.noise() * 2.0 * pi;
                    const double elev = (state.noise() - 0.25) * 1.15;
                    const double speed = 1.15 + state.noise() * 1.45;
                    p.origin=center+point{(state.noise()-.5)*.28,(state.noise()-.5)*.34,(state.noise()-.5)*.28};
                    p.velocity={std::cos(theta)*std::cos(elev)*speed, 0.35 + std::sin(elev)*speed*0.75, std::sin(theta)*std::cos(elev)*speed};
                    p.color_offset=i*16;
                    p.color=tint(config.theme_color,config.color,1.f,p.color_offset); p.born=now;
                    p.radius=.042+state.noise()*.026; p.visible=true; state.particles.push_back(p);
                }
            }
        } else state.hits.sample(ticks,-1,0,0,now);
        const double lifetime=std::clamp(config.lifetime,.2f,1.5f);
        while (!state.particles.empty() && now-state.particles.front().born>=lifetime) state.particles.pop_front();
        // Visibility queries are round-robin and bounded independently of FPS/count.
        int budget=4;
        for (std::size_t n=0;n<state.particles.size() && budget>0;++n) {
            auto& p=state.particles[state.visibility_cursor++%state.particles.size()];
            if (p.next_visibility>now) continue;
            --budget; p.visible=effect_visible(s,p.position(now-p.born)); p.next_visibility=now+.18;
        }
        mesh m;
        for (auto& p:state.particles) {
            if (!p.visible) continue;
            const double age=now-p.born,t=std::clamp(age/lifetime,0.,1.);
            // Exponential air drag + gentle gravity for fluid, buoyant hit bursts
            const double drag_t = (1.0 - std::exp(-2.6 * age)) / 2.6;
            const point center = p.origin + p.velocity * drag_t - point{0, 0.5 * 1.65 * age * age, 0};
            if (dot(center-s.camera,center-s.camera)>576.) continue;
            auto color=effect_tint(p.color,config.theme_color,config.color,p.color_offset);
            const float fade = static_cast<float>(visual_effects_logic::envelope(t, .06) * (1.0 - t * 0.25));
            color.w*=config.opacity*fade;
            const bool reduced=gui::ui_state::get_preferences().reduce_motion;
            const double growth=reduced ? 1. : .55+.45*visual_effects_logic::ease_out(t/.14);
            const double r=p.radius*std::clamp(config.size,.5f,2.f)*growth*(1-t*.38);
            const ImVec4 core_col(
                std::min(1.f, color.x * 0.45f + 0.55f),
                std::min(1.f, color.y * 0.45f + 0.55f),
                std::min(1.f, color.z * 0.45f + 0.55f),
                std::min(1.f, color.w * 1.15f));
            if (config.style==3) {
                // Glow Orb: layered luminous halo + crisp bright core
                const auto push_disc = [&](double rad, ImVec4 col, int segs) {
                    for (int i = 0; i < segs; ++i) {
                        const double a = 2.0 * pi * i / segs;
                        const double b = 2.0 * pi * (i + 1) / segs;
                        const point pa = center + (s.view.right * std::cos(a) + s.view.up * std::sin(a)) * rad;
                        const point pb = center + (s.view.right * std::cos(b) + s.view.up * std::sin(b)) * rad;
                        m.faces.push_back({{center, pa, pb}, col});
                    }
                };
                ImVec4 outer = color; outer.w *= 0.24f;
                ImVec4 mid = color; mid.w *= 0.58f;
                push_disc(r * 1.65, outer, 10);
                push_disc(r * 0.95, mid, 10);
                push_disc(r * 0.45, core_col, 8);
            }
            else if (config.style==2) {
                // Dual-halo expanding ring
                const double radius=r*(reduced ? 1. : 1.+t*.65);
                const int segs = effect_segments(s,center,radius);
                ImVec4 outer = color; outer.w *= 0.42f;
                effect_ring(m,center,s.view.right,s.view.up,radius * 1.25,outer,segs);
                effect_ring(m,center,s.view.right,s.view.up,radius,core_col,segs);
            }
            else if (config.style==1) {
                // Kinetic Spark: tapered trail aligned to instantaneous damped velocity + hot tip
                const point vel = p.velocity * std::exp(-2.6 * age) - point{0, 1.65 * age, 0};
                const point tail = center - vel * (.040 + .055 * (1. - t));
                m.edges.push_back({center, tail, color});
                m.edges.push_back({center, center - vel * .020, core_col});
                const double tip_r = r * 0.32;
                m.faces.push_back({{center + s.view.up * tip_r, center + s.view.right * tip_r, center - s.view.up * tip_r}, core_col});
                m.faces.push_back({{center + s.view.up * tip_r, center - s.view.up * tip_r, center - s.view.right * tip_r}, core_col});
            }
            else {
                // Spinning 4-point Star with luminous diamond core
                const double spin_dir = (p.color_offset & 16) ? 1.0 : -1.0;
                const double angle=reduced ? 0. : age * 2.4 * spin_dir;
                const point right=s.view.right*std::cos(angle)+s.view.up*std::sin(angle);
                const point up=s.view.up*std::cos(angle)-s.view.right*std::sin(angle);
                const double ir = r * 0.28;
                const point top = center + up * r, bot = center - up * r;
                const point lft = center - right * r, rgt = center + right * r;
                const point ne = center + (right + up) * ir, nw = center + (up - right) * ir;
                const point se = center + (right - up) * ir, sw = center - (right + up) * ir;
                m.faces.push_back({{center, top, ne}, color});
                m.faces.push_back({{center, nw, top}, color});
                m.faces.push_back({{center, rgt, se}, color});
                m.faces.push_back({{center, ne, rgt}, color});
                m.faces.push_back({{center, bot, sw}, color});
                m.faces.push_back({{center, se, bot}, color});
                m.faces.push_back({{center, lft, nw}, color});
                m.faces.push_back({{center, sw, lft}, color});
                m.edges.push_back({lft, rgt, core_col});
                m.edges.push_back({bot, top, core_col});
            }
        }
        render(s,m,config.glow); state.advance(s,now);
    } catch (...) { storage.clear(); }
}

void cosmetics::draw_jump_circles(const module_settings::jump_circles& config, visual_effect_state& storage)
{
    if (!platform::jni_context::bind_current_thread()) return;
    effect_cleanup cleanup; jni::frame frame{96};
    auto& state=*storage.state_;
    try {
        scene s; const double now=ImGui::GetTime();
        if (!capture(s,false,false) || !state.observe(s,now)) { storage.clear(); return; }
        const bool grounded=s.context.player.isOnGround.call()==JNI_TRUE;
        const bool excluded=s.context.player.isTouchingWater.call() || s.context.player.isInLava.call() ||
            s.context.player.hasVehicle.call() || s.context.player.isFallFlying.call();
        auto velocity=s.context.player.getVelocity.call();
        if (platform::jni_context::clear_exception() || !velocity) { storage.clear(); return; }
        const double vertical=velocity.y.get();
        if (platform::jni_context::clear_exception() || !std::isfinite(vertical)) { storage.clear(); return; }
        const int event=state.jumps.sample(grounded,vertical>.05);
        if (excluded) state.jumps.reset();
        if (!excluded && event && (config.trigger==2 || config.trigger==event-1)) {
            const point origin=event==1 ? state.previous : s.position;
            trail_ray ground;
            if (cast_trail_ray(s,origin+point{0,.25,0},origin-point{0,1.2,0},ground,true) && ground.blocked && ground.top) {
                while (state.circles.size()>=visual_effects_logic::max_circles) state.circles.pop_front();
                footprint ring; ring.position=ground.position+point{0,.025,0}; ring.born=now;
                ring.color=tint(config.theme_color,config.color,1.f); state.circles.push_back(ring);
            }
        }
        const double lifetime=std::clamp(config.lifetime,.3f,2.f);
        while (!state.circles.empty() && now-state.circles.front().born>=lifetime) state.circles.pop_front();
        mesh m; int budget=2;
        for (auto& ring:state.circles) {
            if (ring.next_visibility<=now && budget>0) {
                --budget; ring.visible=effect_visible(s,ring.position+point{0,.02,0}); ring.next_visibility=now+.2;
            }
            if (!ring.visible || dot(ring.position-s.camera,ring.position-s.camera)>1024.) continue;
            const double t=std::clamp((now-ring.born)/lifetime,0.,1.);
            const bool reduced=gui::ui_state::get_preferences().reduce_motion;
            const double expand=reduced ? .75 : .15+.85*visual_effects_logic::ease_out(t);
            const double radius=std::clamp(config.radius,.3f,1.5f)*expand;
            auto color=effect_tint(ring.color,config.theme_color,config.color);
            color.w*=config.opacity*static_cast<float>(visual_effects_logic::envelope(t));
            const int segments=effect_segments(s,ring.position,radius);
            effect_ring(m,ring.position,{1,0,0},{0,0,1},radius,color,segments);
            if (config.style==1) {
                auto inner_color=color; inner_color.w*=.6f;
                const double inner=reduced ? .77 : .48+.29*visual_effects_logic::ease_out(t);
                effect_ring(m,ring.position,{1,0,0},{0,0,1},radius*inner,inner_color,
                    effect_segments(s,ring.position,radius*inner));
                if (!reduced) {
                    // A short moving accent between the expanding rings, bounded
                    // to a quarter of the outer ring's geometry budget.
                    auto accent=color; accent.w*=.35f;
                    effect_ring(m,ring.position,{1,0,0},{0,0,1},radius*(inner+1.)*.5,accent,
                        std::max(4,segments/4),t*pi*1.5,.18);
                }
            }
        }
        render(s,m,config.glow); state.advance(s,now);
    } catch (...) { storage.clear(); }
}

void cosmetics::draw_block_highlight(const module_settings::block_highlight& config, visual_effect_state& storage)
{
    if (!platform::jni_context::bind_current_thread()) return;
    effect_cleanup cleanup; jni::frame frame{128};
    auto& state=*storage.state_;
    try {
        scene s; const double now=ImGui::GetTime();
        if (!capture(s,false,false) || !state.observe(s,now)) { storage.clear(); return; }
        auto hit=s.context.instance.crosshairTarget.get();
        auto type=hit ? hit.getType.call() : maps::HitResult$Type{};
        auto block_type=maps::HitResult$Type{}.BLOCK.get();
        if (platform::jni_context::clear_exception() || !type || !type.is_same_object(block_type)) { state.block_valid=false; state.boxes.clear(); state.advance(s,now); return; }
        auto pos=maps::BlockHitResult(hit.object_instance,false).getBlockPos.call();
        if (platform::jni_context::clear_exception() || !pos) { storage.clear(); return; }
        const point block{double(pos.getX.call()),double(pos.getY.call()),double(pos.getZ.call())};
        if (platform::jni_context::clear_exception() || !finite(block)) { storage.clear(); return; }
        if (!state.block_valid || dot(block-state.block,block-state.block)>0) state.block_started=now;
        if (!state.block_valid || dot(block-state.block,block-state.block)>0 || now>=state.next_shape) {
            state.boxes.clear(); state.block=block; state.block_valid=true; state.next_shape=now+.05;
            auto raw=s.context.world.getBlockState.call(pos);
            if (platform::jni_context::clear_exception() || !raw) { storage.clear(); return; }
            block_highlight_bindings::State value(raw.object_instance,false);
            auto shape=value.outline.call(block_highlight_bindings::BlockView(s.context.world.object_instance,false),pos);
            auto boxes=shape ? shape.boxes.call() : block_highlight_bindings::List{};
            const int count=boxes ? boxes.size.call() : 0;
            if (platform::jni_context::clear_exception() || count<0 || count>static_cast<int>(visual_effects_logic::max_shape_boxes)) { storage.clear(); return; }
            for (int i=0;i<count;++i) {
                jni::frame box_frame{8};
                auto object=boxes.get.call(i); maps::Box box(object.object_instance,false);
                if (platform::jni_context::clear_exception() || !box) { storage.clear(); return; }
                const point low{box.minX.get(),box.minY.get(),box.minZ.get()}, high{box.maxX.get(),box.maxY.get(),box.maxZ.get()};
                if (platform::jni_context::clear_exception() || !finite(low) || !finite(high)) { storage.clear(); return; }
                state.boxes.push_back({block+low,block+high});
            }
        }
        mesh m;
        const float appearance=gui::ui_state::get_preferences().reduce_motion ? 1.f
            : static_cast<float>(visual_effects_logic::smoothstep((now-state.block_started)/.12));
        const auto outline=tint(config.theme_color,config.color,config.opacity*appearance);
        auto fill=outline; fill.w=config.fill ? config.fill_opacity*outline.w : 0.f;
        constexpr int edges[][2]{{0,1},{1,2},{2,3},{3,0},{4,5},{5,6},{6,7},{7,4},{0,4},{1,5},{2,6},{3,7}};
        constexpr int faces[][4]{{0,3,2,1},{4,5,6,7},{0,1,5,4},{1,2,6,5},{3,7,6,2},{0,4,7,3}};
        for (const auto& box:state.boxes) {
            const auto a=box[0]-point{.002,.002,.002},b=box[1]+point{.002,.002,.002};
            const point p[]{{a.x,a.y,a.z},{b.x,a.y,a.z},{b.x,b.y,a.z},{a.x,b.y,a.z},
                {a.x,a.y,b.z},{b.x,a.y,b.z},{b.x,b.y,b.z},{a.x,b.y,b.z}};
            for (const auto& edge:edges) m.edges.push_back({p[edge[0]],p[edge[1]],outline});
            if (fill.w>0) for (const auto& face:faces) {
                const auto center=(p[face[0]]+p[face[2]])*.5;
                const auto normal=cross(p[face[1]]-p[face[0]],p[face[2]]-p[face[0]]);
                // Only camera-facing surfaces: no translucent back-face pileup.
                if (dot(normal,s.camera-center)<=0) continue;
                m.faces.push_back({{p[face[0]],p[face[1]],p[face[2]]},fill});
                m.faces.push_back({{p[face[0]],p[face[2]],p[face[3]]},fill});
            }
        }
        render(s,m,config.glow); state.advance(s,now);
    } catch (...) { storage.clear(); }
}
