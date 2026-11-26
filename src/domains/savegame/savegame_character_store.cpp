#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "activity_type.h"
#include "addiction.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "cata_variant.h"
#include "character.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "clone_ptr.h"
#include "clzones.h"
#include "coordinates.h"
#include "craft_command.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue_chatbin.h"
#include "effect.h"
#include "enums.h"
#include "faction.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "inventory.h"
#include "item.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_source.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "kill_tracker.h"
#include "lua_platform_content.h"
#include "magic.h"
#include "map.h"
#include "map_memory.h"
#include "mission.h"
#include "morale.h"
#include "mp_actor_binding.h"
#include "mutation.h"
#include "npc.h"
#include "options.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "pimpl.h"
#include "player_activity.h"
#include "player_identity.h"
#include "point.h"
#include "profession.h"
#include "proficiency.h"
#include "radio_car_control.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "rng.h"
#include "scenario.h"
#include "skill.h"
#include "stomach.h"
#include "temp_crafting_inventory.h"
#include "type_id.h"
#include "units.h"
#include "units_utility.h"
#include "vitamin.h"

static const activity_id ACT_FETCH_REQUIRED( "ACT_FETCH_REQUIRED" );

static const std::array<std::string, static_cast<size_t>( object_type::NUM_OBJECT_TYPES )>
obj_type_name = { { "OBJECT_NONE", "OBJECT_ITEM", "OBJECT_ACTOR", "OBJECT_PLAYER",
        "OBJECT_NPC", "OBJECT_MONSTER", "OBJECT_VEHICLE", "OBJECT_TRAP", "OBJECT_FIELD",
        "OBJECT_TERRAIN", "OBJECT_FURNITURE"
    }
};

///// Character.h, avatar + npc

void Character::trait_data::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "corrupted", corrupted );
    json.member( "key", key );
    json.member( "charge", charge );
    json.member( "powered", powered );
    json.member( "show_sprite", show_sprite );
    if( variant != nullptr ) {
        json.member( "variant-parent", variant->parent );
        json.member( "variant-id", variant->id );
    }
    json.end_object();
}

void Character::trait_data::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "corrupted", corrupted );
    data.read( "key", key );
    data.read( "charge", charge );
    data.read( "powered", powered );
    data.read( "show_sprite", show_sprite );
    if( data.has_member( "variant-parent" ) ) {
        trait_id parent;
        std::string variant_id;

        data.read( "variant-parent", parent );
        data.read( "variant-id", variant_id );

        // No parent == nowhere to look up this variant. It's effectively lost
        if( !parent.is_valid() ) {
            return;
        }
        variant = parent->variant( variant_id );
    }
}

void consumption_event::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "time", time );
    json.member( "type_id", type_id );
    json.member( "component_hash", component_hash );
    json.end_object();
}

void consumption_event::deserialize( const JsonObject &jo )
{
    jo.allow_omitted_members();
    jo.read( "time", time );
    jo.read( "type_id", type_id );
    jo.read( "component_hash", component_hash );
}

void activity_tracker::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "current_activity", current_activity );
    json.member( "accumulated_activity", accumulated_activity );
    json.member( "previous_activity", previous_activity );
    json.member( "previous_turn_activity", previous_turn_activity );
    json.member( "current_turn", current_turn );
    json.member( "activity_reset", activity_reset );
    json.member( "num_events", num_events );

    json.member( "tracker", tracker );
    json.member( "intake", intake );
    json.member( "low_activity_ticks", low_activity_ticks );
    json.end_object();
}

void activity_tracker::deserialize( const JsonObject &jo )
{
    jo.allow_omitted_members();
    jo.read( "current_activity", current_activity );
    jo.read( "accumulated_activity", accumulated_activity );
    jo.read( "previous_activity", previous_activity );
    jo.read( "previous_turn_activity", previous_turn_activity );
    jo.read( "current_turn", current_turn );
    jo.read( "activity_reset", activity_reset );
    jo.read( "num_events", num_events );

    jo.read( "tracker", tracker );
    jo.read( "intake", intake );
    jo.read( "low_activity_ticks", low_activity_ticks );
    if( jo.has_member( "tick_counter" ) ) { // migration - remove after 0.G
        tracker *= 1000;
        intake *= 1000;
    }
}

