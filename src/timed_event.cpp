#include "timed_event.h"

#include <calendar.h>
#include <point.h>
#include <submap.h>
#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "avatar_action.h"
#include "character.h"
#include "coordinates.h"
#include "debug.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "game.h"
#include "magic.h"
#include "map.h"
#include "map_extras.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapgen_functions.h"
#include "mapgendata.h"
#include "mdarray.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "rng.h"
#include "sim/world/world_runtime.h"
#include "sounds.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "worldfactory.h"

static const itype_id itype_petrified_eye( "petrified_eye" );
static const map_extra_id map_extra_mx_dsa_alrp( "mx_dsa_alrp" );
static const mod_id MOD_INFORMATION_aftershock_exoplanet( "aftershock_exoplanet" );
static const mod_id MOD_INFORMATION_catalegacy_future( "catalegacy_future" );
static const morale_type morale_scream( "morale_scream" );
static const mtype_id mon_afs_copbot( "mon_afs_copbot" );
static const mtype_id mon_afs_riotbot( "mon_afs_riotbot" );
static const mtype_id mon_amigara_horror( "mon_amigara_horror" );
static const mtype_id mon_dark_wyrm( "mon_dark_wyrm" );
static const mtype_id mon_dermatik( "mon_dermatik" );
static const mtype_id mon_dsa_alien_dispatch( "mon_dsa_alien_dispatch" );
static const mtype_id mon_fcl_copbot( "mon_fcl_copbot" );
static const mtype_id mon_fcl_riotbot( "mon_fcl_riotbot" );
static const mtype_id mon_sewer_snake( "mon_sewer_snake" );
static const mtype_id mon_spider_cellar_giant( "mon_spider_cellar_giant" );
static const mtype_id mon_spider_widow_giant( "mon_spider_widow_giant" );
static const spell_id spell_dks_summon_alrp( "dks_summon_alrp" );
static const ter_str_id ter_t_fault( "t_fault" );
static const ter_str_id ter_t_grate( "t_grate" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );
static const ter_str_id ter_t_root_wall( "t_root_wall" );
static const ter_str_id ter_t_stairs_down( "t_stairs_down" );
static const ter_str_id ter_t_underbrush( "t_underbrush" );
static const ter_str_id ter_t_water_dp( "t_water_dp" );
static const ter_str_id ter_t_water_sh( "t_water_sh" );

time_point timed_event_due_time( const time_point &now,
                                 const time_duration &delay,
                                 const time_duration &phase_offset )
{
    // Keep the native turn formula exact where representable.  Widen before
    // adding the base turn, delay, and phase offset so signed overflow is
    // defined at this scheduling boundary without changing other calendar math.
    const std::int64_t due_turn =
        static_cast<std::int64_t>( to_turn<int>( now ) ) +
        static_cast<std::int64_t>( to_turns<int>( delay ) ) +
        static_cast<std::int64_t>( to_turns<int>( phase_offset ) );
    if( due_turn > std::numeric_limits<int>::max() ) {
        return time_point::from_turn( std::numeric_limits<int>::max() );
    }
    if( due_turn < std::numeric_limits<int>::min() ) {
        return time_point::from_turn( std::numeric_limits<int>::min() );
    }
    return time_point::from_turn( static_cast<int>( due_turn ) );
}

timed_event::timed_event( timed_event_type e_t, const time_point &w, int f_id, tripoint_abs_ms p,
                          int s, std::string key )
    : type( e_t )
    , when( w )
    , faction_id( f_id )
    , map_square( p )
    , strength( s )
    , key( std::move( key ) )
{
    map_point = project_to<coords::sm>( map_square );
}

timed_event::timed_event( timed_event_type e_t, const time_point &w, int f_id, tripoint_abs_ms p,
                          int s, std::string s_id, std::string key )
    : type( e_t )
    , when( w )
    , faction_id( f_id )
    , map_square( p )
    , strength( s )
    , string_id( std::move( s_id ) )
    , key( std::move( key ) )
{
    map_point = project_to<coords::sm>( map_square );
}

timed_event::timed_event( timed_event_type e_t, const time_point &w, int f_id, tripoint_abs_ms p,
                          int s, std::string s_id, submap sr, std::string key )
    : type( e_t )
    , when( w )
    , faction_id( f_id )
    , map_square( p )
    , strength( s )
    , string_id( std::move( s_id ) )
    , key( std::move( key ) )
    , revert( std::move( sr ) )
{
    map_point = project_to<coords::sm>( map_square );
}

