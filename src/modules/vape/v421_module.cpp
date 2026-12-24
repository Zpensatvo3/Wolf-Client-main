#include "v421_runtime.hpp"
#include "../core/module_registry.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../gui/gui.hpp"
#include "../../gui/widgets.hpp"
#include "../../friends/friends.hpp"
#include "../../services/game/world_bridge.hpp"
#include "../../meta_jni.hpp"
#include <algorithm>
#include <cstring>
#include <chrono>
#include <cmath>
#include <mutex>
#include <stdexcept>

namespace modules::v421
{
    namespace
    {
        template<class T> T require(JNIEnv* env, T value)
        {
            if (env->ExceptionCheck() || !value) throw std::runtime_error("Vape 4.21 adapter unavailable");
            return value;
        }

        struct client_runtime
        {
            jobject object{};
            jmethodID configure{}, filters{}, frame{}, stop{}, status_method{};
            int status{};
            int rendered = -1;
            std::chrono::steady_clock::time_point next_friends{};
            bool failed = false;

            void open(JNIEnv* env)
            {
                if (object) return;
                if (failed) throw std::runtime_error("Vape 4.21 requires Fabric 1.21.11");
                failed = true;
                auto type = require(env, services::game::world_bridge::load_v421(env));
                auto init = require(env, env->GetMethodID(type,"<init>","()V"));
                configure = require(env,env->GetMethodID(type,"configure","(ILjava/lang/String;Z[I)V"));
                filters = require(env,env->GetMethodID(type,"filters","(ILjava/lang/String;Ljava/lang/String;)V"));
                frame = require(env,env->GetMethodID(type,"frame","(ZLjava/lang/String;)V"));
                stop = require(env,env->GetMethodID(type,"stop","()V"));
                status_method = require(env,env->GetMethodID(type,"status","()I"));
                auto instance = require(env,env->NewObject(type,init));
                object = require(env,env->NewGlobalRef(instance));
                failed = false;
            }

            void set_filters(JNIEnv* env,int id,const std::array<std::string,2>& lists)
            {
                open(env);
                auto held=require(env,env->NewStringUTF(lists[0].c_str()));
                auto tools=require(env,env->NewStringUTF(lists[1].c_str()));
                env->CallVoidMethod(object,filters,id,held,tools);
                require(env,true);
            }

            void apply(JNIEnv* env, int index, bool active, const values& v)
            {
                open(env);
                const char* name = catalog[index].java_name;
                if (active && ((index==3 && v[6]==3) || (index==5 && v[8])) &&
                    !services::game::world_bridge::enable_combat_actions(env))
                    throw std::runtime_error("Combat action events unavailable");
                if (active && std::string_view(name) == "Reach" && v[7] &&
                    !services::game::world_bridge::enable_render_state_events(env))
                    throw std::runtime_error("Reach render state events unavailable");
                if (active && std::string_view(name) == "JumpReset" &&
                    !services::game::world_bridge::enable_velocity_events(env))
                    throw std::runtime_error("Jump Reset velocity events unavailable");
                auto key = require(env,env->NewStringUTF(name));
                auto params = require(env,env->NewIntArray(static_cast<jsize>(v.size())));
                std::array<jint,width> payload{};
                std::copy(v.begin(),v.end(),payload.begin());
                env->SetIntArrayRegion(params,0,static_cast<jsize>(payload.size()),payload.data());
                require(env,true);
                env->CallVoidMethod(object,configure,index,key,active ? JNI_TRUE : JNI_FALSE,params);
                require(env,true);
            }

