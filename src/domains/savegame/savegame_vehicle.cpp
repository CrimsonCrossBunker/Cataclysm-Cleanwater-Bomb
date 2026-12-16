#include "domains/savegame/savegame_internal.h"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/npc/faction.h"
#include "domains/items/inventory.h"
#include "domains/items/itype.h"
#include "domains/npc/npc.h"
#include "domains/map/point.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/game/world_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/world/world_runtime.h"

////////////////////////////////////////////////////////////////////////////////////////////////////
///// vehicle.h

/*
 * vehicle_part
 */
void vehicle_part::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    vpart_id pid;
    data.read( "id", pid );
    data.read( "variant", variant );

    const vpart_migration *migration = vpart_migration::find_migration( pid );
    if( migration != nullptr ) {
        const std::string &new_variant = migration->variant
                                         ? migration->variant.value()
                                         : migration->part_id_new->variant_default;
        DebugLog( D_WARNING, D_MAIN ) << "vehicle_part::deserialize migrating " <<
                                      "vpid '" << pid.str() << "' to '" << migration->part_id_new.str() << "' "
                                      "variant '" << variant << "' to '" << new_variant << "'";
        pid = migration->part_id_new;
        variant = new_variant;
    }

    if( !pid.is_valid() ) {
        data.throw_error_at( "id", string_format( "bad vehicle part '%s'", pid.str() ) );
    }
    info_ = &pid.obj();

    if( migration != nullptr ) { // migration overrides the base item
        data.get_member( "base" ); // mark member as visited
        base = item( migration->part_id_new->base_item, calendar::turn_zero );
    } else {
        data.read( "base", base );
    }

    if( info().variants.count( variant ) <= 0 ) {
        variant = info().variant_default;
    }

    data.read( "mount_dx", mount.x() );
    data.read( "mount_dy", mount.y() );
    data.read( "mount_level", mount_level );
    if( mount_level < 0 || mount_level > 10 ) {
        data.throw_error_at( "mount_level", "vehicle deck out of range" );
    }
    precalc[0].z() = mount_level;
    precalc[1].z() = mount_level;
    data.read( "open", open );
    int direction_int;
    data.read( "direction", direction_int );
    direction = units::from_degrees( direction_int );
    data.read( "blood", blood );
    data.read( "enabled", enabled );
    power_disabled = data.get_bool( "power_disabled", false );
    data.read( "flags", flags );
    data.read( "passenger_id", passenger_id );
    if( data.has_int( "z_offset" ) ) {
        int z_offset = data.get_int( "z_offset" );
        if( std::abs( z_offset ) > 10 ) {
            data.throw_error_at( "z_offset", "z_offset out of range" );
        }
        precalc[0].z() = z_offset;
        precalc[1].z() = z_offset;
    }

    JsonArray ja_carried = data.get_array( "carried_stack" );
    // count down from size - 1, then stop after unsigned long 0 - 1 becomes MAX_INT
    for( size_t index = ja_carried.size() - 1; index < ja_carried.size(); index-- ) {
        vehicle_part::carried_part_data it;
        ja_carried.read( index, it );
        carried_stack.push( it );
    }

    data.read( "crew_id", crew_id );
    data.read( "items", items );
    data.read( "tools", tools );
    data.read( "salvageable", salvageable );
    ccb::internal::savegame_split::split_loaded_stackable_container_contents( tools );
    ccb::internal::savegame_split::split_loaded_stackable_container_contents( salvageable );
    data.read( "target_first_x", target.first.x() );
    data.read( "target_first_y", target.first.y() );
    data.read( "target_first_z", target.first.z() );
    data.read( "target_second_x", target.second.x() );
    data.read( "target_second_y", target.second.y() );
    data.read( "target_second_z", target.second.z() );
    data.read( "ammo_pref", ammo_pref );
    data.read( "locked", locked );
    data.read( "last_disconnected", last_disconnected );
    data.read( "last_charged", last_charged );
    data.read( "hidden", hidden );

    if( migration != nullptr ) {
        for( const itype_id &it : migration->add_veh_tools ) {
            tools.emplace_back( it, calendar::turn_zero );
        }
    }
}