/**
 * Gather variables for saving. These variables are common to both the avatar and NPCs.
 */
void Character::store_grab_state( JsonOut &out ) const
{
    out.member( "grab_point", grab_point );
    out.member( "grab_type", obj_type_name[static_cast<int>( grab_type )] );
    out.member( "grab_generation", grab_generation_ );
    out.member( "grab_target", grab_target );
}

void Character::load_grab_state( const JsonObject &data )
{
    tripoint_rel_ms point = tripoint_rel_ms::zero;
    data.read( "grab_point", point );
    const std::string type = data.get_string( "grab_type",
        point == tripoint_rel_ms::zero ? "OBJECT_NONE" : "OBJECT_VEHICLE" );
    const std::array<std::string, static_cast<size_t>( object_type::NUM_OBJECT_TYPES )>::const_iterator
    found = std::find( obj_type_name.begin(), obj_type_name.end(), type );
    // Projection/save restoration must not invoke local view or gameplay callbacks.
    grab_type = point == tripoint_rel_ms::zero || found == obj_type_name.end() ? object_type::NONE :
                static_cast<object_type>( std::distance( obj_type_name.begin(), found ) );
    grab_point = grab_type == object_type::NONE ? tripoint_rel_ms::zero : point;
    path_settings->avoid_rough_terrain = grab_type != object_type::NONE;
    grab_generation_ = 0;
    data.read( "grab_generation", grab_generation_ );
    grab_target.reset();
    data.read( "grab_target", grab_target );
}

void Character::store_mission_state( JsonOut &out ) const
{
    out.member( "active_mission", active_mission ? active_mission->get_id() : -1 );
    out.member( "active_missions", mission::to_uid_vector( active_missions ) );
    out.member( "completed_missions", mission::to_uid_vector( completed_missions ) );
    out.member( "failed_missions", mission::to_uid_vector( failed_missions ) );
}

void Character::load_mission_state( const JsonObject &data )
{
    reset_all_missions();
    const auto read_list = [&]( const char *key, std::vector<mission *> &result ) {
        std::vector<int> ids;
        data.read( key, ids );
        for( mission *entry : mission::to_ptr_vector( ids ) ) {
            if( std::find( result.begin(), result.end(), entry ) == result.end() ) {
                result.push_back( entry );
            }
        }
    };
    read_list( "active_missions", active_missions );
    read_list( "completed_missions", completed_missions );
    read_list( "failed_missions", failed_missions );
    const int selected = data.get_int( "active_mission", -1 );
    const auto selected_it = std::find_if( active_missions.begin(), active_missions.end(),
    [selected]( const mission * entry ) {
        return entry->get_id() == selected;
    } );
    active_mission = selected_it == active_missions.end() ? nullptr : *selected_it;

    // A disconnected character's mission can finish while its ledger is saved.
    // Reconcile without replaying completion rewards, dialogue or Lua callbacks.
    for( auto it = active_missions.begin(); it != active_missions.end(); ) {
        mission *entry = *it;
        if( !entry->has_failed() && !entry->has_succeeded() ) {
            ++it;
            continue;
        }
        if( !entry->get_type().invisible_on_complete ) {
            auto &finished = entry->has_failed() ? failed_missions : completed_missions;
            if( std::find( finished.begin(), finished.end(), entry ) == finished.end() ) {
                finished.push_back( entry );
            }
        }
        it = active_missions.erase( it );
    }
    if( active_mission && std::find( active_missions.begin(), active_missions.end(),
                                     active_mission ) == active_missions.end() ) {
        update_active_mission();
    }
}

/**
 * Load variables from json into object. These variables are common to both the avatar and NPCs.
 */