timed_event::timed_event( timed_event_type e_t, const time_point &w, const tripoint_abs_ms &p,
                          const explosion_data explos_data )
    : type( e_t )
    , when( w )
    , faction_id( -1 )
    , map_square( p )
    , strength( -1 )
{
    map_point = project_to<coords::sm>( map_square );
    expl_data = explos_data;
}


namespace
{

void actualize_robot_attack( const timed_event &ev, avatar &player_character )
{
    const tripoint_abs_sm u_pos = player_character.pos_abs_sm();
    if( rl_dist( u_pos, ev.map_point ) > 4 ) {
        return;
    }
    int mod_load_type = 0;
    ccb::sim::WorldRuntime *rt = player_character.world() != nullptr ? player_character.world() :
                                 ( g != nullptr ? &g->runtime() : nullptr );
    if( WORLD *cur = rt != nullptr ? rt->current_world() : nullptr ) {
        for( const mod_id &mod : cur->active_mod_order ) {
            if( mod == MOD_INFORMATION_aftershock_exoplanet && mod_load_type == 0 ) {
                mod_load_type = 1;
            }
            if( mod == MOD_INFORMATION_catalegacy_future ) {
                mod_load_type = 2;
            }
        }
    }
    if( mod_load_type > 0 ) {
        const mtype_id &robot_type = ccb::sim::random::chance( rt,
                                     2 ) ? ( mod_load_type == 1 ? mon_afs_copbot : mon_fcl_copbot )
                                     : ( mod_load_type == 1 ? mon_afs_riotbot : mon_fcl_riotbot );

        ( rt != nullptr ? rt : &g->runtime() )->events()->send<event_type::becomes_wanted>
        ( player_character.getID() );
        point rob( u_pos.x() > ev.map_point.x() ? 0 - SEEX * 2 : SEEX * 4,
                   u_pos.y() > ev.map_point.y() ? 0 - SEEY * 2 : SEEY * 4 );
        tripoint_bub_ms rob_final( tripoint( rob, u_pos.z() ) );

        g->place_critter_at( robot_type, rob_final );
    }
}

void actualize_spawn_wyrms( avatar &player_character, map &here, const tripoint_bub_ms &pos )
{
    if( here.get_abs_sub().z() >= 0 ) {
        return;
    }
    ( here.world() != nullptr ? here.world() : &g->runtime() )->memorial()->add(
        pgettext( "memorial_male", "Drew the attention of more dark wyrms!" ),
        pgettext( "memorial_female", "Drew the attention of more dark wyrms!" ) );

    // 50% chance to spawn a dark wyrm near every orifice on the level.
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        if( here.ter( p ) == ter_id( "t_orifice" ) ) {
            g->place_critter_around( mon_dark_wyrm, p, 1 );
        }
    }

    // You could drop the flag, you know.
    if( player_character.has_amount( itype_petrified_eye, 1 ) ) {
        sounds::sound( pos, MAX_VIEW_DISTANCE, sounds::sound_t::alert,
                       _( "a tortured scream!" ),
                       false,
                       "shout",
                       "scream_tortured" );
        if( !player_character.is_deaf() ) {
            ccb::sim::messages::push( player_character.world(),
                                      _( "The eye you're carrying lets out a tortured scream!" ) );
            player_character.add_morale( morale_scream, -15, 0, 30_minutes, 30_seconds );
        }
    }
}

void actualize_amigara( map &here, const tripoint_bub_ms &pos )
{
    ( here.world() != nullptr ? here.world() :
      &g->runtime() )->events()->send<event_type::angers_amigara_horrors>();
    int num_horrors = ccb::sim::random::range( here.world(),  3, 5 );
    std::optional<tripoint_bub_ms> fault_point;
    bool horizontal = false;
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        if( here.ter( p ) == ter_t_fault ) {
            fault_point = p;
            horizontal = here.ter( p + tripoint::east ) == ter_t_fault ||
                         here.ter( p + tripoint::west ) == ter_t_fault;
            break;
        }
    }
    for( int i = 0; fault_point && i < num_horrors; i++ ) {
        for( int tries = 0; tries < 10; ++tries ) {
            tripoint_bub_ms monp = pos;
            if( horizontal ) {
                monp.x() = ccb::sim::random::range( here.world(),  fault_point->x(),
                                                    fault_point->x() + 2 * SEEX - 8 );
                for( int n = -1; n <= 1; n++ ) {
                    if( here.ter( point_bub_ms( monp.x(), fault_point->y() + n ) ) == ter_t_rock_floor ) {
                        monp.y() = fault_point->y() + n;
                    }
                }
            } else {
                // Vertical fault
                monp.y() = ccb::sim::random::range( here.world(),  fault_point->y(),
                                                    fault_point->y() + 2 * SEEY - 8 );
                for( int n = -1; n <= 1; n++ ) {
                    if( here.ter( point_bub_ms( fault_point->x() + n, monp.y() ) ) == ter_t_rock_floor ) {
                        monp.x() = fault_point->x() + n;
                    }
                }
            }
            if( g->place_critter_at( mon_amigara_horror, monp ) ) {
                break;
            }
        }
    }
}

