#include "domains/multiplayer/mp_internal.h"
#include "sim/world/choice_session.h"
#include "mp_gamestate.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <exception>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "coordinates.h"
#include "json.h"
#include "json_loader.h"
#include "messages.h"
#include "mp_client_conn.h"
#include "mp_server.h"
#include "mp_world_session.h"
#include "npc.h"
#include "player_activity.h"
#include "point.h"
#include "rng.h"
#include "string_formatter.h"
#include "translations.h"
#include "effect.h"
#include "filesystem.h"
#include "game.h"
#include "game_inventory.h"
#include "inventory.h"
#include "item_location.h"
#include "line.h"
#include "monster.h"
#include "overmapbuffer.h"
#include "path_info.h"
#include "pickup.h"
#include "sim/world/world_runtime.h"
#include "sleep.h"
#include "sounds.h"
#include "mp_pickup.h"
#include "mp_log.h"
#include "type_id.h"

// NOLINTBEGIN(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)

namespace
{
using namespace cata_mp;
using namespace ccb::internal::mp_split;
static const morale_type morale_high_five( "morale_high_five" );

static constexpr int high_five_moves_cost = 100;

static std::vector<std::string> mp_local_template_names()
{
    std::vector<std::string> out;
    for( std::string p : get_files_from_path( ".template", PATH_INFO::templatedir(),
            false, true ) ) {
        p.erase( p.find( ".template" ), std::string::npos );
        p.erase( 0, p.find_last_of( "\\/" ) + 1 );
        out.push_back( p );
    }
    return out;
}

// Pick the right transport for outgoing MP messages from this side.  Both
// templates messages and the join-time list go through here so we don't keep
// branching on host/client at every send site.
static void mp_send_payload( world_session &session, const std::string &payload,
                             const peer_admission &recipient )
{
    if( is_host_mode( session ) ) {
        auto srv = cata_mp::get_active_server( session );
        if( srv ) {
            srv->post_send( recipient, payload + "\n" );
        }
    } else if( is_client_mode( session ) ) {
        client_send( session, payload );
    }
}

static bool mp_partner_is_busy( const ccb::sim::WorldRuntime &rt, character_id target )
{
    const std::string &activity = mp_partner_observation( rt, target ).partner_activity;
    return !activity.empty() && !is_wait_activity( activity );
}

static void mp_send_note_msg( world_session &session, const std::string &payload )
{
    if( is_server_mode( session ) || is_hosting( session ) ) {
        auto s = cata_mp::get_active_server( session );
        if( s ) {
            s->post_broadcast( payload + "\n" );
        }
    } else if( is_client_mode( session ) ) {
        client_send( session, payload );
    }
}
} // namespace

