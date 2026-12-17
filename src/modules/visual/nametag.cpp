#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "nametag.hpp"
#include <Windows.h>
#include "runtime_budget.hpp"
#include <chrono>
#include <unordered_set>
#include "../../services/game/name_protect.hpp"
#include "../../services/game/anti_bot_service.hpp"
#include "../../friends/friends.hpp"
#include "../../ui/settings_renderer.hpp"
#include "../../cache/cache.hpp"
#include "../../platform/jni/jni_context.hpp"
#include "../../services/game/overlay_context.hpp"
#include "../../services/game/render_frame_cache.hpp"
#include "../../platform/adapter/game_adapter.hpp"
#include "../../platform/adapter/item_model.hpp"
#include "../ui_redirect.hpp"
#include "../../gui/gui.hpp"

#include <imgui/imgui.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace
{
	struct nametag_icon_quad
	{
		std::array<ImVec2, 4> position{}, uv{};
		std::uintptr_t texture = 0;
		ImU32 tint = IM_COL32_WHITE;
		float depth = 0.0f;
	};

	struct armor_piece
	{
		bool present = false;
		bool enchanted = false;
		int damage = 0;
		int max_damage = 0;
		std::string key;
	};

	struct nametag_entry
	{
		double x = 0.0;
		double y = 0.0;
		double z = 0.0;
		double prev_x = 0.0;
		double prev_y = 0.0;
		double prev_z = 0.0;
		double curr_x = 0.0;
		double curr_y = 0.0;
		double curr_z = 0.0;
		double height_offset = 0.48;
		bool has_prev = false;
		std::string name;
		float health = 20.0f;
		float max_health = 20.0f;
		float distance = 0.0f;
		bool is_friend = false;
		bool sneaking = false;
		// Helmet, chestplate, leggings, boots.
		std::array<armor_piece, 4> armor{};
	};

	enum class carrier_kind
	{
		armor_stand,
		text_display
	};

	struct player_anchor
	{
		maths::vector3d position{};
		std::string name;
	};

	struct carrier_snapshot
	{
		jobject entity = nullptr;
		carrier_kind kind = carrier_kind::armor_stand;
		maths::vector3d position{};
		std::string text;
        std::string folded_text;
	};

	struct suppressed_carrier
	{
		jobject entity = nullptr;
		jobject original_text = nullptr;
		carrier_kind kind = carrier_kind::armor_stand;
		std::string text;
		jboolean original_name_visible = JNI_FALSE;
		bool active = false;
	};

	std::mutex tag_mutex;
    services::game::overlay_session session;
	std::vector<nametag_entry> tag_entries;
	std::atomic_bool camera_valid{ false };
	std::atomic<double> camera_x{ 0.0 };
	std::atomic<double> camera_y{ 0.0 };
	std::atomic<double> camera_z{ 0.0 };
	std::atomic<float> camera_yaw{ 0.0f };
	std::atomic<float> camera_pitch{ 0.0f };
	std::atomic<float> camera_fov{ 70.0f };
    void clear_tag_snapshot()
    {
        camera_valid.store(false, std::memory_order_release);
        std::lock_guard lock(tag_mutex);
        if (jni::get_env()) session.reset(); else session.invalidate();
        tag_entries.clear();
    }

	std::map<std::string, std::string> original_team_by_player;
    std::string retire_after;
	std::string hidden_team_name;
	jobject scoreboard_identity = nullptr;
	std::vector<suppressed_carrier> suppressed_carriers;
    using tag_clock=std::chrono::steady_clock;
    struct armor_metadata {
        std::array<armor_piece, 4> armor{};
        tag_clock::time_point sampled{};
    };
    // Worker-owned caches. Render only reads the published snapshot.
    std::unordered_map<std::string,armor_metadata> armor_cache;
    // Render-thread-only item icon cache (keyed by player|slot|item_key).
    std::unordered_map<std::string, std::vector<nametag_icon_quad>> render_icon_cache;
    std::uint64_t render_icon_generation = 0;
    tag_clock::time_point next_icon_refresh{};

    bool is_per_player_armor_key(const std::string& item_key)
    {
        return item_key.find("leather") != std::string::npos;
    }

    std::string icon_cache_key(const std::string& player_name, int slot, const std::string& item_key)
    {
        if (!is_per_player_armor_key(item_key))
            return item_key;
        std::string id;
        id.reserve(player_name.size() + item_key.size() + 4);
        id.append(player_name);
        id.push_back('|');
        id.push_back(static_cast<char>('0' + slot));
        id.push_back('|');
        id.append(item_key);
        return id;
    }

    std::vector<nametag_icon_quad> build_item_icon(const maps::ItemStack& stack,
        const services::game::client_context& context, const maps::PlayerEntity& player, const std::string& key)
    {
        const auto source = platform::adapter::read_item_model(context.instance,
            maps::World(context.world.object_instance, false), maps::LivingEntity(player.object_instance, false), stack, key);
        std::vector<nametag_icon_quad> result;
        result.reserve(source.size());
        for (const auto& data : source)
        {
            const glm::vec3 rotation(data.rotation[0], data.rotation[1], data.rotation[2]);
            const glm::vec3 translation(data.translation[0], data.translation[1], data.translation[2]);
            const glm::vec3 scaling(data.scale[0], data.scale[1], data.scale[2]);
            glm::mat4 transform = glm::translate(glm::mat4(1.0f), translation);
            transform = glm::rotate(transform, glm::radians(rotation.x), glm::vec3(1, 0, 0));
            transform = glm::rotate(transform, glm::radians(rotation.y), glm::vec3(0, 1, 0));
            transform = glm::rotate(transform, glm::radians(rotation.z), glm::vec3(0, 0, 1));
            transform = glm::scale(transform, scaling);
            nametag_icon_quad quad;
            std::array<glm::vec3, 4> vertex{};
            bool valid = true;
            for (int point = 0; point < 4; ++point)
            {
                vertex[point] = glm::vec3(transform * glm::vec4(data.position[point][0] - 0.5f,
                    data.position[point][1] - 0.5f, data.position[point][2] - 0.5f, 1.0f));
                quad.position[point] = { 0.5f + vertex[point].x, 0.5f - vertex[point].y };
                quad.uv[point] = { data.uv[point][0], data.uv[point][1] };
                quad.depth += vertex[point].z * 0.25f;
                valid &= std::isfinite(quad.position[point].x) && std::isfinite(quad.position[point].y)
                    && std::isfinite(vertex[point].z) && std::isfinite(quad.uv[point].x) && std::isfinite(quad.uv[point].y)
                    && std::abs(quad.position[point].x) < 8.0f && std::abs(quad.position[point].y) < 8.0f;
            }
            if (!valid) continue;
            const glm::vec3 normal = glm::cross(vertex[1] - vertex[0], vertex[2] - vertex[0]);
            if (normal.z <= 0.000001f) continue;
            quad.texture = data.texture;
            const float light = data.side_lit ? 0.65f + 0.35f * std::clamp(glm::dot(glm::normalize(normal),
                glm::normalize(glm::vec3(-0.2f, 1.0f, 0.7f))), 0.0f, 1.0f) : 1.0f;
            quad.tint = IM_COL32(static_cast<int>(((data.tint >> 16) & 255) * light),
                static_cast<int>(((data.tint >> 8) & 255) * light), static_cast<int>((data.tint & 255) * light), 255);
            result.push_back(quad);
        }
        std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.depth < b.depth; });
        return result;
    }

    void refresh_render_icons(const services::game::client_context& context, const std::vector<nametag_entry>& entries)
    {
        bool any_missing = false;
        for (const auto& entry : entries)
        {
            for (int slot = 0; slot < 4; ++slot)
            {
                const auto& key = entry.armor[slot].key;
                if (!entry.armor[slot].present || key.empty()) continue;
                const bool present = is_per_player_armor_key(key)
                    ? render_icon_cache.contains(icon_cache_key(entry.name, slot, key))
                    : render_icon_cache.contains(key);
                if (!present)
                {
                    any_missing = true;
                    break;
                }
            }
            if (any_missing) break;
        }
        const auto now = tag_clock::now();
        if (!any_missing || now < next_icon_refresh) return;
        next_icon_refresh = now + std::chrono::milliseconds(150);
        if (render_icon_cache.size() > 256) render_icon_cache.clear();

        auto& adapter = platform::adapter::get();
        maps::List players = adapter.get_players(context.world);
        if (platform::jni_context::clear_exception() || !players) return;
        maps::Iterator it = maps::Iterable(players.object_instance, false).iterator.call();
        if (platform::jni_context::clear_exception() || !it) return;

        static constexpr int armor_indices[4] = { 3, 2, 1, 0 };
        int baked_this_frame = 0;
        while (it.hasNext.call() == JNI_TRUE && baked_this_frame < 12)
        {
            jni::frame loop_frame{ 48 };
            maps::Object obj = it.next.call();
            if (platform::jni_context::clear_exception() || !obj) continue;
            maps::Entity entity(obj.object_instance, false);
            if (!entity || entity.is_same_object(context.player)) continue;
            maps::String jname = entity.getEntityName();
            if (platform::jni_context::clear_exception() || !jname) continue;
            const std::string name = jname.to_string();
            if (name.empty()) continue;

            maps::PlayerEntity player(obj.object_instance, false);
            maps::PlayerInventory inventory = player.getInventory();
            if (platform::jni_context::clear_exception() || !inventory) continue;

            for (int slot = 0; slot < 4 && baked_this_frame < 12; ++slot)
            {
                maps::ItemStack stack = inventory.armor_stack(armor_indices[slot]);
                if (!stack || stack.isEmpty.call() == JNI_TRUE || platform::jni_context::clear_exception())
                    continue;
                maps::Item item = stack.item.get();
                maps::String jkey = item ? item.getTranslationKey() : maps::String{};
                if (platform::jni_context::clear_exception() || !jkey) continue;
                const std::string key = jkey.to_string();
                if (key.empty()) continue;

                const std::string cid = icon_cache_key(name, slot, key);
                if (render_icon_cache.contains(cid)) continue;
                auto quads = build_item_icon(stack, context, player, key);
                if (!platform::jni_context::clear_exception())
                {
                    render_icon_cache.emplace(cid, std::move(quads));
                    ++baked_this_frame;
                }
            }
        }
        platform::jni_context::clear_exception();
    }
    tag_clock::time_point next_discovery{};
    std::uint64_t worker_generation=0;
    bool cleanup_pending=false;
    std::atomic_bool cleanup_waiting{false};
    tag_clock::time_point next_cleanup{};

    bool restore_team(const maps::Scoreboard& board,const maps::Team& hidden,
        const std::string& name,const std::string& original)
    {
        if (!board || !hidden) return false;
        auto java_name=maps::String::create(name.c_str());
        auto current=board.getScoreHolderTeam(java_name);
        if (platform::jni_context::clear_exception()) return false;
        // The server already assigned a different team: leave its newer state alone.
        if (!current || !current.is_same_object(hidden)) return !platform::jni_context::clear_exception();
        maps::Team previous{};
        if (!original.empty()) {
            previous=board.getTeam(maps::String::create(original.c_str()));
            if (platform::jni_context::clear_exception()) return false;
        }
        if (previous) board.addScoreHolderToTeam(java_name,previous);
        else board.removeScoreHolderFromTeam(java_name,hidden);
        return !platform::jni_context::clear_exception();
    }

