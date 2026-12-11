#include "domains/worldgen/mapgen_internal.h"

#include <array>
#include <cstddef>
#include <exception>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

#include "domains/systems/coordinates.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/savegame/savegame.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/systems/translations.h"

namespace
{

std::string serialize_callback_submap( const submap &value )
{
    std::ostringstream output;
    JsonOut json( output );
    json.start_object();
    value.store( json );
    json.end_object();
    return output.str();
}

struct tx_terrain_snapshot {
    overmap *om = nullptr;
    tripoint_om_omt local;
    oter_id previous;
    bool publication_attempted = false;
};

struct tx_submap_snapshot {
    tripoint_abs_sm position;
    submap value;
};

bool prepare_terrain_snapshot(
    const ccb::sim::WorldRuntime *const rt,
    const tripoint_abs_omt &omt_pos,
    const std::optional<oter_id> &expected_terrain,
    const std::optional<oter_id> &terrain_publication,
    std::optional<tx_terrain_snapshot> &terrain,
    std::string &error )
{
    if( !expected_terrain ) {
        return true;
    }
    if( !expected_terrain->is_valid() ||
        ( terrain_publication && !terrain_publication->is_valid() ) ) {
        error = "Platform terrain transaction received an invalid terrain";
        return false;
    }
    if( rt == nullptr || rt->overmaps() == nullptr ) {
        error = "Platform terrain transaction overmap storage is unavailable";
        return false;
    }
    const overmap_with_local_coords target = rt->overmaps()->get_existing_om_global( omt_pos );
    if( !target.om ) {
        error = "Platform terrain transaction target overmap is not loaded";
        return false;
    }
    const oter_id previous = target.om->ter( target.local );
    if( !previous.is_valid() || previous != *expected_terrain ) {
        error = "Platform terrain transaction target terrain changed before apply";
        return false;
    }
    if( !target.om->platform_terrain_set_preflight( target.local, *expected_terrain, error ) ||
        ( terrain_publication &&
          !target.om->platform_terrain_set_preflight( target.local, *terrain_publication, error ) ) ) {
        return false;
    }
    terrain = tx_terrain_snapshot{ target.om, target.local, previous, false };
    return true;
}

bool capture_submap_snapshots(
    const ccb::sim::WorldRuntime *const rt,
    const tripoint_abs_omt &omt_pos,
    const platform_mapgen_transaction_footprint &footprint,
    std::vector<tx_submap_snapshot> &snapshots,
    std::string &error )
{
    mapbuffer *const mb = rt != nullptr ? rt->submaps() : nullptr;
    if( mb == nullptr ) {
        error = "Platform mapgen transaction target submap storage is unavailable";
        return false;
    }
    const tripoint_abs_sm base = project_to<coords::sm>( omt_pos );
    const int z_count = footprint.max_z - footprint.min_z + 1;
    const point count( footprint.max_submap_x - footprint.min_submap_x + 1,
                       footprint.max_submap_y - footprint.min_submap_y + 1 );
    const std::size_t snapshot_count = static_cast<std::size_t>( count.x ) * count.y * z_count;
    try {
        snapshots.reserve( snapshot_count );
        for( int z = footprint.min_z; z <= footprint.max_z; ++z ) {
            for( int x = footprint.min_submap_x; x <= footprint.max_submap_x; ++x ) {
                for( int y = footprint.min_submap_y; y <= footprint.max_submap_y; ++y ) {
                    const tripoint_abs_sm position{ base.x() + x, base.y() + y, z };
                    submap *source = mb->lookup_submap( position );
                    if( source == nullptr ) {
                        error = "Platform mapgen transaction target submap disappeared";
                        return false;
                    }
                    snapshots.push_back( { position, source->get_revert_submap() } );
                }
            }
        }
    } catch( const std::exception &exception ) {
        error = string_format( _( "could not prepare transactional map update: %s" ),
                               exception.what() );
        return false;
    }
    return true;
}

bool rollback_transactional_update(
    ccb::sim::WorldRuntime *const rt,
    const tripoint_abs_omt &omt_pos,
    std::optional<tx_terrain_snapshot> &terrain,
    std::vector<tx_submap_snapshot> &snapshots,
    std::unordered_map<std::string, tripoint_abs_ms> &queued_points_preimage )
{
    ccb::internal::mapgen_split::queued_points.swap( queued_points_preimage );
    bool restored = true;
    if( terrain && terrain->publication_attempted ) {
        try {
            terrain->om->ter_set( terrain->local, terrain->previous );
            if( terrain->om->ter( terrain->local ) != terrain->previous ) {
                restored = false;
            }
        } catch( ... ) {
            restored = false;
        }
    }
    mapbuffer *const mb = rt != nullptr ? rt->submaps() : nullptr;
    for( tx_submap_snapshot &snapshot : snapshots ) {
        submap *target = mb != nullptr ? mb->lookup_submap( snapshot.position ) : nullptr;
        if( target == nullptr ) {
            restored = false;
            continue;
        }
        try {
            target->revert_submap( snapshot.value );
        } catch( ... ) {
            restored = false;
        }
    }
    if( map *const primary = rt != nullptr ? rt->primary_map() : nullptr ) {
        primary->invalidate_map_cache( omt_pos.z() );
    }
    return restored;
}

} // namespace

