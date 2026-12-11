#include "sim/vehicles/vehicle_ops.h"

#include <unordered_set>
#include <utility>

namespace ccb::sim::vehicles
{

namespace
{

constexpr int MIN_TARGET_VELOCITY = -20000;
constexpr int MAX_TARGET_VELOCITY = 50000;
constexpr int MAX_TURN_DELTA_DEG = 180;

} // namespace

core::status validate_vehicle_command( const vehicle_command_spec &spec )
{
    if( spec.vehicle_name.empty() ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "vehicle_command_spec requires a non-empty vehicle_name" );
    }

    if( spec.target_velocity < MIN_TARGET_VELOCITY ||
        spec.target_velocity > MAX_TARGET_VELOCITY ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "vehicle target_velocity out of allowed range" );
    }

    if( spec.turn_delta_deg < -MAX_TURN_DELTA_DEG ||
        spec.turn_delta_deg > MAX_TURN_DELTA_DEG ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "vehicle turn_delta_deg must be in [-180, 180]" );
    }

    return core::status::success();
}

void record_vehicle_moved( WorldMutationLog &log, const std::uint64_t vehicle_uid,
                           const protocol::world_coord from_pos,
                           const protocol::world_coord to_pos, const std::int64_t turn )
{
    const protocol::entity_ref ref = protocol::entity_ref::from_vehicle( vehicle_uid );
    if( !ref.is_valid() ) {
        return;
    }
    log.entity_changed( ref );
    log.tile_changed( from_pos );
    log.tile_changed( to_pos );

    DomainEvent ev;
    ev.turn = turn;
    ev.kind = DomainEventKind::entity_moved;
    ev.actor = ref;
    ev.from_pos = from_pos;
    ev.to_pos = to_pos;
    ev.tag = "vehicle_step";
    log.emit( std::move( ev ) );
}

void record_vehicle_changed( WorldMutationLog &log, const std::uint64_t vehicle_uid,
                             const protocol::world_coord pos, std::string tag,
                             const std::int64_t turn )
{
    const protocol::entity_ref ref = protocol::entity_ref::from_vehicle( vehicle_uid );
    if( !ref.is_valid() ) {
        return;
    }
    log.entity_changed( ref );
    log.tile_changed( pos );

    DomainEvent ev;
    ev.turn = turn;
    ev.kind = DomainEventKind::entity_changed;
    ev.actor = ref;
    ev.from_pos = pos;
    ev.to_pos = pos;
    ev.tag = std::move( tag );
    log.emit( std::move( ev ) );
}

void record_vehicle_removed( WorldMutationLog &log, const std::uint64_t vehicle_uid,
                             const protocol::world_coord pos, const std::int64_t turn )
{
    const protocol::entity_ref ref = protocol::entity_ref::from_vehicle( vehicle_uid );
    if( !ref.is_valid() ) {
        return;
    }
    log.entity_changed( ref );
    log.tile_changed( pos );

    DomainEvent ev;
    ev.turn = turn;
    ev.kind = DomainEventKind::entity_removed;
    ev.actor = ref;
    ev.from_pos = pos;
    ev.tag = "vehicle_removed";
    log.emit( std::move( ev ) );
}

std::vector<std::uint64_t> collect_dirty_vehicle_uids( const WorldMutationLog &log )
{
    std::vector<std::uint64_t> result;
    std::unordered_set<std::uint64_t> seen;
    for( const protocol::entity_ref &ref : log.dirty_entities() ) {
        const std::optional<std::uint64_t> uid = ref.as_vehicle_uid();
        if( uid.has_value() && seen.insert( *uid ).second ) {
            result.push_back( *uid );
        }
    }
    return result;
}

} // namespace ccb::sim::vehicles
