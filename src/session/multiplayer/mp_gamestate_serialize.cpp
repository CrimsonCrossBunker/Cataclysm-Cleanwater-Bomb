#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <locale>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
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
#include "domains/character/bodypart.h"
#include "domains/worldgen/city.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/combat/kill_statistics.h"
#include "domains/map/map_scale_constants.h"
#include "domains/creatures/monster.h"
#include "domains/character/mutation.h"
#include "domains/character/sleep.h"
#include "domains/map/tileray.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "session/multiplayer/mp_player_view.h"
#include "domains/systems/units.h"

#include "domains/map/current_map.h"
#include "domains/items/itype.h"
#include "sim/session/session_domain_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace cata_mp
{
using namespace ccb::internal::mp_split;

std::string format_json_double( const double value )
{
    std::ostringstream out;
    out.imbue( std::locale::classic() );
    out << value;
    return out.str();
}

namespace
{

void append_tile_delta( std::string &tile_changes, const std::string &delta )
{
    if( delta.size() <= 2 ) {
        return;
    }
    if( tile_changes == "[]" ) {
        tile_changes = delta;
    } else {
        tile_changes = tile_changes.substr( 0, tile_changes.size() - 1 ) + "," + delta.substr( 1 );
    }
}

std::string build_removed_monsters_json( const ccb::sim::WorldRuntime &rt,
        remote_player_session &recipient )
{
    // Death-based monster removal (mirrors removed_vehicles, but glitch-proof).
    // A monster is "removed" only if it had a net id last broadcast and is no
    // longer alive ANYWHERE in the creature tracker (genuinely died / left the
    // bubble) — NOT merely because it fell outside this broadcast's radius. So
    // a transient short broadcast, or a monster wandering past 40 tiles while
    // still alive, never removes it on the client. Replaces the client's old
    // cull-by-absence, which killed live monsters (the woodpecker bug).
    std::unordered_set<uint32_t> mon_alive_now;
    for( const auto &mon_ptr : rt.creatures()->get_monsters_list() ) {
        if( mon_ptr && !mon_ptr->is_dead() ) {
            if( const uint32_t nid = rt.multiplayer_session()->replication.entity_ids.known_id(
                                         *mon_ptr ) ) {
                mon_alive_now.insert( nid );
            }
        }
    }
    std::string removed_monsters_json = "[";
    bool rmfirst = true;
    for( const uint32_t old_nid : recipient.replication.server_mon_known_nids ) {
        if( mon_alive_now.count( old_nid ) ) {
            continue;
        }
        if( !rmfirst ) {
            removed_monsters_json += ',';
        }
        rmfirst = false;
        removed_monsters_json += std::to_string( old_nid );
        mp_log( "[cdda-mp] MON-REMOVED: nid=" + std::to_string( old_nid ) +
                " (died/left bubble)" );
    }
    removed_monsters_json += ']';
    recipient.replication.server_mon_known_nids = std::move( mon_alive_now );
    return removed_monsters_json;
}

std::string build_all_tile_changes( const ccb::sim::WorldRuntime &rt,
                                    remote_player_session &recipient, const tripoint_abs_ms &pos,
                                    const tripoint_abs_ms &host_pos,
                                    const std::vector<tripoint_abs_ms> &changed_tiles,
                                    const peek_authorization *peek )
{
    // Scan for tile changes around both the remote player AND the host so that
    // doors/terrain the host interacts with also reach the client.
    std::string tile_changes = build_tile_changes( rt, recipient, pos, 20 );
    if( host_pos != pos ) {
        append_tile_delta( tile_changes, build_tile_changes( rt, recipient, host_pos, 20 ) );
    }

    // Some owned actions touch a different floor without moving the player.
    // Send only those cells, using the normal per-recipient delta cache.
    for( const auto &changed : changed_tiles ) {
        append_tile_delta( tile_changes, build_tile_changes( rt, recipient, changed, 0 ) );
    }

    if( peek ) {
        const int bottom = std::max( -OVERMAP_DEPTH, peek->viewpoint.z() - peek->z_range );
        const int top = std::min( OVERMAP_HEIGHT, peek->viewpoint.z() + peek->z_range );
        for( int z = bottom; z <= top; ++z ) {
            const tripoint_abs_ms center( peek->viewpoint.xy(), z );
            append_tile_delta( tile_changes, build_tile_changes( rt, recipient, center, MAX_VIEW_DISTANCE ) );
        }
    }
    return tile_changes;
}

std::string build_bodyparts_json( const Character &who, std::string *out_log )
{
    std::string bparts_json = "[";
    bool bfirst = true;
    for( const bodypart_id &bp : who.get_all_body_parts() ) {
        if( !bfirst ) {
            bparts_json += ',';
            if( out_log ) {
                *out_log += ' ';
            }
        }
        bfirst = false;
        const int hp_cur = who.get_hp( bp );
        const int hp_max = who.get_hp_max( bp );
        bparts_json += R"({"id":")" + bp.id().str() +
                       R"(","hp":)" + std::to_string( hp_cur ) +
                       ",\"hp_max\":" + std::to_string( hp_max ) + "}";
        if( out_log ) {
            *out_log += bp.id().str() + "=" + std::to_string( hp_cur ) + "/" + std::to_string( hp_max );
        }
    }
    bparts_json += "]";
    return bparts_json;
}