struct platform_mapgen_callback_transaction::impl {
    struct submap_snapshot {
        submap *target = nullptr;
        std::string serialized;
        bool reverted = false;
        bool player_adjusted_map = false;
        bool was_uniform = false;
        ter_id uniform_terrain;
    };

    mapgendata *data = nullptr;
    platform_mapgen_transaction_report *report = nullptr;
    std::array<submap_snapshot, 4> snapshots;
    std::array<int, 8> directions{};
    std::unordered_map<std::string, tripoint_abs_ms> queued_points_preimage;
    bool prepared = false;
    bool active = false;
};

platform_mapgen_callback_transaction::platform_mapgen_callback_transaction(
    mapgendata &data, platform_mapgen_transaction_report *const report )
{
    if( report != nullptr ) {
        *report = {};
        report->footprint.min_submap_x = 0;
        report->footprint.max_submap_x = 1;
        report->footprint.min_submap_y = 0;
        report->footprint.max_submap_y = 1;
        report->footprint.min_z = data.zlevel();
        report->footprint.max_z = data.zlevel();
        report->footprint.complete_omt_z_stack = false;
    }

    const auto reject = [report]( const std::string & message ) {
        if( report != nullptr ) {
            report->state = platform_mapgen_transaction_state::rejected;
            report->code = "prepare_failed";
            report->message = message;
        }
    };

    try {
        pimpl_ = std::make_unique<impl>();
        pimpl_->data = &data;
        pimpl_->report = report;

        std::size_t snapshot_index = 0;
        for( int x = 0; x < 2; ++x ) {
            for( int y = 0; y < 2; ++y ) {
                submap *const target = data.m.maptile_at(
                                           tripoint_bub_ms{ x * SEEX, y * SEEY,
                                               data.zlevel() } ).wrapped_submap();
                if( target == nullptr ) {
                    throw std::runtime_error(
                        "Platform mapgen callback transaction target submap is missing" );
                }
                if( !target->vehicles.empty() || target->camp ) {
                    throw std::runtime_error(
                        "Platform mapgen callback transaction rejects vehicles or camps" );
                }

                impl::submap_snapshot &snapshot = pimpl_->snapshots[snapshot_index++];
                snapshot.target = target;
                snapshot.serialized = serialize_callback_submap( *target );
                snapshot.reverted = target->reverted;
                snapshot.player_adjusted_map = target->player_adjusted_map;
                snapshot.was_uniform = target->is_uniform();
                if( snapshot.was_uniform ) {
                    snapshot.uniform_terrain = target->get_ter( point_sm_ms::zero );
                }
            }
        }

        for( int index = 0; index < 8; ++index ) {
            pimpl_->directions[static_cast<std::size_t>( index )] = data.dir( index );
        }
        pimpl_->queued_points_preimage = ccb::internal::mapgen_split::queued_points;
        pimpl_->prepared = true;
        pimpl_->active = true;
    } catch( const std::exception &exception ) {
        pimpl_.reset();
        reject( exception.what() );
    } catch( ... ) {
        pimpl_.reset();
        reject( "Platform mapgen callback transaction preparation failed" );
    }
}

