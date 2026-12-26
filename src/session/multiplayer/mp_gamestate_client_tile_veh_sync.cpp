#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/messages.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/city.h"
#include "domains/crafting/construction.h"
#include "domains/character/effect.h"
#include "domains/map/field.h"
#include "domains/items/item_load_context.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/trap.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/systems/type_id.h"
#include "protocol/handles.h"
#include "sim/session/session_domain_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static const vproto_id vehicle_prototype_none( "none" );

template<typename Point>
ccb::protocol::world_coord to_wc( const Point &p ) noexcept
{
    return ccb::protocol::world_coord{ p.x(), p.y(), p.z() };
}

static void mp_apply_partial_con_obj( map &m, const tripoint_bub_ms &bub, const JsonObject &po,
                                      const ccb::sim::session::ISessionDomainOps *ops )
{
    po.allow_omitted_members();
    if( po.world() == nullptr ) {
        po.bind_world( m.world() );
    }
    const std::string con_id = po.get_string( "con", "" );
    const construction_str_id con_sid( con_id );
    if( !con_sid.is_valid() || ops == nullptr ) {
        return;
    }
    const int counter = std::clamp( po.get_int( "counter", 0 ), 0, 10000000 );
    int64_t uid = 0;
    po.read( "uid", uid );
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( m.world() ) );
    std::vector<item> components;
    if( po.has_array( "components" ) ) {
        for( const JsonValue &iv : po.get_array( "components" ) ) {
            try {
                item comp;
                JsonObject io = iv.get_object();
                io.allow_omitted_members();
                comp.deserialize( io, item_load_context::current_state );
                if( !comp.typeId().is_empty() && comp.typeId().is_valid() ) {
                    components.push_back( std::move( comp ) );
                }
            } catch( const JsonError & ) {}
        }
    }
    ops->apply_partial_con_sync( m, to_wc( bub ), con_id, uid, counter, std::move( components ) );
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