std::string text_to_string(const maps::Text& text)
	{
		if (!text)
			return {};
		maps::String value = text.getString.call();
		if (platform::jni_context::clear_exception() || !value)
			return {};
		return value.to_string();
	}

	std::string lower_ascii(std::string value)
	{
		std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character)
		{
			return static_cast<char>(std::tolower(character));
		});
		return value;
	}

	suppressed_carrier* find_suppressed_carrier(jobject entity)
	{
		JNIEnv* env = jni::get_env();
		if (!env || !entity)
			return nullptr;
		for (suppressed_carrier& carrier : suppressed_carriers)
		{
			if (carrier.entity && env->IsSameObject(carrier.entity, entity) == JNI_TRUE)
				return &carrier;
		}
		return nullptr;
	}

	bool restore_and_release_carrier(suppressed_carrier& carrier, bool restore)
	{
		JNIEnv* env = jni::get_env();
		if (!env)
			return false;
		if (restore && carrier.entity)
		{
			if (carrier.kind == carrier_kind::armor_stand)
			{
				maps::Entity entity(carrier.entity, false);
				entity.setCustomNameVisible.call(carrier.original_name_visible);
			}
			else if (carrier.original_text)
			{
				maps::TextDisplayEntity display(carrier.entity, false);
				display.setText.call(maps::Text(carrier.original_text, false));
			}
			if (platform::jni_context::clear_exception()) return false;
		}
		if (carrier.original_text)
			env->DeleteGlobalRef(carrier.original_text);
		if (carrier.entity)
			env->DeleteGlobalRef(carrier.entity);
		carrier.original_text = nullptr;
		carrier.entity = nullptr;
        return true;
	}

    bool release_suppressed_carriers(bool restore, std::size_t budget=64)
    {
        std::size_t attempted=0;
        auto it=suppressed_carriers.begin();
        for (; it!=suppressed_carriers.end();) {
            if (restore && attempted++>=budget) break;
            if (restore_and_release_carrier(*it,restore)) it=suppressed_carriers.erase(it);
            else ++it;
        }
        // Rotate failed records behind untouched ones so retries stay fair.
        if (restore && it!=suppressed_carriers.end()) std::rotate(suppressed_carriers.begin(),it,suppressed_carriers.end());
        return suppressed_carriers.empty();
    }

	std::string read_carrier_text(jobject object, carrier_kind kind)
	{
		if (!object)
			return {};
		std::string current;
		if (kind == carrier_kind::armor_stand)
		{
			maps::Entity entity(object, false);
			current = text_to_string(entity.getCustomName.call());
		}
		else
		{
			maps::TextDisplayEntity display(object, false);
			current = text_to_string(display.getText.call());
		}
		platform::jni_context::clear_exception();
		if (!current.empty())
			return current;
		const suppressed_carrier* saved = find_suppressed_carrier(object);
		return saved ? saved->text : std::string{};
	}

	void suppress_carrier(jobject object, carrier_kind kind, const std::string& visible_text)
	{
		JNIEnv* env = jni::get_env();
		if (!env || !object)
			return;

		suppressed_carrier* saved = find_suppressed_carrier(object);
		if (!saved)
		{
			suppressed_carrier created{};
			created.entity = env->NewGlobalRef(object);
			created.kind = kind;
			created.text = visible_text;
			created.active = true;
			if (kind == carrier_kind::armor_stand)
			{
				maps::Entity entity(object, false);
				created.original_name_visible = entity.isCustomNameVisible.call();
				if (platform::jni_context::clear_exception())
					created.original_name_visible = JNI_TRUE;
			}
			else
			{
				maps::TextDisplayEntity display(object, false);
				maps::Text original = display.getText.call();
				if (!platform::jni_context::clear_exception() && original)
					created.original_text = env->NewGlobalRef(original.object_instance);
			}
			suppressed_carriers.push_back(std::move(created));
			saved = &suppressed_carriers.back();
		}
		else
		{
			saved->active = true;
			// A server packet can refresh TextDisplay contents while the module is
			// active. Preserve the newest value before blanking it again.
			if (kind == carrier_kind::text_display)
			{
				maps::TextDisplayEntity display(object, false);
				maps::Text current = display.getText.call();
				const std::string current_string = text_to_string(current);
				if (!platform::jni_context::clear_exception() && current && !current_string.empty())
				{
					if (saved->original_text)
						env->DeleteGlobalRef(saved->original_text);
					saved->original_text = env->NewGlobalRef(current.object_instance);
					saved->text = current_string;
				}
			}
		}

		if (kind == carrier_kind::armor_stand)
		{
			maps::Entity entity(object, false);
			entity.setCustomNameVisible.call(JNI_FALSE);
		}
		else
		{
			maps::TextDisplayEntity display(object, false);
			maps::Text empty = maps::Text{}.of.call(maps::String::create(""));
			if (empty && !platform::jni_context::clear_exception())
				display.setText.call(empty);
		}
		platform::jni_context::clear_exception();
	}

	bool world_to_screen(
		double world_x,
		double world_y,
		double world_z,
		double view_x,
		double view_y,
		double view_z,
		float yaw,
		float pitch,
		float width,
		float height,
		float fov,
		float& screen_x,
		float& screen_y)
	{
		const double offset_x = world_x - view_x;
		const double offset_y = world_y - view_y;
		const double offset_z = world_z - view_z;
		constexpr double pi = 3.14159265358979323846;
		const double yaw_radians = static_cast<double>(yaw) * pi / 180.0;
		const double pitch_radians = static_cast<double>(pitch) * pi / 180.0;
		const double sin_yaw = std::sin(yaw_radians);
		const double cos_yaw = std::cos(yaw_radians);
		const double sin_pitch = std::sin(pitch_radians);
		const double cos_pitch = std::cos(pitch_radians);

		const double forward_x = -sin_yaw * cos_pitch;
		const double forward_y = -sin_pitch;
		const double forward_z = cos_yaw * cos_pitch;
		const double right_x = cos_yaw;
		const double right_z = sin_yaw;
		const double up_x = -sin_yaw * sin_pitch;
		const double up_y = cos_pitch;
		const double up_z = cos_yaw * sin_pitch;

		const double depth = offset_x * forward_x + offset_y * forward_y + offset_z * forward_z;
		if (depth <= 0.05)
			return false;
		const double horizontal = offset_x * -right_x + offset_z * -right_z;
		const double vertical = offset_x * up_x + offset_y * up_y + offset_z * up_z;
		const double focal = (height * 0.5) / std::tan(static_cast<double>(fov) * pi / 360.0);
		screen_x = static_cast<float>(width * 0.5 + horizontal * focal / depth);
		screen_y = static_cast<float>(height * 0.5 - vertical * focal / depth);
		return true;
	}

	std::string armor_code(const std::string& translation_key)
	{
		if (translation_key.find("netherite_") != std::string::npos) return "NET";
		if (translation_key.find("diamond_") != std::string::npos) return "DIA";
		if (translation_key.find("chainmail_") != std::string::npos) return "CHN";
		if (translation_key.find("golden_") != std::string::npos) return "GLD";
		if (translation_key.find("iron_") != std::string::npos) return "IRN";
		if (translation_key.find("leather_") != std::string::npos) return "LEA";
		if (translation_key.find("turtle_helmet") != std::string::npos) return "TUR";
		if (translation_key.find("elytra") != std::string::npos) return "ELY";
		return "---";
	}

	ImU32 armor_color(const std::string& code, float alpha = 1.0f)
	{
		const int a = static_cast<int>(255.0f * std::clamp(alpha, 0.0f, 1.0f));
		if (code == "NET") return IM_COL32(145, 111, 180, a);
		if (code == "DIA") return IM_COL32(86, 222, 211, a);
		if (code == "CHN") return IM_COL32(170, 177, 188, a);
		if (code == "GLD") return IM_COL32(244, 196, 67, a);
		if (code == "IRN") return IM_COL32(218, 221, 225, a);
		if (code == "LEA") return IM_COL32(170, 105, 66, a);
		if (code == "TUR") return IM_COL32(66, 185, 129, a);
		if (code == "ELY") return IM_COL32(132, 118, 159, a);
		return IM_COL32(84, 86, 96, a);
	}

	maps::Team get_or_create_hidden_team(const maps::Scoreboard& scoreboard)
	{
		if (!scoreboard)
			return {};

		if (!hidden_team_name.empty())
		{
			maps::String name = maps::String::create(hidden_team_name.c_str());
			maps::Team team = scoreboard.getTeam(name);
			if (platform::jni_context::clear_exception())
				return {};
			if (!team)
				team = scoreboard.addTeam(name);
			if (platform::jni_context::clear_exception())
				return {};
			return team;
		}

		for (int suffix = 0; suffix < 100; ++suffix)
		{
			char candidate[16]{};
			std::snprintf(candidate, sizeof(candidate), "wc_nt_%02d", suffix);
			maps::String name = maps::String::create(candidate);
			maps::Team existing = scoreboard.getTeam(name);
			if (platform::jni_context::clear_exception())
				return {};
			if (existing)
				continue;
			maps::Team created = scoreboard.addTeam(name);
			if (platform::jni_context::clear_exception() || !created)
				return {};
			hidden_team_name = candidate;
			return created;
		}
		return {};
	}

	void suppress_vanilla_tag(
		const maps::Scoreboard& scoreboard,
		const maps::Team& hidden_team,
		const std::string& player_name)
	{
		if (!scoreboard || !hidden_team || player_name.empty())
			return;
		maps::String java_name = maps::String::create(player_name.c_str());
		maps::Team current_team = scoreboard.getScoreHolderTeam(java_name);
		if (platform::jni_context::clear_exception())
			return;

		std::string current_team_name;
		if (current_team)
		{
			maps::String current_name = current_team.getName();
			if (current_name && !platform::jni_context::clear_exception())
				current_team_name = current_name.to_string();
		}
		if (current_team_name == hidden_team_name)
			return;
        // A newer server assignment supersedes the previous undo target.
		original_team_by_player[player_name] = current_team_name;
		scoreboard.addScoreHolderToTeam(java_name, hidden_team);
		platform::jni_context::clear_exception();
	}
}

