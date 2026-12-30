#include "session/multiplayer/mp_internal.h"
#include "session/multiplayer/mp_gamestate.h"

#include <algorithm>
#include <cstdint>
#include <locale>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "activities/player_activity.h"
#include "domains/character/bodypart.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/creatures/monster.h"
#include "domains/character/character.h"
#include "domains/combat/kill_statistics.h"
#include "domains/map/current_map.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/npc/npc.h"
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_control.h"
#include "session/multiplayer/mp_log.h"
#include "session/multiplayer/mp_player_feedback.h"
#include "session/multiplayer/mp_player_view.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_server.h"
#include "session/multiplayer/mp_world_session.h"
#include "sim/session/session_domain_ops.h"
#include "sim/world/world_runtime.h"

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

std::string build_all_tile_changes( const ccb::sim::WorldRuntime &rt,
                                    remote_player_session &recipient, const tripoint_abs_ms &pos,
                                    const tripoint_abs_ms &host_pos, const bool include_host,
                                    const std::vector<tripoint_abs_ms> &changed_tiles,
                                    const peek_authorization *peek )
{
    std::string tile_changes = build_tile_changes( rt, recipient, pos, 20 );
    if( include_host && host_pos != pos ) {
        append_tile_delta( tile_changes, build_tile_changes( rt, recipient, host_pos, 20 ) );
    }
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

std::string take_partner_signals_json( remote_player_session &recipient )
{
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
        j += R"({"id":")" + json_escape_str( e.id )
             + R"(","v":")" + json_escape_str( e.variant )
             + R"(","vol":)" + std::to_string( e.vol ) + '}';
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

std::string build_rest_activity_json( const npc &remote )
{
    if( !owns_inventory_activity( remote ) ||
        !is_rest_activity( remote.mind().activity.id().str() ) ) {
        return "";
    }
    return R"(,"rest_activity":{"kind":)" + wire_quote( remote.mind().activity.id().str() ) +
           R"(,"activity":")" + std::to_string( remote.mind().activity.identity_generation() ) +
           R"(","moves_total":)" + std::to_string( remote.mind().activity.moves_total ) +
           R"(,"moves_left":)" + std::to_string( remote.mind().activity.moves_left ) + "}";
}

std::string build_removed_monsters_json( const ccb::sim::WorldRuntime &rt,
        remote_player_session &recipient )
{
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
    }
    removed_monsters_json += ']';
    recipient.replication.server_mon_known_nids = std::move( mon_alive_now );
    return removed_monsters_json;
}

} // namespace
} // namespace cata_mp

