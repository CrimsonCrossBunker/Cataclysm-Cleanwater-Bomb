#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <cmath>
#include <cstdint>
#include <iterator>
#include <locale>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/character.h"
#include "domains/character/effect.h"
#include "domains/character/mutation.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/map/tileray.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_runtime.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;

std::string format_json_double( const double value )
{
    std::ostringstream out;
    out.imbue( std::locale::classic() );
    out << value;
    return out.str();
}

std::string build_host_appearance_json( const Character &host )
{
    std::string host_appearance_json = "[";
    bool happ_first = true;
    for( const trait_and_var &tv : ccb::domains::character::get_mutations_variants( host ) ) {
        const mutation_branch &mb = tv.trait.obj();
        std::string first_type;
        if( !mb.types.empty() ) {
            first_type = *mb.types.begin();
        }
        if( !happ_first ) {
            host_appearance_json += ',';
        }
        happ_first = false;
        host_appearance_json += R"({"type":")" + first_type
                                + R"(","id":")" + tv.trait.str() + "\"";
        if( !tv.variant.empty() ) {
            host_appearance_json += R"(,"var":")" + tv.variant + "\"";
        }
        host_appearance_json += '}';
    }
    host_appearance_json += ']';
    return host_appearance_json;
}

std::string build_host_worn_json( remote_player_session &recipient, const Character &host,
                                  const std::string &host_appearance_json,
                                  const std::string &host_wielded_type,
                                  const item_location &host_wielded_loc,
                                  const ccb::sim::session::ISessionDomainOps *ops )
{
    std::vector<const item *> host_worn_items;
    host.inventory_state().worn.inv_dump( host_worn_items );

    std::string host_worn_sig;
    for( const item *it : host_worn_items ) {
        host_worn_sig += it->typeId().str();
        if( ops != nullptr ) {
            const std::string var_id = ops->get_itype_variant_id( *it );
            if( !var_id.empty() ) {
                host_worn_sig += '[' + var_id + ']';
            }
        }
        host_worn_sig += ',';
    }
    host_worn_sig += '|' + host_appearance_json + '|' + host_wielded_type;
    if( host_wielded_loc ) {
        host_worn_sig += ':' + std::to_string( host_wielded_loc->ammo_remaining() );
    }
    host_worn_sig += '|' + std::to_string( host.weight_carried().value() );

    if( host_worn_sig == recipient.replication.host_worn_sig_cache ) {
        return recipient.replication.host_worn_json_cache;
    }
    recipient.replication.host_worn_sig_cache = host_worn_sig;
    std::string host_worn_json = "[";
    bool hwfirst = true;
    for( const item *it : host_worn_items ) {
        if( !hwfirst ) {
            host_worn_json += ',';
        }
        hwfirst = false;
        std::ostringstream woss;
        {
            JsonOut wout( woss );
            it->serialize( wout );
        }
        host_worn_json += woss.str();
    }
    host_worn_json += "]";
    recipient.replication.host_worn_json_cache = host_worn_json;
    mp_log( "[cdda-mp] host_worn changed: [" + host_worn_sig + "]" );
    return host_worn_json;
}

std::string build_host_effects_json( const Character &host )
{
    std::string host_effects_json = "[";
    bool ef_first = true;
    for( const effect &eff : host.get_effects() ) {
        if( !ef_first ) {
            host_effects_json += ',';
        }
        ef_first = false;
        host_effects_json += R"({"id":")" + eff.get_id().str() +
                             R"(","bp":")" + eff.get_bp().id().str() +
                             R"(","intensity":)" + std::to_string( eff.get_intensity() ) +
                             ",\"dur\":" + std::to_string( to_turns<int>( eff.get_duration() ) ) + "}";
    }
    host_effects_json += "]";
    return host_effects_json;
}