void actualize_temple_flood( avatar &player_character, map &here, const tripoint_bub_ms &pos )
{
    bool flooded = false;

    cata::mdarray<ter_id, point_bub_ms> flood_buf;
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        flood_buf[p.x()][p.y()] = here.ter( p );
    }
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        if( here.ter( p ) == ter_t_water_sh ) {
            bool deepen = false;
            for( const tripoint_bub_ms &w : points_in_radius( p, 1 ) ) {
                if( here.ter( w ) == ter_t_water_dp ) {
                    deepen = true;
                    break;
                }
            }
            if( deepen ) {
                flood_buf[p.x()][p.y()] = ter_t_water_dp;
                flooded = true;
            }
        } else if( here.ter( p ) == ter_t_rock_floor ) {
            bool flood = false;
            for( const tripoint_bub_ms &w : points_in_radius( p, 1 ) ) {
                const ter_id &t = here.ter( w );
                if( t == ter_t_water_dp || t == ter_t_water_sh ) {
                    flood = true;
                    break;
                }
            }
            if( flood ) {
                flood_buf[p.x()][p.y()] = ter_t_water_sh;
                flooded = true;
            }
        }
    }
    if( !flooded ) {
        // We finished flooding the entire chamber!
        return;
    }
    // Check if we should print a message
    if( flood_buf[pos.x()][pos.y()] != here.ter( pos ) ) {
        if( flood_buf[pos.x()][pos.y()] == ter_t_water_sh ) {
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "Water quickly floods up to your knees." ) );
            ( here.world() != nullptr ? here.world() : &g->runtime() )->memorial()->add(
                pgettext( "memorial_male", "Water level reached knees." ),
                pgettext( "memorial_female", "Water level reached knees." ) );
        } else {
            // Must be deep water!
            ccb::sim::messages::push( player_character.world(),  m_warning,
                                      _( "Water fills nearly to the ceiling!" ) );
            ( here.world() != nullptr ? here.world() : &g->runtime() )->memorial()->add(
                pgettext( "memorial_male", "Water level reached the ceiling." ),
                pgettext( "memorial_female", "Water level reached the ceiling." ) );
            avatar_action::swim( here, player_character, pos );
        }
    }
    // flood_buf is filled with correct tiles; now copy them back to here
    for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
        here.ter_set( p, flood_buf[p.x()][p.y()] );
    }
    ( here.world() != nullptr ? here.world() : &g->runtime() )->timed_events()->add(
        timed_event_type::TEMPLE_FLOOD,
        calendar::now( player_character.world() ) + ccb::sim::random::range( player_character.world(),
                2_turns, 3_turns ) );
}

void actualize_dsa_alrp_summon( const timed_event &ev, avatar &player_character, map &here )
{
    const tripoint_abs_sm u_pos = player_character.pos_abs_sm();
    if( rl_dist( u_pos, ev.map_point ) <= 4 ) {
        const tripoint_bub_ms spot = here.get_bub( project_to<coords::ms>( ev.map_point ) );
        monster dispatcher( mon_dsa_alien_dispatch );
        fake_spell summoning( spell_dks_summon_alrp, true, 12 );
        summoning.get_spell( player_character ).cast_all_effects( dispatcher, spot );
    } else {
        const tripoint_abs_omt omt_point = project_to<coords::omt>( ev.map_point );
        ccb::sim::WorldRuntime *rt = here.world() != nullptr ? here.world() :
                                     ( player_character.world() != nullptr ? player_character.world() :
                                       ( g != nullptr ? &g->runtime() : nullptr ) );
        tinymap mx_map( rt );
        mx_map.load( omt_point, false );
        MapExtras::apply_function( map_extra_mx_dsa_alrp, mx_map, omt_point );
        g->load_npcs();
        here.invalidate_map_cache( ev.map_point.z() );
    }
}

} // namespace