void modules::nametag::run(::cache& cache)
{
	jni::frame frame{};
	JNIEnv* env = jni::get_env();
	if (!env || !cache.is_valid() || !cache.instance || !cache.world || !cache.player) { clear_tag_snapshot(); return; }
    if (cleanup_pending) return;

	try
	{
        std::uint64_t generation;
        {
            std::lock_guard lock(tag_mutex);
            if (session.observe({cache.world, cache.player})) tag_entries.clear();
            generation = session.ticket();
        }
        if (worker_generation!=generation) {
            armor_cache.clear(); next_discovery={}; worker_generation=generation;
        }
        const auto now=tag_clock::now();
        const bool discover=now>=next_discovery;
        if (discover) next_discovery=now+std::chrono::milliseconds(100);
		float tick_delta = platform::adapter::get().get_tick_delta(cache.instance);

		maps::Scoreboard scoreboard{};
		maps::Team hidden_team{};
        if (discover) try
        {
            scoreboard = cache.world.getScoreboard();
			if (scoreboard)
			{
				if (scoreboard_identity &&
					env->IsSameObject(scoreboard_identity, scoreboard.object_instance) != JNI_TRUE)
				{
					release_suppressed_carriers(false);
					env->DeleteGlobalRef(scoreboard_identity);
					scoreboard_identity = nullptr;
                    original_team_by_player.clear(); retire_after.clear();
                    armor_cache.clear(); hidden_team_name.clear();
				}
				if (!scoreboard_identity)
					scoreboard_identity = env->NewGlobalRef(scoreboard.object_instance);

				hidden_team = get_or_create_hidden_team(scoreboard);
				maps::TeamVisibilityRule never_rule = maps::TeamVisibilityRule{}.NEVER.get();
                if (hidden_team && never_rule)
                    hidden_team.setNameTagVisibilityRule(never_rule);
				platform::jni_context::clear_exception();
			}
		}
		catch (...)
		{
			platform::jni_context::clear_exception();
		}

		const maths::vector3d local_position = cache.player.get_position();
		std::vector<nametag_entry> next_entries;
		std::vector<player_anchor> player_anchors;
		std::vector<carrier_snapshot> carrier_snapshots;
            std::unordered_set<std::string> seen_players;
            if (discover) for (suppressed_carrier& carrier:suppressed_carriers) carrier.active=false;
            auto& adapter=platform::adapter::get();
            maps::List players=discover ? maps::List{} : adapter.get_players(cache.world);
            const bool players_failed=platform::jni_context::clear_exception();
            maps::Iterable entities=(!discover && players && !players_failed)
                ? maps::Iterable(players.object_instance,false) : adapter.get_entities(cache.world);
            maps::Iterator iterator=entities ? entities.iterator.call() : maps::Iterator{};
            bool scan_complete=iterator && !platform::jni_context::clear_exception();
		while (iterator && iterator.hasNext.call() == JNI_TRUE)
		{
			maps::Object object = iterator.next.call();
            if (!object) { scan_complete=false; continue; }
			maps::Entity entity(object.object_instance);
			if (!entity)
			{
				continue;
			}

            const bool is_player = entity.is_instance_of<maps::PlayerEntity>();
            if (platform::jni_context::clear_exception()) { scan_complete=false; continue; }
				if (!is_player)
				{
                    if (!discover) continue;
					carrier_snapshot carrier{};
				if (entity.is_instance_of<maps::ArmorStandEntity>())
					carrier.kind = carrier_kind::armor_stand;
				else if (entity.is_instance_of<maps::TextDisplayEntity>())
					carrier.kind = carrier_kind::text_display;
				else
					continue;

				carrier.entity = object.object_instance;
				carrier.position = entity.get_position();
					carrier.text = read_carrier_text(object.object_instance, carrier.kind);
                    carrier.folded_text=lower_ascii(carrier.text);
				if (!carrier.text.empty())
					carrier_snapshots.push_back(std::move(carrier));
				continue;
			}

            maps::String java_name=entity.getEntityName();
            if (!java_name || platform::jni_context::clear_exception()) { scan_complete=false; continue; }
            const std::string player_name=java_name.to_string();
            if (player_name.empty()) { scan_complete=false; continue; }
            seen_players.insert(player_name);
			if (entity.is_same_object(cache.player) || entity.isAlive.call() == JNI_FALSE)
				continue;
			if (services::anti_bot::is_bot(entity)) continue;

				maps::PlayerEntity player(entity.object_instance);
			maps::LivingEntity living(entity.object_instance);
			maps::Box bounds = entity.get_bounding_box();
			if (!bounds)
				continue;

			const maths::vector3d current = entity.get_position();
			const maths::vector3d previous = entity.get_prev_position();
			const double interpolated_x = previous.x + (current.x - previous.x) * tick_delta;
			const double interpolated_y = previous.y + (current.y - previous.y) * tick_delta;
			const double interpolated_z = previous.z + (current.z - previous.z) * tick_delta;
			const double shift_x = interpolated_x - current.x;
			const double shift_y = interpolated_y - current.y;
			const double shift_z = interpolated_z - current.z;

			nametag_entry entry{};
			const bool valid_prev = (previous.x != 0.0 || previous.y != 0.0 || previous.z != 0.0);
			entry.prev_x = valid_prev ? previous.x : current.x;
			entry.prev_y = valid_prev ? previous.y : current.y;
			entry.prev_z = valid_prev ? previous.z : current.z;
			entry.curr_x = current.x;
			entry.curr_y = current.y;
			entry.curr_z = current.z;
			const double entity_height = bounds.maxY.get() - current.y;
			entry.height_offset = entity_height + 0.48;
			entry.sneaking = entity_height > 0.5 && entity_height < 1.65;
			entry.has_prev = true;
			entry.x = (bounds.minX.get() + bounds.maxX.get()) * 0.5 + shift_x;
			entry.y = bounds.maxY.get() + 0.48 + shift_y;
			entry.z = (bounds.minZ.get() + bounds.maxZ.get()) * 0.5 + shift_z;
			const double dx = entry.x - local_position.x;
			const double dy = entry.y - local_position.y;
			const double dz = entry.z - local_position.z;
			entry.distance = static_cast<float>(std::sqrt(dx * dx + dy * dy + dz * dz));

			try
			{
                entry.name=player_name;
				entry.is_friend = friends::is_friend(entry.name);
				entry.health = living.getHealth();
				entry.max_health = living.getMaxHealth();
				if (!std::isfinite(entry.health) || !std::isfinite(entry.max_health) || entry.max_health <= 0.0f)
				{
					entry.health = 20.0f;
					entry.max_health = 20.0f;
				}
				entry.health = std::clamp(entry.health, 0.0f, entry.max_health);

                auto& metadata=armor_cache[entry.name];
                if (metadata.sampled.time_since_epoch().count()!=0 && now-metadata.sampled<std::chrono::milliseconds(100)) {
                    entry.armor=metadata.armor;
                } else {
				maps::PlayerInventory inventory = player.getInventory();
				static constexpr int armor_indices[4] = { 3, 2, 1, 0 };
				for (int slot = 0; slot < 4 && inventory; ++slot)
				{
					maps::ItemStack stack = inventory.armor_stack(armor_indices[slot]);
					if (!stack || stack.isEmpty.call() == JNI_TRUE || platform::jni_context::clear_exception())
						continue;
					maps::Item item = stack.item.get();
					maps::String key = item ? item.getTranslationKey() : maps::String{};
					if (!key || platform::jni_context::clear_exception())
						continue;
					armor_piece piece{};
					piece.present = true;
					piece.key = key.to_string();
					if (stack.getMaxDamage.is_valid() && stack.getDamage.is_valid())
					{
						const int maximum = stack.getMaxDamage.call();
						if (!platform::jni_context::clear_exception() && maximum > 0)
						{
							const int dmg = stack.getDamage.call();
							if (!platform::jni_context::clear_exception())
							{
								piece.max_damage = maximum;
								piece.damage = std::clamp(dmg, 0, maximum);
							}
						}
					}
					if (stack.hasEnchantments.is_valid())
					{
						const bool ench = stack.hasEnchantments.call() == JNI_TRUE;
						piece.enchanted = !platform::jni_context::clear_exception() && ench;
					}
					entry.armor[slot] = std::move(piece);
				}
                    if (!platform::jni_context::clear_exception()) {
                        metadata.armor=entry.armor; metadata.sampled=now;
                    }
                }
			}
			catch (...)
			{
				platform::jni_context::clear_exception();
			}

			if (!entry.name.empty())
			{
                if (discover) suppress_vanilla_tag(scoreboard, hidden_team, entry.name);
				player_anchors.push_back({ current, entry.name });
				next_entries.push_back(std::move(entry));
			}
		}

            scan_complete=scan_complete && !platform::jni_context::clear_exception();
            if (scan_complete) std::erase_if(armor_cache,[&](const auto& item) { return !seen_players.contains(item.first); });
            if (discover && scan_complete) {
            // Server-side nametag plugins commonly attach one or more invisible
		// ArmorStand/TextDisplay entities around a player's head. Confirm a
		// cluster by finding the player's name in at least one row, then hide all
		// rows in that same tight head-space cluster (rank, health, guild, etc.).
		const auto carrier_is_near_player = [](const carrier_snapshot& carrier, const player_anchor& player)
		{
			const double dx = carrier.position.x - player.position.x;
			const double dz = carrier.position.z - player.position.z;
			const double dy = carrier.position.y - player.position.y;
			return dx * dx + dz * dz <= 1.65 * 1.65 && dy >= -0.85 && dy <= 5.0;
		};

            visual_runtime::nearby_grid grid;
            std::vector<std::string> names;
            names.reserve(player_anchors.size());
            for (std::size_t i=0;i<player_anchors.size();++i) {
                grid.add(player_anchors[i].position.x,player_anchors[i].position.z,i);
                names.push_back(lower_ascii(player_anchors[i].name));
            }
            std::vector<bool> clustered(player_anchors.size(),false);
            for (const auto& carrier:carrier_snapshots)
                grid.visit(carrier.position.x,carrier.position.z,[&](std::size_t i) {
                    if (!clustered[i] && carrier_is_near_player(carrier,player_anchors[i]) &&
                        carrier.folded_text.find(names[i])!=std::string::npos) clustered[i]=true;
                });
            for (const auto& carrier:carrier_snapshots) {
                bool matched=false;
                grid.visit(carrier.position.x,carrier.position.z,[&](std::size_t i) {
                    if (!matched && clustered[i] && carrier_is_near_player(carrier,player_anchors[i])) matched=true;
                });
                if (matched) suppress_carrier(carrier.entity,carrier.kind,carrier.text);
            }
            // Never evict an undo record until its restoration succeeded. Budget
            // departures so a crowded lobby cannot monopolize the module loop.
            visual_runtime::retire_records(original_team_by_player,seen_players,retire_after,
                [&](const auto& name,const auto& original) {
                    return restore_team(scoreboard,hidden_team,name,original);
                });

		for (auto iterator = suppressed_carriers.begin(); iterator != suppressed_carriers.end();)
		{
			if (!iterator->active)
			{
                if (restore_and_release_carrier(*iterator,true)) iterator=suppressed_carriers.erase(iterator);
                else ++iterator;
			}
			else
			{
				++iterator;
			}
		}

            } // Full discovery/restore pass only.
			std::lock_guard lock(tag_mutex);
        if (!session.accepts(generation)) return;
		tag_entries = std::move(next_entries);
	}
	catch (...)
	{
		platform::jni_context::clear_exception();
        clear_tag_snapshot();
	}
}