platform_mapgen_callback_transaction::~platform_mapgen_callback_transaction() noexcept
{
    if( pimpl_ != nullptr && pimpl_->active ) {
        try {
            rollback( "callback_aborted",
                      "Platform mapgen callback transaction was aborted" );
        } catch( ... ) {
        }
    }
}

bool platform_mapgen_callback_transaction::ready() const noexcept
{
    return pimpl_ != nullptr && pimpl_->prepared;
}

void platform_mapgen_callback_transaction::commit() noexcept
{
    if( pimpl_ == nullptr || !pimpl_->prepared || !pimpl_->active ) {
        return;
    }
    pimpl_->active = false;
    try {
        if( pimpl_->report != nullptr ) {
            pimpl_->report->state = platform_mapgen_transaction_state::committed;
            pimpl_->report->code = "committed";
            pimpl_->report->message.clear();
        }
    } catch( ... ) {
    }
}

bool platform_mapgen_callback_transaction::rollback(
    const std::string &code, const std::string &message ) noexcept
{
    if( pimpl_ == nullptr || !pimpl_->prepared || !pimpl_->active ) {
        return false;
    }

    bool restored = true;
    try {
        for( int index = 0; index < 8; ++index ) {
            pimpl_->data->dir( index ) = pimpl_->directions[static_cast<std::size_t>( index )];
        }
        ccb::internal::mapgen_split::queued_points.swap( pimpl_->queued_points_preimage );

        for( const impl::submap_snapshot &snapshot : pimpl_->snapshots ) {
            try {
                JsonValue parsed = json_loader::from_string( snapshot.serialized );
                const JsonObject object = parsed.get_object();
                submap fresh;
                for( JsonMember member : object ) {
                    fresh.load( member, member.name(), savegame_version );
                }
                if( snapshot.was_uniform ) {
                    fresh.make_uniform( snapshot.uniform_terrain );
                }
                *snapshot.target = std::move( fresh );
                snapshot.target->reverted = snapshot.reverted;
                snapshot.target->player_adjusted_map = snapshot.player_adjusted_map;
                if( serialize_callback_submap( *snapshot.target ) != snapshot.serialized ) {
                    restored = false;
                }
            } catch( ... ) {
                restored = false;
            }
        }
    } catch( ... ) {
        restored = false;
    }

    pimpl_->active = false;
    try {
        if( pimpl_->report != nullptr ) {
            if( restored ) {
                pimpl_->report->state = platform_mapgen_transaction_state::rolled_back;
                pimpl_->report->code = code;
                pimpl_->report->message = message;
            } else {
                pimpl_->report->state = platform_mapgen_transaction_state::rollback_failed;
                pimpl_->report->code = "rollback_failed";
                pimpl_->report->message = string_format(
                                              "Platform mapgen callback transaction rollback failed (code=%s, message=%s)",
                                              code, message );
            }
        }
    } catch( ... ) {
        return false;
    }
    return restored;
}