std::string build_host_appearance_json( const Character &host )
{
    // Build host mutation array — ALL active mutations (cosmetics like skin/hair
    // plus physical mutations like Fangs / Sleek Fur / Spines / Feathered Arms).
    // The earlier appearance-only list omitted physical mutations, so the proxy
    // NPC rendered as a bare base sprite even when the host was a deeply mutated
    // character.  Receiver clears the proxy's full mutation set and applies this
    // list.  The "type" field is the mutation's first type tag (used only for
    // logging now — receiver no longer clears by-type, it clears everything).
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
    // Host worn items — cached; JSON only rebuilt when worn list or appearance changes.
    std::vector<const item *> host_worn_items;
    host.inventory_state().worn.inv_dump( host_worn_items );

    std::string host_worn_sig;
    for( const item *it : host_worn_items ) {
        host_worn_sig += it->typeId().str();
        if( ops != nullptr ) {
            const std::string var_id = ops->get_itype_variant_id( *it );
            if( !var_id.empty() ) {
                host_worn_sig += '[';
                host_worn_sig += var_id;
                host_worn_sig += ']';
            }
        }
        host_worn_sig += ',';
    }
    host_worn_sig += '|' + host_appearance_json + '|' + host_wielded_type;
    if( host_wielded_loc ) {
        host_worn_sig += ':';
        host_worn_sig += std::to_string( host_wielded_loc->ammo_remaining() );
    }
    host_worn_sig += '|';
    host_worn_sig += std::to_string( host.weight_carried().value() );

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

std::string serialize_vehicle_parts( remote_player_session &recipient, const vehicle &v,
                                     uint32_t nid,
                                     const ccb::sim::session::ISessionDomainOps *ops )
{
    // Per-part state: open/enabled, HP, and fuel (for tanks/fuel stores).
    // Sequential index over get_all_parts() — host and client share the same
    // save so the iteration order is identical on both sides.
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
        // Fuel stores: sync current fuel type and amount.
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
    // Per-cargo-part contents.  Baseline-diff gated so a 100-item trunk
    // with stable contents costs nothing on the wire — we only emit
    // parts whose items actually changed since the last broadcast.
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
            continue; // no change since last broadcast
        }
        baseline = items_sig;
        mp_log( "[cdda-mp] host veh cargo @ " +
                std::to_string( vp_abs.x() ) + "," +
                std::to_string( vp_abs.y() ) + "," +
                std::to_string( vp_abs.z() ) +
                " items_sig_len=" + std::to_string( items_sig.size() ) );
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

std::string serialize_vehicles_state( const ccb::sim::WorldRuntime &rt,
                                      remote_player_session &recipient,
                                      std::string &removed_vehicles_json )
{
    // Build vehicle sync payload: position, facing, and velocity for all vehicles
    // in the active reality bubble.  Clients use this to keep vehicle sprites in sync.
    std::string vehicles_json = "[";
    std::unordered_set<uint32_t> alive_now;
    bool vfirst = true;
    map &vmap = rt.current_map();
    for( const wrapped_vehicle &wv : vmap.get_vehicles() ) {
        vehicle *v = wv.v;
        if( !v ) {
            continue;
        }
        // Assign a stable net ID on first encounter.
        v->ensure_uid();
        const uint32_t nid = rt.multiplayer_session()->replication.entity_ids.assign( *v );
        alive_now.insert( nid );
        recipient.replication.server_veh_nid_uids[nid] = v->uid().get_value();

        const tripoint_abs_ms vabs = v->pos_abs();
        const int face_deg     = static_cast<int>( std::lround( to_degrees( v->face.dir() ) ) );
        const int turn_dir_deg = static_cast<int>( std::lround( to_degrees( v->turn_dir ) ) );
        const std::string vname_escaped = json_escape_str( v->name );
        const std::string parts_json = serialize_vehicle_parts(
                                           recipient, *v, nid, rt.session_domain_ops() );
        const std::string cargo_json = serialize_vehicle_cargo( recipient, vmap, *v );

        if( !vfirst ) {
            vehicles_json += ',';
        }
        vfirst = false;
        // First sight or a changed part/tank identity needs a save-format
        // snapshot. Other updates use the existing part and cargo deltas.
        std::string snapshot_field;
        if( !recipient.replication.client_known_veh_nids.count( nid ) ) {
            snapshot_field = ",\"snapshot\":" + ::serialize( *v );
            recipient.replication.client_known_veh_nids.insert( nid );
            mp_log( "[cdda-mp] HOST-VEH-SNAPSHOT: nid=" + std::to_string( nid )
                    + " name=\"" + v->name + "\" bytes="
                    + std::to_string( snapshot_field.size() ) );
        }
        vehicles_json += "{\"nid\":" + std::to_string( nid )
                         + ",\"uid\":" + std::to_string( v->uid().get_value() )
                         + ",\"x\":" + std::to_string( vabs.x() )
                         + ",\"y\":" + std::to_string( vabs.y() )
                         + ",\"z\":" + std::to_string( vabs.z() )
                         + ",\"face\":" + std::to_string( face_deg )
                         + ",\"turn_dir\":" + std::to_string( turn_dir_deg )
                         + ",\"vel\":" + std::to_string( v->velocity )
                         + ",\"cruise\":" + std::to_string( v->cruise_velocity )
                         + ",\"gear\":" + std::to_string( v->transmission_gear )
                         + ",\"manual_shift\":" + ( v->is_manual_transmission() ? "true" : "false" )
                         + ",\"engine_load\":" + format_json_double( v->engine_load )
                         + ",\"is_locked\":" + ( v->is_locked ? "true" : "false" )
                         + ",\"has_elock\":" + ( v->has_electronic_lock ? "true" : "false" )
                         + ",\"last_shift\":" + std::to_string( to_turn<int>( v->last_transmission_shift ) );
        vehicles_json += R"(,"name":")";
        vehicles_json += vname_escaped;
        vehicles_json += R"(","parts":)";
        vehicles_json += parts_json;
        vehicles_json += ",\"cargo\":";
        vehicles_json += cargo_json;
        vehicles_json += snapshot_field;
        vehicles_json += '}';
    }
    vehicles_json += ']';

    // Diff against the previous broadcast: any nid that was live last time but
    // isn't in alive_now has disappeared (folded, fully destroyed, driven out
    // of bubble, etc.).  Emit a removed_vehicles array so the client can
    // mirror SP's map::destroy_vehicle path.  Also drop those nids from the
    // snapshot/part identity tracking so a future re-encounter triggers a fresh
    // snapshot.
    removed_vehicles_json = "[";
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
    recipient.replication.server_veh_live_nids = std::move( alive_now );
    return vehicles_json;
}

