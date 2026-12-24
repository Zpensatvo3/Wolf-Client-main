#include "xray.hpp"
#include "block_icon_bindings.hpp"
#include "../../gui/gui.hpp"
#include "../../platform/adapter/item_model.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/client_context.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../ui_redirect.hpp"
#include "../../../resource.h"

#include <jvmti.h>
#include <algorithm>
#include <atomic>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
#include <imgui/imgui.h>

extern JavaVM* jvm;

namespace
{
    template<class T> T xray_checked(JNIEnv* env, T value)
    {
        if (env->ExceptionCheck() || !value) throw std::runtime_error("X-Ray JNI binding");
        return value;
    }

    std::span<const unsigned char> xray_resource(int id)
    {
        HMODULE owner = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&xray_resource), &owner);
        auto entry = FindResourceW(owner, MAKEINTRESOURCEW(id), RT_RCDATA);
        if (!entry) return {};
        return { static_cast<const unsigned char*>(LockResource(LoadResource(owner, entry))), SizeofResource(owner, entry) };
    }

    std::string display_block_name(const std::string& identifier)
    {
        std::string name = identifier;
        const std::size_t sep = name.find(':');
        if (sep != std::string::npos) name.erase(0, sep + 1);
        bool cap = true;
        for (char& ch : name)
        {
            if (ch == '_') { ch = ' '; cap = true; continue; }
            if (cap && ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
            cap = false;
        }
        return name;
    }

    std::string join_blocks(const std::vector<std::string>& blocks)
    {
        std::string out;
        out.reserve(blocks.size() * 28);
        for (const auto& b : blocks)
        {
            if (!b.empty()) { out += b; out.push_back('\n'); }
        }
        return out;
    }
}

struct modules::xray::runtime
{
    inline static std::atomic<runtime*> transforming{ nullptr };
    jvmtiEnv* tooling = nullptr;
    services::game::overlay_session session;
    jclass client_cls = nullptr;
    jclass block_cls = nullptr;
    jclass state_cls = nullptr;
    jclass occlusion_builder_cls = nullptr;
    jclass occlusion_data_cls = nullptr;
    jclass world_renderer_cls = nullptr;
    jclass terrain_model_cls = nullptr;
    jclass sodium_context_cls = nullptr;
    jclass sodium_occlusion_cls = nullptr;
    jclass sodium_culler_cls = nullptr;
    jclass bridge = nullptr;
    jclass transformer = nullptr;
    jmethodID configure = nullptr;
    jmethodID maintain = nullptr;
    jmethodID reload_chunks = nullptr;
    jmethodID hook_summary = nullptr;
    jmethodID stop = nullptr;
    jmethodID transform = nullptr;
    bool installed = false;
    bool changed = false;
    bool failed = false;
    bool configured = false;
    bool was_active = false;
    bool sodium_detected = false;
    module_settings::xray previous{};
    std::string hooks_text;
    std::string error;

