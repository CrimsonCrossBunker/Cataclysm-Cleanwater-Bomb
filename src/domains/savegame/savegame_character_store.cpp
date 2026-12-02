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
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "cata_variant.h"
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
#include "game_constants.h"
#include "inventory.h"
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
#include "map_memory.h"
#include "mission.h"
#include "morale.h"
#include "mp_actor_binding.h"
#include "mutation.h"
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
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/sim_world.h"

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
void ccb::domains::character::store_grab_state( const Character &char_self,  JsonOut &out )
{
    out.member( "grab_point", char_self.body_state().grab_point );
    out.member( "grab_type", obj_type_name[static_cast<int>( char_self.body_state().grab_type )] );
    out.member( "grab_generation", char_self.body_state().grab_generation_ );
    out.member( "grab_target", char_self.body_state().grab_target );
}

void ccb::domains::character::load_grab_state( Character &char_self,  const JsonObject &data )
{
    tripoint_rel_ms point = tripoint_rel_ms::zero;
    data.read( "grab_point", point );
    const std::string type = data.get_string( "grab_type",
        point == tripoint_rel_ms::zero ? "OBJECT_NONE" : "OBJECT_VEHICLE" );
    const std::array<std::string, static_cast<size_t>( object_type::NUM_OBJECT_TYPES )>::const_iterator
    found = std::find( obj_type_name.begin(), obj_type_name.end(), type );
    // Projection/save restoration must not invoke local view or gameplay callbacks.
    char_self.body_state().grab_type = point == tripoint_rel_ms::zero || found == obj_type_name.end() ? object_type::NONE :
                static_cast<object_type>( std::distance( obj_type_name.begin(), found ) );
    char_self.body_state().grab_point = char_self.body_state().grab_type == object_type::NONE ? tripoint_rel_ms::zero : point;
    char_self.mind().path_settings->avoid_rough_terrain = char_self.body_state().grab_type != object_type::NONE;
    char_self.body_state().grab_generation_ = 0;
    data.read( "grab_generation", char_self.body_state().grab_generation_ );
    char_self.body_state().grab_target.reset();
    data.read( "grab_target", char_self.body_state().grab_target );
}

void ccb::domains::character::store_mission_state( const Character &char_self,  JsonOut &out )
{
    out.member( "active_mission", char_self.identity().active_mission ? char_self.identity().active_mission->get_id() : -1 );
    out.member( "active_missions", mission::to_uid_vector( char_self.identity().active_missions ) );
    out.member( "completed_missions", mission::to_uid_vector( char_self.identity().completed_missions ) );
    out.member( "failed_missions", mission::to_uid_vector( char_self.identity().failed_missions ) );
}

void ccb::domains::character::load_mission_state( Character &char_self,  const JsonObject &data )
{
    ccb::domains::character::reset_all_missions( char_self );
    const auto read_list = [&]( const char *key, std::vector<mission *> &result ) {
        std::vector<int> ids;
        data.read( key, ids );
        for( mission *entry : mission::to_ptr_vector( ids ) ) {
            if( std::find( result.begin(), result.end(), entry ) == result.end() ) {
                result.push_back( entry );
            }
        }
    };
    read_list( "active_missions", char_self.identity().active_missions );
    read_list( "completed_missions", char_self.identity().completed_missions );
    read_list( "failed_missions", char_self.identity().failed_missions );
    const int selected = data.get_int( "active_mission", -1 );
    const auto selected_it = std::find_if( char_self.identity().active_missions.begin(), char_self.identity().active_missions.end(),
    [selected]( const mission * entry ) {
        return entry->get_id() == selected;
    } );
    char_self.identity().active_mission = selected_it == char_self.identity().active_missions.end() ? nullptr : *selected_it;

    // A disconnected character's mission can finish while its ledger is saved.
    // Reconcile without replaying completion rewards, dialogue or Lua callbacks.
    for( auto it = char_self.identity().active_missions.begin(); it != char_self.identity().active_missions.end(); ) {
        mission *entry = *it;
        if( !entry->has_failed() && !entry->has_succeeded() ) {
            ++it;
            continue;
        }
        if( !entry->get_type().invisible_on_complete ) {
            auto &finished = entry->has_failed() ? char_self.identity().failed_missions : char_self.identity().completed_missions;
            if( std::find( finished.begin(), finished.end(), entry ) == finished.end() ) {
                finished.push_back( entry );
            }
        }
        it = char_self.identity().active_missions.erase( it );
    }
    if( char_self.identity().active_mission && std::find( char_self.identity().active_missions.begin(), char_self.identity().active_missions.end(),
                                     char_self.identity().active_mission ) == char_self.identity().active_missions.end() ) {
        ccb::domains::character::update_active_mission( char_self );
    }
}