namespace
{
namespace ops
{

void serialize( const vehicle_part &part, const ccb::sim::WorldRuntime *world, JsonOut &json )
{
    const npc *passenger = world != nullptr && world->creatures() != nullptr &&
                           part.passenger_id.is_valid() && part.has_flag( vp_flag::passenger_flag )
                           ? world->creatures()->critter_by_id<npc>( part.passenger_id ) : nullptr;
    // Co-op guests are restored by the player store, independently of vehicles.
    const auto *proxy_tag = passenger != nullptr ? passenger->maybe_get_value( "mp_proxy" ) : nullptr;
    const bool guest_seat = proxy_tag != nullptr && proxy_tag->is_str() && proxy_tag->str() == "1";
    json.start_object();
    json.member( "id", part.info_->id.str() );
    if( !part.variant.empty() ) {
        json.member( "variant", part.variant );
    }
    json.member( "base", part.base );
    json.member( "mount_dx", part.mount.x() );
    json.member( "mount_dy", part.mount.y() );
    if( part.mount_level != 0 ) {
        json.member( "mount_level", part.mount_level );
    }
    json.member( "open", part.open );
    json.member( "direction", std::lround( to_degrees( part.direction ) ) );
    json.member( "blood", part.blood );
    json.member( "enabled", part.enabled );
    json.member( "power_disabled", part.power_disabled );
    json.member( "flags", guest_seat ? part.flags & ~static_cast<uint32_t>( vp_flag::passenger_flag )
                 : part.flags );
    if( !part.carried_stack.empty() ) {
        std::stack<vehicle_part::carried_part_data> carried_copy = part.carried_stack;
        json.member( "carried_stack" );
        json.start_array();
        while( !carried_copy.empty() ) {
            json.write( carried_copy.top() );
            carried_copy.pop();
        }
        json.end_array();
    }
    json.member( "passenger_id", guest_seat ? character_id() : part.passenger_id );
    json.member( "crew_id", part.crew_id );
    if( part.precalc[0].z() ) {
        json.member( "z_offset", part.precalc[0].z() );
    }
    json.member( "items", part.items );
    json.member( "tools", part.tools );
    json.member( "salvageable", part.salvageable );
    if( part.target.first != tripoint_abs_ms::invalid ) {
        json.member( "target_first_x", part.target.first.x() );
        json.member( "target_first_y", part.target.first.y() );
        json.member( "target_first_z", part.target.first.z() );
    }
    if( part.target.second != tripoint_abs_ms::invalid ) {
        json.member( "target_second_x", part.target.second.x() );
        json.member( "target_second_y", part.target.second.y() );
        json.member( "target_second_z", part.target.second.z() );
    }
    json.member( "ammo_pref", part.ammo_pref );
    json.member( "locked", part.locked );
    json.member( "last_disconnected", part.last_disconnected );
    json.member( "last_charged", part.last_charged );
    json.member( "hidden", part.hidden );
    json.end_object();
}

} // namespace ops
} // namespace

void vehicle_part::serialize( JsonOut &json ) const
{
    ops::serialize( *this, nullptr, json );
}

void vehicle_part::carried_part_data::deserialize( const JsonObject &data )
{
    data.read( "veh_name", veh_name );
    face_dir = units::from_degrees( data.get_int( "face_dir" ) );
    data.read( "mount_x", mount.x() );
    data.read( "mount_y", mount.y() );
    data.read( "mount_z", mount.z() );
}

void vehicle_part::carried_part_data::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "veh_name", veh_name );
    json.member( "face_dir", std::lround( to_degrees( face_dir ) ) );
    json.member( "mount_x", mount.x() );
    json.member( "mount_y", mount.y() );
    json.member( "mount_z", mount.z() );
    json.end_object();
}

/*
 * label
 */
void label::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "x", x() );
    data.read( "y", y() );
    data.read( "text", text );
    data.read( "z", mount_level );
}

