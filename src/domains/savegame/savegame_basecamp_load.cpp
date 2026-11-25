#include "domains/savegame/savegame_internal.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "avatar.h"
#include "basecamp.h"
#include "calendar.h"
#include "character_id.h"
#include "coordinates.h"
#include "debug.h"
#include "faction.h"
#include "game.h"
#include "json.h"
#include "map.h"
#include "mapdata.h"
#include "mission.h"
#include "point.h"
#include "type_id.h"

void basecamp::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    std::uint64_t loaded_platform_id = 0;
    data.read( "platform_id", loaded_platform_id );
    set_platform_id( loaded_platform_id );
    platform_core_upgrade_generation_ = 1;
    if( data.has_member( "platform_core_upgrade_generation" ) ) {
        if( !data.read( "platform_core_upgrade_generation", platform_core_upgrade_generation_ ) ||
            platform_core_upgrade_generation_ == 0 ) {
            // A present but malformed generation is not an old-save omission;
            // it invalidates upgrade recovery rather than silently selecting a
            // generation that could target the wrong camp core.
            platform_core_upgrade_generation_ = 0;
        }
    }
    platform_tasks.clear();
    platform_expansions_.clear();
    platform_retired_expansion_generations_.clear();
    if( !data.read( "owner", owner ) ) {
        faction_id your_fac( "your_followers" );
        owner = your_fac;
    }
    data.read( "name", name );
    data.read( "pos", omt_pos );
    data.read( "bb_pos", bb_pos );
    data.read( "dumping_spot", dumping_spot );
    data.read( "liquid_dumping_spots", liquid_dumping_spots );
    for( int tab_num = base_camps::TAB_MAIN; tab_num <= base_camps::TAB_NW; tab_num++ ) {
        std::vector<ui_mission_id> temp;
        hidden_missions.push_back( temp );
    }
    int tab_num = base_camps::TAB_MAIN;
    for( JsonObject list : data.get_array( "hidden_missions" ) ) {
        list.allow_omitted_members();
        for( JsonObject miss_id_json : list.get_array( "dir" ) ) {
            miss_id_json.allow_omitted_members();
            ui_mission_id miss_id;
            miss_id_json.read( "mission_id", miss_id.id );
            miss_id.ret = false;
            hidden_missions[tab_num].push_back( miss_id );
        }
        tab_num++;
    }

    for( JsonObject edata : data.get_array( "expansions" ) ) {
        edata.allow_omitted_members();
        expansion_data e;
        point_rel_omt dir;
        if( edata.has_string( "dir" ) ) {
            // old save compatibility
            const std::string dir_id = edata.get_string( "dir" );
            dir = base_camps::direction_from_id( dir_id );
        } else {
            edata.read( "dir", dir );
        }
        edata.read( "type", e.type );
        if( edata.has_int( "cur_level" ) ) {
            edata.read( "cur_level", e.cur_level );
        }
        if( edata.has_array( "provides" ) ) {
            e.cur_level = -1;
            for( JsonObject provide_data : edata.get_array( "provides" ) ) {
                provide_data.allow_omitted_members();
                std::string id = provide_data.get_string( "id" );
                int amount = provide_data.get_int( "amount" );
                e.provides[ id ] = amount;
            }
        }
        // in case of save corruption, sanity check provides from expansions
        const std::string &initial_provide = base_camps::faction_encode_abs( e, 0 );
        if( e.provides.find( initial_provide ) == e.provides.end() ) {
            e.provides[ initial_provide ] = 1;
        }
        for( JsonObject in_progress_data : edata.get_array( "in_progress" ) ) {
            in_progress_data.allow_omitted_members();
            std::string id = in_progress_data.get_string( "id" );
            int amount = in_progress_data.get_int( "amount" );
            e.in_progress[ id ] = amount;
        }
        edata.read( "pos", e.pos );
        expansions[ dir ] = e;
        if( dir != base_camps::base_dir ) {
            directions.push_back( dir );
        }
    }
    if( data.has_array( "platform_expansions" ) ) {
        std::uint32_t platform_expansions_version = 0;
        data.read( "platform_expansions_version", platform_expansions_version );
        if( platform_expansions_version == basecamp_platform_expansion_schema_version ) {
            std::set<std::uint64_t> expansion_ids;
            std::set<point_rel_omt> expansion_directions;
            std::set<tripoint_abs_omt> expansion_positions;
            const auto valid_expansion_name = []( const std::string_view value ) {
                return !value.empty() && value.size() <= 64 &&
                std::all_of( value.begin(), value.end(), []( const unsigned char ch ) {
                    return ch >= 0x20U && ch != 0x7fU;
                } );
            };
            for( JsonObject expansion_data_json : data.get_array( "platform_expansions" ) ) {
                expansion_data_json.allow_omitted_members();
                basecamp_platform_expansion expansion;
                bool valid =
                    expansion_data_json.read( "expansion_id", expansion.expansion_id ) &&
                    expansion_data_json.read( "generation", expansion.identity_generation ) &&
                    expansion_data_json.read( "camp_id", expansion.camp_id ) &&
                    expansion_data_json.read( "direction", expansion.direction ) &&
                    expansion_data_json.read( "type", expansion.type ) &&
                    expansion_data_json.read( "name", expansion.name ) &&
                    expansion_data_json.read( "pos", expansion.position );
                if( valid && expansion_data_json.has_member( "work_in_progress" ) ) {
                    valid = expansion_data_json.read( "work_in_progress",
                                                      expansion.work_in_progress );
                }
                const auto legacy = expansions.find( expansion.direction );
                valid = valid && expansion.expansion_id != 0 &&
                        expansion.identity_generation != 0 &&
                        expansion.camp_id == platform_id_ &&
                        expansion.type.rfind( base_camps::prefix, 0 ) == 0 &&
                        oter_type_str_id( expansion.type ).is_valid() &&
                        valid_expansion_name( expansion.name ) &&
                        platform_id_ != 0 &&
                        expansion.position.z() == omt_pos.z() &&
                        expansion.position != omt_pos &&
                        expansion.position.x() >= omt_pos.x() - 1 &&
                        expansion.position.x() <= omt_pos.x() + 1 &&
                        expansion.position.y() >= omt_pos.y() - 1 &&
                        expansion.position.y() <= omt_pos.y() + 1 &&
                        expansion_ids.insert( expansion.expansion_id ).second &&
                        expansion_directions.insert( expansion.direction ).second &&
                        expansion_positions.insert( expansion.position ).second &&
                        legacy != expansions.end() &&
                        legacy->second.pos == expansion.position;
                if( valid ) {
                    platform_expansions_.emplace( expansion.expansion_id, expansion );
                    reserve_platform_expansion_id( expansion.expansion_id );
                }
            }
        }
    } else {
        for( const auto &[direction, expansion] : expansions ) {
            platform_register_expansion_identity( direction, expansion, expansion.type );
        }
    }
    for( JsonObject edata : data.get_array( "fortifications" ) ) {
        edata.allow_omitted_members();
        tripoint_abs_omt restore_pos;
        edata.read( "pos", restore_pos );
        fortifications.push_back( restore_pos );
    }

    for( JsonObject edata : data.get_array( "salt_water_pipes" ) ) {
        edata.allow_omitted_members();
        expansion_salt_water_pipe *pipe = new expansion_salt_water_pipe;
        edata.read( "expansion", pipe->expansion );
        edata.read( "connection_direction", pipe->connection_direction );
        for( JsonObject seg : edata.get_array( "segments" ) ) {
            seg.allow_omitted_members();
            expansion_salt_water_pipe_segment segment;
            seg.read( "point", segment.point );
            seg.read( "started", segment.started );
            seg.read( "finished", segment.finished );
            pipe->segments.push_back( segment );
        }
        salt_water_pipes.push_back( pipe );
    }

    std::uint32_t platform_tasks_version = 0;
    if( data.has_array( "platform_tasks" ) ) {
        data.read( "platform_tasks_version", platform_tasks_version );
        if( platform_tasks_version == basecamp_platform_task_schema_version ||
            platform_tasks_version == basecamp_platform_task_schema_version_legacy ||
            platform_tasks_version == basecamp_platform_task_schema_version_legacy_v1 ) {
            std::set<std::uint64_t> loaded_task_ids;
            for( JsonObject task_data : data.get_array( "platform_tasks" ) ) {
                task_data.allow_omitted_members();
                basecamp_platform_task task;
                std::string state_name;
                std::string persisted_kind;
                const bool has_upgrade_kind =
                    task_data.has_string( "kind" ) &&
                    task_data.read( "kind", persisted_kind ) &&
                    persisted_kind == basecamp_platform_upgrade_work_kind;
                const bool upgrade_payload_present =
                    has_upgrade_kind || task_data.has_object( "upgrade_work" ) ||
                    task_data.has_member( "upgrade_commit_marker" ) ||
                    task_data.has_member( "upgrade_applying_marker" );
                std::vector<basecamp_platform_recipe_escrow_item> preserved_upgrade_escrow;
                bool preserved_upgrade_escrow_structurally_valid = !upgrade_payload_present;
                if( upgrade_payload_present ) {
                    // Read escrow before any common-field/descriptor rejection.  A
                    // malformed descriptor must not make serialized Item values
                    // disappear from the recovery boundary.
                    ccb::internal::savegame_split::read_recipe_escrow( task_data, preserved_upgrade_escrow,
                            preserved_upgrade_escrow_structurally_valid );
                    // These reads are deliberately independent of the common
                    // validity chain below, whose short-circuiting is not a
                    // safe way to identify a recoverable record.
                    task_data.read( "task_id", task.task_id );
                    task_data.read( "generation", task.identity_generation );
                    task_data.read( "camp_id", task.camp_id );
                    task_data.read( "owner_faction", task.owner_faction );
                    task_data.read( "manager_id", task.manager );
                    task_data.read( "worker_id", task.worker );
                    task_data.read( "kind", task.kind );
                    task_data.read( "state", state_name );
                    task_data.read( "started_at", task.started_at );
                    task_data.read( "due_at", task.due_at );
                }
                bool valid =
                    task_data.read( "task_id", task.task_id ) &&
                    task_data.read( "generation", task.identity_generation ) &&
                    task_data.read( "camp_id", task.camp_id ) &&
                    task_data.read( "owner_faction", task.owner_faction ) &&
                    task_data.read( "manager_id", task.manager ) &&
                    task_data.read( "worker_id", task.worker ) &&
                    task_data.read( "kind", task.kind ) &&
                    task_data.read( "state", state_name ) &&
                    task_data.read( "started_at", task.started_at ) &&
                    task_data.read( "due_at", task.due_at );
                if( valid && task_data.has_member( "parameters" ) ) {
                    valid = task_data.read( "parameters", task.parameters );
                } else if( valid ) {
                    // v1/v2 records predate the explicit schema member.  The
                    // kind determines the only safe default; unknown kinds
                    // remain rejected below.
                    if( task.kind == basecamp_platform_worker_reservation_kind ) {
                        task.parameters.clear();
                    } else if( task.kind == basecamp_platform_resource_work_kind ) {
                        task.parameters = std::string(
                                              basecamp_platform_resource_work_parameter_schema );
                    } else if( task.kind == basecamp_platform_recipe_work_kind ) {
                        task.parameters = std::string(
                                              basecamp_platform_recipe_work_parameter_schema );
                    } else {
                        // v1/v2 never had a safe upgrade descriptor, and
                        // unknown kinds cannot be assigned one either.
                        valid = false;
                    }
                }
                if( valid && task_data.has_member( "manager_identity_generation" ) ) {
                    valid = task_data.read( "manager_identity_generation",
                                            task.manager_identity_generation );
                } else if( valid ) {
                    task.manager_identity_generation =
                        g != nullptr && get_avatar().getID() == task.manager ? 0 : 1;
                }
                if( valid && task_data.has_member( "worker_identity_generation" ) ) {
                    valid = task_data.read( "worker_identity_generation",
                                            task.worker_identity_generation );
                } else if( valid ) {
                    task.worker_identity_generation = 1;
                }
                if( valid && task_data.has_member( "finished_at" ) ) {
                    time_point finished_at = calendar::before_time_starts;
                    valid = task_data.read( "finished_at", finished_at );
                    if( valid ) {
                        task.finished_at = finished_at;
                    }
                }
                ccb::internal::savegame_split::read_basecamp_platform_task_work(
                    task_data, task, upgrade_payload_present, preserved_upgrade_escrow,
                    preserved_upgrade_escrow_structurally_valid, valid );
                if( upgrade_payload_present && !valid &&
                    !preserved_upgrade_escrow.empty() && task.task_id != 0 &&
                    task.identity_generation != 0 && task.camp_id == platform_id_ &&
                    !task.owner_faction.is_null() && task.owner_faction == owner ) {
                    // Keep the exact serialized escrow in a non-executable
                    // recovery record.  No descriptor, parameter default, or
                    // recipe/upgrade operation is inferred from the legacy
                    // shape; only an explicit refund/recovery claim may retire
                    // these Items.
                    task.kind = basecamp_platform_upgrade_work_kind;
                    task.parameters.clear();
                    task.upgrade_work.reset();
                    task.recipe_escrow = std::move( preserved_upgrade_escrow );
                    task.recipe_recovery_required = true;
                    task.recipe_commit_marker = 0;
                    task.upgrade_commit_marker = 0;
                    task.upgrade_applying_marker = 0;
                    task.state = basecamp_platform_task_state::refund_pending;
                    task.finished_at.reset();
                    task.awaiting_reconciliation = false;
                    if( loaded_task_ids.insert( task.task_id ).second ) {
                        platform_tasks.push_back( task );
                        reserve_platform_task_id( task.task_id );
                    }
                    continue;
                }
                const std::optional<basecamp_platform_task_state> state =
                    basecamp_platform_task_state_from_name( state_name );
                valid = valid && state.has_value();
                if( valid ) {
                    task.state = *state;
                }
                bool upgrade_marker_requires_authoritative_recovery = false;
                if( valid && task.kind == basecamp_platform_upgrade_work_kind &&
                    task.upgrade_work && task.upgrade_applying_marker != 0 ) {
                    if( task.state != basecamp_platform_task_state::running ||
                        task.upgrade_commit_marker != 0 ||
                        task.upgrade_applying_marker != task.identity_generation ) {
                        valid = false;
                    } else {
                        std::string recovery_error;
                        const basecamp_platform_upgrade_commit_state commit_state =
                            platform_upgrade_commit_state(
                                *task.upgrade_work, task.identity_generation,
                                task.upgrade_applying_marker, task.upgrade_commit_marker,
                                recovery_error );
                        if( commit_state == basecamp_platform_upgrade_commit_state::committed ) {
                            if( task.identity_generation ==
                                std::numeric_limits<std::uint64_t>::max() ) {
                                valid = false;
                            } else {
                                task.upgrade_commit_marker = task.upgrade_applying_marker;
                                task.upgrade_applying_marker = 0;
                                task.state = basecamp_platform_task_state::completed_unclaimed;
                                task.finished_at = task.due_at;
                                ++task.identity_generation;
                            }
                        } else if( commit_state ==
                                   basecamp_platform_upgrade_commit_state::not_committed ) {
                            task.upgrade_applying_marker = 0;
                            task.upgrade_commit_marker = 0;
                            task.state = basecamp_platform_task_state::running;
                        } else {
                            // The target OMT or its metadata is not
                            // authoritative yet.  Keep the record and marker
                            // intact until the world-load boundary can decide;
                            // never replay mapgen from an unknown state.
                            upgrade_marker_requires_authoritative_recovery = true;
                        }
                    }
                }
                std::string kind_error;
                const bool valid_kind = upgrade_marker_requires_authoritative_recovery ?
                                        true : validate_basecamp_platform_task_kind(
                                            task.kind, task.parameters,
                                            basecamp_platform_task_operation::resolve,
                                            kind_error );
                const bool escrow_terminal =
                    task.state == basecamp_platform_task_state::completed_unclaimed ||
                    task.state == basecamp_platform_task_state::refund_pending;
                const bool terminal =
                    task.state == basecamp_platform_task_state::completed ||
                    task.state == basecamp_platform_task_state::cancelled;
                const bool active =
                    task.state == basecamp_platform_task_state::pending ||
                    task.state == basecamp_platform_task_state::running;
                valid = valid && task.task_id != 0 && task.identity_generation != 0 &&
                        task.camp_id == platform_id_ && !task.owner_faction.is_null() &&
                        task.owner_faction == owner && task.manager.is_valid() &&
                        task.worker.is_valid() && task.worker_identity_generation != 0 &&
                        valid_kind;
                ccb::internal::savegame_split::validate_basecamp_platform_task_work_state(
                    task, escrow_terminal, valid );
                if( active ) {
                    valid = valid && task.finished_at == std::nullopt;
                }
                if( task.state == basecamp_platform_task_state::pending ) {
                    valid = valid && task.started_at == calendar::before_time_starts &&
                            task.due_at == calendar::before_time_starts;
                } else if( task.state == basecamp_platform_task_state::cancelled &&
                           task.started_at == calendar::before_time_starts &&
                           task.due_at == calendar::before_time_starts ) {
                    // A pending task may be retired before it ever starts.
                } else {
                    valid = valid && task.started_at != calendar::before_time_starts &&
                            task.due_at >= task.started_at;
                }
                if( terminal ) {
                    valid = valid && task.finished_at.has_value() &&
                            *task.finished_at >= task.started_at;
                }
                if( task.state == basecamp_platform_task_state::completed_unclaimed ) {
                    valid = valid && task.finished_at.has_value() &&
                            *task.finished_at >= task.started_at;
                }
                if( !valid && ( task.kind == basecamp_platform_recipe_work_kind ||
                                task.kind == basecamp_platform_upgrade_work_kind ) &&
                    !task.recipe_escrow.empty() && task.task_id != 0 &&
                    task.camp_id == platform_id_ ) {
                    // Isolate invalid item-escrow records instead of dropping the
                    // serialized Item values.  The task is intentionally not
                    // executable until an explicit recovery boundary repairs
                    // the descriptor/escrow; camp removal will refuse it.
                    task.recipe_recovery_required = true;
                    task.state = basecamp_platform_task_state::refund_pending;
                    task.recipe_commit_marker = 0;
                    task.upgrade_commit_marker = 0;
                    task.upgrade_applying_marker = 0;
                    task.awaiting_reconciliation = false;
                    if( loaded_task_ids.insert( task.task_id ).second ) {
                        platform_tasks.push_back( task );
                        reserve_platform_task_id( task.task_id );
                    }
                    continue;
                }
                if( !valid ) {
                    debugmsg( "Discarding invalid persisted Platform camp task" );
                    continue;
                }
                // Deserialization is deliberately structural only.  The
                // referenced NPC may belong to an overmap that has not been
                // loaded yet, so active records wait for the explicit NPC /
                // world reconciliation boundary instead of being retired.
                task.awaiting_reconciliation = active;
                if( loaded_task_ids.insert( task.task_id ).second ) {
                    platform_tasks.push_back( task );
                    reserve_platform_task_id( task.task_id );
                } else {
                    debugmsg( "Discarding duplicate persisted Platform camp task" );
                }
            }
        } else {
            debugmsg( "Discarding Platform camp tasks with an unsupported schema version" );
        }
    }
}