namespace ccb::internal::mp_split
{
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
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

namespace
{
struct serialized_actor_views {
    std::string character_turn;
    std::string missions;
    std::string radio_contacts;
    std::string bparts_json;
    std::string host_player_str;
    std::string host_name;
    int host_actor_id = -1;
    int self_ping = -1;
    bool host_has_avatar = true;
};

serialized_actor_views build_serialized_actor_views( const ccb::sim::WorldRuntime &rt,
        const world_session &session, const remote_player_session &recipient, npc &remote )
{
    std::ostringstream character_turn;
    JsonOut character_out( character_turn );
    remote.store_turn_state( character_out );
    std::ostringstream missions_state;
    JsonOut missions_out( missions_state );
    write_mission_view( missions_out, remote );
    std::ostringstream radio_state;
    JsonOut radio_out( radio_state );
    write_radio_contacts( radio_out, remote );
    std::string bp_log;
    std::string bparts_json = build_bodyparts_json( remote, &bp_log );
    if( bp_log != session.presentation.last_bp ) {
        rt.multiplayer_session()->presentation.last_bp = bp_log;
        mp_log( "[cdda-mp] SRP-BP: " + bp_log );
    }
    const auto srv = get_active_server( session );
    const bool host_has_avatar = !is_server_mode( session ) && ( !srv || srv->host_has_avatar() );
    const auto *ops = rt.session_domain_ops();
    const Character &host = rt.u();
    return serialized_actor_views{
        character_turn.str(),
        missions_state.str(),
        radio_state.str(),
        std::move( bparts_json ),
        ( host_has_avatar &&ops != nullptr ) ? ops->get_player_id_str( host ) : std::string(),
        host_has_avatar ? host.identity().name : std::string(),
        host_has_avatar ? host.getID().get_value() : -1,
        srv ? srv->peer_ping_ms( recipient.admission.peer_id() ) : -1,
        host_has_avatar
    };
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
    const world_session &session = *rt.multiplayer_session();
    const Character &host = rt.u();
    const tripoint_abs_ms host_pos = host.pos_abs();
    const peek_authorization *peek = active_peek( rt, recipient );
    std::string removed_vehicles_json;
    const std::string vehicles_json = serialize_vehicles_state( rt, recipient, removed_vehicles_json );
    const serialized_actor_views views = build_serialized_actor_views( rt, session, recipient,
                                         *remote );
    const auto *ops = rt.session_domain_ops();
    map &veh_map = ( remote->world() != nullptr && remote->world()->active_map_context() != nullptr )
                   ? remote->world()->current_map() : rt.current_map();

    return "{\"type\":\"state\","
           "\"host_has_avatar\":" + std::string( views.host_has_avatar ? "true" : "false" ) + ","
           "\"host_player\":\"" + views.host_player_str + "\","
           "\"self_player\":\"" + recipient.credentials.id.str() + "\","
           "\"host_actor_id\":" + std::to_string( views.host_actor_id ) + ","
           "\"self_actor_id\":" + std::to_string( remote->getID().get_value() ) + ","
           "\"self_ping_ms\":" + std::to_string( views.self_ping ) + ","
           "\"waiting_choice\":" + ( recipient.pending_choice.has_value() ? "true" : "false" ) + ","
           "\"players\":" + build_player_roster( rt, recipient ) + ","
           "\"missions\":" + views.missions + ","
           "\"radio_contacts\":" + views.radio_contacts + ","
           "\"npcs\":" + build_npc_roster( rt, recipient, *remote ) + ","
           "\"calendar_turn\":" + std::to_string( to_turn<int>( calendar::now( rt ) ) ) + ","
           "\"host_name\":" + wire_quote( views.host_name ) + ","
           "\"pos\":{\"x\":" + std::to_string( pos.x() ) +
           ",\"y\":" + std::to_string( pos.y() ) +
           ",\"z\":" + std::to_string( pos.z() ) + "}," +
           ( views.host_has_avatar ? build_host_fields_json( rt, recipient, host,
                   host_pos ) : std::string() ) +
           take_partner_signals_json( recipient ) +
           "\"character_revision\":" + std::to_string( ++recipient.turn.character_revision ) +
           ",\"character_turn\":" + views.character_turn +
           build_kill_statistics_update( recipient, *remote, ops ) +
           build_rest_activity_json( *remote ) +
           ",\"bodyparts\":" + views.bparts_json +
           ",\"moves\":" + std::to_string( recipient.turn.remote_moves ) +
           ",\"speed\":" + std::to_string( remote->get_speed() ) +
           R"(,"client_move_mode":")" + remote->body_state().move_mode.str() + "\""
           ",\"client_stamina\":" + std::to_string( remote->get_stamina() ) +
           ",\"client_stamina_max\":" + std::to_string( remote->get_stamina_max() ) +
           ",\"client_ctrl_veh\":" +
           ( controlled_vehicle( *remote, veh_map ) ? "true" : "false" ) +
           build_client_veh_pos_json( rt, *remote ) +
           ",\"peek\":" + ( peek ? serialize( *peek ) : "null" ) +
           ",\"monsters\":" + build_monster_list( rt, recipient, pos, 84 ) +
           ",\"removed_monsters\":" + build_removed_monsters_json( rt, recipient ) +
           ",\"tile_changes\":" + build_all_tile_changes( rt, recipient, pos, host_pos,
                   views.host_has_avatar, changed_tiles, peek ) +
           ",\"vehicles\":" + vehicles_json +
           ",\"removed_vehicles\":" + removed_vehicles_json +
           ",\"message_specs\":" + take_observer_messages( recipient ) +
           ",\"player_feedback\":" + take_player_feedback( recipient ) +
           ",\"craft_notices\":" + take_craft_notifications( recipient.inventory_activity ) +
           ",\"group_fast_forward\":" + ( should_fast_forward( rt ) ? "true" : "false" ) +
           ",\"grant_seq\":" + std::to_string( recipient.turn.grant_seq ) +
           ",\"sfx\":" + take_sfx_json( recipient ) +
           ",\"map\":" + build_viewport( rt, recipient, pos_bub ) + "}";
}

} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