void label::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "x", x() );
    json.member( "y", y() );
    json.member( "text", text );
    if( mount_level != 0 ) {
        json.member( "z", mount_level );
    }
    json.end_object();
}

void smart_controller_config::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    data.read( "bat_lo", battery_lo );
    data.read( "bat_hi", battery_hi );
}

void smart_controller_config::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "bat_lo", battery_lo );
    json.member( "bat_hi", battery_hi );
    json.end_object();
}

namespace
{

void deserialize_motion_and_locks( vehicle &veh, const JsonObject &data )
{
    data.read( "velocity", veh.velocity );
    data.read( "avg_velocity", veh.avg_velocity );
    data.read( "falling", veh.is_falling );
    if( !data.read( "in_deep_water", veh.in_deep_water ) ) {
        // fallback; remove after 0.I
        data.read( "floating", veh.in_deep_water );
    }
    data.read( "in_water", veh.in_water );
    data.read( "flying", veh.is_flying );
    veh.flight_altitude_m.reset();
    if( veh.is_flying && data.has_member( "flight_altitude_m" ) ) {
        const double height = data.get_float( "flight_altitude_m" );
        if( height >= -500.0 && height <= 15000.0 ) {
            veh.flight_altitude_m = height;
        }
    }
    data.read( "cruise_velocity", veh.cruise_velocity );
    veh.transmission_gear = std::clamp( data.get_int( "transmission_gear", 1 ), 0, 18 );
    veh.engine_load = std::clamp( static_cast<double>( data.get_float( "engine_load", 0.0 ) ), 0.0,
                                  1.0 );
    data.read( "last_transmission_shift", veh.last_transmission_shift );
    data.read( "vertical_velocity", veh.vertical_velocity );
    data.read( "engine_on", veh.engine_on );
    data.read( "tracking_on", veh.tracking_on );
    data.read( "skidding", veh.skidding );
    data.read( "of_turn_carry", veh.of_turn_carry );
    data.read( "is_locked", veh.is_locked );
    data.read( "lock_key_id", veh.lock_key_id );
    data.read( "has_electronic_lock", veh.has_electronic_lock );
    data.read( "key_spawn_pending", veh.key_spawn_pending );
    data.read( "is_alarm_on", veh.is_alarm_on );
    data.read( "camera_on", veh.camera_on );
    data.read( "autopilot_on", veh.autopilot_on );
    data.read( "precollision_on", veh.precollision_on );
    data.read( "last_update_turn", veh.last_update );
}

void deserialize_autopilot_and_tags( vehicle &veh, const JsonObject &data )
{
    data.read( "is_on_ramp", veh.is_on_ramp );
    data.read( "is_autodriving", veh.is_autodriving );
    data.read( "is_following", veh.is_following );
    data.read( "is_patrolling", veh.is_patrolling );
    veh.following_character.reset();
    veh.patrol_faction = your_fac;
    data.read( "following_character", veh.following_character );
    data.read( "patrol_faction", veh.patrol_faction );
    data.read( "autodrive_local_target", veh.autodrive_local_target );
    data.read( "airworthy", veh.flyable );
    data.read( "requested_z_change", veh.requested_z_change );
    data.read( "summon_time_limit", veh.summon_time_limit );
    data.read( "magic", veh.magic );

    veh.smart_controller_cfg = std::nullopt;
    data.read( "smart_controller", veh.smart_controller_cfg );
    data.read( "vehicle_noise", veh.vehicle_noise );
    data.read( "tags", veh.tags );
    if( veh.transmission_part() >= 0 ) {
        veh.tags.insert( "TRANSMISSION_REQUIRED" );
    }
    data.read( "labels", veh.labels );
    data.read( "fuel_remainder", veh.fuel_remainder );
    data.read( "fuel_used_last_turn", veh.fuel_used_last_turn );
    data.read( "effects", veh.effects );
    erase_if( veh.effects, []( const auto & entry ) {
        return entry.second.is_null();
    } );
}

void deserialize_vehicle_navigation_and_zones( vehicle &veh, const JsonObject &data,
        const units::angle fdir_angle )
{
    // Persist the pivot anchor so changes to pivot rules do not shift saved vehicles.
    data.read( "pivot", veh.pivot_anchor[0] );
    veh.pivot_anchor[1] = veh.pivot_anchor[0];
    veh.pivot_rotation[1] = veh.pivot_rotation[0] = fdir_angle;
    deserialize_autopilot_and_tags( veh, data );

    veh.refresh();

    veh.loot_zones.clear();
    for( JsonObject sdata : data.get_array( "zones" ) ) {
        sdata.allow_omitted_members();
        point_rel_ms p;
        zone_data zd;
        sdata.read( "point", p );
        const int mount_level = sdata.get_int( "mount_level", 0 );
        sdata.read( "zone", zd );
        zd.set_vehicle_owner( veh );
        veh.loot_zones.emplace( tripoint_rel_ms( p, mount_level ), zd );
    }
    data.read( "other_tow_point", veh.tow_data.other_towing_point );
}
} // namespace