std::string build_host_effects_json( const Character &host )
{
    // Host effects for the observing client's partner markers. The local
    // player receives its complete body/effect projection separately.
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

std::string take_partner_signals_json( remote_player_session &recipient )
{
    // One-shot host→client swap/push signals — client renders the
    // observer message locally from the proxy name (no text relay).
    std::string s;
    if( recipient.turn.pending_partner_swap ) {
        recipient.turn.pending_partner_swap = false;
        s += R"("partner_swapped":true,"swap_from":")" + json_escape_str( recipient.turn.swap_from ) +
             "\",";
    }
    if( recipient.turn.pending_partner_push ) {
        recipient.turn.pending_partner_push = false;
        s += R"("partner_pushed":true,"push_from":")" + json_escape_str( recipient.turn.push_from ) +
             "\",";
    }
    return s;
}

std::string build_client_veh_pos_json( const ccb::sim::WorldRuntime &rt, const npc &remote )
{
    map &here = ( remote.world() != nullptr &&
                  remote.world()->active_map_context() != nullptr ) ? remote.world()->current_map() :
                rt.current_map();
    vehicle *target = controlled_vehicle( remote, here );
    if( !target ) {
        return "";
    }
    const tripoint_abs_ms vabs = target->pos_abs();
    return R"(,"client_veh_pos":{"x":)" + std::to_string( vabs.x() )
           + ",\"y\":" + std::to_string( vabs.y() )
           + ",\"z\":" + std::to_string( vabs.z() ) + "}";
}