namespace
{

void apply_tile_items( map &m, const tripoint_abs_ms &abs, const tripoint_bub_ms &bub,
                       const JsonObject &to,
                       const ccb::sim::session::ISessionDomainOps *ops )
{
    if( !to.has_array( "items" ) ) {
        return;
    }
    // Log any items that currently exist locally but are about to be
    // cleared — these are client-only drops that the server doesn't know
    // about and will erase.
    map_stack existing = m.i_at( bub );
    if( !existing.empty() ) {
        std::string had;
        for( const item &it : existing ) {
            had += it.typeId().str() + ' ';
        }
        mp_log( "[cdda-mp] apply_tile_changes: clearing local items @ " +
                std::to_string( abs.x() ) + "," +
                std::to_string( abs.y() ) + "," +
                std::to_string( abs.z() ) + " had=[" + had + "]" );
    }
    m.i_clear( bub );
    std::string applied;
    for( const JsonValue &iv : to.get_array( "items" ) ) {
        try {
            item new_item;
            JsonObject io = iv.get_object();
            io.allow_omitted_members();
            new_item.deserialize( io );
            if( !new_item.typeId().is_empty() && new_item.typeId().is_valid() ) {
                applied += new_item.typeId().str() + ' ';
                // Restore the server's item state without running placement effects on the replica.
                if( ops != nullptr ) {
                    ops->add_item_unprocessed( m, to_wc( bub ), std::move( new_item ), true );
                }
            }
        } catch( const JsonError & ) {}
    }
    if( !applied.empty() ) {
        mp_log( "[cdda-mp] apply_tile_changes: set items @ " +
                std::to_string( abs.x() ) + "," +
                std::to_string( abs.y() ) + "," +
                std::to_string( abs.z() ) + " items=[" + applied + "]" );
    }
}

void apply_tile_fields( map &m, const tripoint_bub_ms &bub, const JsonObject &to )
{
    if( !to.has_array( "fields" ) ) {
        return;
    }
    // Clear all existing fields on this tile, then apply the server's set.
    field &fld = m.field_at( bub );
    std::vector<field_type_id> to_remove;
    for( const auto &[ftype, fentry] : fld ) {
        to_remove.push_back( ftype );
    }
    for( const field_type_id &ftype : to_remove ) {
        m.delete_field( bub, ftype );
    }
    for( const JsonValue &fv : to.get_array( "fields" ) ) {
        JsonObject fo = fv.get_object();
        fo.allow_omitted_members();
        const std::string type_str = fo.get_string( "t", "" );
        if( type_str.empty() ) {
            continue;
        }
        const field_type_id ftid( type_str );
        if( ftid.is_valid() ) {
            m.add_field( bub, ftid, fo.get_int( "i", 1 ) );
        }
    }
}

void apply_tile_trap_and_extras( map &m, const tripoint_bub_ms &bub, const JsonObject &to,
                                 bool &any_new_trap,
                                 const ccb::sim::session::ISessionDomainOps *ops )
{
    if( to.has_string( "trap" ) ) {
        const std::string trap_str = to.get_string( "trap" );
        // Skip if the terrain has a built-in trap (e.g. downspout funnel on
        // t_gutter_downspout); trap_set refuses any trap on such tiles and
        // debugmsgs.  Peer derives the trap from the terrain.
        const trap_id &builtin = m.ter( bub )->trap;
        if( builtin != tr_null ) {
            // no-op
        } else if( trap_str.empty() || trap_str == "tr_null" ) {
            m.trap_set( bub, tr_null );
        } else {
            const trap_str_id tsid( trap_str );
            if( tsid.is_valid() ) {
                m.trap_set( bub, tsid.id() );
                any_new_trap = true;
            }
        }
    }

    if( to.has_string( "graffiti" ) ) {
        const std::string gtext = to.get_string( "graffiti" );
        if( gtext.empty() ) {
            m.delete_graffiti( bub );
        } else {
            m.set_graffiti( bub, gtext );
        }
    }

    // Partial construction (the host's in-progress build site).  An object
    // creates/updates it; partial_con_remove clears it (build finished or
    // cancelled). Clients never upload these replicated sites.
    if( to.has_object( "partial_con" ) ) {
        mp_apply_partial_con_obj( m, bub, to.get_object( "partial_con" ), ops );
    } else if( to.get_bool( "partial_con_remove", false ) ) {
        if( ops != nullptr ) {
            ops->remove_partial_con( m, to_wc( bub ) );
        }
    }
}

void clear_vehicle_render_cache( map &m, vehicle *veh,
                                 const ccb::sim::session::ISessionDomainOps *ops )
{
    if( ops == nullptr ) {
        return;
    }
    for( const vpart_reference &vpr : veh->get_all_parts_with_fakes() ) {
        if( !vpr.part().removed ) {
            ops->clear_vehicle_point_from_cache( m, veh,
                                                 to_wc( veh->bub_part_pos( m, vpr.part() ) ) );
        }
    }
}

void sync_vehicle_pose_and_motion( map &m, vehicle *found, const tripoint_abs_ms &new_abs,
                                   int face_deg, int turn_dir_deg, int vel, int cruise,
                                   const std::string &vname, bool first_encounter,
                                   const ccb::sim::session::ISessionDomainOps *ops )
{
    // Compute target facing.
    const units::angle face_angle = units::from_degrees( face_deg );
    const bool face_changed = ( found->face.dir() != face_angle );

    // Always prime precalc[1] before any displacement.
    // displace_vehicle → advance_precalc_mounts copies precalc[1] → precalc[0]
    // then calls add_vehicle_to_cache.  Without this, a pure translation (no face
    // change) would copy stale precalc[1] into the cache — wrong part positions.
    found->pivot_rotation[1] = face_angle;
    if( ops != nullptr ) {
        ops->precalc_mounts( *found, 1, face_deg, &m );
    }

    // Move vehicle to server-authoritative position if it has changed AND the
    // target is inside the client's loaded map.  Driving out of the bubble is
    // handled naturally when the submaps unload; we don't force the vehicle to
    // follow into territory the client hasn't loaded.
    bool did_displace = false;
    if( found->pos_abs() != new_abs && m.inbounds( new_abs ) ) {
        const tripoint_bub_ms cur_bub = found->pos_bub( m );
        const tripoint_bub_ms new_bub = m.get_bub( new_abs );
        const tripoint_rel_ms dp      = new_bub - cur_bub;
        if( dp != tripoint_rel_ms::zero && ops != nullptr ) {
            ops->displace_vehicle( m, *found, to_wc( dp ) );
            did_displace = true;
            // advance_precalc_mounts inside displace_vehicle already:
            //   - cleared the rendering cache at old positions
            //   - copied precalc[1] (new facing) → precalc[0]
            //   - set pivot_rotation[0] = pivot_rotation[1] = face_angle
            // add_vehicle_to_cache was called inside displace_vehicle with the
            // correct new-facing part positions.
        }
    }

    // Finalise facing state.  face.init() and move.init() must still be updated
    // even when displace_vehicle already set pivot_rotation[0].
    // turn_dir synced unconditionally: it updates immediately after pldrive on the
    // server (before vehmove), so the client sees the new intended heading right away.
    found->turn_dir = units::from_degrees( turn_dir_deg );

    if( face_changed ) {
        found->face.init( face_angle );
        found->move.init( face_angle );
        found->pivot_rotation[0] = face_angle;

        if( !did_displace ) {
            // No displacement occurred: advance_precalc_mounts was NOT called,
            // so precalc[0] and the rendering cache still reflect the old facing.
            // Clear the stale cache entries, recompute precalc[0], then re-add.
            clear_vehicle_render_cache( m, found, ops );
            if( ops != nullptr ) {
                ops->precalc_mounts( *found, 0, face_deg, &m );
                ops->add_vehicle_to_cache( m, found );
            }
        }
        // did_displace case: cache and precalc[0] are already correct (set by
        // advance_precalc_mounts from the pre-set precalc[1]).
    }

    // First encounter: vehicle may have uninitialized precalc (debug spawn, save
    // load without a physics tick, etc.).  Force a full rebuild so the render
    // cache reflects correct part positions from the start.
    if( first_encounter && !did_displace && !face_changed ) {
        clear_vehicle_render_cache( m, found, ops );
        if( ops != nullptr ) {
            ops->precalc_mounts( *found, 0,
                                 static_cast<int>( std::lround( units::to_degrees( found->face.dir() ) ) ),
                                 nullptr );
            ops->add_vehicle_to_cache( m, found );
        }
    }

    // Update velocity and cruise target (server is authoritative for physics).
    found->velocity = vel;
    found->cruise_velocity = cruise;

    // Sync vehicle name — server is authoritative; overrides any local rename.
    if( !vname.empty() && found->name != vname ) {
        found->name = vname;
    }
}

void sync_vehicle_transmission( vehicle *found, const JsonObject &vo )
{
    found->transmission_gear = std::clamp( vo.get_int( "gear", found->transmission_gear ), 0, 18 );
    if( vo.has_bool( "manual_shift" ) ) {
        found->set_transmission_manual_mode( vo.get_bool( "manual_shift" ) );
    }
    found->engine_load = std::clamp(
                             vo.get_float( "engine_load", static_cast<double>( found->engine_load ) ),
                             0.0, 1.0 );
    if( vo.has_bool( "is_locked" ) ) {
        found->is_locked = vo.get_bool( "is_locked", found->is_locked );
    }
    if( vo.has_bool( "has_elock" ) ) {
        found->has_electronic_lock = vo.get_bool( "has_elock", found->has_electronic_lock );
    }
    if( vo.has_int( "last_shift" ) ) {
        found->last_transmission_shift = time_point::from_turn( vo.get_int( "last_shift" ) );
    }
}

void sync_vehicle_parts( map &m, vehicle *found, const JsonObject &vo,
                         const ccb::sim::session::ISessionDomainOps *ops )
{
    if( !vo.has_array( "parts" ) ) {
        return;
    }
    std::vector<vpart_reference> parts;
    for( const vpart_reference &vpr : found->get_all_parts() ) {
        parts.push_back( vpr );
    }

    bool parts_changed = false;
    for( const JsonValue &pv : vo.get_array( "parts" ) ) {
        JsonObject po = const_cast<JsonValue &>( pv ).get_object();
        po.allow_omitted_members();
        const int idx = po.get_int( "i", -1 );
        if( idx < 0 || idx >= static_cast<int>( parts.size() ) ) {
            continue;
        }
        const vpart_reference &part = parts[idx];
        vehicle_part &vp = part.part();
        const bool new_open    = po.get_bool( "open",    vp.open );
        const bool new_enabled = po.get_bool( "enabled", vp.enabled );
        const bool new_locked  = po.get_bool( "locked",  vp.locked );
        if( vp.open != new_open || vp.enabled != new_enabled || vp.locked != new_locked ) {
            vp.open    = new_open;
            vp.enabled = new_enabled;
            vp.locked  = new_locked;
            parts_changed = true;
        }
        // HP: server is authoritative; apply if it differs from local value.
        const int new_hp = po.get_int( "hp", -1 );
        if( new_hp >= 0 && new_hp != vp.hp() ) {
            found->set_hp( vp, new_hp, true );
            parts_changed = true;
        }
        // Fuel: sync amount for tanks and fuel stores.
        std::string fuel_type_str;
        if( po.read( "fuel_type", fuel_type_str ) && !fuel_type_str.empty() ) {
            const itype_id ftype( fuel_type_str );
            const int fuel_amt = po.get_int( "fuel_amt", 0 );
            if( vp.is_tank() && po.has_member( "liquid_uid" ) ) {
                const int64_t liquid_uid = po.get_int64( "liquid_uid" );
                const item &base = vp.get_base();
                if( fuel_amt > 0 && !base.empty() && ops != nullptr &&
                    ops->legacy_front( base ).typeId() == ftype &&
                    ops->legacy_front( base ).uid().get_value() == liquid_uid &&
                    vp.ammo_remaining() != fuel_amt ) {
                    item_location tank = found->part_base( part.part_index() );
                    ops->legacy_front( *tank ).charges = fuel_amt;
                    tank.on_contents_changed();
                    ops->invalidate_vehicle_mass( *found );
                }
            } else if( ftype.is_valid() && vp.ammo_remaining() != fuel_amt ) {
                vp.ammo_set( ftype, fuel_amt, calendar::now( m.world() ) );
            }
        }
    }
    // Rebuild the render cache so part sprite changes are visible immediately.
    if( parts_changed ) {
        clear_vehicle_render_cache( m, found, ops );
        if( ops != nullptr ) {
            ops->precalc_mounts( *found, 0,
                                 static_cast<int>( std::lround( units::to_degrees( found->face.dir() ) ) ),
                                 nullptr );
            ops->add_vehicle_to_cache( m, found );
        }
    }
}

vehicle_part *find_target_cargo_part( map &m, vehicle &found, int64_t part_uid, int part_idx,
                                      const tripoint_abs_ms &position )
{
    vehicle_part *target_part = nullptr;
    for( const vpart_reference &vpr : found.get_any_parts( VPFLAG_CARGO ) ) {
        if( part_uid > 0 && vpr.part().get_base().uid().get_value() == part_uid ) {
            target_part = &vpr.part();
            if( part_idx < 0 || static_cast<int>( vpr.part_index() ) == part_idx ) {
                return target_part;
            }
            continue;
        }
        if( part_uid <= 0 && part_idx >= 0 && static_cast<int>( vpr.part_index() ) == part_idx ) {
            return &vpr.part();
        }
        if( part_uid <= 0 && part_idx < 0 && m.get_abs( vpr.pos_bub( m ) ) == position ) {
            return &vpr.part();
        }
    }
    return target_part;
}

void sync_vehicle_cargo( map &m, vehicle *found, const JsonObject &vo )
{
    if( !vo.has_array( "cargo" ) || found == nullptr ) {
        return;
    }
    for( const JsonValue &entry : vo.get_array( "cargo" ) ) {
        const JsonObject cargo = entry.get_object();
        cargo.allow_omitted_members();
        const tripoint_abs_ms position{ cargo.get_int( "x" ), cargo.get_int( "y" ), cargo.get_int( "z" ) };
        if( !m.inbounds( position ) ) {
            continue;
        }
        const int64_t part_uid = cargo.has_member( "part" ) ? cargo.get_int64( "part" ) : 0;
        const int part_idx = cargo.has_member( "part_idx" ) ? cargo.get_int( "part_idx" ) : -1;
        vehicle_part *target_part = find_target_cargo_part( m, *found, part_uid, part_idx, position );
        if( target_part == nullptr ) {
            continue;
        }
        std::vector<item> contents;
        for( const JsonValue &value : cargo.get_array( "items" ) ) {
            item restored;
            const JsonObject data = value.get_object();
            data.allow_omitted_members();
            restored.deserialize( data );
            if( !restored.is_null() && restored.typeId().is_valid() ) {
                contents.emplace_back( std::move( restored ) );
            }
        }
        found->restore_cargo( m, *target_part, std::move( contents ) );
    }
}

} // namespace