void Character::store( JsonOut &json ) const
{
    Creature::store( json );

    if( !weapon.is_null() ) {
        json.member( "weapon", weapon ); // also saves contents
    }

    // stat
    json.member( "str_max", str_max );
    json.member( "dex_max", dex_max );
    json.member( "int_max", int_max );
    json.member( "per_max", per_max );

    json.member( "str_bonus", str_bonus );
    json.member( "dex_bonus", dex_bonus );
    json.member( "per_bonus", per_bonus );
    json.member( "int_bonus", int_bonus );

    json.member( "name", name );
    json.member( "play_name", play_name );

    json.member( "base_age", init_age );
    json.member( "base_height", init_height );
    json.member_as_string( "blood_type", my_blood_type );
    json.member( "blood_rh_factor", blood_rh_factor );
    json.member( "avg_nat_bpm", avg_nat_bpm );

    json.member( "custom_profession", custom_profession );

    // health
    json.member( "healthy", lifestyle );
    json.member( "healthy_mod", daily_health );
    json.member( "health_tally", health_tally );

    // sensitivity
    json.member( "sensitive", sensitive );
    json.member( "sensitive_mod", sensitive_mod );

    //sleep
    json.member( "daily_sleep", daily_sleep );
    json.member( "continuous_sleep", continuous_sleep );

    // needs
    json.member( "thirst", thirst );
    json.member( "hunger", hunger );
    json.member( "sleepiness", sleepiness );
    json.member( "cardio_acc", cardio_acc );
    json.member( "activity_history", activity_history );
    json.member( "sleep_deprivation", sleep_deprivation );
    json.member( "stored_calories", stored_calories );
    json.member( "radiation", radiation );
    json.member( "stamina", stamina );
    json.member( "vitamin_levels", vitamin_levels );
    json.member( "daily_vitamins", daily_vitamins );
    json.member( "pkill", pkill );
    json.member( "omt_path", omt_path );
    json.member( "consumption_history", consumption_history );

    // crafting etc
    json.member( "destination_activity", destination_activity );
    json.member( "activity", activity );
    json.member( "stashed_outbounds_activity", stashed_outbounds_activity );
    json.member( "stashed_outbounds_backlog", stashed_outbounds_backlog );
    json.member( "backlog", backlog );
    json.member( "activity_vehicle_part_index", activity_vehicle_part_index ); // NPC activity

    // handling for storing activity requirements
    if( !backlog.empty() && !backlog.front().str_values.empty() && ( ( activity &&
            activity.id() == ACT_FETCH_REQUIRED ) || ( destination_activity &&
                    destination_activity.id() == ACT_FETCH_REQUIRED ) ) ) {
        requirement_data things_to_fetch = requirement_id( backlog.front().str_values.back() ).obj();
        json.member( "fetch_data", things_to_fetch );
    }

    json.member( "stim", stim );
    json.member( "type_of_scent", type_of_scent );
    json.member( "focus_pool", focus_pool );

    //legacy value, maintained until kill_xp dependency removed from in-repo mods
    json.member( "kill_xp", kill_xp );

    json.member( "mental_metrics" );
    json.start_object();
    json.member( "guilt_kills", mental_metric_guilt_kills );
    json.member( "human_dissections", mental_metric_human_dissections );
    json.member( "cannibalism", mental_metric_cannibalism );
    json.end_object();

    // breathing
    json.member( "underwater", underwater );
    json.member( "oxygen", oxygen );

    // traits: permanent 'mutations' more or less
    json.member( "traits", my_traits );
    json.member( "mutations", my_mutations );
    json.member( "cached_mutations", cached_mutations );
    json.member( "moncams", moncams );
    json.member( "magic", magic );
    json.member( "martial_arts_data", martial_arts_data );
    // "Fracking Toasters" - Saul Tigh, toaster
    json.member( "my_bionics", *my_bionics );
    json.member( "next_bionic_uid", next_bionic_uid );

    json.member_as_string( "move_mode",  move_mode );

    // monsters recorded by the character
    json.member( "known_monsters", known_monsters );

    // storing the mount
    if( is_mounted() ) {
        json.member( "mounted_creature", g->critter_tracker->temporary_id( *mounted_creature ) );
    }

    morale->store( json );

    // skills
    json.member( "skills" );
    json.start_object();
    for( const auto &pair : *_skills ) {
        json.member( pair.first.str(), pair.second );
    }
    json.end_object();

    json.member( "proficiencies", _proficiencies );
    json.member( "learned_recipes", *learned_recipes );

    // npc; unimplemented
    json.member( "power_level", power_level );
    json.member( "max_power_level_modifier", max_power_level_modifier );

    if( !overmap_time.empty() ) {
        json.member( "overmap_time" );
        json.start_array();
        for( const std::pair<const point_abs_omt, time_duration> &pr : overmap_time ) {
            json.write( pr.first );
            json.write( pr.second );
        }
        json.end_array();
    }
    json.member( "stomach", stomach );
    json.member( "guts", guts );
    json.member( "automoveroute", auto_move_route );
    json.member( "known_traps" );
    json.start_array();
    for( const auto &elem : known_traps ) {
        json.start_object();
        json.member( "x", elem.first.x() );
        json.member( "y", elem.first.y() );
        json.member( "z", elem.first.z() );
        json.member( "trap", elem.second );
        json.end_object();
    }
    json.end_array();

    // energy
    json.member( "last_sleep_check", last_sleep_check );
    // misc levels
    json.member( "slow_rad", slow_rad );
    json.member( "scent", static_cast<int>( scent ) );

    // gender
    json.member( "male", male );

    // Some misc values that are character-specific
    json.member( "free_dodges_left", free_dodges_left );
    json.member( "cash", cash );
    json.member( "recoil", recoil );
    json.member( "book_chapters", book_chapters );
    store_grab_state( json );
    store_mission_state( json );
    if( is_avatar() || !faction_representatives.empty() ) {
        json.member( "faction_representatives", faction_representatives );
    }
    json.member( "kill_tracker", kill_statistics_ );
    json.member( "items_identified", items_identified );
    json.member( "in_vehicle", in_vehicle );
    json.member( "id", getID() );

    // "Looks like I picked the wrong week to quit smoking." - Steve McCroskey
    json.member( "addictions", addictions );
    json.member( "death_eocs", death_eocs );
    json.member( "lua_character_state", lua_character_state );
    json.member( "lua_platform_death_mod", lua_platform_death_mod );
    json.member( "lua_platform_death_handler", lua_platform_death_handler );
    json.member( "worn", worn ); // also saves contents
    json.member( "inv" );
    inv->json_save_items( json );

    if( const auto lt_ptr = last_target.lock() ) {
        if( const npc *const guy = dynamic_cast<const npc *>( lt_ptr.get() ) ) {
            json.member( "last_target", guy->getID() );
            json.member( "last_target_type", +1 );
        } else if( const monster *const mon = dynamic_cast<const monster *>( lt_ptr.get() ) ) {
            // monsters don't have IDs, so get its index in the creature_tracker instead
            json.member( "last_target", g->critter_tracker->temporary_id( *mon ) );
            json.member( "last_target_type", -1 );
        }
    } else {
        json.member( "last_target_pos", last_target_pos );
    }

    json.member( "last_magic_target_pos", last_magic_target_pos );

    json.member( "destination_point", destination_point );

    // faction warnings
    json.member( "faction_warnings" );
    json.start_array();
    for( const auto &elem : warning_record ) {
        json.start_object();
        json.member( "fac_warning_id", elem.first );
        json.member( "fac_warning_num", elem.second.first );
        json.member( "fac_warning_time", elem.second.second );
        json.end_object();
    }
    json.end_array();

    if( ammo_location ) {
        json.member( "ammo_location", ammo_location );
    }

    json.member( "camps" );
    json.start_array();
    for( const tripoint_abs_omt &bcpt : camps ) {
        json.start_object();
        json.member( "pos", bcpt );
        json.end_object();
    }
    json.end_array();

    // Hauling state
    json.member( "hauling", hauling );
    json.member( "autohaul", autohaul );
    json.member( "hauling_filter", hauling_filter );
    json.member( "haul_list", haul_list );
    json.member( "suppress_autohaul", suppress_autohaul );

    // Save queued delayed effects and Lua turn tasks
    json.member( "queued_effects" );
    json.start_array();
    for( const delayed_effect &entry : queued_effects ) {
        json.start_object();
        json.member( "effect", entry.effect );
        json.member( "due", entry.due );
        json.member( "duration", to_turns<int>( entry.duration ) );
        json.end_object();
    }
    json.end_array();

    json.member( "lua_turn_tasks" );
    json.start_array();
    for( const lua_turn_task &task : lua_turn_tasks ) {
        json.start_object();
        json.member( "due", task.due );
        json.member( "mod", task.mod );
        json.member( "handler", task.handler );
        json.member( "data", task.data );
        json.end_object();
    }
    json.end_array();
}