            void update(JNIEnv* env)
            {
                const int current = ImGui::GetFrameCount();
                if (rendered == current) return;
                rendered = current;
                const auto now = std::chrono::steady_clock::now();
                jstring list = nullptr;
                if (now >= next_friends) {
                    std::string names = "\n";
                    for (auto& name : friends::friend_names_snapshot()) {
                        for (unsigned char c : name) names += char(std::tolower(c));
                        names += '\n';
                    }
                    list = require(env,env->NewStringUTF(names.c_str()));
                    next_friends = now + std::chrono::milliseconds(500);
                }
                auto window = gui::get_window();
                const bool allowed = !gui::should_unload && !gui::draw && !gui::loader_visible &&
                    window && GetForegroundWindow() == window;
                env->CallVoidMethod(object,frame,allowed ? JNI_TRUE : JNI_FALSE,list);
                require(env,true);
                status = env->CallIntMethod(object,status_method);
                require(env,true);
                const int count = (status & 65535) - 1;
                if (allowed && count >= 0) {
                    auto* draw = ImGui::GetBackgroundDrawList();
                    const auto size = ImGui::GetIO().DisplaySize;
                    const std::string text = "Totems  " + std::to_string(count);
                    auto* font = gui::ui_font ? gui::ui_font : ImGui::GetFont();
                    const float w = font->CalcTextSizeA(15.f,FLT_MAX,0.f,text.c_str()).x;
                    ImVec2 origin{std::round((size.x-w)*.5f),std::round(size.y*.5f+32.f)};
                    draw->AddRectFilled({origin.x-10,origin.y-5},{origin.x+w+10,origin.y+20},IM_COL32(13,13,16,215),10);
                    draw->AddText(font,15.f,origin,IM_COL32_WHITE,text.c_str());
                }
            }

            void close(JNIEnv* env)
            {
                if (object) {
                    env->CallVoidMethod(object,stop);
                    platform::jni_context::clear_exception();
                    env->DeleteGlobalRef(object);
                }
                *this = {};
            }
        } runtime;

        class local_module final : public module
        {
            const int index;
            std::mutex lock;
            values options{}, sent{};
            bool active = false;
            std::array<std::string,2> lists{{"swords","pickaxes, shovels"}}, sent_lists{};
            void list_input(int kind)
            {
                char buffer[1024]{};
                auto& text=lists[kind];
                std::memcpy(buffer,text.data(),text.size());
                ImGui::PushID(kind);
                ImGui::SetNextItemWidth(-1.f);
                if (ImGui::InputTextWithHint("##v421_items","swords, slot2, minecraft:mace",buffer,sizeof(buffer)))
                    text=buffer;
                ImGui::PopID();
                gui::option_tooltip("Comma-separated item names, IDs, groups or slots. Append :damage for an exact damage value.");
            }
        public:
            explicit local_module(int i) : module(catalog[i].display,"Vape",catalog[i].id), index(i)
            {
                if (i==9) lists[0]="blocks";
                if (i==15) lists[0]="totem of undying";
                for (size_t n=0; n<options.size(); ++n) options[n] = controls[i].fields[n].initial;
            }
            bool render_when_disabled() const override { return true; }
            bool has_pending_render_cleanup() const override { return active; }
            bool has_custom_options() override { return true; }
            void render_overlay() override
            {
                if (!platform::jni_context::bind_current_thread()) return;
                jni::frame frame{48};
                auto* env = jni::get_env();
                try {
                    bool requested = enabled && !gui::should_unload;
                    if (requested) for (auto id : catalog[index].conflicts) {
                        if (!id) break;
                        auto* other = find_module_by_id(id);
                        if (other && other->enabled) {
                            enabled = requested = false;
                            gui::push_workspace_toast(std::string(get_name())+" disabled for "+other->get_name(),false);
                            break;
                        }
                    }
                    if (!requested && !active) return;
                    values current;
                    {
                        std::lock_guard guard(lock);
                        current = options;
                        if (requested && (!active || lists!=sent_lists)) {
                            runtime.set_filters(env,index,lists);
                            sent_lists=lists;
                        }
                    }
                    if (active != requested || current != sent) {
                        runtime.apply(env,index,requested,current);
                        active = requested;
                        sent = current;
                    }
                    if (active) {
                        runtime.update(env);
                        if ((index==11 && (runtime.status & 65536)) || (index==15 && (runtime.status & 131072))) {
                            runtime.apply(env,index,false,current);
                            enabled = active = false;
                        }
                    }
                } catch (const std::exception& error) {
                    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
                    if (active) {
                        try { runtime.apply(env,index,false,sent); }
                        catch (...) { platform::jni_context::clear_exception(); }
                    }
                    enabled = active = false;
                    gui::push_workspace_toast(std::string(get_name())+" - "+error.what(),false);
                }
            }

