#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "basecamp.h"
#include "calendar.h"
#include "character_id.h"
#include "coordinates.h"
#include "json.h"
#include "map.h"
#include "mapdata.h"
#include "mission.h"
#include "point.h"
#include "type_id.h"

// basecamp
void basecamp::serialize( JsonOut &json ) const
{
    if( omt_pos != tripoint_abs_omt() ) {
        json.start_object();
        json.member( "owner", owner );
        json.member( "name", name );
        json.member( "pos", omt_pos );
        json.member( "platform_id", platform_id_ );
        json.member( "platform_core_upgrade_generation", platform_core_upgrade_generation_ );
        json.member( "platform_tasks_version", basecamp_platform_task_schema_version );
        json.member( "platform_tasks" );
        json.start_array();
        const auto serialize_recipe_holder = [&json](
        const basecamp_platform_recipe_holder & holder ) {
            json.start_object();
            json.member( "kind", "character" );
            json.member( "character_id", holder.character );
            json.member( "identity_generation", holder.identity_generation );
            json.member( "slot", holder.slot );
            json.end_object();
        };
        for( const basecamp_platform_task &task : platform_tasks ) {
            json.start_object();
            json.member( "task_id", task.task_id );
            json.member( "generation", task.identity_generation );
            json.member( "camp_id", task.camp_id );
            json.member( "owner_faction", task.owner_faction );
            json.member( "manager_id", task.manager );
            json.member( "worker_id", task.worker );
            json.member( "manager_identity_generation", task.manager_identity_generation );
            json.member( "worker_identity_generation", task.worker_identity_generation );
            json.member( "kind", task.kind );
            json.member( "parameters", task.parameters );
            json.member( "state", basecamp_platform_task_state_name( task.state ) );
            json.member( "started_at", task.started_at );
            json.member( "due_at", task.due_at );
            if( task.finished_at ) {
                json.member( "finished_at", *task.finished_at );
            }
            if( task.resource_work ) {
                const basecamp_platform_resource_work &work = *task.resource_work;
                json.member( "resource_work" );
                json.start_object();
                json.member( "resource_inputs" );
                json.start_array();
                for( const basecamp_platform_resource_change &change : work.resource_inputs ) {
                    json.start_object();
                    json.member( "id", change.resource_id.str() );
                    json.member( "amount", change.delta );
                    json.end_object();
                }
                json.end_array();
                json.member( "resource_outputs" );
                json.start_array();
                for( const basecamp_platform_resource_change &change : work.resource_outputs ) {
                    json.start_object();
                    json.member( "id", change.resource_id.str() );
                    json.member( "amount", change.delta );
                    json.end_object();
                }
                json.end_array();
                if( work.food_input_kcal ) {
                    json.member( "food_input_kcal", *work.food_input_kcal );
                }
                if( work.food_output_kcal ) {
                    json.member( "food_output_kcal", *work.food_output_kcal );
                }
                json.member( "duration_turns", work.duration_turns );
                json.end_object();

                json.member( "reserved_resources" );
                json.start_array();
                for( const basecamp_platform_resource_change &change :
                     task.reserved_resources ) {
                    json.start_object();
                    json.member( "id", change.resource_id.str() );
                    json.member( "amount", change.delta );
                    json.end_object();
                }
                json.end_array();
                json.member( "reserved_food_kcal", task.reserved_food_kcal );
                json.member( "reservation_discarded", task.reservation_discarded );
            } else if( task.recipe_work ) {
                const basecamp_platform_recipe_work &work = *task.recipe_work;
                json.member( "recipe_work" );
                json.start_object();
                json.member( "recipe_id", work.recipe_id );
                json.member( "batch", work.batch );
                json.member( "duration_turns", work.duration_turns );
                json.member( "source_holders" );
                json.start_array();
                for( const basecamp_platform_recipe_holder &holder : work.source_holders ) {
                    serialize_recipe_holder( holder );
                }
                json.end_array();
                json.member( "destination_holder" );
                serialize_recipe_holder( work.destination_holder );
                json.end_object();
                json.member( "recipe_escrow" );
                json.start_array();
                for( const basecamp_platform_recipe_escrow_item &entry : task.recipe_escrow ) {
                    json.start_object();
                    json.member( "stable_uid", entry.stable_uid );
                    json.member( "identity_generation", entry.identity_generation );
                    json.member( "charges", entry.charges );
                    json.member( "tool", entry.tool );
                    json.member( "serialized_item", entry.serialized_item );
                    json.member( "source_holder" );
                    serialize_recipe_holder( entry.source_holder );
                    json.end_object();
                }
                json.end_array();
                json.member( "recipe_commit_marker", task.recipe_commit_marker );
                json.member( "recipe_recovery_required", task.recipe_recovery_required );
            } else if( task.upgrade_work ) {
                const basecamp_platform_upgrade_work &work = *task.upgrade_work;
                json.member( "upgrade_work" );
                json.start_object();
                json.member( "upgrade_id", work.upgrade_id );
                json.member( "blueprint_id", work.blueprint_id );
                json.member( "target_kind", work.target_kind ==
                             basecamp_platform_upgrade_target_kind::camp_core ?
                             "camp_core" : "expansion" );
                json.member( "target_core_generation", work.target_core_generation );
                json.member( "target_expansion_id", work.target_expansion_id );
                json.member( "target_expansion_generation", work.target_expansion_generation );
                json.member( "target_position", work.target_position );
                json.member( "target_terrain", work.target_terrain );
                json.member( "mapgen_args" );
                work.mapgen_args.serialize( json );
                json.member( "duration_turns", work.duration_turns );
                json.member( "source_holders" );
                json.start_array();
                for( const basecamp_platform_recipe_holder &holder : work.source_holders ) {
                    serialize_recipe_holder( holder );
                }
                json.end_array();
                json.member( "destination_holder" );
                serialize_recipe_holder( work.destination_holder );
                json.end_object();
                json.member( "recipe_escrow" );
                json.start_array();
                for( const basecamp_platform_recipe_escrow_item &entry : task.recipe_escrow ) {
                    json.start_object();
                    json.member( "stable_uid", entry.stable_uid );
                    json.member( "identity_generation", entry.identity_generation );
                    json.member( "charges", entry.charges );
                    json.member( "tool", entry.tool );
                    json.member( "serialized_item", entry.serialized_item );
                    json.member( "source_holder" );
                    serialize_recipe_holder( entry.source_holder );
                    json.end_object();
                }
                json.end_array();
                json.member( "upgrade_commit_marker", task.upgrade_commit_marker );
                json.member( "upgrade_applying_marker", task.upgrade_applying_marker );
                json.member( "recipe_recovery_required", task.recipe_recovery_required );
            }
            json.end_object();
        }
        json.end_array();
        json.member( "bb_pos", bb_pos );
        json.member( "dumping_spot", dumping_spot );
        json.member( "liquid_dumping_spots", liquid_dumping_spots );
        json.member( "hidden_missions" );
        json.start_array();
        for( const std::vector<ui_mission_id> &list : hidden_missions ) {
            json.start_object();
            json.member( "dir" );
            json.start_array();
            for( const ui_mission_id &miss_id : list ) {
                json.start_object();
                json.member( "mission_id", miss_id.id );
                json.end_object();
            }
            json.end_array();
            json.end_object();
        }
        json.end_array();
        json.member( "expansions" );
        json.start_array();
        for( const auto &expansion : expansions ) {
            json.start_object();
            json.member( "dir", expansion.first );
            json.member( "type", expansion.second.type );
            json.member( "provides" );
            json.start_array();
            for( const auto &provide : expansion.second.provides ) {
                json.start_object();
                json.member( "id", provide.first );
                json.member( "amount", provide.second );
                json.end_object();
            }
            json.end_array();
            json.member( "in_progress" );
            json.start_array();
            for( const auto &working : expansion.second.in_progress ) {
                json.start_object();
                json.member( "id", working.first );
                json.member( "amount", working.second );
                json.end_object();
            }
            json.end_array();
            json.member( "pos", expansion.second.pos );
            json.end_object();
        }
        json.end_array();
        json.member( "platform_expansions_version", basecamp_platform_expansion_schema_version );
        json.member( "platform_expansions" );
        json.start_array();
        for( const auto &[expansion_id, expansion] : platform_expansions_ ) {
            json.start_object();
            json.member( "expansion_id", expansion_id );
            json.member( "generation", expansion.identity_generation );
            json.member( "camp_id", expansion.camp_id );
            json.member( "direction", expansion.direction );
            json.member( "type", expansion.type );
            json.member( "name", expansion.name );
            json.member( "pos", expansion.position );
            json.member( "work_in_progress", expansion.work_in_progress );
            json.end_object();
        }
        json.end_array();
        json.member( "fortifications" );
        json.start_array();
        for( const auto &fortification : fortifications ) {
            json.start_object();
            json.member( "pos", fortification );
            json.end_object();
        }
        json.end_array();
        json.member( "salt_water_pipes" );
        json.start_array();
        for( expansion_salt_water_pipe * const &pipe : salt_water_pipes ) {
            json.start_object();
            json.member( "expansion", pipe->expansion );
            json.member( "connection_direction", pipe->connection_direction );
            json.member( "segments" );
            json.start_array();
            for( const expansion_salt_water_pipe_segment &segment : pipe->segments ) {
                json.start_object();
                json.member( "point", segment.point );
                json.member( "started", segment.started );
                json.member( "finished", segment.finished );
                json.end_object();
            }
            json.end_array();
            json.end_object();
        }
        json.end_array();
        json.end_object();

    } else {
        return;
    }
}
