#include "domains/savegame/savegame_internal.h"
#include "domains/savegame/character_component_codec.h"

#include <algorithm>
#include <array>
#include <list>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor.h"
#include "activities/activity_type.h"
#include "domains/character/addiction.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/bionics.h"
#include "domains/character/player_session_state.h"
#include "domains/character/bodypart.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_source.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map_memory.h"
#include "domains/missions/mission.h"
#include "domains/character/morale.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/vehicles/radio_car_control.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"
#include "domains/creatures/monster.h"

static const activity_id ACT_FETCH_REQUIRED( "ACT_FETCH_REQUIRED" );

static const std::array<std::string, static_cast<size_t>( object_type::NUM_OBJECT_TYPES )>
obj_type_name = { { "OBJECT_NONE", "OBJECT_ITEM", "OBJECT_ACTOR", "OBJECT_PLAYER",
        "OBJECT_NPC", "OBJECT_MONSTER", "OBJECT_VEHICLE", "OBJECT_TRAP", "OBJECT_FIELD",
        "OBJECT_TERRAIN", "OBJECT_FURNITURE"
    }
};

///// Character.h, player + npc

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
 * Gather variables for saving. These variables are common to both player characters and NPCs.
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
    char_self.body_state().grab_type = point == tripoint_rel_ms::zero ||
                                       found == obj_type_name.end() ? object_type::NONE :
                                       static_cast<object_type>( std::distance( obj_type_name.begin(), found ) );
    char_self.body_state().grab_point = char_self.body_state().grab_type == object_type::NONE ?
                                        tripoint_rel_ms::zero : point;
    char_self.mind().path_settings->avoid_rough_terrain = char_self.body_state().grab_type !=
            object_type::NONE;
    char_self.body_state().grab_generation_ = 0;
    data.read( "grab_generation", char_self.body_state().grab_generation_ );
    char_self.body_state().grab_target.reset();
    data.read( "grab_target", char_self.body_state().grab_target );
}

void ccb::domains::character::store_mission_state( const Character &char_self,  JsonOut &out )
{
    out.member( "active_mission", char_self.identity().active_mission ?
                char_self.identity().active_mission->get_id() : -1 );
    out.member( "active_missions", mission::to_uid_vector( char_self.world(),
                char_self.identity().active_missions ) );
    out.member( "completed_missions", mission::to_uid_vector( char_self.world(),
                char_self.identity().completed_missions ) );
    out.member( "failed_missions", mission::to_uid_vector( char_self.world(),
                char_self.identity().failed_missions ) );
}

void ccb::domains::character::load_mission_state( Character &char_self,  const JsonObject &data )
{
    ccb::domains::character::reset_all_missions( char_self );
    ccb::sim::WorldRuntime *const world = char_self.world() != nullptr ? char_self.world() :
                                          data.world();
    const auto read_list = [&]( const char *key, std::vector<mission *> &result ) {
        std::vector<int> ids;
        data.read( key, ids );
        if( world == nullptr || world->missions() == nullptr ) {
            return;
        }
        for( mission *entry : world->missions()->to_ptr_vector( ids ) ) {
            if( std::find( result.begin(), result.end(), entry ) == result.end() ) {
                result.push_back( entry );
            }
        }
    };
    read_list( "active_missions", char_self.identity().active_missions );
    read_list( "completed_missions", char_self.identity().completed_missions );
    read_list( "failed_missions", char_self.identity().failed_missions );
    const int selected = data.get_int( "active_mission", -1 );
    const auto selected_it = std::find_if( char_self.identity().active_missions.begin(),
                                           char_self.identity().active_missions.end(),
    [selected]( const mission * entry ) {
        return entry->get_id() == selected;
    } );
    char_self.identity().active_mission = selected_it == char_self.identity().active_missions.end() ?
                                          nullptr : *selected_it;

    // A disconnected character's mission can finish while its ledger is saved.
    // Reconcile without replaying completion rewards, dialogue or Lua callbacks.
    for( auto it = char_self.identity().active_missions.begin();
         it != char_self.identity().active_missions.end(); ) {
        mission *entry = *it;
        if( !entry->has_failed() && !entry->has_succeeded() ) {
            ++it;
            continue;
        }
        if( !entry->get_type().invisible_on_complete ) {
            auto &finished = entry->has_failed() ? char_self.identity().failed_missions :
                             char_self.identity().completed_missions;
            if( std::find( finished.begin(), finished.end(), entry ) == finished.end() ) {
                finished.push_back( entry );
            }
        }
        it = char_self.identity().active_missions.erase( it );
    }
    if( char_self.identity().active_mission &&
        std::find( char_self.identity().active_missions.begin(), char_self.identity().active_missions.end(),
                   char_self.identity().active_mission ) == char_self.identity().active_missions.end() ) {
        ccb::domains::character::update_active_mission( char_self );
    }
}