namespace ccb::internal::mp_split
{
using namespace cata_mp;

void mp_templates_sync_on_join( world_session &session, const peer_admission &recipient )
{
    const std::vector<std::string> names = mp_local_template_names();
    std::ostringstream oss;
    {
        JsonOut jo( oss );
        jo.start_object();
        jo.member( "type", "templates_list" );
        jo.member( "names", names );
        jo.end_object();
    }
    mp_send_payload( session, oss.str(), recipient );
    mp_log( "[cdda-mp] TEMPLATES: sent list, n=" + std::to_string( names.size() ) );
}

void mp_handle_templates_list( world_session &session, const std::string &msg,
                               const peer_admission &recipient )
{
    try {
        JsonValue jv = json_loader::from_string( msg );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        if( !jo.has_array( "names" ) ) {
            return;
        }
        std::set<std::string> local;
        for( const std::string &n : mp_local_template_names() ) {
            local.insert( n );
        }
        std::vector<std::string> missing;
        for( const JsonValue &v : jo.get_array( "names" ) ) {
            const std::string n = v.get_string();
            if( local.find( n ) == local.end() ) {
                missing.push_back( n );
            }
        }
        if( missing.empty() ) {
            mp_log( "[cdda-mp] TEMPLATES: nothing to request from partner" );
            return;
        }
        std::ostringstream oss;
        {
            JsonOut out( oss );
            out.start_object();
            out.member( "type", "template_request" );
            out.member( "names", missing );
            out.end_object();
        }
        mp_send_payload( session, oss.str(), recipient );
        mp_log( "[cdda-mp] TEMPLATES: requested " + std::to_string( missing.size() ) );
    } catch( const JsonError &e ) {
        mp_log( "[cdda-mp] TEMPLATES list parse error: " + std::string( e.what() ) );
    }
}

void mp_handle_template_request( world_session &session, const std::string &msg,
                                 const peer_admission &recipient )
{
    try {
        JsonValue jv = json_loader::from_string( msg );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        if( !jo.has_array( "names" ) ) {
            return;
        }
        int sent = 0;
        for( const JsonValue &v : jo.get_array( "names" ) ) {
            const std::string name = v.get_string();
            const std::string path = PATH_INFO::templatedir() + name + ".template";
            std::optional<std::string> content = read_whole_file( path );
            if( !content ) {
                mp_log( "[cdda-mp] TEMPLATES: requested template missing locally: " + name );
                continue;
            }
            std::ostringstream oss;
            {
                JsonOut out( oss );
                out.start_object();
                out.member( "type", "template_data" );
                out.member( "name", name );
                out.member( "content", *content );
                out.end_object();
            }
            mp_send_payload( session, oss.str(), recipient );
            ++sent;
        }
        mp_log( "[cdda-mp] TEMPLATES: sent " + std::to_string( sent ) + " requested" );
    } catch( const JsonError &e ) {
        mp_log( "[cdda-mp] TEMPLATES request parse error: " + std::string( e.what() ) );
    }
}

void mp_handle_template_data( const std::string &msg )
{
    try {
        JsonValue jv = json_loader::from_string( msg );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        const std::string name = jo.get_string( "name", "" );
        const std::string content = jo.get_string( "content", "" );
        if( name.empty() || content.empty() ) {
            return;
        }
        const std::string path = PATH_INFO::templatedir() + name + ".template";
        // Local-wins on name collision so a player can't have their custom
        // template silently replaced by a partner's same-named one.
        if( file_exist( path ) ) {
            mp_log( "[cdda-mp] TEMPLATES: skip overwrite of existing: " + name );
            return;
        }
        const bool ok = write_to_file( path, [&]( std::ostream & out ) {
            out << content;
        }, _( "received template" ) );
        if( ok ) {
            mp_log( "[cdda-mp] TEMPLATES: wrote received '" + name + "'" );
        }
    } catch( const JsonError &e ) {
        mp_log( "[cdda-mp] TEMPLATES data parse error: " + std::string( e.what() ) );
    }
}

bool mp_apply_high_five( Character &who )
{
    if( who.has_morale( morale_high_five ) > 0 ) {
        return false;
    }
    who.add_morale( morale_high_five, 5, 5, 30_minutes, 10_minutes );
    return true;
}

void mp_handle_shout_recv( const ccb::sim::WorldRuntime &rt,
                           remote_player_session &recipient, const std::string &msg )
{
    npc *remote = mp_remote_actor( rt, recipient );
    if( !remote ) {
        return;
    }
    try {
        JsonValue jv = json_loader::from_string( msg );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        const int vol = jo.get_int( "vol", 0 );
        const bool order = jo.get_bool( "order", false );
        if( vol <= 0 ) {
            return;
        }
        // Authoritative sound at the remote player's real position: a FULL sound
        // (not monster-only) so the host (a) hears it as a real "you hear <name>
        // yells" message — the only tiles-visible signal, since CDDA's sound
        // overlay is curses-only — (b) gets the normal '?' sound marker when the
        // partner is out of view, and (c) draws monsters toward the proxy tile.
        // The "<name> yells" line this produces on the host is suppressed from
        // the host->client relay (mp_forward_*), so the client doesn't double it
        // against its own local "You yell ...".
        sounds::sound( remote->pos_bub(), vol,
                       order ? sounds::sound_t::order : sounds::sound_t::alert,
                       string_format( _( "%s yells" ), remote->disp_name() ),
                       false, "shout", "default" );
        mp_log( "[cdda-mp] shout recv: vol=" + std::to_string( vol ) +
                " order=" + ( order ? "1" : "0" ) + " at proxy" );
    } catch( const JsonError &e ) {
        mp_log( std::string( "[cdda-mp] shout recv parse error: " ) + e.what() );
    }
}

void mp_handle_high_five_recv( ccb::sim::WorldRuntime &rt, const std::string &msg )
{
    std::string from = mp_partner_display_name( rt );
    try {
        JsonValue jv = json_loader::from_string( msg );
        jv.bind_world( &rt );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        if( jo.has_string( "name" ) ) {
            const std::string n = jo.get_string( "name" );
            if( !n.empty() ) {
                from = n;
            }
        }
    } catch( const std::exception & ) {
        // malformed packet — fall back to the looked-up partner name
    }
    mp_apply_high_five( rt.u() );
    ccb::sim::messages::push( &rt, m_good, _( "%s high-fives you!" ), from );
}

void mp_handle_note_sync( ccb::sim::WorldRuntime &rt, const std::string &msg )
{
    world_session &session = *rt.multiplayer_session();
    try {
        JsonValue jv = json_loader::from_string( msg );
        jv.bind_world( &rt );
        JsonObject jo = jv.get_object();
        jo.allow_omitted_members();
        const std::string op = jo.get_string( "op" );
        const tripoint_abs_omt pos( tripoint( jo.get_int( "x" ), jo.get_int( "y" ),
                                              jo.get_int( "z", 0 ) ) );
        session.replication.applying_remote_note = true;
        overmapbuffer &omb = *rt.overmaps();
        if( op == "add" ) {
            const std::string text = jo.get_string( "text" );
            omb.add_note( pos, text );
            mp_log( "[cdda-mp] note_sync recv: add at " + std::to_string( pos.x() ) + ","
                    + std::to_string( pos.y() ) + " text=" + text );
            ccb::sim::messages::push( &rt, m_info, _( "Your partner marked a spot on the map." ) );
        } else if( op == "delete" ) {
            omb.delete_note( pos );
            mp_log( "[cdda-mp] note_sync recv: delete at " + std::to_string( pos.x() ) + ","
                    + std::to_string( pos.y() ) );
        } else if( op == "danger" ) {
            const int radius = jo.get_int( "radius", 0 );
            const bool dangerous = jo.get_bool( "dangerous", true );
            omb.mark_note_dangerous( pos, radius, dangerous );
            mp_log( "[cdda-mp] note_sync recv: danger at " + std::to_string( pos.x() ) + ","
                    + std::to_string( pos.y() ) + " r=" + std::to_string( radius ) );
            if( dangerous ) {
                ccb::sim::messages::push( &rt, m_warning,
                                          _( "Your partner marked an area as dangerous." ) );
            }
        }
        session.replication.applying_remote_note = false;
    } catch( const JsonError &e ) {
        session.replication.applying_remote_note = false;
        mp_log( std::string( "[cdda-mp] note_sync parse error: " ) + e.what() );
    }
}
} // namespace ccb::internal::mp_split