/**
 * Load variables from json into object. These variables are common to both the avatar and NPCs.
 */
void Character::store( JsonOut &json ) const
{
    Creature::store( json );

    if( !inventory_.weapon.is_null() ) {
        json.member( "weapon", inventory_.weapon ); // also saves contents
    }

    // stat
    json.member( "str_max", body_state_.str_max );
    json.member( "dex_max", body_state_.dex_max );
    json.member( "int_max", body_state_.int_max );
    json.member( "per_max", body_state_.per_max );

    json.member( "str_bonus", get_str_bonus() );
    json.member( "dex_bonus", get_dex_bonus() );
    json.member( "per_bonus", get_per_bonus() );
    json.member( "int_bonus", get_int_bonus() );

    json.member( "name", identity_.name );
    json.member( "play_name", identity_.play_name );

    json.member( "base_age", identity_.init_age );
    json.member( "base_height", identity_.init_height );
    json.member_as_string( "blood_type", body_state_.my_blood_type );
    json.member( "blood_rh_factor", body_state_.blood_rh_factor );
    json.member( "avg_nat_bpm", body_state_.avg_nat_bpm );

    json.member( "custom_profession", identity_.custom_profession );

    // health
    json.member( "healthy", metabolism_.lifestyle );
    json.member( "healthy_mod", metabolism_.daily_health );
    json.member( "health_tally", metabolism_.health_tally );

    // sensitivity
    json.member( "sensitive", metabolism_.sensitive );
    json.member( "sensitive_mod", metabolism_.sensitive_mod );

    //sleep
    json.member( "daily_sleep", metabolism_.daily_sleep );
    json.member( "continuous_sleep", metabolism_.continuous_sleep );

    // needs
    json.member( "thirst", metabolism_.thirst );
    json.member( "hunger", metabolism_.hunger );
    json.member( "sleepiness", metabolism_.sleepiness );
    json.member( "cardio_acc", metabolism_.cardio_acc );
    json.member( "activity_history", metabolism_.activity_history );
    json.member( "sleep_deprivation", metabolism_.sleep_deprivation );
    json.member( "stored_calories", metabolism_.stored_calories );
    json.member( "radiation", metabolism_.radiation );
    json.member( "stamina", metabolism_.stamina );
    json.member( "vitamin_levels", metabolism_.vitamin_levels );
    json.member( "daily_vitamins", metabolism_.daily_vitamins );
    json.member( "pkill", metabolism_.pkill );
    json.member( "omt_path", mind_.omt_path );
    json.member( "consumption_history", metabolism_.consumption_history );

    // crafting etc
    json.member( "destination_activity", mind_.destination_activity );
    json.member( "activity", mind_.activity );
    json.member( "stashed_outbounds_activity", mind_.stashed_outbounds_activity );
    json.member( "stashed_outbounds_backlog", mind_.stashed_outbounds_backlog );
    json.member( "backlog", mind_.backlog );
    json.member( "activity_vehicle_part_index", mind_.activity_vehicle_part_index ); // NPC activity

    // handling for storing activity requirements
    if( !mind_.backlog.empty() && !mind_.backlog.front().str_values.empty() && ( ( mind_.activity &&
            mind_.activity.id() == ACT_FETCH_REQUIRED ) || ( mind_.destination_activity &&
                    mind_.destination_activity.id() == ACT_FETCH_REQUIRED ) ) ) {
        requirement_data things_to_fetch = requirement_id( mind_.backlog.front().str_values.back() ).obj();
        json.member( "fetch_data", things_to_fetch );
    }

    json.member( "stim", metabolism_.stim );
    json.member( "type_of_scent", body_state_.type_of_scent );
    json.member( "focus_pool", mind_.focus_pool );

    //legacy value, maintained until kill_xp dependency removed from in-repo mods
    json.member( "kill_xp", identity_.kill_xp );

    json.member( "mental_metrics" );
    json.start_object();
    json.member( "guilt_kills", mind_.mental_metric_guilt_kills );
    json.member( "human_dissections", mind_.mental_metric_human_dissections );
    json.member( "cannibalism", mind_.mental_metric_cannibalism );
    json.end_object();

    // breathing
    json.member( "underwater", underwater );
    json.member( "oxygen", metabolism_.oxygen );

    // traits: permanent 'mutations' more or less
    json.member( "traits", body_state_.my_traits );
    json.member( "mutations", body_state_.my_mutations );
    json.member( "cached_mutations", body_state_.cached_mutations );
    json.member( "moncams", body_state_.moncams );
    json.member( "magic", progression_.magic );
    json.member( "martial_arts_data", progression_.martial_arts_data );
    // "Fracking Toasters" - Saul Tigh, toaster
    json.member( "my_bionics", *body_state_.my_bionics );
    json.member( "next_bionic_uid", body_state_.next_bionic_uid );

    json.member_as_string( "move_mode",  body_state_.move_mode );
    json.member_as_string( "desired_move_mode",  body_state_.desired_move_mode );

    // monsters recorded by the character
    json.member( "known_monsters", progression_.known_monsters );

    // storing the mount
    if( is_mounted() ) {
        json.member( "mounted_creature", g->sim_world().critter_tracker->temporary_id( *body_state_.mounted_creature ) );
    }

    mind_.morale->store( json );

    // skills
    json.member( "skills" );
    json.start_object();
    for( const auto &pair : *progression_._skills ) {
        json.member( pair.first.str(), pair.second );
    }
    json.end_object();

    json.member( "proficiencies", progression_._proficiencies );
    json.member( "learned_recipes", *progression_.learned_recipes );

    // npc; unimplemented
    json.member( "power_level", body_state_.power_level );
    json.member( "max_power_level_modifier", body_state_.max_power_level_modifier );

    if( !progression_.overmap_time.empty() ) {
        json.member( "overmap_time" );
        json.start_array();
        for( const std::pair<const point_abs_omt, time_duration> &pr : progression_.overmap_time ) {
            json.write( pr.first );
            json.write( pr.second );
        }
        json.end_array();
    }
    json.member( "stomach", metabolism_.stomach );
    json.member( "guts", metabolism_.guts );
    json.member( "automoveroute", mind_.auto_move_route );
    json.member( "known_traps" );
    json.start_array();
    for( const auto &elem : progression_.known_traps ) {
        json.start_object();
        json.member( "x", elem.first.x() );
        json.member( "y", elem.first.y() );
        json.member( "z", elem.first.z() );
        json.member( "trap", elem.second );
        json.end_object();
    }
    json.end_array();

    // energy
    json.member( "last_sleep_check", metabolism_.last_sleep_check );
    // misc levels
    json.member( "slow_rad", metabolism_.slow_rad );
    json.member( "scent", static_cast<int>( body_state_.scent ) );

    // gender
    json.member( "male", identity_.male );

    // Some misc values that are character-specific
    json.member( "free_dodges_left", body_state_.free_dodges_left );
    json.member( "cash", identity_.cash );
    json.member( "recoil", body_state_.recoil );
    json.member( "book_chapters", progression_.book_chapters );
    ccb::domains::character::store_grab_state( *this,  json );
    ccb::domains::character::store_mission_state( *this,  json );
    if( capabilities().requires_prompts || !identity_.faction_representatives.empty() ) {
        json.member( "faction_representatives", identity_.faction_representatives );
    }
    json.member( "kill_tracker", identity_.kill_statistics_ );
    json.member( "items_identified", inventory_.items_identified );
    json.member( "in_vehicle", body_state_.in_vehicle );
    json.member( "id", getID() );

    // "Looks like I picked the wrong week to quit smoking." - Steve McCroskey
    json.member( "addictions", metabolism_.addictions );
    json.member( "death_eocs", identity_.death_eocs );
    json.member( "lua_character_state", identity_.lua_character_state );
    json.member( "lua_platform_death_mod", identity_.lua_platform_death_mod );
    json.member( "lua_platform_death_handler", identity_.lua_platform_death_handler );
    json.member( "worn", inventory_.worn ); // also saves contents
    json.member( "inv" );
    inventory_.inv->json_save_items( json );

    if( const auto lt_ptr = mind_.last_target.lock() ) {
        if( const npc *const guy = dynamic_cast<const npc *>( lt_ptr.get() ) ) {
            json.member( "last_target", guy->getID() );
            json.member( "last_target_type", +1 );
        } else if( const monster *const mon = dynamic_cast<const monster *>( lt_ptr.get() ) ) {
            // monsters don't have IDs, so get its index in the creature_tracker instead
            json.member( "last_target", g->sim_world().critter_tracker->temporary_id( *mon ) );
            json.member( "last_target_type", -1 );
        }
    } else {
        json.member( "last_target_pos", mind_.last_target_pos );
    }

    json.member( "last_magic_target_pos", mind_.last_magic_target_pos );

    json.member( "destination_point", mind_.destination_point );

    // faction warnings
    json.member( "faction_warnings" );
    json.start_array();
    for( const auto &elem : identity_.warning_record ) {
        json.start_object();
        json.member( "fac_warning_id", elem.first );
        json.member( "fac_warning_num", elem.second.first );
        json.member( "fac_warning_time", elem.second.second );
        json.end_object();
    }
    json.end_array();

    if( inventory_.ammo_location ) {
        json.member( "ammo_location", inventory_.ammo_location );
    }

    json.member( "camps" );
    json.start_array();
    for( const tripoint_abs_omt &bcpt : identity_.camps ) {
        json.start_object();
        json.member( "pos", bcpt );
        json.end_object();
    }
    json.end_array();

    // Hauling state
    json.member( "hauling", inventory_.hauling );
    json.member( "autohaul", inventory_.autohaul );
    json.member( "hauling_filter", inventory_.hauling_filter );
    json.member( "haul_list", inventory_.haul_list );
    json.member( "suppress_autohaul", inventory_.suppress_autohaul );

    // Save queued delayed effects and Lua turn tasks
    json.member( "queued_effects" );
    json.start_array();
    for( const delayed_effect &entry : metabolism_.queued_effects ) {
        json.start_object();
        json.member( "effect", entry.effect );
        json.member( "due", entry.due );
        json.member( "duration", to_turns<int>( entry.duration ) );
        json.end_object();
    }
    json.end_array();

    json.member( "lua_turn_tasks" );
    json.start_array();
    for( const lua_turn_task &task : identity_.lua_turn_tasks ) {
        json.start_object();
        json.member( "due", task.due );
        json.member( "mod", task.mod );
        json.member( "handler", task.handler );
        json.member( "data", task.data );
        json.end_object();
    }
    json.end_array();
}