namespace
{
    // Called only on the module worker while JNI is attached. A pending
    // restoration belongs exclusively to the scoreboard that was modified.
    void process_tag_cleanup(::cache& cache, bool final)
    {
        JNIEnv* env=jni::get_env();
        if (!env) return; // Do not pretend JNI references have been released.
        jni::frame frame{};
        try {
            // Discard undo refs from an old world without mutating it.
            if (scoreboard_identity && cache.is_valid() && cache.world) {
                auto current=cache.world.getScoreboard();
                if (!platform::jni_context::clear_exception() && current &&
                    env->IsSameObject(scoreboard_identity,current.object_instance)!=JNI_TRUE)
                    release_suppressed_carriers(false);
            }
            const bool carriers_done=release_suppressed_carriers(true, final ? suppressed_carriers.size() : 64);
            if (cleanup_pending && hidden_team_name.empty() && original_team_by_player.empty())
                cleanup_pending=false;
            if (cleanup_pending && scoreboard_identity && cache.is_valid() && cache.world) {
                maps::Scoreboard board=cache.world.getScoreboard();
                if (platform::jni_context::clear_exception()) board={};
                if (board && env->IsSameObject(scoreboard_identity,board.object_instance)!=JNI_TRUE) {
                    // The old world cannot be safely modified through the new one.
                    original_team_by_player.clear();
                    hidden_team_name.clear();
                    cleanup_pending=false;
                } else if (board && !hidden_team_name.empty()) {
                    auto hidden=board.getTeam(maps::String::create(hidden_team_name.c_str()));
                    if (!platform::jni_context::clear_exception()) {
                        if (!hidden) {
                            original_team_by_player.clear();
                            cleanup_pending=false;
                        } else {
                            const auto count=original_team_by_player.size();
                            std::unordered_set<std::string> no_players;
                            visual_runtime::retire_records(original_team_by_player,no_players,retire_after,
                                [&](const auto& name,const auto& old) { return restore_team(board,hidden,name,old); },
                                final ? count : 64);
                            if (original_team_by_player.empty()) {
                                board.removeTeam(hidden);
                                if (!platform::jni_context::clear_exception()) cleanup_pending=false;
                            }
                        }
                    }
                }
            }
            cleanup_pending=cleanup_pending || !carriers_done;
        } catch (...) { platform::jni_context::clear_exception(); }
        if (final) release_suppressed_carriers(false);
        if (!cleanup_pending || final) {
            // During final unload no later retry is possible; release references
            // even if the game could not restore a disconnected scoreboard.
            original_team_by_player.clear(); retire_after.clear(); hidden_team_name.clear();
            if (scoreboard_identity) env->DeleteGlobalRef(scoreboard_identity);
            scoreboard_identity=nullptr; cleanup_pending=false;
        }
    }
}