namespace cata_mp
{
using namespace ccb::internal::mp_split;

void mp_templates_sync_on_join( world_session &session )
{
    if( is_client_mode( session ) ) {
        ccb::internal::mp_split::mp_templates_sync_on_join( session, {} );
    }
}

void mp_handle_pass_item( ccb::sim::WorldRuntime &rt, character_id target )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_hosting( session ) && !is_client_mode( session ) ) {
        return;
    }
    npc *partner = get_partner_npc( rt, target );
    avatar &giver = rt.u();
    if( !partner || rl_dist( giver.pos_abs(), partner->pos_abs() ) > 1 ) {
        ccb::sim::messages::push( &rt, m_warning,
                                  _( "You need to be adjacent to your partner." ) );
        return;
    }
    std::vector<item_location> candidates = giver.all_items_loc();
    if( candidates.empty() ) {
        ccb::sim::messages::push( &rt, m_info, _( "You have no items to pass." ) );
        return;
    }
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( candidates.size() );
    for( size_t i = 0; i < candidates.size(); ++i ) {
        opts.push_back( { std::to_string( i ), candidates[i]->display_name(), true } );
    }
    const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
            &rt,
            ccb::protocol::ChoiceSpec::select_one(
                "mp::pass_item", _( "Pass what?" ), std::move( opts ) ) );
    if( ans == nullptr || ans->cancelled || !ans->selected_index ||
        *ans->selected_index < 0 ||
        static_cast<size_t>( *ans->selected_index ) >= candidates.size() ) {
        return;
    }
    item_location source = candidates[*ans->selected_index];
    if( !source ) {
        return;
    }
    if( is_client_mode( session ) ) {
        const auto request = make_give_request( source, partner_identity( rt, partner->getID() ),
                                                session.client_pickup );
        if( request ) {
            client_send( session, client_enrich_action( rt, *request ) );
            giver.set_moves( 0 );
            client_mark_action_sent( session );
        }
        return;
    }
    auto *recipient = session.find_remote( partner->getID() );
    if( !recipient || recipient->detach_pending ||
        recipient->pickup.revision >= std::numeric_limits<int64_t>::max() - 1 ) {
        return;
    }
    const std::string name = source->tname();
    if( Pickup::give_item( giver, *partner, source ) ) {
        publish_inventory_update( rt, *recipient );
        host_broadcast_post_action( rt );
        ccb::sim::messages::push( &rt, _( "You pass the %s to %s." ), name,
                                  partner->get_name() );
    } else {
        ccb::sim::messages::push( &rt, m_info, _( "Your partner cannot carry that item." ) );
    }
}