            void on_render_shutdown() override
            {
                active = false;
                if (runtime.object && platform::jni_context::bind_current_thread()) runtime.close(jni::get_env());
            }

            void render_options() override
            {
                std::lock_guard guard(lock);
                for (size_t n=0; n<options.size(); ++n) {
                    auto& c = controls[index].fields[n];
                    if (!c.key) break;
                    if ((index==0 && n==12 && !options[7]) || (index==1 && n==10 && !options[7])
                        || (index==11 && n==18 && !options[11])) continue;
                    if (index==2 && (((n==6 || n==14) && !options[5]) || ((n==8 || n==15) && !options[7])
                        || (n==4 && !options[3]) || (n==11 && options[10]) || (n==13 && !options[12]))) continue;
                    if (index==11 && (((n==2 || n==8 || n==9) && options[10]) || (n==12 && !options[11]))) continue;
                    if (index==4 && n==15 && options[14]!=1) continue;
                    if (index==4 && n==13 && options[2]!=0) continue;
                    if (index==3 && n>=7 && options[6]!=3) continue;
                    if (index==8 && n==8 && !options[7]) continue;
                    if (index==15 && (((n==7 || n==9) && !options[6]) || (n==7 && options[9])
                        || (n==11 && !options[10]) || (n==8 && options[10]))) continue;
                    if (c.choices) {
                        gui::option_combo(c.label,&options[n],c.choices,c.high+1);
                        if (c.choices==optimizations && options[n]==2)
                            gui::option_tooltip("Predict hides the attacked crystal locally before server confirmation.");
                        if ((c.choices==items && options[n]==6) || (c.choices==explosion_items && options[n]==4)) list_input(0);
                    } else if (c.high == 1) {
                        bool value = options[n] != 0;
                        if (gui::option_toggle(c.label,&value)) options[n] = value;
                        if (value && std::string_view(c.key)=="break_filter") list_input(1);
                    } else if (c.scale > 1) {
                        float value = float(options[n])/c.scale;
                        if (gui::option_slider(c.label,&value,float(c.low)/c.scale,float(c.high)/c.scale,c.format))
                            options[n] = std::clamp(int(std::lround(value*c.scale)),c.low,c.high);
                    } else gui::option_slider(c.label,&options[n],c.low,c.high,c.format);
                }
            }

            void visit_config(config_visitor& visitor) override
            {
                std::lock_guard guard(lock);
                auto candidate = options;
                auto inputs=lists;
                if (visitor.importing()) visitor.stage_values(true);
                for (size_t n=0; n<options.size(); ++n) {
                    auto& c = controls[index].fields[n];
                    if (!c.key) break;
                    if (!c.choices && c.high == 1) {
                        bool v = candidate[n] != 0;
                        visitor.field(c.key,v);
                        candidate[n] = v;
                    } else visitor.field(c.key,candidate[n]);
                    if (candidate[n] < c.low || candidate[n] > c.high) {
                        visitor.reject("Invalid Vape 4.21 setting");
                        break;
                    }
                }
                for (const auto& c:controls[index].fields) {
                    if (!c.key) break;
                    if (c.choices==items || c.choices==explosion_items) visitor.field("item_entries",inputs[0]);
                    if (std::string_view(c.key)=="break_filter") visitor.field("break_entries",inputs[1]);
                }
                for (const auto& text:inputs)
                    if (text.size()>=1024 || text.find(char(0))!=std::string::npos) {
                        visitor.reject("Invalid item list");
                        if (visitor.importing()) visitor.stage_values(false);
                        return;
                    }
                if (visitor.importing()) visitor.stage_values(false);
                if (visitor.reading() && visitor.valid()) {options=candidate; lists=inputs;}
            }
        };
    }

    void register_modules()
    {
        for (int i=0; i<int(std::size(catalog)); ++i) register_module(new local_module(i));
    }
}