void timed_event::actualize()
{
    avatar &player_character = g->runtime().u();
    map &here = ( player_character.world() != nullptr &&
                  player_character.world()->active_map_context() != nullptr ) ?
                player_character.world()->current_map() : g->runtime().current_map();
    const tripoint_bub_ms pos = player_character.pos_bub( here );
    ccb::sim::WorldRuntime *rt = here.world() != nullptr ? here.world() :
                                 ( g != nullptr ? &g->runtime() : nullptr );
    map *bubble = here.world() != nullptr ? &here.bubble_map() :
                  ( rt != nullptr ? rt->primary_map() : nullptr );

    switch( type ) {
        case timed_event_type::HELP:
            debugmsg( "Currently disabled while NPC and monster factions are being rewritten." );
            break;

        case timed_event_type::ROBOT_ATTACK:
            actualize_robot_attack( *this, player_character );
            break;

        case timed_event_type::SPAWN_WYRMS:
            actualize_spawn_wyrms( player_character, here, pos );
            break;

        case timed_event_type::AMIGARA:
            actualize_amigara( here, pos );
            break;

        case timed_event_type::ROOTS_DIE:
            ( here.world() != nullptr ? here.world() :
              &g->runtime() )->events()->send<event_type::destroys_triffid_grove>();
            for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
                if( here.ter( p ) == ter_t_root_wall && ccb::sim::random::chance( rt,  3 ) ) {
                    here.ter_set( p, ter_t_underbrush );
                }
            }
            break;

        case timed_event_type::TEMPLE_OPEN: {
            ( here.world() != nullptr ? here.world() :
              &g->runtime() )->events()->send<event_type::opens_temple>();
            bool saw_grate = false;
            for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
                if( here.ter( p ) == ter_t_grate ) {
                    here.ter_set( p, ter_t_stairs_down );
                    if( !saw_grate && player_character.sees( here, p ) ) {
                        saw_grate = true;
                    }
                }
            }
            if( saw_grate ) {
                ccb::sim::messages::push( rt,  _( "The nearby grates open to reveal a staircase!" ) );
            }
        }
        break;

        case timed_event_type::TEMPLE_FLOOD:
            actualize_temple_flood( player_character, here, pos );
            break;

        case timed_event_type::TEMPLE_SPAWN: {
            static const std::array<mtype_id, 4> temple_monsters = { {
                    mon_sewer_snake, mon_dermatik, mon_spider_widow_giant, mon_spider_cellar_giant
                }
            };
            const mtype_id &montype = random_entry( rt,  temple_monsters );
            g->place_critter_around( montype, pos, 2 );
        }
        break;

        case timed_event_type::EXPLOSION: {
            explosion_handler::explosion( &player_character, here.get_bub( map_square ),
                                          expl_data );
        }
        break;

        case timed_event_type::DSA_ALRP_SUMMON:
            actualize_dsa_alrp_summon( *this, player_character, here );
            break;

        case timed_event_type::TRANSFORM_RADIUS: {
            map tm;
            tm.bind_world( rt );
            tm.load( project_to<coords::sm>( map_square - point{ strength, strength} ), false );
            tm.transform_radius( ter_furn_transform_id( string_id ), strength,
                                 map_square );
            break;
        }
        case timed_event_type::UPDATE_MAPGEN:
            run_mapgen_update_func(
                update_mapgen_id( string_id ), project_to<coords::omt>( map_point ), {}, nullptr );
            set_queued_points( rt != nullptr ? *rt : g->runtime() );
            if( bubble != nullptr ) {
                bubble->invalidate_map_cache( map_point.z() );
            }
            break;

        case timed_event_type::REVERT_SUBMAP: {
            if( rt != nullptr && rt->submaps() != nullptr ) {
                if( submap *sm = rt->submaps()->lookup_submap( map_point ) ) {
                    sm->revert_submap( revert );
                }
            }
            if( bubble != nullptr ) {
                bubble->invalidate_map_cache( map_point.z() );
            }
            break;
        }

        default:
            // Nothing happens for other events
            break;
    }
}