std::string take_sfx_json( remote_player_session &recipient )
{
    std::string j = "[";
    bool first = true;
    for( const MPSfxEvent &e : recipient.turn.host_sfx_queue ) {
        if( !first ) {
            j += ',';
        }
        first = false;
        j += R"({"id":")";
        j += json_escape_str( e.id );
        j += R"(","v":")";
        j += json_escape_str( e.variant );
        j += R"(","vol":)";
        j += std::to_string( e.vol );
        j += '}';
    }
    recipient.turn.host_sfx_queue.clear();
    j += "]";
    return j;
}

std::string build_kill_statistics_update( remote_player_session &recipient, const npc &remote,
        const ccb::sim::session::ISessionDomainOps *ops )
{
    if( ops == nullptr ) {
        return "";
    }
    const kill_statistics &kills = ops->get_kill_statistics( remote );
    if( recipient.turn.last_kill_statistics_revision == kills.revision() ) {
        return "";
    }
    std::ostringstream serialized_kills;
    JsonOut kill_out( serialized_kills );
    kills.serialize( kill_out );
    recipient.turn.last_kill_statistics_revision = kills.revision();
    return ",\"kill_tracker\":" + serialized_kills.str();
}

std::string build_host_fields_json( const ccb::sim::WorldRuntime &rt,
                                    remote_player_session &recipient, const Character &host,
                                    const tripoint_abs_ms &host_pos )
{
    const std::string host_male_str = host.get_gender() ? "true" : "false";
    const std::string host_appearance_json = build_host_appearance_json( host );

    // Host wielded weapon — typeId for legacy, full object for trade/skill checks.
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

    // Host main inventory — tools, books, currency, etc. for trade menu.
    std::ostringstream inv_oss;
    {
        JsonOut inv_out( inv_oss );
        host.inventory_state().inv->json_save_items( inv_out );
    }
    const std::string host_inv_json = inv_oss.str();
    const auto *ops = rt.session_domain_ops();
    const std::string host_worn_json = build_host_worn_json( recipient, host, host_appearance_json,
                                       host_wielded_type, host_wielded_loc, ops );
    const std::string host_effects_json = build_host_effects_json( host );
    // Host per-bodypart HP so the client's co-op partner-HP HUD reflects the host's real health.
    const std::string host_hp_json = build_bodyparts_json( host, nullptr );

    return "\"host_pos\":{\"x\":" + std::to_string( host_pos.x() ) +
           ",\"y\":" + std::to_string( host_pos.y() ) +
           ",\"z\":" + std::to_string( host_pos.z() ) + "},"
           "\"host_worn\":" + host_worn_json + ","
           "\"host_wielded\":\"" + host_wielded_type + "\","
           "\"host_wielded_obj\":" + host_wielded_obj_json + ","
           "\"host_inv\":" + host_inv_json + ","
           "\"host_weight\":" + std::to_string( host.weight_carried().value() ) + ","
           "\"host_male\":" + host_male_str + ","
           "\"host_appearance\":" + host_appearance_json + ","
           "\"host_move_mode\":\"" + host.body_state().move_mode.str() + "\","
           "\"host_facing\":" + std::to_string( host.facing == FacingDirection::LEFT ? 0 : 1 ) + ","
           "\"host_light\":" + std::to_string( ops != nullptr ? ops->active_light( host ) : 0.0f ) + ","
           "\"host_in_vehicle\":" + std::string( host.body_state().in_vehicle ? "true" : "false" ) + ","
           "\"host_ctrl_veh\":" + std::string( host.body_state().controlling_vehicle ? "true" : "false" ) + ","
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

} // namespace