bool mapgen_function_json_base::platform_transaction_safe( std::string &error ) const
{
    if( !is_ready ) {
        error = "mapgen update operator has not completed static setup";
        return false;
    }
    if( mapgensize.x() != SEEX * 2 || mapgensize.y() != SEEY * 2 ) {
        error = "mapgen update operator does not have the complete OMT footprint";
        return false;
    }
    if( !objects.empty() ) {
        error = "mapgen update operator contains an object with unclassified side effects";
        return false;
    }
    if( !parameters.map.empty() ) {
        error = "mapgen update operator has unresolved parameter-dependent behavior";
        return false;
    }

    static constexpr std::array<jmapgen_flags, 13> unsafe_flags = {
        jmapgen_flags::allow_terrain_under_other_data,
        jmapgen_flags::dismantle_all_before_placing_terrain,
        jmapgen_flags::erase_all_before_placing_terrain,
        jmapgen_flags::allow_terrain_under_furniture,
        jmapgen_flags::dismantle_furniture_before_placing_terrain,
        jmapgen_flags::erase_furniture_before_placing_terrain,
        jmapgen_flags::allow_terrain_under_trap,
        jmapgen_flags::dismantle_trap_before_placing_terrain,
        jmapgen_flags::erase_trap_before_placing_terrain,
        jmapgen_flags::allow_terrain_under_items,
        jmapgen_flags::erase_items_before_placing_terrain,
        jmapgen_flags::avoid_creatures,
        jmapgen_flags::skip_on_open_air
    };
    for( const jmapgen_flags flag : unsafe_flags ) {
        if( flags_.test( flag ) ) {
            error = "mapgen update operator has an unsafe entity or side-effect flag";
            return false;
        }
    }
    if( setmap_points.empty() ) {
        error = "mapgen update operator has no statically visible map-only operation";
        return false;
    }

    const auto bounded = []( const jmapgen_int & value, const int upper ) {
        return value.val >= 0 && value.valmax >= value.val && value.valmax < upper;
    };
    for( const jmapgen_setmap &setmap : setmap_points ) {
        if( setmap.chance < 1 || setmap.repeat.val < 1 ||
            setmap.repeat.valmax < setmap.repeat.val ||
            setmap.z.val != setmap.z.valmax ||
            setmap.z.val < -OVERMAP_DEPTH || setmap.z.val > OVERMAP_HEIGHT ||
            !bounded( setmap.x, mapgensize.x() ) ||
            !bounded( setmap.y, mapgensize.y() ) ) {
            error = "mapgen update operator has an unbounded setmap footprint";
            return false;
        }

        switch( setmap.op ) {
            case JMAPGEN_SETMAP_TER:
            case JMAPGEN_SETMAP_FURN:
            case JMAPGEN_SETMAP_LINE_TER:
            case JMAPGEN_SETMAP_LINE_FURN:
            case JMAPGEN_SETMAP_SQUARE_TER:
            case JMAPGEN_SETMAP_SQUARE_FURN:
                if( !bounded( setmap.x2, mapgensize.x() ) ||
                    !bounded( setmap.y2, mapgensize.y() ) ) {
                    error = "mapgen update operator has an out-of-footprint setmap endpoint";
                    return false;
                }
                break;
            default:
                error = "mapgen update operator is not a map-only terrain/furniture operation";
                return false;
        }
    }
    error.clear();
    return true;
}

namespace
{

bool platform_transaction_safe_in(
    const ccb::sim::WorldRuntime *const rt,
    const update_mapgen_id &update_mapgen_id, const tripoint_abs_omt &omt_pos,
    platform_mapgen_transaction_footprint &footprint, std::string &error )
{
    if( omt_pos.is_invalid() || update_mapgen_id.is_null() ) {
        error = "Platform mapgen transaction received an invalid target";
        footprint = {};
        return false;
    }

    const auto update_function = update_mapgens.find( update_mapgen_id );
    if( update_function == update_mapgens.end() ||
        update_function->second.funcs().size() != 1 ) {
        error = "Platform mapgen transaction requires a single update operator";
        footprint = {};
        return false;
    }

    if( !update_function->second.funcs().front()->platform_transaction_safe( error ) ) {
        footprint = {};
        return false;
    }

    footprint.min_submap_x = 0;
    footprint.max_submap_x = 1;
    footprint.min_submap_y = 0;
    footprint.max_submap_y = 1;
    footprint.min_z = -OVERMAP_DEPTH;
    footprint.max_z = OVERMAP_HEIGHT;
    footprint.complete_omt_z_stack = true;
    mapbuffer *const mb = rt != nullptr ? rt->submaps() : nullptr;
    if( mb == nullptr ) {
        error = "Platform mapgen transaction target submap storage is unavailable";
        footprint = {};
        return false;
    }
    const tripoint_abs_sm base = project_to<coords::sm>( omt_pos );
    for( int z = footprint.min_z; z <= footprint.max_z; ++z ) {
        for( int x = footprint.min_submap_x; x <= footprint.max_submap_x; ++x ) {
            for( int y = footprint.min_submap_y; y <= footprint.max_submap_y; ++y ) {
                const tripoint_abs_sm position{ base.x() + x, base.y() + y, z };
                if( !mb->submap_exists( position ) ||
                    mb->lookup_submap( position ) == nullptr ) {
                    error = "Platform mapgen transaction target footprint is not fully loaded";
                    footprint = {};
                    return false;
                }
            }
        }
    }
    error.clear();
    return true;
}

} // namespace