std::string serialize_vehicle_parts( remote_player_session &recipient, const vehicle &v,
                                     uint32_t nid,
                                     const ccb::sim::session::ISessionDomainOps *ops )
{
    std::string parts_json = "[";
    bool psfirst = true;
    int pidx = 0;
    std::vector<replicated_vehicle_part_identity> part_identities;
    for( const vpart_reference &vpr : v.get_all_parts() ) {
        const vehicle_part &vp = vpr.part();
        const item &base = vp.get_base();
        const item *contents = vp.is_tank() && !base.empty() && ops != nullptr ?
                               &ops->legacy_front( base ) : nullptr;
        const int64_t liquid_uid = contents ? contents->uid().get_value() : 0;
        part_identities.push_back( { base.uid().get_value(), liquid_uid,
                                     contents &&contents->made_of( phase_id::LIQUID ) } );
        if( !psfirst ) {
            parts_json += ',';
        }
        psfirst = false;
        parts_json += "{\"i\":" + std::to_string( pidx )
                      + ",\"open\":" + ( vp.open ? "true" : "false" )
                      + ",\"enabled\":" + ( vp.enabled ? "true" : "false" )
                      + ",\"locked\":" + ( vp.locked ? "true" : "false" )
                      + ",\"hp\":" + std::to_string( vp.hp() );
        if( vp.is_fuel_store( false ) && !vp.ammo_current().is_null() ) {
            parts_json += R"(,"fuel_type":")" + vp.ammo_current().str()
                          + R"(","fuel_amt":)" + std::to_string( vp.ammo_remaining() );
            if( contents ) {
                parts_json += R"(,"liquid_uid":)" + std::to_string( liquid_uid );
            }
        }
        parts_json += "}";
        ++pidx;
    }
    parts_json += ']';

    auto &previous_parts = recipient.replication.server_veh_parts[nid];
    if( previous_parts != part_identities ) {
        recipient.replication.client_known_veh_nids.erase( nid );
        previous_parts = std::move( part_identities );
    }
    return parts_json;
}

std::string serialize_vehicle_cargo( remote_player_session &recipient, map &vmap, vehicle &v )
{
    std::string cargo_json = "[";
    bool cfirst = true;
    const int64_t veh_uid = v.uid().get_value();
    for( const vpart_reference &vpr : v.get_any_parts( VPFLAG_CARGO ) ) {
        const tripoint_abs_ms vp_abs = vmap.get_abs( vpr.pos_bub( vmap ) );
        const int part_idx = static_cast<int>( vpr.part_index() );
        const int64_t part_uid = vpr.part().get_base().uid().get_value();
        std::string items_sig = std::to_string( part_uid ) + ':';
        std::string items_json = "[";
        bool ifirst = true;
        for( const item &it : v.get_items( vpr.part() ) ) {
            const std::string item_json = serialize( it );
            items_sig += item_json + ',';
            if( !ifirst ) {
                items_json += ',';
            }
            ifirst = false;
            items_json += item_json;
        }
        items_json += "]";
        const mp_veh_cargo_key cargo_key{ veh_uid, part_idx, part_uid };
        auto &baseline = recipient.replication.host_veh_cargo_baseline[cargo_key];
        if( baseline == items_sig ) {
            continue;
        }
        baseline = items_sig;
        if( !cfirst ) {
            cargo_json += ',';
        }
        cfirst = false;
        cargo_json += "{\"x\":" + std::to_string( vp_abs.x() )
                      + ",\"y\":" + std::to_string( vp_abs.y() )
                      + ",\"z\":" + std::to_string( vp_abs.z() )
                      + ",\"part_idx\":" + std::to_string( part_idx )
                      + ",\"part\":" + std::to_string( part_uid )
                      + ",\"items\":" + items_json + "}";
    }
    cargo_json += ']';
    return cargo_json;
}

