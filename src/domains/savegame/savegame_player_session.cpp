#include "domains/savegame/savegame_internal.h"

#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "domains/character/character.h"
#include "domains/character/character_id.h"
#include "domains/systems/debug.h"
#include "domains/character/character_components.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/items/explored_item_memory.h"
#include "domains/items/inventory.h"
#include "domains/npc/npc.h"
#include "domains/character/player_identity.h"
#include "domains/map/point.h"
#include "domains/systems/profession.h"
#include "domains/systems/scenario.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/type_id.h"

void Character::serialize( JsonOut &json ) const
{
    json.start_object();

    store( json );

    json.end_object();
}

void Character::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    load( data );
}

namespace ccb::internal::savegame_split
{

void store_player_session_fields( const Character &who, JsonOut &json )
{
    const auto &ps = ccb::domains::character::player_session( who );
    const auto &ident = who.identity();
    const auto &body = who.body_state();
    const auto &inv = who.inventory_state();

    if( ps.local_player_id.valid() ) {
        json.member( "local_player_id", ps.local_player_id.str() );
    }

    // player-specific specifics
    if( ident.prof != nullptr ) {
        json.member( "profession", ident.prof->ident() );
    }
    if( who.world() != nullptr && who.world()->scenario() != nullptr ) {
        json.member( "scenario", who.world()->scenario()->ident() );
    }
    if( !ident.hobbies.empty() ) {
        json.member( "hobbies" );
        json.start_array();
        for( const profession *hobby : ident.hobbies ) {
            json.write( hobby->ident() );
        }
        json.end_array();
    }

    json.member( "followers", ps.follower_ids );
    if( ps.shadow_npc ) {
        json.member( "shadow_npc", *ps.shadow_npc );
    }
    // someday, npcs may drive
    json.member( "controlling_vehicle", body.controlling_vehicle );

    // Player only, snippets they have read at least once.
    json.member( "snippets_read", ps.snippets_read );

    json.member( "translocators", ps.translocators );

    // mission stuff
    json.member( "active_point_of_interest_pos", ps.active_point_of_interest.pos );
    json.member( "active_point_of_interest_text",
                 ps.active_point_of_interest.pos == tripoint_abs_omt::invalid ? "" :
                 ps.active_point_of_interest.text );

    json.member( "points_of_interest" );
    json.start_array();
    for( const point_of_interest &entry : ps.points_of_interest ) {
        json.start_object();
        json.member( "pos", entry.pos );
        json.member( "text", entry.text );
        json.end_object();
    }
    json.end_array();

    json.member( "assigned_invlet" );
    json.start_array();
    for( const auto &iter : inv.inv->assigned_invlet ) {
        json.start_array();
        json.write( iter.first );
        json.write( iter.second );
        json.end_array();
    }
    json.end_array();

    json.member( "invcache" );
    inv.inv->json_save_invcache( json );

    json.member( "calorie_diary", ps.calorie_diary );

    json.member( "preferred_aiming_mode", ps.preferred_aiming_mode );
    if( ps.overmap_travel_direct ) {
        json.member( "overmap_travel_direct", true );
    }
    if( ps.overmap_travel_driving ) {
        json.member( "overmap_travel_driving", true );
    }
    if( ps.overmap_travel_avoid_cities ) {
        json.member( "overmap_travel_avoid_cities", true );
    }

    json.member( "power_prev_turn", ps.power_prev_turn );
    if( !ps.tracked_recipes.empty() ) {
        json.member( "tracked_recipes" );
        json.start_array();
        for( const ccb::domains::crafting::tracked_recipe_entry &entry : ps.tracked_recipes ) {
            json.start_object();
            json.member( "recipe", entry.recipe );
            json.member( "batch_size", entry.batch_size );
            json.member( "auto_pickup", entry.auto_pickup );
            json.end_object();
        }
        json.end_array();
    }
    json.member( "may_activity_occupancy_after_end_items_loc",
                 inv.may_activity_occupancy_after_end_items_loc );
    if( ps.explored_items && !ps.explored_items->empty() ) {
        ps.explored_items->serialize( json );
    }
}

player_id validate_restored_player_id( const JsonObject &data )
{
    player_id restored_player;
    if( data.has_member( "local_player_id" ) ) {
        try {
            restored_player = player_id( data.get_string( "local_player_id" ) );
        } catch( const std::invalid_argument & ) {
            data.throw_error_at( "local_player_id", "Invalid local player identity" );
        }
    }
    return restored_player;
}

namespace
{

void load_player_session_poi(
    ccb::domains::character::PlayerSessionState &ps, const JsonObject &data )
{
    ps.points_of_interest.clear();
    for( JsonObject object : data.get_array( "points_of_interest" ) ) {
        point_of_interest poi;
        object.read( "pos", poi.pos );
        object.read( "text", poi.text );
        ps.points_of_interest.push_back( poi );
    }

    if( !data.read( "active_point_of_interest_pos", ps.active_point_of_interest.pos ) ) {
        ps.active_point_of_interest.pos = tripoint_abs_omt::invalid;
        ps.active_point_of_interest.text = "";
    } else {
        data.read( "active_point_of_interest_text", ps.active_point_of_interest.text );
    }
}

void load_player_session_tracking_and_memories(
    ccb::domains::character::PlayerSessionState &ps, const JsonObject &data )
{
    ps.tracked_recipes.clear();
    if( data.has_member( "tracked_recipes" ) ) {
        for( JsonObject object : data.get_array( "tracked_recipes" ) ) {
            ccb::domains::crafting::tracked_recipe_entry entry;
            object.read( "recipe", entry.recipe );
            object.read( "batch_size", entry.batch_size );
            if( !object.read( "auto_pickup", entry.auto_pickup ) ) {
                entry.auto_pickup = true;
            }
            if( !entry.recipe.is_null() && entry.batch_size > 0 ) {
                ps.tracked_recipes.push_back( entry );
            }
        }
    }
    if( data.has_member( "explored_item_types" ) ) {
        if( !ps.explored_items ) {
            ps.explored_items = std::make_unique<ccb::domains::items::ExploredItemMemory>();
        }
        ps.explored_items->deserialize( data );
    } else if( ps.explored_items ) {
        ps.explored_items->clear();
    }
}

} // namespace

void load_player_session_fields( Character &who, const player_id &restored_player,
                                 const JsonObject &data )
{
    auto &ps = ccb::domains::character::player_session( who );
    auto &ident = who.identity();
    auto &body = who.body_state();
    auto &inv = who.inventory_state();

    ps.local_player_id = restored_player;

    std::string prof_ident = "(null)";
    if( data.read( "profession", prof_ident ) && string_id<profession>( prof_ident ).is_valid() ) {
        ident.prof = &string_id<profession>( prof_ident ).obj();
    } else {
        //We are likely an older profession which has since been removed so just set to default.  This is only cosmetic after game start.
        ident.prof = profession::generic();
    }

    ident.hobbies.clear();
    std::vector<string_id<profession>> hobby_ids;
    data.read( "hobbies", hobby_ids );
    for( const profession_id &hobby : hobby_ids ) {
        ident.hobbies.insert( ident.hobbies.end(), &hobby.obj() );
    }

    data.read( "followers", ps.follower_ids );
    ps.shadow_npc.reset();
    if( data.has_member( "shadow_npc" ) ) {
        ps.shadow_npc = std::make_unique<npc>();
        ps.shadow_npc->bind_world( who.world() );
        data.read( "shadow_npc", *ps.shadow_npc );
    }
    data.read( "controlling_vehicle", body.controlling_vehicle );

    // Preserve the shared loader's identity. Re-grabbing here could bind a
    // different object before the saved map is loaded.
    ccb::domains::character::refresh_grab_memory( who );

    ccb::domains::character::calc_mutation_levels( who );
    ccb::domains::character::drench_mut_calc( who );
    std::string scen_ident = "(null)";
    if( ccb::sim::WorldRuntime *const wr = who.world() ) {
        if( data.read( "scenario", scen_ident ) && string_id<scenario>( scen_ident ).is_valid() ) {
            wr->assign_scenario( &string_id<scenario>( scen_ident ).obj() );

            if( wr->scenario() != nullptr && !wr->scenario()->allowed_start( ident.start_location ) ) {
                ident.start_location = wr->scenario()->random_start_location( wr );
            }
        } else {
            const scenario *generic_scenario = scenario::generic();

            debugmsg( "Tried to use non-existent scenario '%s'. Setting to generic '%s'.",
                      scen_ident.c_str(), generic_scenario->ident().c_str() );
            wr->assign_scenario( generic_scenario );
        }
    } else {
        static_cast<void>( data.read( "scenario", scen_ident ) );
    }

    who.progression().valid_autolearn_skills->clear(); // Invalidates the cache

    data.read( "translocators", ps.translocators );
    load_player_session_poi( ps, data );

    inv.inv->assigned_invlet.clear();
    for( JsonArray pair : data.get_array( "assigned_invlet" ) ) {
        inv.inv->assigned_invlet[static_cast<char>( pair.get_int( 0 ) )] =
            itype_id( pair.get_string( 1 ) );
    }

    if( data.has_member( "invcache" ) ) {
        inv.inv->json_load_invcache( data.get_member( "invcache" ) );
    }

    data.read( "calorie_diary", ps.calorie_diary );

    data.read( "preferred_aiming_mode", ps.preferred_aiming_mode );
    ps.overmap_travel_direct = false;
    data.read( "overmap_travel_direct", ps.overmap_travel_direct );
    ps.overmap_travel_driving = false;
    data.read( "overmap_travel_driving", ps.overmap_travel_driving );
    ps.overmap_travel_avoid_cities = false;
    data.read( "overmap_travel_avoid_cities", ps.overmap_travel_avoid_cities );

    ps.power_prev_turn = 0_kJ;
    if( data.has_member( "power_prev_turn" ) ) {
        data.read( "power_prev_turn", ps.power_prev_turn );
    }

    data.read( "snippets_read", ps.snippets_read );
    load_player_session_tracking_and_memories( ps, data );
    data.read( "may_activity_occupancy_after_end_items_loc",
               inv.may_activity_occupancy_after_end_items_loc );
}

} // namespace ccb::internal::savegame_split
