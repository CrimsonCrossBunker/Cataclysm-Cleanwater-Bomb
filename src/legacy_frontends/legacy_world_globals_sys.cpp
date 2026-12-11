#include <map>
#include <optional>
#include <set>
#include <string>

#include "domains/combat/ballistics.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug_menu.h"
#include "domains/character/char_chargen_ops.h"
#include "domains/camp/faction_camp.h"
#include "game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_player_identity.h"
#include "session/multiplayer/mp_protocol.h"
#include "session/multiplayer/mp_server.h"
#include "domains/combat/projectile.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/type_id.h"

namespace ccb::domains::character
{

bool chargen_cities_enabled()
{
    return chargen_cities_enabled( g != nullptr ? &g->runtime() : nullptr );
}

} // namespace ccb::domains::character

std::string talk_function::name_mission_tabs(
    const tripoint_abs_omt &omt_pos, const std::string &role_id,
    const std::string &cur_title, base_camps::tab_mode cur_tab )
{
    return talk_function::name_mission_tabs(
               g != nullptr ? &g->runtime() : nullptr, omt_pos, role_id, cur_title, cur_tab );
}

namespace debug_menu
{

bool is_debug_character()
{
    return is_debug_character( g != nullptr ? &g->runtime() : nullptr );
}

void map_reveal( int reveal_level_int, const std::optional<tripoint_abs_omt> &p )
{
    map_reveal( g != nullptr ? &g->runtime() : nullptr, reveal_level_int, p );
}

void show_game_report()
{
    show_game_report( g != nullptr ? &g->runtime() : nullptr );
}

void export_save_archive_and_game_report()
{
    export_save_archive_and_game_report( g != nullptr ? &g->runtime() : nullptr );
}

void do_debug_quick_setup()
{
    do_debug_quick_setup( g != nullptr ? &g->runtime() : nullptr );
}

} // namespace debug_menu

void projectile_attack( dealt_projectile_attack &attack, const projectile &proj_arg,
                        const tripoint_bub_ms &source, const tripoint_bub_ms &target_arg,
                        const dispersion_sources &dispersion, Creature *origin, const vehicle *in_veh,
                        const weakpoint_attack &wp_attack )
{
    map *const here =
        ( origin != nullptr && origin->world() != nullptr &&
          origin->world()->active_map_context() != nullptr ) ?
        &origin->world()->current_map() :
        ( ( g != nullptr && g->runtime().active_map_context() != nullptr ) ?
          &g->runtime().current_map() : nullptr );
    projectile_attack( attack, proj_arg, here, source, target_arg, dispersion,
                       origin, in_veh, wp_attack );
}

void apply_ammo_effects( Creature *source, const tripoint_bub_ms &p,
                         const std::set<ammo_effect_str_id> &effects, const int dealt_damage )
{
    ccb::sim::WorldRuntime *const wr =
        ( source != nullptr && source->world() != nullptr ) ? source->world() :
        ( g != nullptr ? &g->runtime() : nullptr );
    apply_ammo_effects( wr, source, p, effects, dealt_damage );
}

namespace spell_effect
{

std::set<tripoint_bub_ms> spell_effect_blast( const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    const ::map *const here =
        ( g != nullptr && g->runtime().active_map_context() != nullptr ) ?
        &g->runtime().current_map() : nullptr;
    return spell_effect_blast( here, params, source, target );
}

std::set<tripoint_bub_ms> spell_effect_cone( const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    const ::map *const here =
        ( !params.ignore_walls && g != nullptr && g->runtime().active_map_context() != nullptr ) ?
        &g->runtime().current_map() : nullptr;
    return spell_effect_cone( here, params, source, target );
}

std::set<tripoint_bub_ms> spell_effect_line( const override_parameters &params,
        const tripoint_bub_ms &source, const tripoint_bub_ms &target )
{
    const ::map *const here =
        ( !params.ignore_walls && g != nullptr && g->runtime().active_map_context() != nullptr ) ?
        &g->runtime().current_map() : nullptr;
    return spell_effect_line( here, params, source, target );
}

} // namespace spell_effect

bool you_know_where_you_are()
{
    return you_know_where_you_are( g != nullptr ? &g->runtime() : nullptr );
}

void mapgen_place_zone( tripoint_abs_ms const &start, tripoint_abs_ms const &end,
                        zone_type_id const &type,
                        faction_id const &fac, std::string const &name, std::string const &filter )
{
    map *const pmap =
        ( g != nullptr && g->runtime().active_map_context() != nullptr ) ?
        &g->runtime().current_map() : nullptr;
    mapgen_place_zone( start, end, type, fac, name, filter, pmap );
}

namespace cata_mp
{

bool is_client_mode()
{
    const auto *client = current_client_connection();
    return client && client->enabled();
}

void set_client_mode( bool enabled )
{
    if( auto *client = current_client_connection() ) {
        client->set_enabled( enabled );
    }
}

bool client_connect( const std::string &host, uint16_t port, const std::string &name,
                     const std::string &password, const std::string &version )
{
    auto *client = current_client_connection();
    if( !client || get_active_server() || !client->connect( host, port, name, password, version ) ) {
        return false;
    }
    const std::string welcome = client->welcome();
    std::map<std::string, std::string> fields;
    read_handshake( welcome, fields );
    mp_set_client_host_world_name( fields["world"] );
    mp_set_client_host_player_name( fields["host_name"] );
    mp_store_pending_welcome( welcome );
    return true;
}

std::string client_connect_error()
{
    const auto *client = current_client_connection();
    if( get_active_server() ) {
        return "Stop hosting before joining another world";
    }
    return client ? client->error() : "No active application session";
}

std::string client_identity_scope()
{
    const auto *client = current_client_connection();
    return client ? client->identity_scope() : std::string();
}

void client_send_join( const player_credentials &player )
{
    if( auto *client = current_client_connection() ) {
        client->send_join( player );
    }
}

bool client_join_is_sent()
{
    const auto *client = current_client_connection();
    return client && client->join_is_sent();
}

void client_send( const std::string &json )
{
    if( auto *client = current_client_connection() ) {
        client->send( json );
    }
}

bool client_recv_pop( std::string &out )
{
    auto *client = current_client_connection();
    return client && client->recv_pop( out );
}

} // namespace cata_mp