void timed_event::per_turn()
{
    ccb::sim::WorldRuntime &rt = g->runtime();
    Character &player_character = rt.player();
    map &here = ( player_character.world() != nullptr &&
                  player_character.world()->active_map_context() != nullptr ) ?
                player_character.world()->current_map() : g->runtime().current_map();
    const ccb::sim::WorldRuntime &clock_rt = player_character.world() != nullptr ?
            *player_character.world() : rt;
    switch( type ) {

        case timed_event_type::SPAWN_WYRMS:
            if( here.get_abs_sub().z() >= 0 ) {
                when -= 1_turns;
                return;
            }
            if( calendar::once_every( clock_rt, time_duration::from_seconds( ccb::sim::random::range( &rt,  2,
                                      3 ) ) ) &&
                !player_character.is_deaf() ) {
                ccb::sim::messages::push( &rt,  m_warning,
                                          _( "You hear screeches from the rock above and around you!" ) );
            }
            break;

        case timed_event_type::AMIGARA:
            if( calendar::once_every( clock_rt, time_duration::from_seconds( ccb::sim::random::range( &rt,  2,
                                      3 ) ) ) ) {
                ccb::sim::messages::push( &rt,  m_warning, _( "The entire cavern shakes!" ) );
            }
            break;

        case timed_event_type::AMIGARA_WHISPERS: {
            bool faults = false;
            for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
                if( here.ter( p ) == ter_t_fault ) {
                    faults = true;
                    break;
                }
            }

            if( calendar::once_every( clock_rt, time_duration::from_seconds( 10 ) ) && faults ) {
                ccb::sim::messages::push( &rt,  m_info, _( "You hear someone whispering \"%s\"" ),
                                          SNIPPET.random_from_category( "amigara_whispers", &rt ).value_or( translation() ) );
            }
        }
        break;

        case timed_event_type::TEMPLE_OPEN:
            if( calendar::once_every( clock_rt, time_duration::from_seconds( ccb::sim::random::range( &rt,  2,
                                      3 ) ) ) ) {
                ccb::sim::messages::push( &rt,  m_warning, _( "The earth rumbles." ) );
            }
            break;

        default:
            // Nothing happens for other events
            break;
    }
}

void timed_event_manager::process()
{
    for( auto it = events.begin(); it != events.end(); ) {
        it->per_turn();
        if( it->when <= calendar::now( world() ) ) {
            it->actualize();
            it = events.erase( it );
        } else {
            ++it;
        }
    }
}

void timed_event_manager::add( timed_event_type type, const time_point &when,
                               const int faction_id, int strength, const std::string &key )
{
    add( type, when, faction_id, g->runtime().player().pos_abs(), strength, "", key );
}

void timed_event_manager::add( timed_event_type type, const time_point &when,
                               const int faction_id,
                               const tripoint_abs_ms &where,
                               int strength, const std::string &key )
{
    events.emplace_back( type, when, faction_id, where, strength, key );
}

void timed_event_manager::add( timed_event_type type, const time_point &when,
                               const int faction_id,
                               const tripoint_abs_ms &where,
                               int strength, const std::string &string_id,
                               const std::string &key )
{
    events.emplace_back( type, when, faction_id, where, strength, string_id, key );
}

void timed_event_manager::add( timed_event_type type, const time_point &when,
                               const tripoint_abs_ms &where, const explosion_data expl_data )
{
    events.emplace_back( type, when, where, expl_data );
}

void timed_event_manager::add( timed_event_type type, const time_point &when,
                               const int faction_id,
                               const tripoint_abs_ms &where,
                               int strength, const std::string &string_id, submap sr,
                               const std::string &key )
{
    events.emplace_back( type, when, faction_id, where, strength, string_id, std::move( sr ), key );
}

bool timed_event_manager::queued( const timed_event_type type ) const
{
    return const_cast<timed_event_manager &>( *this ).get( type ) != nullptr;
}

timed_event *timed_event_manager::get( const timed_event_type type )
{
    for( timed_event &e : events ) {
        if( e.type == type ) {
            return &e;
        }
    }
    return nullptr;
}

timed_event *timed_event_manager::get( const timed_event_type type, const std::string &key )
{
    for( timed_event &e : events ) {
        if( e.type == type && e.key == key ) {
            return &e;
        }
    }
    return nullptr;
}

std::list<timed_event> const &timed_event_manager::get_all() const
{
    return events;
}

void timed_event_manager::set_all( const std::string &key, time_duration time_in_future )
{
    const time_point now = calendar::now( world() );
    for( timed_event &e : events ) {
        if( e.key == key ) {
            // This retimes matching events; zero and negative delays remain valid.
            e.when = timed_event_due_time( now, time_in_future, 0_seconds );
        }
    }
}

bool you_know_where_you_are()
{
    return g == nullptr || g->runtime().timed_events() == nullptr ||
           !g->runtime().timed_events()->get( timed_event_type::OVERRIDE_PLACE );
}