void modules::nametag::on_disable(::cache& cache)
{
    clear_tag_snapshot();
    armor_cache.clear(); next_discovery={}; worker_generation=0;
    cleanup_pending=scoreboard_identity!=nullptr || !suppressed_carriers.empty();
    next_cleanup={};
    process_tag_cleanup(cache,false);
    cleanup_waiting.store(cleanup_pending,std::memory_order_release);
}

void modules::nametag::maintenance(::cache& cache)
{
    if (!cleanup_pending || tag_clock::now()<next_cleanup) return;
    next_cleanup=tag_clock::now()+std::chrono::milliseconds(100);
    process_tag_cleanup(cache,false);
    cleanup_waiting.store(cleanup_pending,std::memory_order_release);
    static auto next_report=tag_clock::time_point{};
    if (cleanup_pending && tag_clock::now()>=next_report) {
        char message[160]{};
        std::snprintf(message,sizeof(message),"OneStep: Nametag waiting for cleanup: %zu teams, %zu carriers; retrying\n",
            original_team_by_player.size(),suppressed_carriers.size());
        OutputDebugStringA(message); next_report=tag_clock::now()+std::chrono::seconds(5);
    }
}

void modules::nametag::on_worker_shutdown(::cache& cache)
{
    clear_tag_snapshot();
    cleanup_pending=cleanup_pending || scoreboard_identity!=nullptr || !suppressed_carriers.empty();
    if (cleanup_pending) OutputDebugStringA("OneStep: final Nametag cleanup; unresolved restoration may be discarded\n");
    process_tag_cleanup(cache,true);
    cleanup_waiting.store(cleanup_pending,std::memory_order_release);
    armor_cache.clear(); next_discovery={}; worker_generation=0;
}