std::string serialize_remote_player_state( const ccb::sim::WorldRuntime &world_runtime,
        remote_player_session &recipient,
        const std::vector<tripoint_abs_ms> &changed_tiles )
{
    if( !recipient.connected ) {
        return R"({"type":"state","connected":false})";
    }

    npc *remote = mp_remote_actor( world_runtime, recipient );
    if( !remote ) {
        return R"({"type":"state","connected":false})";
    }

    const ccb::sim::WorldRuntime &rt = remote->world() != nullptr ? *remote->world() : world_runtime;
    const swap_map context( remote_actor_map( rt, recipient, *remote ) );
    const tripoint_bub_ms pos_bub = remote->pos_bub();
    const tripoint_abs_ms pos = remote->pos_abs();
    mp_log( "[cdda-mp] SRP: npc_abs=" + std::to_string( pos.x() ) + "," + std::to_string( pos.y() ) +
            " bub=" + std::to_string( pos_bub.x() ) + "," + std::to_string( pos_bub.y() ) );
    const Character &host = rt.u();
    const tripoint_abs_ms host_pos = host.pos_abs();

    const std::string viewport = build_viewport( rt, recipient, pos_bub );
    // Broadcast every monster in the reality bubble the client can see (~84-tile
    // view radius), not just 40 — at 40, host monsters in the 40–84 band weren't
    // sent (the EXCLUDED-NEAR diag) and the client filled the gap with its own
    // divergent local-mapgen monsters.  Must match the client's cull radius in
    // apply_monster_sync.
    const std::string monsters = build_monster_list( rt, recipient, pos, 84 );
    const std::string removed_monsters_json = build_removed_monsters_json( rt, recipient );
    const peek_authorization *peek = active_peek( rt, recipient );
    const std::string peek_state = peek ? serialize( *peek ) : "null";
    const std::string tile_changes = build_all_tile_changes( rt, recipient, pos, host_pos,
                                     changed_tiles, peek );

    // Per-bodypart HP for accurate client sidebar display.
    std::string bp_log;
    const std::string bparts_json = build_bodyparts_json( *remote, &bp_log );
    // Per-turn body-part HP dump — rarely changes, so log only on change.
    if( bp_log != rt.multiplayer_session()->presentation.last_bp ) {
        rt.multiplayer_session()->presentation.last_bp = bp_log;
        mp_log( "[cdda-mp] SRP-BP: " + bp_log );
    }

    const std::string host_fields_json = build_host_fields_json( rt, recipient, host, host_pos );

    std::string removed_vehicles_json;
    const std::string vehicles_json = serialize_vehicles_state( rt, recipient,
                                      removed_vehicles_json );

    std::ostringstream character_turn;
    JsonOut character_out( character_turn );
    remote->store_turn_state( character_out );
    std::ostringstream missions_state;
    JsonOut missions_out( missions_state );
    write_mission_view( missions_out, *remote );
    std::ostringstream radio_state;
    JsonOut radio_out( radio_state );
    write_radio_contacts( radio_out, *remote );
    const std::string kill_statistics_update =
        build_kill_statistics_update( recipient, *remote, rt.session_domain_ops() );

    return "{\"type\":\"state\","
           "\"host_player\":\"" +
           ( rt.session_domain_ops() != nullptr ?
             rt.session_domain_ops()->get_player_id_str( host ) : std::string() ) + "\","
           "\"self_player\":\"" + recipient.credentials.id.str() + "\","
           "\"host_actor_id\":" + std::to_string( host.getID().get_value() ) + ","
           "\"self_actor_id\":" + std::to_string( remote->getID().get_value() ) + ","
           "\"players\":" + build_player_roster( rt, recipient ) + ","
           "\"missions\":" + missions_state.str() + ","
           "\"radio_contacts\":" + radio_state.str() + ","
           "\"npcs\":" + build_npc_roster( rt, recipient, *remote ) + ","
           "\"calendar_turn\":" + std::to_string( to_turn<int>( calendar::now( rt ) ) ) + ","
           "\"host_name\":" + wire_quote( host.identity().name ) + ","
           "\"pos\":{\"x\":" + std::to_string( pos.x() ) +
           ",\"y\":" + std::to_string( pos.y() ) +
           ",\"z\":" + std::to_string( pos.z() ) + "}," +
           host_fields_json +
           take_partner_signals_json( recipient ) +
           "\"character_revision\":" + std::to_string( ++recipient.turn.character_revision ) +
           ",\"character_turn\":" + character_turn.str() + kill_statistics_update +
           ( owns_inventory_activity( *remote ) && is_rest_activity( remote->mind().activity.id().str() ) ?
             R"(,"rest_activity":{"kind":)" + wire_quote( remote->mind().activity.id().str() ) +
             R"(,"activity":")" + std::to_string( remote->mind().activity.identity_generation() ) +
             R"(","moves_total":)" + std::to_string( remote->mind().activity.moves_total ) +
             R"(,"moves_left":)" + std::to_string( remote->mind().activity.moves_left ) + "}" : "" ) +
           ",\"bodyparts\":" + bparts_json +
           ",\"moves\":" + std::to_string( recipient.turn.remote_moves ) +
           ",\"speed\":" + std::to_string( remote->get_speed() ) +
           R"(,"client_move_mode":")" + remote->body_state().move_mode.str() + "\""
           ",\"client_stamina\":" + std::to_string( remote->get_stamina() ) +
           ",\"client_stamina_max\":" + std::to_string( remote->get_stamina_max() ) +
           ",\"client_ctrl_veh\":" +
           ( controlled_vehicle( *remote, ( remote->world() != nullptr &&
                                            remote->world()->active_map_context() != nullptr ) ?
                                 remote->world()->current_map() : rt.current_map() ) ?
             "true" : "false" ) +
           build_client_veh_pos_json( rt, *remote ) +
           ",\"peek\":" + peek_state +
           ",\"monsters\":" + monsters +
           ",\"removed_monsters\":" + removed_monsters_json +
           ",\"tile_changes\":" + tile_changes +
           ",\"vehicles\":" + vehicles_json +
           ",\"removed_vehicles\":" + removed_vehicles_json +
           ",\"message_specs\":" + take_observer_messages( recipient ) +
           ",\"player_feedback\":" + take_player_feedback( recipient ) +
           ",\"craft_notices\":" + take_craft_notifications( recipient.inventory_activity ) +
           ",\"group_fast_forward\":" + ( should_fast_forward( rt ) ? std::string( "true" ) :
                                          std::string( "false" ) ) +
           ",\"grant_seq\":" + std::to_string( recipient.turn.grant_seq ) +
           ",\"sfx\":" + take_sfx_json( recipient ) +
           ",\"map\":" + viewport + "}";
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