void apply_tile_changes( ccb::sim::WorldRuntime &rt, JsonObject &jo )
{
    if( !jo.has_array( "tile_changes" ) ) {
        return;
    }
    jo.bind_world( &rt );
    map &m = rt.current_map();
    const auto *ops = rt.session_domain_ops();
    bool any_new_trap = false;

    // Diagnostic: is the host's terrain reaching us, and does it differ from
    // our own world-gen terrain?  ter_seen = tiles carrying a "ter"; ter_diff =
    // tiles where the host's terrain differs from what we already had locally
    // (i.e. our scratch-world map disagreeing with the host's).
    int ter_seen = 0;
    int ter_diff = 0;
    int ter_logged = 0;

    for( const JsonValue &entry : jo.get_array( "tile_changes" ) ) {
        JsonObject to = entry.get_object();
        to.allow_omitted_members();

        const tripoint_abs_ms abs{
            to.get_int( "x" ), to.get_int( "y" ), to.get_int( "z" )
        };
        if( !m.inbounds( abs ) ) {
            continue;
        }
        const tripoint_bub_ms bub = m.get_bub( abs );

        std::string ter_str;
        std::string furn_str;
        to.read( "ter", ter_str );
        to.read( "furn", furn_str );

        if( !ter_str.empty() ) {
            ter_seen++;
            const std::string local_ter = m.ter( bub ).id().str();
            if( local_ter != ter_str ) {
                ter_diff++;
                if( ter_logged < 8 ) {
                    ter_logged++;
                    mp_log( "[cdda-mp] apply_tile_changes: TER @ " +
                            std::to_string( abs.x() ) + "," + std::to_string( abs.y() ) +
                            " local=" + local_ter + " -> host=" + ter_str );
                }
            }
            m.ter_set( bub, ter_id( ter_str ) );
        }
        if( !furn_str.empty() ) {
            // furn_reset=true — see comment on the other MP furn_set call.
            m.furn_set( bub, furn_id( furn_str ), /* furn_reset */ true );
        }

        apply_tile_items( m, abs, bub, to, ops );
        apply_tile_fields( m, bub, to );
        apply_tile_trap_and_extras( m, bub, to, any_new_trap, ops );
    }

    if( ter_seen > 0 ) {
        mp_log( "[cdda-mp] apply_tile_changes: batch ter_seen=" + std::to_string( ter_seen ) +
                " ter_diff=" + std::to_string( ter_diff ) +
                "  (ter_diff>0 => host terrain differs from our local world-gen)" );
    }

    // Run detection so newly synced traps show the warning tile immediately,
    // mirroring the search_surroundings() call that SP makes after every move.
    if( any_new_trap && ops != nullptr ) {
        ops->search_surroundings( rt.u() );
    }
}