void modules::nametag::render_overlay()
{
    auto settings_snapshot = settings_.read();
    if (!platform::jni_context::bind_current_thread()) { clear_tag_snapshot(); return; }
    jni::frame render_frame{96};
    services::game::client_context context;
    if (!services::game::capture_client_context(context, true, false)) { clear_tag_snapshot(); return; }
	ImDrawList* draw_list = ImGui::GetForegroundDrawList();
	ImFont* font = ImGui::GetFont();
	const ImVec2 display = ImGui::GetIO().DisplaySize;
	if (!draw_list || !font || display.x < 1.0f || display.y < 1.0f)
		return;

    const auto& cam_snap = services::game::render_frame_cache::get_camera(context);
    if (!cam_snap.valid) { clear_tag_snapshot(); return; }
    const float render_tick_delta = cam_snap.tick_delta;
    const auto& cam_data = cam_snap.camera;
    camera_x.store(cam_data.pos.x, std::memory_order_relaxed);
    camera_y.store(cam_data.pos.y, std::memory_order_relaxed);
    camera_z.store(cam_data.pos.z, std::memory_order_relaxed);
    camera_yaw.store(cam_data.yaw, std::memory_order_relaxed);
    camera_pitch.store(cam_data.pitch, std::memory_order_relaxed);
    camera_fov.store(cam_data.fov, std::memory_order_relaxed);
    camera_valid.store(true, std::memory_order_release);

	std::vector<nametag_entry> entries;
	std::uint64_t current_generation = 0;
	{
		std::lock_guard lock(tag_mutex);
        if (session.observe({context.world, context.player})) { tag_entries.clear(); render_icon_cache.clear(); return; }
		entries = tag_entries;
		current_generation = session.ticket();
	}
	if (render_icon_generation != current_generation)
	{
		render_icon_cache.clear();
		next_icon_refresh = {};
		render_icon_generation = current_generation;
	}
	if (settings_snapshot.show_armor && !entries.empty())
		refresh_render_icons(context, entries);

	const double view_x = camera_x.load(std::memory_order_relaxed);
	const double view_y = camera_y.load(std::memory_order_relaxed);
	const double view_z = camera_z.load(std::memory_order_relaxed);
	const float yaw = camera_yaw.load(std::memory_order_relaxed);
	const float pitch = camera_pitch.load(std::memory_order_relaxed);
	const float fov = camera_fov.load(std::memory_order_relaxed);
	const float base_scale = std::clamp(settings_snapshot.tag_scale, 0.55f, 1.75f);

	for (const nametag_entry& entry : entries)
	{
		double ent_x = entry.x;
		double ent_y = entry.y;
		double ent_z = entry.z;
		if (entry.has_prev)
		{
			ent_x = entry.prev_x + (entry.curr_x - entry.prev_x) * render_tick_delta;
			ent_y = entry.prev_y + (entry.curr_y - entry.prev_y) * render_tick_delta + entry.height_offset;
			ent_z = entry.prev_z + (entry.curr_z - entry.prev_z) * render_tick_delta;
		}

		float anchor_x = 0.0f;
		float anchor_y = 0.0f;
		if (!world_to_screen(ent_x, ent_y, ent_z, view_x, view_y, view_z,
			yaw, pitch, display.x, display.y, fov, anchor_x, anchor_y))
		{
			continue;
		}
		if (anchor_x < -300.0f || anchor_x > display.x + 300.0f ||
			anchor_y < -160.0f || anchor_y > display.y + 160.0f)
		{
			continue;
		}

		const double live_dx = ent_x - view_x;
		const double live_dy = ent_y - view_y;
		const double live_dz = ent_z - view_z;
		const float live_dist = static_cast<float>(std::sqrt(live_dx * live_dx + live_dy * live_dy + live_dz * live_dz));
		const float distance_scale = std::clamp(
			std::sqrt(9.5f / std::max(live_dist, 5.0f)), 0.72f, 1.28f);
		const float scale = base_scale * distance_scale;
		ImFont* name_font = gui::ui_bold_font ? gui::ui_bold_font : font;
		const float font_size = font->FontSize * scale * 0.90f;
		const float hp_font_size = font_size * 0.86f;
		const float badge_font_size = font_size * 0.72f;
		const float dura_font_size = font_size * 0.66f;

		char health_text[32]{};
		if (std::abs(entry.health - std::round(entry.health)) < 0.05f)
			std::snprintf(health_text, sizeof(health_text), "%.0f", std::round(entry.health));
		else
			std::snprintf(health_text, sizeof(health_text), "%.1f", entry.health);

		const auto display_name = services::privacy::display_name(entry.name);
		const ImVec2 name_size = name_font->CalcTextSizeA(font_size, FLT_MAX, 0.0f, display_name.c_str());
		const ImVec2 health_size = settings_snapshot.show_health
			? name_font->CalcTextSizeA(hp_font_size, FLT_MAX, 0.0f, health_text)
			: ImVec2{};

		const char* prefix_badge = entry.is_friend ? "F" : (entry.sneaking ? "S" : nullptr);
		const float badge_w = prefix_badge ? (14.0f * scale) : 0.0f;
		const float badge_gap = prefix_badge ? (5.0f * scale) : 0.0f;
		const float text_gap = settings_snapshot.show_health ? 7.0f * scale : 0.0f;
		const float content_width = badge_w + badge_gap + name_size.x + text_gap + health_size.x;
		const float content_height = std::max(name_size.y, health_size.y);
		const float pad_x = 8.0f * scale;
		const float pad_y = 4.0f * scale;

		const float pill_w = std::ceil(content_width + pad_x * 2.0f);
		const float pill_h = std::ceil(content_height + pad_y * 2.0f);
		const ImVec2 pill_min(std::floor(anchor_x - pill_w * 0.5f), std::floor(anchor_y - pill_h * 0.5f));
		const ImVec2 pill_max(pill_min.x + pill_w, pill_min.y + pill_h);
		const float rounding = 5.0f * scale;

		// Unified glass pill card with subtle friend/sneak border tint
		draw_list->AddRectFilled(pill_min, pill_max, IM_COL32(13, 14, 21, 198), rounding);
		const ImU32 border_col = entry.is_friend
			? IM_COL32(72, 232, 152, 145)
			: (entry.sneaking ? IM_COL32(255, 190, 82, 115) : IM_COL32(255, 255, 255, 26));
		draw_list->AddRect(pill_min, pill_max, border_col, rounding, 0, 1.0f);

		const float center_y = pill_min.y + pill_h * 0.5f;
		float cursor_x = pill_min.x + pad_x;
		if (prefix_badge)
		{
			const float bh = 13.0f * scale;
			const ImVec2 bmin(cursor_x, center_y - bh * 0.5f);
			const ImVec2 bmax(cursor_x + badge_w, center_y + bh * 0.5f);
			const ImU32 b_bg = entry.is_friend ? IM_COL32(62, 224, 142, 48) : IM_COL32(255, 190, 82, 46);
			const ImU32 b_fg = entry.is_friend ? IM_COL32(96, 244, 168, 255) : IM_COL32(255, 212, 126, 255);
			draw_list->AddRectFilled(bmin, bmax, b_bg, 3.0f * scale);
			const ImVec2 bsz = name_font->CalcTextSizeA(badge_font_size, FLT_MAX, 0.0f, prefix_badge);
			draw_list->AddText(name_font, badge_font_size,
				ImVec2(bmin.x + (badge_w - bsz.x) * 0.5f, bmin.y + (bh - bsz.y) * 0.5f),
				b_fg, prefix_badge);
			cursor_x += badge_w + badge_gap;
		}

		const ImVec2 name_pos(cursor_x, center_y - name_size.y * 0.5f);
		const ImU32 name_col = entry.is_friend
			? IM_COL32(118, 245, 178, 255)
			: (entry.sneaking ? IM_COL32(255, 226, 170, 255) : IM_COL32(246, 247, 252, 255));
		draw_list->AddText(name_font, font_size, ImVec2(name_pos.x + 1.0f * scale, name_pos.y + 1.0f * scale),
			IM_COL32(0, 0, 0, 185), display_name.c_str());
		draw_list->AddText(name_font, font_size, name_pos, name_col, display_name.c_str());

		cursor_x += name_size.x + text_gap;
		if (settings_snapshot.show_health)
		{
			const float health_ratio = entry.max_health > 0.0f
				? std::clamp(entry.health / entry.max_health, 0.0f, 1.0f)
				: 0.0f;
			const ImU32 hp_color = ImColor::HSV(health_ratio * 0.34f, 0.78f, 0.98f);
			const ImVec2 hp_pos(cursor_x, center_y - health_size.y * 0.5f);
			draw_list->AddText(name_font, hp_font_size, ImVec2(hp_pos.x + 1.0f * scale, hp_pos.y + 1.0f * scale),
				IM_COL32(0, 0, 0, 185), health_text);
			draw_list->AddText(name_font, hp_font_size, hp_pos, hp_color, health_text);
		}

		// Real equipped armor icons + durability neatly centered above the pill
		if (settings_snapshot.show_armor)
		{
			std::array<int, 4> equipped_slots{};
			int equipped_count = 0;
			for (int slot = 0; slot < 4; ++slot)
			{
				if (entry.armor[slot].present)
					equipped_slots[equipped_count++] = slot;
			}

			if (equipped_count > 0)
			{
				const float icon_size = 22.0f * scale;
				const float icon_gap = 5.0f * scale;
				const float row_w = equipped_count * icon_size + (equipped_count - 1) * icon_gap;
				const float row_bottom = pill_min.y - 4.0f * scale;
				const float row_top = row_bottom - icon_size;
				float icon_x = anchor_x - row_w * 0.5f;

				for (int i = 0; i < equipped_count; ++i)
				{
					const int slot = equipped_slots[i];
					const auto& piece = entry.armor[slot];
					const ImVec2 imin(icon_x, row_top);
					const ImVec2 imax(icon_x + icon_size, row_bottom);
					if (piece.enchanted)
					{
						draw_list->AddRectFilled(imin, imax, IM_COL32(158, 108, 245, 30), 3.0f * scale);
						draw_list->AddRect(imin, imax, IM_COL32(184, 142, 255, 115), 3.0f * scale, 0, 1.0f);
					}

					const auto it_icon = is_per_player_armor_key(piece.key)
						? render_icon_cache.find(icon_cache_key(entry.name, slot, piece.key))
						: render_icon_cache.find(piece.key);
					if (it_icon != render_icon_cache.end() && !it_icon->second.empty())
					{
						draw_list->PushClipRect(imin, imax, true);
						for (const auto& quad : it_icon->second)
						{
							const auto vtx = [&](int idx)
							{
								return ImVec2(imin.x + quad.position[idx].x * icon_size,
									imin.y + quad.position[idx].y * icon_size);
							};
							draw_list->AddImageQuad(reinterpret_cast<ImTextureID>(quad.texture),
								vtx(0), vtx(1), vtx(2), vtx(3),
								quad.uv[0], quad.uv[1], quad.uv[2], quad.uv[3], quad.tint);
						}
						draw_list->PopClipRect();
					}
					else
					{
						// Brief fallback while icon bakes on first frame
						const std::string code = armor_code(piece.key);
						const ImVec2 cs = font->CalcTextSizeA(dura_font_size, FLT_MAX, 0.0f, code.c_str());
						draw_list->AddText(font, dura_font_size,
							ImVec2(imin.x + (icon_size - cs.x) * 0.5f, imin.y + (icon_size - cs.y) * 0.5f),
							armor_color(code, 0.9f), code.c_str());
					}

					if (settings_snapshot.show_durability && piece.max_damage > 0)
					{
						const float ratio = std::clamp(
							static_cast<float>(piece.max_damage - piece.damage) / static_cast<float>(piece.max_damage),
							0.0f, 1.0f);
						const ImU32 dura_col = ImColor::HSV(ratio * 0.34f, 0.82f, 0.98f);

						// Compact 2px durability bar at bottom of icon
						const float bar_h = std::max(1.5f, 2.0f * scale);
						const float bar_pad = 1.5f * scale;
						const float bar_w = icon_size - bar_pad * 2.0f;
						const float bar_y = imax.y - bar_h;
						draw_list->AddRectFilled(
							ImVec2(imin.x + bar_pad, bar_y),
							ImVec2(imin.x + bar_pad + bar_w, imax.y),
							IM_COL32(8, 8, 12, 215), 1.0f);
						if (ratio > 0.0f)
						{
							draw_list->AddRectFilled(
								ImVec2(imin.x + bar_pad, bar_y),
								ImVec2(imin.x + bar_pad + bar_w * ratio, imax.y),
								dura_col, 1.0f);
						}

						// Crisp percentage right above the icon
						char pct_text[16]{};
						std::snprintf(pct_text, sizeof(pct_text), "%d%%", static_cast<int>(std::lround(ratio * 100.0f)));
						const ImVec2 pct_size = font->CalcTextSizeA(dura_font_size, FLT_MAX, 0.0f, pct_text);
						const ImVec2 pct_pos(imin.x + (icon_size - pct_size.x) * 0.5f, imin.y - pct_size.y - 1.0f * scale);
						draw_list->AddText(font, dura_font_size,
							ImVec2(pct_pos.x + 1.0f * scale, pct_pos.y + 1.0f * scale),
							IM_COL32(0, 0, 0, 200), pct_text);
						draw_list->AddText(font, dura_font_size, pct_pos, dura_col, pct_text);
					}

					icon_x += icon_size + icon_gap;
				}
			}
		}
	}
}

void modules::nametag::render_options()
{
    gui::settings::render(settings_, module_settings::nametag::schema());
    if (cleanup_waiting.load(std::memory_order_acquire))
        ImGui::TextDisabled("Restoring previous nametags; retrying...");
}