void vehicle::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    if( world() != nullptr && data.world() == nullptr ) {
        data.bind_world( world() );
    } else if( world() == nullptr && data.world() != nullptr ) {
        bind_world( data.world() );
    }

    int fdir = 0;
    int mdir = 0;

    int64_t loaded_uid = 0;
    if( data.read( "uid", loaded_uid ) ) {
        uid_.deserialize( loaded_uid );
        if( world() != nullptr ) {
            ccb::domains::game::observe_vehicle_uid( *world(), uid_.get_value() );
        }
    }

    data.read( "type", type );
    grid_scale = std::clamp( data.get_int( "grid_scale", 1 ), 1, 8 );
    chassis_ballast_mass = 0_gram;
    data.read( "chassis_ballast_mass", chassis_ballast_mass );
    initial_structure_count = data.get_int( "initial_structure_count", 0 );
    data.read( "posx", pos.x() );
    data.read( "posy", pos.y() );
    data.read( "om_id", om_id );
    data.read( "faceDir", fdir );
    data.read( "moveDir", mdir );
    data.read( "values", values );
    data.read( "chat_topics", chat_topics );
    int turn_dir_int;
    data.read( "turn_dir", turn_dir_int );
    turn_dir = units::from_degrees( turn_dir_int );
    data.read( "last_turn", turn_dir_int );
    last_turn = units::from_degrees( turn_dir_int );
    deserialize_motion_and_locks( *this, data );

    units::angle fdir_angle = units::from_degrees( fdir );
    face.init( fdir_angle );
    move.init( units::from_degrees( mdir ) );
    data.read( "name", name );
    std::string temp_id;
    std::string temp_old_id;
    data.read( "owner", temp_id );
    data.read( "old_owner", temp_old_id );
    owner = faction_id( temp_id );
    old_owner = faction_id( temp_old_id );
    data.read( "theft_time", theft_time );

    deserialize_parts( data.get_array( "parts" ) );
    deserialize_vehicle_navigation_and_zones( *this, data, fdir_angle );
    // Setting of_turn to zero ensures the vehicle won't move until the start of the next turn.
    of_turn = 0;
    recalculate_enchantment_cache();
    if( world() != nullptr ) {
        bind_world( world() );
    }
    ensure_uid();
}

void vehicle::deserialize_parts( const JsonArray &data )
{
    parts.clear();
    parts.reserve( data.size() );
    for( const JsonValue jv : data ) {
        try {
            vehicle_part part;
            jv.read( part, /* throw_on_error = */ true );
            parts.emplace_back( std::move( part ) );
        } catch( const JsonError &err ) {
            debugmsg( err.what() );
        }
    }
}