// Client: apply vehicle position, facing, and velocity from the server state packet.
// Scope: stationary and moving vehicles visible to the host.  Driving, boarding,
// and reality-bubble edge transitions are excluded until those features are designed.
void apply_vehicle_sync( ccb::sim::WorldRuntime &rt, JsonObject &jo )
{
    if( !jo.has_array( "vehicles" ) ) {
        return;
    }
    jo.bind_world( &rt );
    map &m = rt.current_map();
    const auto *ops = rt.session_domain_ops();

    auto &known = rt.multiplayer_session()->replication.client.vehicle_uids;
    std::unordered_map<int64_t, vehicle *> vehicles;
    for( const wrapped_vehicle &local : m.get_vehicles() ) {
        if( local.v ) {
            vehicles.emplace( local.v->uid().get_value(), local.v );
        }
    }
    const auto lookup = [&]( int64_t uid ) -> vehicle * {
        const auto found = vehicles.find( uid );
        return found == vehicles.end() ? nullptr : found->second;
    };
    if( jo.has_array( "removed_vehicles" ) ) {
        for( const JsonValue &removed : jo.get_array( "removed_vehicles" ) ) {
            const auto entry = known.find( static_cast<uint32_t>( removed.get_int() ) );
            if( entry != known.end() ) {
                if( vehicle *old = lookup( entry->second ) ) {
                    vehicles.erase( entry->second );
                    m.destroy_vehicle( old );
                }
                known.erase( entry );
            }
        }
    }
    const JsonArray incoming = jo.get_array( "vehicles" );
    std::unordered_set<int64_t> host_uids;
    for( const JsonValue &entry : incoming ) {
        const JsonObject description = entry.get_object();
        description.allow_omitted_members();
        const int64_t uid = description.has_member( "uid" ) ? description.get_int64( "uid" ) : 0;
        if( uid > 0 ) {
            host_uids.insert( uid );
        }
    }

    for( const JsonValue &entry : incoming ) {
        JsonObject vo = entry.get_object();
        vo.allow_omitted_members();
        const uint32_t nid = static_cast<uint32_t>( vo.get_int( "nid", 0 ) );
        const tripoint_abs_ms new_abs{ vo.get_int( "x" ), vo.get_int( "y" ), vo.get_int( "z" ) };
        const int face_deg = vo.get_int( "face", 0 );
        const int turn_dir_deg = vo.get_int( "turn_dir", face_deg );
        const int vel = vo.get_int( "vel", 0 );
        const int cruise = vo.get_int( "cruise", vel );
        const std::string vname = vo.get_string( "name", "" );
        const auto prior = known.find( nid );
        const bool first_encounter = prior == known.end();
        const int64_t uid = vo.has_member( "uid" ) ? vo.get_int64( "uid" ) :
                            ( first_encounter ? 0 : prior->second );

        if( vo.has_object( "snapshot" ) && m.inbounds( new_abs ) ) {
            JsonObject snapshot = vo.get_object( "snapshot" );
            snapshot.bind_world( &rt );
            snapshot.allow_omitted_members();
            auto replica = std::make_unique<vehicle>( vehicle_prototype_none );
            replica->deserialize( snapshot );
            const int64_t identity = replica->uid().get_value();
            if( identity <= 0 || ( uid > 0 && uid != identity ) ) {
                continue;
            }
            vehicle *previous = lookup( identity );
            if( !previous ) {
                const auto at_origin = m.veh_at( m.get_bub( new_abs ) );
                if( at_origin && at_origin->vehicle().pos_abs() == new_abs &&
                    !host_uids.count( at_origin->vehicle().uid().get_value() ) ) {
                    previous = &at_origin->vehicle();
                }
            }
            const int64_t previous_uid = previous ? previous->uid().get_value() : 0;
            if( vehicle *restored = ops != nullptr
                                    ? ops->restore_vehicle_snapshot( m, std::move( replica ),
                                            to_wc( new_abs ), previous )
                                    : nullptr ) {
                vehicles.erase( previous_uid );
                vehicles[identity] = restored;
                known[nid] = identity;
                host_uids.insert( identity );
            }
            continue;
        }

        vehicle *found = lookup( uid );
        if( !found ) {
            continue;
        }
        known[nid] = uid;

        sync_vehicle_pose_and_motion( m, found, new_abs, face_deg, turn_dir_deg, vel, cruise, vname,
                                      first_encounter, ops );
        sync_vehicle_transmission( found, vo );
        sync_vehicle_parts( m, found, vo, ops );
        sync_vehicle_cargo( m, found, vo );
    }

    // Full lists contain every authoritative vehicle in the same loaded region.
    // Preserve the avatar's current vehicle until boarding state is reconciled.
    if( host_uids.size() == incoming.size() ) {
        const auto avatar_part = m.veh_at( rt.u().pos_bub() );
        const vehicle *avatar_vehicle = avatar_part ? &avatar_part->vehicle() : nullptr;
        for( const wrapped_vehicle &local : m.get_vehicles() ) {
            if( local.v && local.v != avatar_vehicle && !host_uids.count( local.v->uid().get_value() ) ) {
                m.destroy_vehicle( local.v );
            }
        }
    }
}
} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