std::string serialize_single_vehicle_json( const ccb::sim::WorldRuntime &rt,
        remote_player_session &recipient, map &vmap, vehicle &v,
        std::unordered_set<uint32_t> &alive_now )
{
    v.ensure_uid();
    const uint32_t nid = rt.multiplayer_session()->replication.entity_ids.assign( v );
    alive_now.insert( nid );
    recipient.replication.server_veh_nid_uids[nid] = v.uid().get_value();

    const tripoint_abs_ms vabs = v.pos_abs();
    const int face_deg = static_cast<int>( std::lround( to_degrees( v.face.dir() ) ) );
    const int turn_dir_deg = static_cast<int>( std::lround( to_degrees( v.turn_dir ) ) );
    const std::string vname_escaped = json_escape_str( v.name );
    const std::string parts_json = serialize_vehicle_parts(
                                       recipient, v, nid, rt.session_domain_ops() );
    const std::string cargo_json = serialize_vehicle_cargo( recipient, vmap, v );

    std::string snapshot_field;
    if( !recipient.replication.client_known_veh_nids.count( nid ) ) {
        snapshot_field = ",\"snapshot\":" + ::serialize( v );
        recipient.replication.client_known_veh_nids.insert( nid );
        mp_log( "[cdda-mp] HOST-VEH-SNAPSHOT: nid=" + std::to_string( nid )
                + " name=\"" + v.name + "\" bytes="
                + std::to_string( snapshot_field.size() ) );
    }
    return "{\"nid\":" + std::to_string( nid )
           + ",\"uid\":" + std::to_string( v.uid().get_value() )
           + ",\"x\":" + std::to_string( vabs.x() )
           + ",\"y\":" + std::to_string( vabs.y() )
           + ",\"z\":" + std::to_string( vabs.z() )
           + ",\"face\":" + std::to_string( face_deg )
           + ",\"turn_dir\":" + std::to_string( turn_dir_deg )
           + ",\"vel\":" + std::to_string( v.velocity )
           + ",\"cruise\":" + std::to_string( v.cruise_velocity )
           + ",\"gear\":" + std::to_string( v.transmission_gear )
           + ",\"manual_shift\":" + ( v.is_manual_transmission() ? "true" : "false" )
           + ",\"engine_load\":" + format_json_double( v.engine_load )
           + ",\"is_locked\":" + ( v.is_locked ? "true" : "false" )
           + ",\"has_elock\":" + ( v.has_electronic_lock ? "true" : "false" )
           + ",\"last_shift\":" + std::to_string( to_turn<int>( v.last_transmission_shift ) )
           + R"(,"name":")" + vname_escaped
           + R"(","parts":)" + parts_json
           + ",\"cargo\":" + cargo_json
           + snapshot_field + '}';
}

std::string build_removed_vehicles_json( remote_player_session &recipient,
        const std::unordered_set<uint32_t> &alive_now )
{
    std::string removed_vehicles_json = "[";
    bool rfirst = true;
    for( const uint32_t old_nid : recipient.replication.server_veh_live_nids ) {
        if( alive_now.count( old_nid ) ) {
            continue;
        }
        if( !rfirst ) {
            removed_vehicles_json += ',';
        }
        rfirst = false;
        removed_vehicles_json += std::to_string( old_nid );
        recipient.replication.client_known_veh_nids.erase( old_nid );
        recipient.replication.server_veh_parts.erase( old_nid );
        const auto uid_it = recipient.replication.server_veh_nid_uids.find( old_nid );
        if( uid_it != recipient.replication.server_veh_nid_uids.end() ) {
            const int64_t removed_uid = uid_it->second;
            for( auto bit = recipient.replication.host_veh_cargo_baseline.begin();
                 bit != recipient.replication.host_veh_cargo_baseline.end(); ) {
                bit = ( bit->first.veh_uid == removed_uid )
                      ? recipient.replication.host_veh_cargo_baseline.erase( bit )
                      : std::next( bit );
            }
            recipient.replication.server_veh_nid_uids.erase( uid_it );
        }
        mp_log( "[cdda-mp] HOST-VEH-REMOVED: nid=" + std::to_string( old_nid ) );
    }
    removed_vehicles_json += ']';
    return removed_vehicles_json;
}

} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