void vehicle::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "uid", uid_ );
    json.member( "type", type );
    if( grid_scale != 1 ) {
        json.member( "grid_scale", grid_scale );
    }
    if( chassis_ballast_mass > 0_gram ) {
        json.member( "chassis_ballast_mass", chassis_ballast_mass );
        json.member( "initial_structure_count", initial_structure_count );
    }
    json.member( "posx", pos.x() );
    json.member( "posy", pos.y() );
    json.member( "om_id", om_id );
    json.member( "values", values );
    json.member( "chat_topics", chat_topics );
    json.member( "faceDir", std::lround( to_degrees( face.dir() ) ) );
    json.member( "moveDir", std::lround( to_degrees( move.dir() ) ) );
    json.member( "turn_dir", std::lround( to_degrees( turn_dir ) ) );
    json.member( "last_turn", std::lround( to_degrees( last_turn ) ) );
    json.member( "velocity", velocity );
    json.member( "avg_velocity", avg_velocity );
    json.member( "falling", is_falling );
    json.member( "in_water", in_water );
    json.member( "in_deep_water", in_deep_water );
    json.member( "flying", is_flying );
    if( is_flying && flight_altitude_m ) {
        json.member( "flight_altitude_m", *flight_altitude_m );
    }
    json.member( "cruise_velocity", cruise_velocity );
    json.member( "transmission_gear", transmission_gear );
    json.member( "engine_load", engine_load );
    json.member( "last_transmission_shift", last_transmission_shift );
    json.member( "vertical_velocity", vertical_velocity );
    json.member( "engine_on", engine_on );
    json.member( "tracking_on", tracking_on );
    json.member( "skidding", skidding );
    json.member( "of_turn_carry", of_turn_carry );
    json.member( "name", name );
    json.member( "owner", owner );
    json.member( "old_owner", old_owner );
    json.member( "theft_time", theft_time );
    json.member( "parts" );
    json.start_array();
    for( const vehicle_part &part : real_parts() ) {
        ops::serialize( part, world(), json );
    }
    json.end_array();
    json.member( "tags", tags );
    json.member( "fuel_remainder", fuel_remainder );
    json.member( "fuel_used_last_turn", fuel_used_last_turn );
    json.member( "labels", labels );
    json.member( "zones" );
    json.start_array();
    for( auto const &z : loot_zones ) {
        json.start_object();
        json.member( "point", z.first.xy() );
        json.member( "mount_level", z.first.z() );
        json.member( "zone", z.second );
        json.end_object();
    }
    json.end_array();
    tripoint_bub_ms other_tow_temp_point;
    if( is_towed() && world() != nullptr && world()->active_map_context() != nullptr ) {
        vehicle *tower = tow_data.get_towed_by();
        if( tower ) {
            const map &here = world()->current_map();
            other_tow_temp_point = tower->bub_part_pos( here,
                                   ccb::domains::vehicles::kinematics::get_tow_part( *( tower ) ) );
        }
    }
    json.member( "other_tow_point", other_tow_temp_point );

    json.member( "is_locked", is_locked );
    if( lock_key_id != 0 ) {
        json.member( "lock_key_id", lock_key_id );
    }
    if( has_electronic_lock ) {
        json.member( "has_electronic_lock", has_electronic_lock );
    }
    if( key_spawn_pending ) {
        json.member( "key_spawn_pending", key_spawn_pending );
    }
    json.member( "is_alarm_on", is_alarm_on );
    json.member( "camera_on", camera_on );
    json.member( "autopilot_on", autopilot_on );
    json.member( "precollision_on", precollision_on );
    json.member( "last_update_turn", last_update );
    json.member( "pivot", pivot_anchor[0] );
    json.member( "is_on_ramp", is_on_ramp );
    json.member( "is_autodriving", is_autodriving );
    json.member( "is_following", is_following );
    json.member( "is_patrolling", is_patrolling );
    json.member( "following_character", following_character );
    json.member( "patrol_faction", patrol_faction );
    json.member( "autodrive_local_target", autodrive_local_target );
    json.member( "airworthy", flyable );
    json.member( "requested_z_change", requested_z_change );
    json.member( "summon_time_limit", summon_time_limit );
    json.member( "magic", magic );
    json.member( "smart_controller", smart_controller_cfg );
    json.member( "vehicle_noise", vehicle_noise );
    json.member( "effects", effects );

    json.end_object();
}