    static void JNICALL class_bytes(jvmtiEnv* tools, JNIEnv* env, jclass redefining, jobject,
        const char*, jobject, jint size, const unsigned char* bytes, jint* new_size, unsigned char** new_bytes)
    {
        auto* self = transforming.load(std::memory_order_acquire);
        if (!self || !redefining) return;
        const bool match =
            (self->client_cls && env->IsSameObject(redefining, self->client_cls)) ||
            (self->block_cls && env->IsSameObject(redefining, self->block_cls)) ||
            (self->state_cls && env->IsSameObject(redefining, self->state_cls)) ||
            (self->occlusion_builder_cls && env->IsSameObject(redefining, self->occlusion_builder_cls)) ||
            (self->occlusion_data_cls && env->IsSameObject(redefining, self->occlusion_data_cls)) ||
            (self->world_renderer_cls && env->IsSameObject(redefining, self->world_renderer_cls)) ||
            (self->terrain_model_cls && env->IsSameObject(redefining, self->terrain_model_cls)) ||
            (self->sodium_context_cls && env->IsSameObject(redefining, self->sodium_context_cls)) ||
            (self->sodium_occlusion_cls && env->IsSameObject(redefining, self->sodium_occlusion_cls)) ||
            (self->sodium_culler_cls && env->IsSameObject(redefining, self->sodium_culler_cls));
        if (!match) return;

        if (env->PushLocalFrame(8) != JNI_OK) { if (env->ExceptionCheck()) env->ExceptionClear(); return; }
        auto input = env->NewByteArray(size);
        if (input) env->SetByteArrayRegion(input, 0, size, reinterpret_cast<const jbyte*>(bytes));
        auto result = input && !env->ExceptionCheck()
            ? static_cast<jbyteArray>(env->CallStaticObjectMethod(self->transformer, self->transform,
                input, static_cast<jint>(mc::target.build_id)))
            : nullptr;
        if (result && !env->ExceptionCheck())
        {
            const int length = env->GetArrayLength(result);
            unsigned char* output = nullptr;
            if (length > 0 && length < size * 4 + 65536 && tools->Allocate(length, &output) == JVMTI_ERROR_NONE)
            {
                env->GetByteArrayRegion(result, 0, length, reinterpret_cast<jbyte*>(output));
                if (!env->ExceptionCheck()) { *new_size = length; *new_bytes = output; self->changed = true; }
                else tools->Deallocate(output);
            }
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        env->PopLocalFrame(nullptr);
    }

    void disable(JNIEnv* env)
    {
        if (bridge && stop) env->CallStaticVoidMethod(bridge, stop);
        if (env->ExceptionCheck()) env->ExceptionClear();
        services::game::set_unculled_terrain(services::game::terrain_owner::xray, false);
        was_active = false;
        configured = false;
    }

    void shutdown(JNIEnv* env)
    {
        disable(env);
        session.reset();
        if (tooling)
        {
            tooling->SetEventNotificationMode(JVMTI_DISABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
            if (changed)
            {
                jclass targets[10]{};
                int count = 0;
                for (jclass c : { client_cls, block_cls, state_cls, occlusion_builder_cls, occlusion_data_cls,
                    world_renderer_cls, terrain_model_cls, sodium_context_cls, sodium_occlusion_cls, sodium_culler_cls })
                {
                    if (c) targets[count++] = c;
                }
                if (count > 0) tooling->RetransformClasses(count, targets);
            }
            tooling->DisposeEnvironment();
            tooling = nullptr;
        }
        if (env->ExceptionCheck()) env->ExceptionClear();
        for (auto* ref : { &client_cls, &block_cls, &state_cls, &occlusion_builder_cls, &occlusion_data_cls,
            &world_renderer_cls, &terrain_model_cls, &sodium_context_cls, &sodium_occlusion_cls, &sodium_culler_cls, &bridge, &transformer })
        {
            if (*ref) { env->DeleteGlobalRef(*ref); *ref = nullptr; }
        }
        installed = changed = sodium_detected = false;
        hooks_text.clear();
        configure = maintain = reload_chunks = hook_summary = stop = transform = nullptr;
    }

    bool connect(JNIEnv* env)
    {
        if (installed) return true;
        if (failed || !jvm) return false;
        try
        {
            auto game = xray_checked(env, jni::get_cached_jclass<maps::MinecraftClient>());
            auto klass = xray_checked(env, env->FindClass("java/lang/Class"));
            auto get_loader = xray_checked(env, env->GetMethodID(klass, "getClassLoader", "()Ljava/lang/ClassLoader;"));
            auto loader = xray_checked(env, env->CallObjectMethod(game, get_loader));
            auto for_name = xray_checked(env, env->GetStaticMethodID(
                klass, "forName", "(Ljava/lang/String;ZLjava/lang/ClassLoader;)Ljava/lang/Class;"));

            auto load_opt = [&](const char* dotted, const char* binary, int resource) -> jclass
            {
                auto name = xray_checked(env, env->NewStringUTF(dotted));
                auto type = static_cast<jclass>(env->CallStaticObjectMethod(klass, for_name, name, JNI_TRUE, loader));
                if (env->ExceptionCheck()) { env->ExceptionClear(); type = nullptr; }
                if (!type && resource)
                {
                    auto bytes = xray_resource(resource);
                    if (bytes.empty()) throw std::runtime_error("X-Ray resource missing");
                    type = env->DefineClass(binary, loader, reinterpret_cast<const jbyte*>(bytes.data()),
                        static_cast<jsize>(bytes.size()));
                    if (env->ExceptionCheck()) { env->ExceptionClear(); type = nullptr; }
                }
                if (!type) return nullptr;
                auto g = static_cast<jclass>(env->NewGlobalRef(type));
                env->DeleteLocalRef(type);
                return g;
            };

            bridge = load_opt("net.onestep.visual.XrayBridge", "net/onestep/visual/XrayBridge", IDR_XRAY_BRIDGE);
            transformer = load_opt("net.onestep.visual.XrayTransformer", "net/onestep/visual/XrayTransformer", IDR_XRAY_TRANSFORMER);
            if (!bridge || !transformer) throw std::runtime_error("X-Ray bridge classes unavailable");

            client_cls = load_opt(ONESTEP_MINECRAFT_26_1 ? "net.minecraft.client.Minecraft" : "net.minecraft.class_310", nullptr, 0);
            block_cls = load_opt(ONESTEP_MINECRAFT_26_1 ? "net.minecraft.world.level.block.Block" : "net.minecraft.class_2248", nullptr, 0);
            state_cls = load_opt(ONESTEP_MINECRAFT_26_1 ? "net.minecraft.world.level.block.state.BlockBehaviour$BlockStateBase" : "net.minecraft.class_4970$class_4971", nullptr, 0);
            occlusion_builder_cls = load_opt(ONESTEP_MINECRAFT_26_1 ? "net.minecraft.client.renderer.chunk.VisGraph" : "net.minecraft.class_852", nullptr, 0);
            occlusion_data_cls = load_opt(ONESTEP_MINECRAFT_26_1 ? "net.minecraft.client.renderer.chunk.VisibilitySet" : "net.minecraft.class_854", nullptr, 0);
            world_renderer_cls = load_opt(ONESTEP_MINECRAFT_26_1 ? "net.minecraft.client.renderer.LevelRenderer" : "net.minecraft.class_761", nullptr, 0);
            if (!block_cls || !state_cls) throw std::runtime_error("Minecraft block classes unavailable");

            // Optional Sodium support (0.6/0.7/0.8+ caffeinemc or legacy jellysquid).
            // Sodium 0.8 moved terrain face culling out of the FRAPI package.
            sodium_context_cls = load_opt(
                "net.caffeinemc.mods.sodium.client.render.model.AbstractBlockRenderContext", nullptr, 0);
            if (!sodium_context_cls)
            {
                sodium_context_cls = load_opt(
                    "net.caffeinemc.mods.sodium.client.render.frapi.render.AbstractBlockRenderContext", nullptr, 0);
            }
            sodium_occlusion_cls = load_opt(
                "net.caffeinemc.mods.sodium.client.render.chunk.compile.pipeline.BlockOcclusionCache", nullptr, 0);
            if (!sodium_occlusion_cls)
            {
                sodium_occlusion_cls = load_opt(
                    "me.jellysquid.mods.sodium.client.render.chunk.compile.pipeline.BlockOcclusionCache", nullptr, 0);
            }
            sodium_culler_cls = load_opt(
                "net.caffeinemc.mods.sodium.client.render.chunk.occlusion.OcclusionCuller", nullptr, 0);
            if (!sodium_culler_cls)
            {
                sodium_culler_cls = load_opt(
                    "me.jellysquid.mods.sodium.client.render.chunk.occlusion.OcclusionCuller", nullptr, 0);
            }
            sodium_detected = (sodium_context_cls != nullptr || sodium_occlusion_cls != nullptr || sodium_culler_cls != nullptr);

            // The terrain renderer has the block position needed for whole-block exposure.
            if (!ONESTEP_MINECRAFT_26_1)
                terrain_model_cls = load_opt(sodium_detected
                    ? "net.caffeinemc.mods.sodium.client.render.chunk.compile.pipeline.BlockRenderer"
                    : "net.minecraft.class_776", nullptr, 0);

            configure = xray_checked(env, env->GetStaticMethodID(bridge, "configure", "(ZZZZZLjava/lang/String;)V"));
            maintain = xray_checked(env, env->GetStaticMethodID(bridge, "maintain", "()V"));
            reload_chunks = xray_checked(env, env->GetStaticMethodID(bridge, "reloadChunks", "()V"));
            hook_summary = xray_checked(env, env->GetStaticMethodID(bridge, "hookSummary", "()Ljava/lang/String;"));
            stop = xray_checked(env, env->GetStaticMethodID(bridge, "stop", "()V"));
            auto prepare = xray_checked(env, env->GetStaticMethodID(bridge, "prepare", "(Ljava/lang/ClassLoader;I)V"));
            env->CallStaticVoidMethod(bridge, prepare, loader, static_cast<jint>(mc::target.build_id));
            if (env->ExceptionCheck()) throw std::runtime_error("X-Ray bridge prepare failed");

            transform = xray_checked(env, env->GetStaticMethodID(transformer, "transform", "([BI)[B"));
            if (jvm->GetEnv(reinterpret_cast<void**>(&tooling), JVMTI_VERSION_1_2) != JNI_OK || !tooling)
                throw std::runtime_error("JVMTI unavailable");

            jvmtiCapabilities capability{};
            capability.can_retransform_classes = 1;
            if (tooling->AddCapabilities(&capability) != JVMTI_ERROR_NONE)
                throw std::runtime_error("Retransformation unavailable");

            jvmtiEventCallbacks callbacks{};
            callbacks.ClassFileLoadHook = &class_bytes;
            if (tooling->SetEventCallbacks(&callbacks, sizeof(callbacks)) != JVMTI_ERROR_NONE)
                throw std::runtime_error("Hook callback failed");

            transforming.store(this, std::memory_order_release);
            auto status = tooling->SetEventNotificationMode(JVMTI_ENABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
            if (status == JVMTI_ERROR_NONE)
            {
                // Retransform core classes first, then optional classes individually so one mismatch cannot abort the rest.
                jclass core[2]{ block_cls, state_cls };
                status = tooling->RetransformClasses(2, core);
                if (status == JVMTI_ERROR_NONE)
                {
                    for (jclass opt : { client_cls, occlusion_builder_cls, occlusion_data_cls, world_renderer_cls,
                        terrain_model_cls, sodium_context_cls, sodium_occlusion_cls, sodium_culler_cls })
                    {
                        if (opt) tooling->RetransformClasses(1, &opt);
                    }
                }
            }
            tooling->SetEventNotificationMode(JVMTI_DISABLE, JVMTI_EVENT_CLASS_FILE_LOAD_HOOK, nullptr);
            transforming.store(nullptr, std::memory_order_release);
            if (status != JVMTI_ERROR_NONE || !changed)
                throw std::runtime_error("X-Ray hook failed (status=" + std::to_string(static_cast<int>(status)) + ")");

            if (auto summary = static_cast<jstring>(env->CallStaticObjectMethod(bridge, hook_summary));
                summary && !env->ExceptionCheck())
            {
                if (const char* chars = env->GetStringUTFChars(summary, nullptr))
                {
                    hooks_text = chars;
                    env->ReleaseStringUTFChars(summary, chars);
                }
                env->DeleteLocalRef(summary);
            }
            if (env->ExceptionCheck()) env->ExceptionClear();

            installed = true;
            return true;
        }
        catch (const std::exception& ex)
        {
            std::string detail = ex.what();
            if (env->ExceptionCheck())
            {
                jthrowable exc = env->ExceptionOccurred();
                env->ExceptionClear();
                if (exc)
                {
                    jclass cls = env->GetObjectClass(exc);
                    jmethodID to_str = cls ? env->GetMethodID(cls, "toString", "()Ljava/lang/String;") : nullptr;
                    if (to_str)
                    {
                        auto jstr = static_cast<jstring>(env->CallObjectMethod(exc, to_str));
                        if (jstr && !env->ExceptionCheck())
                        {
                            const char* chars = env->GetStringUTFChars(jstr, nullptr);
                            if (chars) { detail += ": "; detail += chars; env->ReleaseStringUTFChars(jstr, chars); }
                            env->DeleteLocalRef(jstr);
                        }
                    }
                    if (cls) env->DeleteLocalRef(cls);
                    env->DeleteLocalRef(exc);
                }
            }
            if (env->ExceptionCheck()) env->ExceptionClear();
            transforming.store(nullptr, std::memory_order_release);
            shutdown(env);
            failed = true;
            error = detail;
            return false;
        }
        catch (...)
        {
            if (env->ExceptionCheck()) env->ExceptionClear();
            transforming.store(nullptr, std::memory_order_release);
            shutdown(env);
            failed = true;
            error = "X-Ray could not connect to the game renderer.";
            return false;
        }
    }

    void update(JNIEnv* env, const module_settings::xray& cfg, bool active, bool force_reload)
    {
        if (configured && previous == cfg && active == was_active && !force_reload)
        {
            if (active && bridge && maintain)
            {
                env->CallStaticVoidMethod(bridge, maintain);
                if (env->ExceptionCheck()) env->ExceptionClear();
            }
            return;
        }

        const std::string joined = join_blocks(cfg.selected_blocks);
        jstring jblocks = env->NewStringUTF(joined.c_str());
        if (!jblocks || env->ExceptionCheck())
        {
            if (env->ExceptionCheck()) env->ExceptionClear();
            return;
        }
        env->CallStaticVoidMethod(
            bridge,
            configure,
            active ? JNI_TRUE : JNI_FALSE,
            cfg.full_bright ? JNI_TRUE : JNI_FALSE,
            cfg.show_fluids ? JNI_TRUE : JNI_FALSE,
            cfg.show_containers ? JNI_TRUE : JNI_FALSE,
            cfg.exposed_only ? JNI_TRUE : JNI_FALSE,
            jblocks
        );
        env->DeleteLocalRef(jblocks);
        if (!env->ExceptionCheck())
            env->CallStaticVoidMethod(bridge, reload_chunks);
        if (env->ExceptionCheck())
        {
            env->ExceptionClear();
            return;
        }
        previous = cfg;
        was_active = active;
        configured = true;
    }
};

modules::xray::xray() : module("xray", "Visual", "xray"), state_(std::make_unique<runtime>()) {}
modules::xray::~xray() = default;

void modules::xray::on_render_shutdown()
{
    block_icons_.clear();
    if (!state_) return;
    if (platform::jni_context::bind_current_thread())
    {
        jni::frame frame{ 16 };
        if (auto* env = jni::get_env()) state_->shutdown(env);
    }
}

void modules::xray::render_overlay()
{
    if (!state_) return;
    if (!enabled && !state_->was_active) return;
    if (!platform::jni_context::bind_current_thread())
    {
        if (!enabled) render_cleanup_pending = true;
        return;
    }
    jni::frame frame{ 48 };
    auto* env = jni::get_env();
    if (!env) return;

    if (!enabled || gui::loader_visible || gui::should_unload)
    {
        if (state_->installed && state_->was_active) state_->disable(env);
        return;
    }

    services::game::client_context context;
    if (!services::game::capture_client_context(context, true, false))
    {
        if (state_->installed && state_->was_active) state_->disable(env);
        return;
    }

    if (!state_->connect(env)) return;
    const bool world_changed = state_->session.observe({ context.world, context.player });
    const bool manual_reload = reload_requested_.exchange(false, std::memory_order_acq_rel);
    // Acquire before the bridge snapshots culling and release after it restores it.
    services::game::set_unculled_terrain(services::game::terrain_owner::xray, true, context.instance.object_instance);
    state_->update(env, settings_.read(), true, world_changed || manual_reload);
    if (!state_->was_active) state_->disable(env);
}

void modules::xray::render_options()
{
    gui::settings::edit(settings_, module_settings::xray::schema(), [&](auto& candidate) {
        gui::settings::render(candidate, module_settings::xray::schema());

        const float avail = ImGui::GetContentRegionAvail().x;
        constexpr float btn_h = 28.0f;
        static const std::vector<std::string> groups[]{
            {
                "minecraft:diamond_ore", "minecraft:deepslate_diamond_ore",
                "minecraft:ancient_debris",
                "minecraft:emerald_ore", "minecraft:deepslate_emerald_ore",
                "minecraft:gold_ore", "minecraft:deepslate_gold_ore", "minecraft:nether_gold_ore",
                "minecraft:iron_ore", "minecraft:deepslate_iron_ore",
                "minecraft:redstone_ore", "minecraft:deepslate_redstone_ore",
                "minecraft:lapis_ore", "minecraft:deepslate_lapis_ore",
                "minecraft:coal_ore", "minecraft:deepslate_coal_ore",
                "minecraft:copper_ore", "minecraft:deepslate_copper_ore",
                "minecraft:nether_quartz_ore"
            },
            {
                "minecraft:diamond_ore", "minecraft:deepslate_diamond_ore",
                "minecraft:ancient_debris",
                "minecraft:emerald_ore", "minecraft:deepslate_emerald_ore",
                "minecraft:gold_ore", "minecraft:deepslate_gold_ore",
                "minecraft:diamond_block", "minecraft:netherite_block",
                "minecraft:emerald_block", "minecraft:gold_block",
                "minecraft:beacon", "minecraft:obsidian", "minecraft:crying_obsidian"
            },
            {
                "minecraft:ancient_debris",
                "minecraft:nether_gold_ore",
                "minecraft:nether_quartz_ore",
                "minecraft:gilded_blackstone",
                "minecraft:glowstone",
                "minecraft:crying_obsidian",
                "minecraft:obsidian",
                "minecraft:spawner"
            }
        };
        const gui::settings::preset_option presets[]{
            {"Ores", nullptr, candidate.selected_blocks == groups[0]},
            {"Valuables", nullptr, candidate.selected_blocks == groups[1]},
            {"Nether", nullptr, candidate.selected_blocks == groups[2]},
            {"Clear", nullptr, false, true}
        };
        const int chosen = gui::settings::render_presets(presets);
        if (chosen == 3) candidate.selected_blocks.clear();
        else if (chosen >= 0) candidate.selected_blocks = groups[chosen];
        ImGui::Dummy({ 0.0f, 4.0f });
        if (gui::action_button("Reload Chunks##xray_reload", { avail, btn_h }, gui::action_tone::accent))
            reload_requested_.store(true, std::memory_order_release);
        ImGui::Dummy({ 0.0f, 4.0f });

        if (state_ && !state_->error.empty())
            ImGui::TextColored({ 1.f, .45f, .45f, 1.f }, "%s", state_->error.c_str());
        else if (state_ && state_->installed)
        {
            ImGui::TextDisabled("Renderer: %s", state_->sodium_detected ? "Vanilla + Sodium" : "Vanilla");
            if (!state_->hooks_text.empty())
                ImGui::TextWrapped("Hooks: %s", state_->hooks_text.c_str());
        }

        bool needs_catalog = false;
        {
            std::scoped_lock lock(catalog_mutex_);
            needs_catalog = !registry_loaded_;
        }
        if (needs_catalog && platform::jni_context::bind_current_thread())
        {
            try
            {
                jni::frame frame{ 2048 };
                maps::DefaultedRegistry block_registry = maps::Registries{}.BLOCK.get();
                std::vector<std::string> catalog;
                maps::Iterator iterator = block_registry ? block_registry.iterator.call() : maps::Iterator{};
                while (iterator && iterator.hasNext.call() == JNI_TRUE && !platform::jni_context::clear_exception())
                {
                    maps::Object block = iterator.next.call();
                    maps::Identifier identifier = block ? block_registry.getId.call(block) : maps::Identifier{};
                    maps::String text = identifier && !platform::jni_context::clear_exception() ? identifier.toString.call() : maps::String{};
                    if (text && !platform::jni_context::clear_exception()) catalog.push_back(text.to_string());
                    platform::jni_context::clear_exception();
                }
                if (!catalog.empty())
                {
                    std::sort(catalog.begin(), catalog.end());
                    catalog.erase(std::unique(catalog.begin(), catalog.end()), catalog.end());
                    std::scoped_lock lock(catalog_mutex_);
                    available_blocks_ = std::move(catalog);
                    registry_loaded_ = true;
                }
            }
            catch (...) { platform::jni_context::clear_exception(); }
        }

        std::vector<std::string> catalog;
        {
            std::scoped_lock lock(catalog_mutex_);
            catalog = available_blocks_;
        }
        if (picker_catalog_.size() != catalog.size())
        {
            picker_catalog_.clear();
            for (const auto& key : catalog)
            {
                const auto label = display_block_name(key);
                picker_catalog_.push_back({ key, label, gui::block_picker::lowercase(key + " " + label) });
            }
        }
        const int frame_number = ImGui::GetFrameCount();
        if (picker_frame_ + 1 != frame_number) block_icons_.clear();
        picker_frame_ = frame_number;
        while (block_icons_.size() > 192)
        {
            auto oldest = std::min_element(block_icons_.begin(), block_icons_.end(),
                [](const auto& a, const auto& b) { return a.second.last_used < b.second.last_used; });
            block_icons_.erase(oldest);
        }
        std::optional<services::game::client_context> context;
        bool context_checked = false, game_ready = false;
        int reads_left = 2;
        const double now = ImGui::GetTime();
        const auto icon = [&](const std::string& key, ImDrawList* draw, ImVec2 minimum, ImVec2 maximum)
        {
            auto found = block_icons_.find(key);
            if (reads_left > 0 && (found == block_icons_.end() || found->second.refresh_at <= now))
            {
                --reads_left;
                std::vector<gui::item_icons::quad> quads;
                try
                {
                    if (!context_checked)
                    {
                        context_checked = true;
                        if (platform::jni_context::bind_current_thread())
                        {
                            context.emplace();
                            game_ready = services::game::capture_client_context(*context, true, false);
                        }
                    }
                    if (game_ready)
                    {
                        jni::frame icon_frame{ 128 };
                        const auto identifier = block_icon_bindings::Identifier{}.parse.call(maps::String::create(key.c_str()));
                        const auto registry = maps::Registries{}.BLOCK.get();
                        const auto object = identifier && registry && !platform::jni_context::clear_exception()
                            ? block_icon_bindings::Registry(registry.object_instance, false).get.call(identifier) : maps::Object{};
                        const auto item = object && !platform::jni_context::clear_exception()
                            ? maps::Block(object.object_instance, false).asItem.call() : maps::Item{};
                        const auto stack = item && !platform::jni_context::clear_exception()
                            ? block_icon_bindings::Item(item.object_instance, false).default_stack.call() : maps::ItemStack{};
                        if (stack && !platform::jni_context::clear_exception() && stack.isEmpty.call() != JNI_TRUE
                            && !platform::jni_context::clear_exception())
                        {
                            const auto translation = item.getTranslationKey.call();
                            if (translation && !platform::jni_context::clear_exception())
                                quads = gui::item_icons::project(platform::adapter::read_item_model(context->instance,
                                    maps::World(context->world.object_instance, false),
                                    maps::LivingEntity(context->player.object_instance, false), stack, translation.to_string()));
                        }
                    }
                }
                catch (...) { quads.clear(); }
                if (platform::jni_context::clear_exception()) quads.clear();
                auto& cached = block_icons_[key];
                cached.quads = std::move(quads);
                cached.refresh_at = now + 2.0;
                found = block_icons_.find(key);
            }
            if (found != block_icons_.end()) found->second.last_used = frame_number;
            if (found != block_icons_.end() && !found->second.quads.empty())
                gui::item_icons::draw(draw, found->second.quads, minimum, maximum);
            else
            {
                const ImVec2 center((minimum.x + maximum.x) * 0.5f, (minimum.y + maximum.y) * 0.5f);
                const ImU32 color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
                draw->AddQuad({ center.x, center.y - 9.f }, { center.x + 9.f, center.y - 4.f },
                    { center.x, center.y + 1.f }, { center.x - 9.f, center.y - 4.f }, color, 1.4f);
                draw->AddLine({ center.x - 9.f, center.y - 4.f }, { center.x - 9.f, center.y + 5.f }, color, 1.4f);
                draw->AddLine({ center.x + 9.f, center.y - 4.f }, { center.x + 9.f, center.y + 5.f }, color, 1.4f);
                draw->AddLine({ center.x, center.y + 1.f }, { center.x, center.y + 10.f }, color, 1.4f);
                draw->AddLine({ center.x - 9.f, center.y + 5.f }, { center.x, center.y + 10.f }, color, 1.4f);
                draw->AddLine({ center.x + 9.f, center.y + 5.f }, { center.x, center.y + 10.f }, color, 1.4f);
            }
        };
        gui::block_picker::render(picker_catalog_, candidate.selected_blocks, picker_state_,
            gui::ui_font, ImGui::GetStyleColorVec4(ImGuiCol_CheckMark), icon);
    });
}
