#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_hooks.h"

#include <algorithm>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace cata::lua_platform
{

namespace
{

void append_character_hook_specs( std::vector<script_hook_spec> &specs )
{
    specs.insert( specs.end(), {
        {
            "on_character_death", script_hook_mode::observe,
            { "character", "killer" }
        },
        {
            "on_avatar_fatal", script_hook_mode::intercept,
            { "character", "killer" }, { "allow" }
        },
        {
            "on_bionic_activated", script_hook_mode::observe,
            {
                "character", "bionic", "bionic_uid",
                "activation_cost_millijoules"
            }
        },
        {
            "on_bionic_deactivated", script_hook_mode::observe,
            {
                "character", "bionic", "bionic_uid",
                "deactivation_cost_millijoules"
            }
        },
        {
            "on_bionic_processed", script_hook_mode::observe,
            {
                "character", "bionic", "bionic_uid",
                "over_time_energy_millijoules"
            }
        },
        {
            "on_mutation_activated", script_hook_mode::observe,
            { "character", "mutation" }
        },
        {
            "on_mutation_deactivated", script_hook_mode::observe,
            { "character", "mutation" }
        },
        {
            "on_mutation_processed", script_hook_mode::observe,
            { "character", "mutation", "activation_cost", "cooldown_turns" }
        },
        {
            "on_npc_fatal", script_hook_mode::intercept,
            { "character", "killer" }, { "allow" }
        },
        {
            "on_character_display_skill_action", script_hook_mode::intercept,
            { "character", "skill", "action" }, { "handled" }
        },
        {
            "on_character_display_skill_info", script_hook_mode::intercept,
            { "character", "skill" }, { "text" }
        },
        {
            "on_character_effect", script_hook_mode::observe,
            { "character", "effect", "body_part", "intensity" }
        },
        {
            "on_character_effect_added", script_hook_mode::observe,
            { "character", "effect", "body_part", "intensity" }
        },
        {
            "on_character_effect_removed", script_hook_mode::observe,
            { "character", "effect", "body_part" }
        },
        {
            "on_character_reset_stats", script_hook_mode::observe,
            { "character" }
        },
        {
            "on_character_try_move", script_hook_mode::intercept,
            {
                "character", "from", "to", "movement_mode",
                "via_ramp", "mounted", "mount"
            }, { "allow" }
        },
        {
            "on_control_npc", script_hook_mode::observe,
            { "avatar", "npc", "debug" }
        },
        {
            "on_craft_result", script_hook_mode::observe,
            { "character", "recipe", "result", "batch" }
        },
    } );
}

void append_creature_and_world_hook_specs( std::vector<script_hook_spec> &specs )
{
    specs.insert( specs.end(), {
        {
            "on_creature_blocked", script_hook_mode::observe,
            { "creature", "source", "damage_blocked" }
        },
        {
            "on_creature_do_turn", script_hook_mode::observe,
            { "creature" }
        },
        {
            "on_creature_dodged", script_hook_mode::observe,
            { "creature", "source" }
        },
        {
            "on_creature_loaded", script_hook_mode::observe,
            { "creature" }
        },
        {
            "on_creature_melee_attacked", script_hook_mode::observe,
            { "attacker", "target", "weapon" }
        },
        {
            "on_creature_performed_technique", script_hook_mode::observe,
            { "creature", "target", "technique" }
        },
        {
            "on_creature_spawn", script_hook_mode::observe,
            { "creature", "source" }
        },
        {
            "on_dialogue_end", script_hook_mode::observe,
            { "speaker", "interlocutor", "last_topic", "by_radio", "reason" }
        },
        {
            "on_dialogue_option", script_hook_mode::intercept,
            { "speaker", "interlocutor", "current_topic", "selected_topic", "by_radio", "reason" },
            { "result" }
        },
        {
            "on_dialogue_start", script_hook_mode::intercept,
            { "speaker", "interlocutor", "initial_topic", "by_radio", "reason" },
            { "result" }
        },
        {
            "on_elevator_try_use", script_hook_mode::intercept,
            { "character", "position", "destination" }, { "allow" }
        },
        {
            "on_explosion_start", script_hook_mode::observe,
            { "position", "power", "source" }
        },
        { "on_game_load", script_hook_mode::observe, {} },
        { "on_game_save", script_hook_mode::observe, {} },
        { "on_game_started", script_hook_mode::observe, {} },
        {
            "on_make_mapgen_factory_list", script_hook_mode::intercept,
            { "candidates" }, { "results" }
        },
        {
            "on_mapgen_postprocess", script_hook_mode::observe,
            { "context" }
        },
        {
            "on_mission_end", script_hook_mode::observe,
            { "mission", "success" }
        },
        {
            "on_mission_start", script_hook_mode::observe,
            { "mission" }
        },
        {
            "on_mon_death", script_hook_mode::observe,
            { "monster", "killer", "corpse", "monster_vars" }
        },
        {
            "on_mon_effect", script_hook_mode::observe,
            { "monster", "effect", "body_part", "intensity" }
        },
        {
            "on_mon_effect_added", script_hook_mode::observe,
            { "monster", "effect", "body_part", "intensity" }
        },
        {
            "on_mon_effect_removed", script_hook_mode::observe,
            { "monster", "effect", "body_part" }
        },
    } );
}

void append_monster_hook_specs( std::vector<script_hook_spec> &specs )
{
    specs.insert( specs.end(), {
        {
            "on_butchery_harvest", script_hook_mode::intercept,
            { "character", "corpse", "monster_type", "action", "products" },
            { "allow", "products" }
        },
        {
            "on_egg_hatch", script_hook_mode::observe,
            { "egg", "offspring", "position" }
        },
        {
            "on_monster_before_reproduce", script_hook_mode::intercept,
            {
                "monster", "due_time", "season", "season_match",
                "native_will_spawn", "count", "next_interval_turns"
            },
            { "allow", "count", "next_interval_turns" }
        },
        {
            "on_monster_do_turn", script_hook_mode::observe,
            { "monster" }
        },
        {
            "on_monster_examine_menu_entry", script_hook_mode::observe,
            { "character", "monster", "entry" }
        },
        {
            "on_monster_get_examine_menu_entries", script_hook_mode::intercept,
            { "character", "monster" }, { "entries" }
        },
        {
            "on_monster_loaded", script_hook_mode::observe,
            { "monster" }
        },
        {
            "on_monster_milk", script_hook_mode::observe,
            { "character", "monster", "item", "amount", "remaining" }
        },
        {
            "on_monster_refill_udders", script_hook_mode::intercept,
            {
                "monster", "item", "current_amount", "default_amount",
                "cooldown_turns"
            },
            { "allow", "amount", "cooldown_turns" }
        },
        {
            "on_monster_reproduce", script_hook_mode::observe,
            { "monster", "offspring", "eggs", "position", "due_time" }
        },
        {
            "on_monster_shear", script_hook_mode::intercept,
            { "character", "monster", "drops", "cooldown_turns" },
            { "allow", "drops", "cooldown_turns" }
        },
        {
            "on_monster_spawn", script_hook_mode::observe,
            { "monster", "source" }
        },
        {
            "on_monster_tame", script_hook_mode::observe,
            { "character", "monster" }
        },
        {
            "on_monster_try_move", script_hook_mode::intercept,
            { "monster", "from", "to", "force" }, { "allow" }
        },
        {
            "on_monster_upgraded", script_hook_mode::observe,
            { "monster", "from_type", "to_type", "position", "reason" }
        },
    } );
}

void append_action_hook_specs( std::vector<script_hook_spec> &specs )
{
    specs.insert( specs.end(), {
        {
            "on_mortar_fired", script_hook_mode::observe,
            { "character", "source", "target", "furniture", "ammunition" }
        },
        {
            "on_npc_do_turn", script_hook_mode::observe,
            { "npc" }
        },
        {
            "on_npc_interaction", script_hook_mode::observe,
            { "avatar", "npc" }
        },
        {
            "on_npc_loaded", script_hook_mode::observe,
            { "npc" }
        },
        {
            "on_npc_spawn", script_hook_mode::observe,
            { "npc", "source" }
        },
        {
            "on_npc_try_move", script_hook_mode::intercept,
            {
                "npc", "from", "to", "movement_mode",
                "via_ramp", "mounted", "mount"
            }, { "allow" }
        },
        {
            "on_player_try_move", script_hook_mode::intercept,
            {
                "player", "from", "to", "movement_mode",
                "via_ramp", "mounted", "mount"
            }, { "allow" }
        },
        {
            "on_shoot", script_hook_mode::observe,
            { "character", "weapon", "target", "shots" }
        },
        {
            "on_throw", script_hook_mode::observe,
            { "character", "item", "target" }
        },
        {
            "on_try_monster_interaction", script_hook_mode::intercept,
            { "avatar", "monster" }, { "allow" }
        },
        {
            "on_try_npc_interaction", script_hook_mode::intercept,
            { "avatar", "npc" }, { "allow" }
        },
        {
            "on_weather_changed", script_hook_mode::observe,
            { "before", "after" }
        },
        {
            "on_weather_updated", script_hook_mode::observe,
            { "weather", "temperature", "windpower" }
        },
    } );
}

std::vector<script_hook_spec> build_script_hook_specs()
{
    std::vector<script_hook_spec> specs;
    append_character_hook_specs( specs );
    append_creature_and_world_hook_specs( specs );
    append_monster_hook_specs( specs );
    append_action_hook_specs( specs );
    return specs;
}

} // namespace

const std::vector<script_hook_spec> &script_hook_specs()
{
    static const std::vector<script_hook_spec> specs = build_script_hook_specs();
    return specs;
}

const script_hook_spec *find_script_hook_spec( const std::string_view name )
{
    const std::vector<script_hook_spec> &specs = script_hook_specs();
    const auto found = std::find_if(
                           specs.begin(), specs.end(),
    [name]( const script_hook_spec & spec ) {
        return spec.name == name;
    } );
    return found == specs.end() ? nullptr : &*found;
}

bool script_hook_supports_result(
    const script_hook_spec &spec, const std::string_view field )
{
    return std::find(
               spec.result_fields.begin(), spec.result_fields.end(),
               field ) != spec.result_fields.end();
}

std::string_view script_hook_mode_name( const script_hook_mode mode )
{
    switch( mode ) {
        case script_hook_mode::observe:
            return "observe";
        case script_hook_mode::intercept:
            return "intercept";
    }
    throw std::invalid_argument( "unknown Lua hook mode" );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