namespace
{

template<typename Map, typename Less>
auto sorted_map_entry_ptrs( const Map &map, Less &&less )
{
    std::vector<const typename Map::value_type *> out;
    out.reserve( map.size() );
    for( const auto &elem : map ) {
        out.push_back( &elem );
    }
    std::sort( out.begin(), out.end(), std::forward<Less>( less ) );
    return out;
}

void store_character_stats_and_needs( const Character &ch, JsonOut &json )
{
    const auto &inv = ch.inventory_state();
    const auto &body = ch.body_state();
    const auto &ident = ch.identity();
    const auto &met = ch.metabolism();
    const auto &mnd = ch.mind();

    if( !inv.weapon.is_null() ) {
        json.member( "weapon", inv.weapon ); // also saves contents
    }

    // stat + core scalar identity/body/metabolism components via versioned declarative codec
    json.member( "ccb_component_schema_version",
                 static_cast<int>( ccb::domains::savegame::CHARACTER_COMPONENT_SCHEMA_VERSION ) );
    ccb::domains::savegame::write_schema_fields_json(
        ccb::domains::savegame::character_body_scalar_schema(), body, json );

    json.member( "str_bonus", ch.get_str_bonus() );
    json.member( "dex_bonus", ch.get_dex_bonus() );
    json.member( "per_bonus", ch.get_per_bonus() );
    json.member( "int_bonus", ch.get_int_bonus() );

    ccb::domains::savegame::write_schema_fields_json(
        ccb::domains::savegame::character_identity_scalar_schema(), ident, json );
    json.member( "play_name", ident.play_name );
    json.member_as_string( "blood_type", body.my_blood_type );

    // metabolism scalars (including stored_calories)
    ccb::domains::savegame::write_schema_fields_json(
        ccb::domains::savegame::character_metabolism_scalar_schema(), met, json );

    // sleep & activity durations / compound fields
    json.member( "daily_sleep", met.daily_sleep );
    json.member( "continuous_sleep", met.continuous_sleep );

    json.member( "activity_history", met.activity_history );
    json.member( "vitamin_levels", met.vitamin_levels );
    json.member( "daily_vitamins", met.daily_vitamins );
    json.member( "omt_path", mnd.omt_path );
    json.member( "consumption_history", met.consumption_history );

    // crafting etc
    json.member( "destination_activity", mnd.destination_activity );
    json.member( "activity", mnd.activity );
    json.member( "stashed_outbounds_activity", mnd.stashed_outbounds_activity );
    json.member( "stashed_outbounds_backlog", mnd.stashed_outbounds_backlog );
    json.member( "backlog", mnd.backlog );
    json.member( "activity_vehicle_part_index", mnd.activity_vehicle_part_index ); // NPC activity

    if( !mnd.backlog.empty() && !mnd.backlog.front().str_values.empty() && ( ( mnd.activity &&
            mnd.activity.id() == ACT_FETCH_REQUIRED ) || ( mnd.destination_activity &&
                    mnd.destination_activity.id() == ACT_FETCH_REQUIRED ) ) ) {
        requirement_data things_to_fetch = requirement_id( mnd.backlog.front().str_values.back() ).obj();
        json.member( "fetch_data", things_to_fetch );
    }

    json.member( "type_of_scent", body.type_of_scent );
    json.member( "focus_pool", mnd.focus_pool );

    json.member( "mental_metrics" );
    json.start_object();
    ccb::domains::savegame::write_schema_fields_json(
        ccb::domains::savegame::character_mental_metrics_schema(), mnd, json );
    json.end_object();

    json.member( "underwater", ch.underwater );
}

void store_character_traits_and_progression( const Character &ch, JsonOut &json )
{
    const auto &body = ch.body_state();
    const auto &ident = ch.identity();
    const auto &met = ch.metabolism();
    const auto &mnd = ch.mind();
    const auto &prog = ch.progression();
    const auto &inv = ch.inventory_state();

    json.member( "traits", body.my_traits );
    json.member( "mutations", body.my_mutations );
    json.member( "intrinsic_mutations", body.my_intrinsic_mutations );
    json.member( "cached_mutations", body.cached_mutations );
    json.member( "moncams", body.moncams );
    json.member( "magic", prog.magic );
    json.member( "martial_arts_data", prog.martial_arts_data );
    json.member( "my_bionics", *body.my_bionics );
    json.member( "next_bionic_uid", body.next_bionic_uid );

    json.member_as_string( "move_mode", body.move_mode );
    json.member_as_string( "desired_move_mode", body.desired_move_mode );

    json.member( "known_monsters", prog.known_monsters );

    if( ch.is_mounted() ) {
        creature_tracker *const creatures = ch.world() != nullptr ? ch.world()->creatures() : nullptr;
        if( creatures != nullptr ) {
            json.member( "mounted_creature", creatures->temporary_id( *body.mounted_creature ) );
        }
    }

    mnd.morale->store( json );

    json.member( "skills" );
    json.start_object();
    for( const auto *pair : sorted_map_entry_ptrs( *prog._skills,
    []( const auto * a, const auto * b ) {
    return a->first.str() < b->first.str();
    } ) ) {
        json.member( pair->first.str(), pair->second );
    }
    json.end_object();

    json.member( "proficiencies", prog._proficiencies );
    json.member( "learned_recipes", *prog.learned_recipes );

    json.member( "power_level", body.power_level );
    json.member( "max_power_level_modifier", body.max_power_level_modifier );

    if( !prog.overmap_time.empty() ) {
        json.member( "overmap_time" );
        json.start_array();
        for( const auto *pr : sorted_map_entry_ptrs( prog.overmap_time,
        []( const auto * a, const auto * b ) {
        return a->first < b->first;
    } ) ) {
            json.write( pr->first );
            json.write( pr->second );
        }
        json.end_array();
    }
    json.member( "stomach", met.stomach );
    json.member( "guts", met.guts );
    json.member( "automoveroute", mnd.auto_move_route );
    json.member( "known_traps" );
    json.start_array();
    for( const auto *elem : sorted_map_entry_ptrs( prog.known_traps,
    []( const auto * a, const auto * b ) {
    return a->first < b->first;
} ) ) {
        json.start_object();
        json.member( "x", elem->first.x() );
        json.member( "y", elem->first.y() );
        json.member( "z", elem->first.z() );
        json.member( "trap", elem->second );
        json.end_object();
    }
    json.end_array();

    json.member( "last_sleep_check", met.last_sleep_check );
    json.member( "slow_rad", met.slow_rad );
    json.member( "scent", static_cast<int>( body.scent ) );
    json.member( "male", ident.male );

    json.member( "char_blocks_left", body.blocks_left );
    json.member( "char_dodges_left", body.dodges_left );
    json.member( "free_dodges_left", body.free_dodges_left );
    json.member( "cash", ident.cash );
    json.member( "death_drops", ident.death_drops );
    json.member( "time_died", ident.time_died );
    json.member( "old_weary_level", met.old_weary_level );
    json.member( "recoil", body.recoil );
    json.member( "book_chapters", prog.book_chapters );
    json.member( "map_revealed_omts", prog.map_revealed_omts );
    ccb::domains::character::store_grab_state( ch, json );
    ccb::domains::character::store_mission_state( ch, json );
    const bool controlled = ch.world() != nullptr &&
                            ( ch.world()->controls() != nullptr ?
                              ch.world()->controls()->controlled( ch ) :
                              ch.world()->primary_avatar() == &ch );
    if( controlled || !ident.faction_representatives.empty() ) {
        json.member( "faction_representatives", ident.faction_representatives );
    }
    json.member( "kill_tracker", ident.kill_statistics_ );
    json.member( "items_identified", inv.items_identified );
    json.member( "in_vehicle", body.in_vehicle );
    json.member( "id", ch.getID() );
}

void store_character_inventory_and_tasks( const Character &ch, JsonOut &json )
{
    const auto &ident = ch.identity();
    const auto &met = ch.metabolism();
    const auto &mnd = ch.mind();
    const auto &inv = ch.inventory_state();

    json.member( "addictions", met.addictions );
    json.member( "last_addiction_dream" );
    json.start_array();
    for( const auto &[kind, when] : met.last_addiction_dream ) {
        json.start_array();
        json.write( kind );
        json.write( when );
        json.end_array();
    }
    json.end_array();
    json.member( "death_eocs", ident.death_eocs );
    json.member( "lua_character_state", ident.lua_character_state );
    json.member( "lua_platform_death_mod", ident.lua_platform_death_mod );
    json.member( "lua_platform_death_handler", ident.lua_platform_death_handler );
    json.member( "worn", inv.worn ); // also saves contents
    json.member( "inv" );
    inv.inv->json_save_items( json );

    if( const auto lt_ptr = mnd.last_target.lock() ) {
        if( const npc *const guy = dynamic_cast<const npc *>( lt_ptr.get() ) ) {
            json.member( "last_target", guy->getID() );
            json.member( "last_target_type", +1 );
        } else if( const monster *const mon = dynamic_cast<const monster *>( lt_ptr.get() ) ) {
            creature_tracker *const creatures = ch.world() != nullptr ? ch.world()->creatures() : nullptr;
            if( creatures != nullptr ) {
                json.member( "last_target", creatures->temporary_id( *mon ) );
                json.member( "last_target_type", -1 );
            }
        }
    } else {
        json.member( "last_target_pos", mnd.last_target_pos );
    }

    json.member( "last_magic_target_pos", mnd.last_magic_target_pos );
    json.member( "destination_point", mnd.destination_point );

    json.member( "faction_warnings" );
    json.start_array();
    for( const auto *elem : sorted_map_entry_ptrs( ident.warning_record,
    []( const auto * a, const auto * b ) {
    return a->first.str() < b->first.str();
    } ) ) {
        json.start_object();
        json.member( "fac_warning_id", elem->first );
        json.member( "fac_warning_num", elem->second.first );
        json.member( "fac_warning_time", elem->second.second );
        json.end_object();
    }
    json.end_array();

    if( inv.ammo_location ) {
        json.member( "ammo_location", inv.ammo_location );
    }

    json.member( "camps" );
    json.start_array();
    for( const tripoint_abs_omt &bcpt : ident.camps ) {
        json.start_object();
        json.member( "pos", bcpt );
        json.end_object();
    }
    json.end_array();

    json.member( "hauling", inv.hauling );
    json.member( "autohaul", inv.autohaul );
    json.member( "hauling_filter", inv.hauling_filter );
    json.member( "haul_list", inv.haul_list );
    json.member( "suppress_autohaul", inv.suppress_autohaul );

    json.member( "queued_effects" );
    json.start_array();
    for( const delayed_effect &entry : met.queued_effects ) {
        json.start_object();
        json.member( "effect", entry.effect );
        json.member( "due", entry.due );
        json.member( "duration", to_turns<int>( entry.duration ) );
        json.end_object();
    }
    json.end_array();

    json.member( "lua_turn_tasks" );
    json.start_array();
    for( const lua_turn_task &task : ident.lua_turn_tasks ) {
        json.start_object();
        json.member( "due", task.due );
        json.member( "mod", task.mod );
        json.member( "handler", task.handler );
        json.member( "data", task.data );
        json.end_object();
    }
    json.end_array();
}

} // namespace

/**
 * Load variables from json into object. These variables are common to both player characters and NPCs.
 */
void Character::store( JsonOut &json ) const
{
    Creature::store( json );
    ccb::domains::character::write_last_damage_record( *this, json );
    store_character_stats_and_needs( *this, json );
    store_character_traits_and_progression( *this, json );
    store_character_inventory_and_tasks( *this, json );
    if( ccb::domains::character::has_player_session( *this ) ) {
        ccb::internal::savegame_split::store_player_session_fields( *this, json );
    }
}