bool platform_transaction_safe(
    const ccb::sim::WorldRuntime *const rt,
    const update_mapgen_id &update_mapgen_id, const tripoint_abs_omt &omt_pos,
    platform_mapgen_transaction_footprint &footprint, std::string &error )
{
    return platform_transaction_safe_in(
               rt, update_mapgen_id, omt_pos, footprint, error );
}


namespace
{

ret_val<void> execute_transactional_mapgen_apply(
    ccb::sim::WorldRuntime *const rt,
    const update_mapgen_id &update_mapgen_id, const tripoint_abs_omt &omt_pos,
    const mapgen_arguments &args, const bool cancel_on_collision,
    const bool mirror_horizontal, const bool mirror_vertical, const int rotation,
    std::optional<tx_terrain_snapshot> &terrain,
    const std::optional<oter_id> &terrain_publication )
{
    ret_val<void> outcome = ret_val<void>::make_success();
    try {
        const auto update_function = update_mapgens.find( update_mapgen_id );
        if( update_function == update_mapgens.end() ||
            update_function->second.funcs().size() != 1 ) {
            outcome = ret_val<void>::make_failure(
                          "Platform mapgen transaction operator changed after preflight" );
        } else {
            outcome = update_function->second.funcs().front()->update_map_platform_transaction(
                          rt, omt_pos, args, tripoint_rel_ms::zero, nullptr, cancel_on_collision,
                          mirror_horizontal, mirror_vertical, rotation );
        }
    } catch( const std::exception &exception ) {
        outcome = ret_val<void>::make_failure( string_format(
                "Platform mapgen transaction threw while applying: %s", exception.what() ) );
    } catch( ... ) {
        outcome = ret_val<void>::make_failure(
                      "Platform mapgen transaction threw while applying" );
    }
    if( outcome.success() && terrain && terrain_publication ) {
        terrain->publication_attempted = true;
        try {
            terrain->om->ter_set( terrain->local, *terrain_publication );
            if( terrain->om->ter( terrain->local ) != *terrain_publication ) {
                outcome = ret_val<void>::make_failure(
                              "Platform terrain publication did not update the exact tile" );
            }
        } catch( const std::exception &exception ) {
            outcome = ret_val<void>::make_failure( string_format(
                    "Platform terrain publication threw: %s", exception.what() ) );
        } catch( ... ) {
            outcome = ret_val<void>::make_failure( "Platform terrain publication threw" );
        }
    }
    return outcome;
}

ret_val<void> run_mapgen_update_func_transactional_in(
    ccb::sim::WorldRuntime *const rt,
    const update_mapgen_id &update_mapgen_id, const tripoint_abs_omt &omt_pos,
    const mapgen_arguments &args, mission *miss, const bool cancel_on_collision,
    const bool mirror_horizontal, const bool mirror_vertical, const int rotation,
    const std::optional<oter_id> &expected_terrain,
    const std::optional<oter_id> &terrain_publication,
    platform_mapgen_transaction_report *report )
{
    if( report != nullptr ) {
        *report = {};
    }
    const auto set_report = [report]( const platform_mapgen_transaction_state state,
    const std::string & code, const std::string & message ) {
        if( report != nullptr ) {
            report->state = state;
            report->code = code;
            report->message = message;
        }
    };
    const auto reject = [&set_report]( const std::string & code, const std::string & message ) {
        set_report( platform_mapgen_transaction_state::rejected, code, message );
        return ret_val<void>::make_failure( message );
    };

    if( miss != nullptr ) {
        return reject( "invalid_context",
                       "Platform mapgen transaction cannot carry a mission context" );
    }
    if( !cancel_on_collision ) {
        return reject( "invalid_context",
                       "Platform mapgen transaction requires collision cancellation" );
    }
    if( rotation < 0 || rotation > 3 ) {
        return reject( "invalid_context",
                       "Platform mapgen transaction received an invalid rotation" );
    }
    if( mirror_horizontal || mirror_vertical || rotation != 0 ) {
        return reject( "unsupported_transform",
                       "Platform mapgen transaction does not support mirroring or rotation" );
    }

    platform_mapgen_transaction_footprint footprint;
    std::string safety_error;
    if( !platform_transaction_safe_in(
            rt, update_mapgen_id, omt_pos, footprint, safety_error ) ) {
        return reject( "unsafe_operator", safety_error );
    }
    if( report != nullptr ) {
        report->footprint = footprint;
    }

    if( !expected_terrain && terrain_publication ) {
        return reject( "terrain_mismatch",
                       "Platform terrain transaction requires an expected terrain" );
    }

    std::optional<tx_terrain_snapshot> terrain;
    std::string terrain_error;
    if( !prepare_terrain_snapshot( rt, omt_pos, expected_terrain, terrain_publication,
                                   terrain, terrain_error ) ) {
        return reject( "terrain_mismatch", terrain_error );
    }

    std::vector<tx_submap_snapshot> snapshots;
    std::string snapshot_error;
    if( !capture_submap_snapshots( rt, omt_pos, footprint, snapshots, snapshot_error ) ) {
        return reject( "prepare_failed", snapshot_error );
    }

    std::unordered_map<std::string, tripoint_abs_ms> queued_points_preimage;
    try {
        queued_points_preimage = ccb::internal::mapgen_split::queued_points;
    } catch( const std::exception &exception ) {
        return reject( "prepare_failed", string_format(
                           _( "could not prepare transactional map update: %s" ), exception.what() ) );
    }

    const ret_val<void> outcome = execute_transactional_mapgen_apply(
                                      rt, update_mapgen_id, omt_pos, args, cancel_on_collision,
                                      mirror_horizontal, mirror_vertical, rotation, terrain, terrain_publication );
    if( outcome.success() ) {
        set_report( platform_mapgen_transaction_state::committed, "committed", "" );
        return outcome;
    }

    const bool restored = rollback_transactional_update(
                              rt, omt_pos, terrain, snapshots, queued_points_preimage );
    const std::string outcome_message = outcome.str();
    if( !restored ) {
        const std::string rollback_message = string_format(
                _( "%s; transactional map update rollback failed" ), outcome_message );
        set_report( platform_mapgen_transaction_state::rollback_failed, "rollback_failed",
                    rollback_message );
        return ret_val<void>::make_failure( rollback_message );
    }
    set_report( platform_mapgen_transaction_state::rolled_back, "apply_failed", outcome_message );
    return outcome;
}

} // namespace

ret_val<void> run_mapgen_update_func_transactional(
    ccb::sim::WorldRuntime *const rt,
    const update_mapgen_id &update_mapgen_id, const tripoint_abs_omt &omt_pos,
    const mapgen_arguments &args, mission *miss, const bool cancel_on_collision,
    const bool mirror_horizontal, const bool mirror_vertical, const int rotation,
    const std::optional<oter_id> &expected_terrain,
    const std::optional<oter_id> &terrain_publication,
    platform_mapgen_transaction_report *report )
{
    return run_mapgen_update_func_transactional_in(
               rt, update_mapgen_id, omt_pos, args, miss, cancel_on_collision,
               mirror_horizontal, mirror_vertical, rotation, expected_terrain,
               terrain_publication, report );
}

