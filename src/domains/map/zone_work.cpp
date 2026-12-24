#include "domains/map/zone_work.h"

#include <memory>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/actor_defs_zone_multi.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/clzones.h"
#include "activities/player_activity.h"

#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"
zone_query_context active_zone_query( const Character &who )
{
    const auto query = [&]( const player_activity & activity ) -> std::optional<zone_query_context> {
        return activity.actor ? activity.actor->zone_query_for( who ) : std::nullopt;
    };
    if( const auto current = query( who.mind().activity ) ) {
        return *current;
    }
    if( !who.mind().backlog.empty() && who.mind().backlog.front().auto_resume ) {
        if( const auto parent = query( who.mind().backlog.front() ) ) {
            return *parent;
        }
    }
    return zone_query_context::for_character( who, who.pos_abs() );
}

bool start_owned_zone_work( Character &who, const std::string &action )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    if( ( wr != nullptr && wr->mp_hooks() != nullptr &&
          wr->mp_hooks()->is_client_mode( *wr ) ) ||
        who.is_dead_state() || who.mind().activity || who.get_moves() <= 0 ) {
        return false;
    }
    if( action == "sort" || action == "sort_static" || action == "sort_personal" ) {
        return start_owned_zone_sort( who, action == "sort_static" ? zone_scope::static_only :
                                      action == "sort_personal" ? zone_scope::personal_only : zone_scope::all );
    }
    std::unique_ptr<activity_actor> actor;
    zone_type_id type;
    if( action == "unload" ) {
        actor = std::make_unique<unload_loot_activity_actor>();
        type = zone_type_id( "UNLOAD_ALL" );
    } else if( action == "construct" ) {
        actor = std::make_unique<multi_build_construction_activity_actor>();
        type = zone_type_id( "CONSTRUCTION_BLUEPRINT" );
    } else if( action == "farm" ) {
        actor = std::make_unique<multi_farm_activity_actor>();
        type = zone_type_id( "FARM_PLOT" );
    } else if( action == "chop_trees" ) {
        actor = std::make_unique<multi_chop_trees_activity_actor>();
        type = zone_type_id( "CHOP_TREES" );
    } else if( action == "chop_planks" ) {
        actor = std::make_unique<multi_chop_planks_activity_actor>();
        type = zone_type_id( "LOOT_WOOD" );
    } else if( action == "vehicle_deconstruct" ) {
        actor = std::make_unique<multi_vehicle_deconstruct_activity_actor>();
        type = zone_type_id( "VEHICLE_DECONSTRUCT" );
    } else if( action == "vehicle_repair" ) {
        actor = std::make_unique<multi_vehicle_repair_activity_actor>();
        type = zone_type_id( "VEHICLE_REPAIR" );
    } else if( action == "butcher" ) {
        actor = std::make_unique<multi_butchery_activity_actor>();
        type = zone_type_id( "LOOT_CORPSE" );
    } else if( action == "mine" ) {
        actor = std::make_unique<multi_mine_activity_actor>();
        type = zone_type_id( "MINING" );
    } else if( action == "disassemble" ) {
        actor = std::make_unique<multi_disassemble_activity_actor>();
        type = zone_type_id( "DISASSEMBLE" );
    } else if( action == "mop" ) {
        actor = std::make_unique<multi_mop_activity_actor>();
        type = zone_type_id( "MOPPING" );
    } else if( action == "study" ) {
        actor = std::make_unique<multi_study_activity_actor>();
        type = zone_type_id( "STUDY_ZONE" );
    } else {
        return false;
    }
    const auto query = zone_query_context::for_character( who, who.pos_abs() );
    cata_assert( wr != nullptr && wr->zones() != nullptr );
    zone_manager &manager = *wr->zones();
    const faction_id faction = who.get_faction_id();
    if( !manager.has_near( type, who.pos_abs(), MAX_VIEW_DISTANCE, faction, &query ) &&
        !( action == "unload" && manager.has_near( zone_type_id( "STRIP_CORPSES" ), who.pos_abs(),
                MAX_VIEW_DISTANCE, faction, &query ) ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    player_activity activity( *actor );
    activity.auto_resume = activity.is_multi_type();
    activity.set_execution( activity_execution::authoritative );
    who.assign_activity( activity );
    return lifetime && who.mind().activity &&
           who.mind().activity.execution() == activity_execution::authoritative;
}