// STEP3-LEGACY-WRAPPER
void mp_handle_pass_item( character_id target )
{
    if( g != nullptr ) {
        mp_handle_pass_item( g->runtime(), target );
    }
}

void mp_high_five( ccb::sim::WorldRuntime &rt, character_id target )
{
    world_session &session = *rt.multiplayer_session();
    if( !is_hosting( session ) && !is_client_mode( session ) ) {
        return;
    }
    npc *partner = get_partner_npc( rt, target );
    if( !partner ) {
        ccb::sim::messages::push( &rt, m_warning,
                                  _( "Your partner is not connected." ) );
        return;
    }
    avatar &av = rt.u();
    if( rl_dist( av.pos_bub().raw(), partner->pos_bub().raw() ) > 1 ) {
        ccb::sim::messages::push( &rt, m_warning,
                                  _( "You need to be adjacent to your partner to high-five." ) );
        return;
    }
    // Availability gate — a busy partner is never interrupted; the gesture
    // just whiffs with flavor (same restraint as tap-on-shoulder).
    if( mp_partner_is_busy( rt, target ) ) {
        const std::string verb = mp_activity_verb_phrase( mp_partner_observation(
                rt, target ).partner_activity );
        if( verb.empty() ) {
            ccb::sim::messages::push( &rt, m_info, _( "%s is busy and leaves you hanging." ),
                                      partner->get_name() );
        } else {
            ccb::sim::messages::push( &rt, m_info, _( "%s is busy %s and leaves you hanging." ),
                     partner->get_name(), verb );
        }
        return;
    }

    // Charge the action up front so the cost lands whether or not morale is
    // still on cooldown — same beat every time, on both host and client.
    const int pre_moves = av.get_moves();
    av.mod_moves( -high_five_moves_cost );

    // Local effect on the initiator; the peer applies its own on receipt.
    mp_apply_high_five( av );
    ccb::sim::messages::push( &rt, m_good, _( "You high-five %s!" ), partner->get_name() );

    // The name rides in the packet so the receiver renders the correct
    // attribution itself (avoids the "You"->name substitution path that the
    // yell feature mis-uses).
    std::ostringstream encoded;
    JsonOut out( encoded );
    out.start_object();
    out.member( "type", "high_five" );
    out.member( "name", av.get_name() );
    out.member( "target_player", partner_identity( rt, partner->getID() ).str() );
    out.end_object();
    const std::string payload = encoded.str();
    if( is_hosting( session ) || is_server_mode( session ) ) {
        mp_apply_high_five( *partner );
        if( auto s = cata_mp::get_active_server( session ) ) {
            if( const auto *recipient = session.find_remote( partner->getID() ) ) {
                s->post_send( recipient->admission, payload + "\n" );
            }
        }
    } else if( is_client_mode( session ) ) {
        client_send( session, payload );
    }

    if( is_client_mode( session ) ) {
        mp_client_post_action( rt, pre_moves );
    }
}

// STEP3-LEGACY-WRAPPER
void mp_high_five( character_id target )
{
    if( g != nullptr ) {
        mp_high_five( g->runtime(), target );
    }
}