std::string build_host_fields_json( const ccb::sim::WorldRuntime &rt,
                                    remote_player_session &recipient, const Character &host,
                                    const tripoint_abs_ms &host_pos )
{
    const std::string host_appearance_json = build_host_appearance_json( host );
    std::string host_wielded_type;
    std::string host_wielded_obj_json = "null";
    item_location host_wielded_loc = host.get_wielded_item();
    if( host_wielded_loc ) {
        host_wielded_type = host_wielded_loc->typeId().str();
        std::ostringstream hw_oss;
        {
            JsonOut hw_out( hw_oss );
            host_wielded_loc->serialize( hw_out );
        }
        host_wielded_obj_json = hw_oss.str();
    }
    std::ostringstream inv_oss;
    {
        JsonOut inv_out( inv_oss );
        host.inventory_state().inv->json_save_items( inv_out );
    }
    const auto *ops = rt.session_domain_ops();
    const std::string host_worn_json = build_host_worn_json( recipient, host, host_appearance_json,
                                       host_wielded_type, host_wielded_loc, ops );
    const std::string host_effects_json = build_host_effects_json( host );
    const std::string host_hp_json = build_bodyparts_json( host, nullptr );

    return "\"host_pos\":{\"x\":" + std::to_string( host_pos.x() ) +
           ",\"y\":" + std::to_string( host_pos.y() ) +
           ",\"z\":" + std::to_string( host_pos.z() ) + "},"
           "\"host_worn\":" + host_worn_json + ","
           "\"host_wielded\":\"" + host_wielded_type + "\","
           "\"host_wielded_obj\":" + host_wielded_obj_json + ","
           "\"host_inv\":" + inv_oss.str() + ","
           "\"host_weight\":" + std::to_string( host.weight_carried().value() ) + ","
           "\"host_male\":" + ( host.get_gender() ? "true" : "false" ) + ","
           "\"host_appearance\":" + host_appearance_json + ","
           "\"host_move_mode\":\"" + host.body_state().move_mode.str() + "\","
           "\"host_facing\":" + std::to_string( host.facing == FacingDirection::LEFT ? 0 : 1 ) + ","
           "\"host_light\":" + std::to_string( ops != nullptr ? ops->active_light( host ) : 0.0f ) + ","
           "\"host_in_vehicle\":" + ( host.body_state().in_vehicle ? "true" : "false" ) + ","
           "\"host_ctrl_veh\":" + ( host.body_state().controlling_vehicle ? "true" : "false" ) + ","
           "\"host_activity\":\"" + ( host.mind().activity ? host.mind().activity.id().str() : "" ) + "\","
           "\"host_help_target\":" + wire_quote( activity_help_target( host.mind().activity ) ) + ","
           "\"host_activity_pct\":" + std::to_string(
               mp_compute_activity_pct( rt, host.mind().activity ) ) + ","
           "\"host_activity_moves_total\":" + std::to_string(
               host.mind().activity ? host.mind().activity.moves_total : 0 ) + ","
           "\"host_morale\":" + std::to_string( host.get_morale_level() ) + ","
           "\"host_hp_cur\":" + std::to_string( mp_worst_limb_hp( host ).first ) + ","
           "\"host_hp_max\":" + std::to_string( mp_worst_limb_hp( host ).second ) + ","
           "\"host_ping_echo\":" + std::to_string( recipient.turn.last_client_ping_stamp ) + ","
           "\"host_effects\":" + host_effects_json + ","
           "\"host_hp\":" + host_hp_json + ",";
}

std::string serialize_vehicles_state( const ccb::sim::WorldRuntime &rt,
                                      remote_player_session &recipient,
                                      std::string &removed_vehicles_json )
{
    std::string vehicles_json = "[";
    std::unordered_set<uint32_t> alive_now;
    bool vfirst = true;
    map &vmap = rt.current_map();
    for( const wrapped_vehicle &wv : vmap.get_vehicles() ) {
        vehicle *v = wv.v;
        if( !v ) {
            continue;
        }
        if( !vfirst ) {
            vehicles_json += ',';
        }
        vfirst = false;
        vehicles_json += serialize_single_vehicle_json( rt, recipient, vmap, *v, alive_now );
    }
    vehicles_json += ']';
    removed_vehicles_json = build_removed_vehicles_json( recipient, alive_now );
    recipient.replication.server_veh_live_nids = std::move( alive_now );
    return vehicles_json;
}

} // namespace ccb::internal::mp_split

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