void mp_relay_shout( world_session &session, int vol, bool order )
{
    // The host's own yell already created authoritative noise locally when it
    // called sounds::sound() inside Character::shout(); nothing to relay.  Only
    // the client needs to forward, because its local shout lands in its own
    // (non-authoritative) bubble — the host must reproduce the noise at the
    // proxy.  Noise only: the spoken line is shown on each side via the normal
    // message path, so the packet carries volume + loudness, not text.
    if( vol <= 0 || !is_client_mode( session ) ) {
        return;
    }
    const std::string payload = R"({"type":"shout","vol":)" + std::to_string( vol ) +
                                ",\"order\":" + ( order ? "true" : "false" ) + "}";
    client_send( session, payload );
    mp_log( "[cdda-mp] shout relay sent: vol=" + std::to_string( vol ) +
            " order=" + ( order ? "1" : "0" ) );
}

// WAVE2-CROSS-SHARD
void mp_relay_shout( int vol, bool order )
{
    mp_relay_shout( mp_session(), vol, order );
}

void mp_sync_note_add( world_session &session, const tripoint_abs_omt &pos, std::string_view text )
{
    if( session.replication.applying_remote_note ) {
        return;
    }
    if( !is_hosting( session ) && !is_client_mode( session ) ) {
        return;
    }
    std::string escaped;
    escaped.reserve( text.size() );
    for( char c : text ) {
        if( c == '\\' ) {
            escaped += "\\\\";
        } else if( c == '"' ) {
            escaped += "\\\"";
        } else {
            escaped += c;
        }
    }
    std::string payload = R"({"type":"note_sync","op":"add","x":)" + std::to_string( pos.x() ) + ","
                           "\"y\":" + std::to_string( pos.y() ) + ","
                           "\"z\":" + std::to_string( pos.z() ) + ","
                           "\"text\":\"" + escaped + "\"}";
    mp_send_note_msg( session, payload );
    mp_log( "[cdda-mp] note_sync send: add at " + std::to_string( pos.x() ) + ","
            + std::to_string( pos.y() ) );
}

// STEP3-LEGACY-WRAPPER
void mp_sync_note_add( const tripoint_abs_omt &pos, std::string_view text )
{
    mp_sync_note_add( mp_session(), pos, text );
}

void mp_sync_note_delete( world_session &session, const tripoint_abs_omt &pos )
{
    if( session.replication.applying_remote_note ) {
        return;
    }
    if( !is_hosting( session ) && !is_client_mode( session ) ) {
        return;
    }
    std::string payload = R"({"type":"note_sync","op":"delete","x":)" + std::to_string( pos.x() ) + ","
                           "\"y\":" + std::to_string( pos.y() ) + ","
                           "\"z\":" + std::to_string( pos.z() ) + "}";
    mp_send_note_msg( session, payload );
    mp_log( "[cdda-mp] note_sync send: delete at " + std::to_string( pos.x() ) + ","
            + std::to_string( pos.y() ) );
}

// STEP3-LEGACY-WRAPPER
void mp_sync_note_delete( const tripoint_abs_omt &pos )
{
    mp_sync_note_delete( mp_session(), pos );
}

void mp_sync_note_danger( world_session &session, const tripoint_abs_omt &pos, int radius,
                          bool dangerous )
{
    if( session.replication.applying_remote_note ) {
        return;
    }
    if( !is_hosting( session ) && !is_client_mode( session ) ) {
        return;
    }
    std::string payload = R"({"type":"note_sync","op":"danger","x":)" + std::to_string( pos.x() ) + ","
                           "\"y\":" + std::to_string( pos.y() ) + ","
                           "\"z\":" + std::to_string( pos.z() ) + ","
                           "\"radius\":" + std::to_string( radius ) + ","
                           "\"dangerous\":" + ( dangerous ? "true" : "false" ) + "}";
    mp_send_note_msg( session, payload );
    mp_log( "[cdda-mp] note_sync send: danger at " + std::to_string( pos.x() ) + ","
            + std::to_string( pos.y() ) + " r=" + std::to_string( radius ) );
}

// STEP3-LEGACY-WRAPPER
void mp_sync_note_danger( const tripoint_abs_omt &pos, int radius, bool dangerous )
{
    mp_sync_note_danger( mp_session(), pos, radius, dangerous );
}
} // namespace cata_mp

// NOLINTEND(cata-no-long,cata-static-string_id-constants,cata-xy,misc-use-internal-linkage,performance-inefficient-string-concatenation)
