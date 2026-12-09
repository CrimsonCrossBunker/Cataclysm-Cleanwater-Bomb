#include "domains/missions/mission.h" // IWYU pragma: associated

#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <set>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/character/character_action_guard.h"
#include "domains/computer/computer.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "item.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translations.h"

static const furn_str_id furn_f_bed( "f_bed" );
static const furn_str_id furn_f_console( "f_console" );
static const furn_str_id furn_f_console_broken( "f_console_broken" );
static const furn_str_id furn_f_dresser( "f_dresser" );

static const itype_id itype_safe_box( "safe_box" );
static const itype_id itype_software_medical( "software_medical" );
static const itype_id itype_software_useless( "software_useless" );
static const itype_id itype_usb_drive( "usb_drive" );

static const mission_type_id
mission_MISSION_GET_ZOMBIE_BLOOD_ANAL( "MISSION_GET_ZOMBIE_BLOOD_ANAL" );

static const npc_class_id NC_DOCTOR( "NC_DOCTOR" );

static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_wall_metal( "t_wall_metal" );

namespace
{
constexpr int local_mission_range = 20000 / ( 2 * SEEX );

tripoint_abs_omt find_local_om_ter( overmapbuffer &omb, tripoint_abs_omt origin,
                                    const std::string &omter )
{
    origin.z() = 0;
    const tripoint_abs_omt place = omb.find_closest( origin, omter, local_mission_range, false );
    if( !place.is_invalid() && rl_dist( origin, place ) > local_mission_range ) {
        return tripoint_abs_omt::invalid;
    }
    return place;
}
} // namespace

/* These functions are responsible for making changes to the game at the moment
 * the mission is accepted by the player.  They are also responsible for
 * updating *miss with the target and any other important information.
 */

void mission_start::standard( mission *, Character & )
{
}

void mission_start::kill_nemesis( mission *miss, Character &who )
{
    const int quest_id = miss->get_id();
    const std::size_t generation = miss->identity_generation();
    const character_action_guard owner( who );
    ccb::sim::WorldRuntime *const wr =
        ( miss != nullptr && miss->world() != nullptr ) ? miss->world() : who.world();
    const auto live = [&]() {
        const mission *current = ( wr != nullptr && wr->missions() != nullptr ) ?
                                 wr->missions()->find( quest_id, true ) : nullptr;
        return owner && current == miss && current->identity_generation() == generation &&
               current->in_progress() && current->get_assigned_player_id() == who.getID();
    };
    if( !live() ) {
        return;
    }
    // Pick an area for the nemesis to spawn

    // Force z = 0 for overmapbuffer::find_random. (spawning on a rooftop is valid!)
    const tripoint_abs_omt center = { who.pos_abs_omt().xy(), 0 };
    tripoint_abs_omt site = tripoint_abs_omt::invalid;

    static const std::array<float, 3> attempts_multipliers {1.0f, 1.5f, 2.f};

    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    size_t attempt = 0;
    do {
        if( attempt++ >= attempts_multipliers.size() ) {
            debugmsg( "Failed adding a nemesis mission" );
            return;
        }
        int range = ccb::sim::random::range( who.world(),  40, 80 ) * attempts_multipliers[attempt - 1];
        overmapbuffer &omb = *wr->overmaps();
        site = omb.find_random( center, "field", range, false );
        if( !live() ) {
            return;
        }
    } while( site.is_invalid() );
    wr->overmaps()->add_nemesis( site, quest_id );
}

/*
 * Find a location to place a computer.  In order, prefer:
 * 1) Broken consoles.
 * 2) Corners or coords adjacent to a bed/dresser? (this logic may be flawed, dates from Whales in 2011)
 * 3) A spot near the center of the tile that is not a console
 * 4) A random spot near the center of the tile.
 */
static tripoint_omt_ms find_potential_computer_point( const tinymap &compmap )
{
    constexpr int rng_x_min = 10;
    constexpr int rng_x_max = SEEX * 2 - 11;
    constexpr int rng_y_min = 10;
    constexpr int rng_y_max = SEEY * 2 - 11;
    static_assert( rng_x_min <= rng_x_max && rng_y_min <= rng_y_max, "invalid randomization range" );
    std::vector<tripoint_omt_ms> broken;
    std::vector<tripoint_omt_ms> potential;
    std::vector<tripoint_omt_ms> last_resort;
    for( const tripoint_omt_ms &p : compmap.points_on_zlevel() ) {
        const furn_id &f = compmap.furn( p );
        if( f == furn_f_console_broken ) {
            broken.emplace_back( p );
        } else if( broken.empty() && compmap.ter( p ) == ter_t_floor &&
                   f == furn_str_id::NULL_ID() ) {
            for( const tripoint_omt_ms &p2 : compmap.points_in_radius( p, 1 ) ) {
                const furn_id &f = compmap.furn( p2 );
                if( f == furn_f_bed || f == furn_f_dresser ) {
                    potential.emplace_back( p );
                    break;
                }
            }
            int wall = 0;
            for( const tripoint_omt_ms &p2 : compmap.points_in_radius( p, 1 ) ) {
                if( compmap.has_flag_ter( ter_furn_flag::TFLAG_WALL, p2 ) ) {
                    wall++;
                }
            }
            if( wall == 5 ) {
                if( compmap.is_last_ter_wall( true, point_omt_ms( p.xy() ), { SEEX * 2, SEEY * 2 },
                                              direction::NORTH ) &&
                    compmap.is_last_ter_wall( true, point_omt_ms( p.xy() ), { SEEX * 2, SEEY * 2 }, direction::SOUTH )
                    &&
                    compmap.is_last_ter_wall( true, point_omt_ms( p.xy() ), { SEEX * 2, SEEY * 2 }, direction::WEST ) &&
                    compmap.is_last_ter_wall( true, point_omt_ms( p.xy() ), { SEEX * 2, SEEY * 2 },
                                              direction::EAST ) ) {
                    potential.emplace_back( p );
                }
            }
        } else if( broken.empty() && potential.empty() && p.x() >= rng_x_min && p.x() <= rng_x_max
                   && p.y() >= rng_y_min && p.y() <= rng_y_max && compmap.furn( p ) != furn_f_console ) {
            last_resort.emplace_back( p );
        }
    }
    std::vector<tripoint_omt_ms> *used = &broken;
    if( used->empty() ) {
        used = &potential;
    }
    if( used->empty() ) {
        used = &last_resort;
    }
    // if there's no possible location, then we have to overwrite an existing console...
    const tripoint_omt_ms fallback( ccb::sim::random::range( compmap.world(),  rng_x_min, rng_x_max ),
                                    ccb::sim::random::range( compmap.world(),  rng_y_min, rng_y_max ),
                                    compmap.get_abs_sub().z() );
    return random_entry( compmap.world(),  *used, fallback );
}

void mission_start::place_npc_software( mission *miss, Character &who )
{
    ccb::sim::WorldRuntime *const wr =
        ( miss != nullptr && miss->world() != nullptr ) ? miss->world() : who.world();
    npc *dev = ( wr != nullptr && wr->creatures() != nullptr ) ?
               wr->creatures()->find_npc( miss->npc_id ) : nullptr;
    if( dev == nullptr ) {
        debugmsg( "Couldn't find NPC!  %d", miss->npc_id.get_value() );
        return;
    }
    const character_action_guard owner( who );
    const character_action_guard giver( *dev );
    const int mission_id = miss->get_id();
    const std::size_t generation = miss->identity_generation();
    who.i_add( item( itype_usb_drive, calendar::turn_zero ) );
    if( !owner || !giver || wr == nullptr || wr->missions() == nullptr ||
        wr->missions()->find( mission_id, true ) != miss ||
        miss->identity_generation() != generation ) {
        return;
    }
    who.add_msg_if_player( _( "%s gave you a USB drive." ), dev->get_name() );

    std::string type = "house";

    if( dev->myclass == NC_DOCTOR ) {
        miss->item_id = itype_software_medical;
        static const std::set<std::string> pharmacies = { "s_pharm", "s_pharm_1" };
        type = random_entry( who.world(),  pharmacies );
        miss->follow_up = mission_MISSION_GET_ZOMBIE_BLOOD_ANAL;
    } else {
        miss->item_id = itype_software_useless;
    }

    cata_assert( wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    tripoint_abs_omt place;
    if( type == "house" ) {
        place = mission_util::random_house_in_closest_city( who );
    } else {
        place = find_local_om_ter( omb, dev->pos_abs_omt(), type );
        if( place.is_invalid() ) {
            place = mission_util::random_house_in_closest_city( who );
        }
    }
    miss->target = place;
    omb.reveal( place, 6 );

    tinymap compmap( wr );
    compmap.load( place, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *compmap.cast_to_map() );
    tripoint_omt_ms comppoint;

    oter_id oter = omb.ter( place );
    if( is_ot_match( "house", oter, ot_match_type::prefix ) ||
        is_ot_match( "s_pharm", oter, ot_match_type::prefix ) || oter.id().is_empty() ) {
        comppoint = find_potential_computer_point( compmap );
    }

    compmap.i_clear( comppoint );
    compmap.furn_set( comppoint, furn_f_console );
    computer *tmpcomp = compmap.add_computer( comppoint, string_format( _( "%s's Terminal" ),
        dev->get_name() ), 0 );
    tmpcomp->set_mission( miss->get_id() );
    tmpcomp->add_option( _( "Download Software" ), COMPACT_DOWNLOAD_SOFTWARE, 0 );
    compmap.save();
}

void mission_start::place_deposit_box( mission *miss, Character &who )
{
    ccb::sim::WorldRuntime *wr =
        ( miss != nullptr && miss->world() != nullptr ) ? miss->world() : who.world();
    npc *p = ( wr != nullptr && wr->creatures() != nullptr ) ?
             wr->creatures()->find_npc( miss->npc_id ) : nullptr;
    if( p == nullptr ) {
        debugmsg( "could not find mission NPC %d", miss->npc_id.get_value() );
        return;
    }
    // Npc joins you
    p->set_attitude( NPCATT_FOLLOW );
    if( p->world() != nullptr ) {
        wr = p->world();
    }
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    tripoint_abs_omt site = find_local_om_ter( omb, p->pos_abs_omt(), "bank" );
    if( site.is_invalid() ) {
        site = find_local_om_ter( omb, p->pos_abs_omt(), "office_tower_1" );
    }

    if( site.is_invalid() ) {
        site = p->pos_abs_omt();
        debugmsg( "Couldn't find a place for deposit box" );
    }

    miss->target = site;
    omb.reveal( site, 2 );

    tinymap compmap( wr );
    compmap.load( site, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *compmap.cast_to_map() );
    std::vector<tripoint_omt_ms> valid;
    for( const tripoint_omt_ms &p : compmap.points_on_zlevel() ) {
        if( compmap.ter( p ) == ter_t_floor ) {
            for( const tripoint_omt_ms &p2 : compmap.points_in_radius( p, 1 ) ) {
                if( compmap.ter( p2 ) == ter_t_wall_metal ) {
                    valid.push_back( p );
                    break;
                }
            }
        }
    }
    const tripoint_omt_ms fallback = rng_map_point<tripoint_omt_ms>( ( p != nullptr ? p->world() :
                                     nullptr ), 6, site.z() );
    const tripoint_omt_ms comppoint = random_entry( ( p != nullptr ? p->world() : nullptr ),  valid,
                                      fallback );
    compmap.spawn_item( comppoint, itype_safe_box );
    compmap.save();
}

void mission_start::find_safety( mission *miss, Character &who )
{
    const tripoint_abs_omt place = who.pos_abs_omt();
    for( int radius = 0; radius <= 20; radius++ ) {
        for( int dist = 0 - radius; dist <= radius; dist++ ) {
            int offset = ccb::sim::random::range( who.world(),  0,
                                                  3 ); // Randomizes the direction we check first
            for( int i = 0; i <= 3; i++ ) { // Which direction?
                tripoint_abs_omt check = place;
                switch( ( offset + i ) % 4 ) {
                    case 0:
                        check.x() += dist;
                        check.y() -= radius;
                        break;
                    case 1:
                        check.x() += dist;
                        check.y() += radius;
                        break;
                    case 2:
                        check.y() += dist;
                        check.x() -= radius;
                        break;
                    case 3:
                        check.y() += dist;
                        check.x() += radius;
                        break;
                }
                ccb::sim::WorldRuntime *const wr = who.world();
                cata_assert( wr != nullptr && wr->overmaps() != nullptr );
                overmapbuffer &omb = *wr->overmaps();
                if( omb.is_safe( check ) ) {
                    miss->target = check;
                    return;
                }
            }
        }
    }
    // Couldn't find safety; so just set the target to far away
    switch( ccb::sim::random::range( who.world(),  0, 3 ) ) {
        case 0:
            miss->target = place + point( -20, -20 );
            break;
        case 1:
            miss->target = place + point( -20, 20 );
            break;
        case 2:
            miss->target = place + point( 20, -20 );
            break;
        case 3:
            miss->target = place + point( 20, 20 );
            break;
    }
}

void mission_start::place_book( mission *, Character & )
{
}

void mission_start::reveal_refugee_center( mission *miss, Character &who )
{
    mission_target_params t;
    t.overmap_terrain = "refctr_S3e";
    t.overmap_special = "evac_center";
    t.mission_pointer = miss;
    t.search_range = 0;
    t.reveal_radius = 1;
    t.min_distance = 0;

    dialogue d( talker::create( who ), nullptr );
    std::optional<tripoint_abs_omt> target_pos = mission_util::assign_mission_target( t, d );

    if( !target_pos ) {
        who.add_msg_if_player( _( "You don't know where the address could be…" ) );
        return;
    }

    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const tripoint_abs_omt source_road = omb.find_closest(
            who.pos_abs_omt(), "road",
            3, false );
    const tripoint_abs_omt dest_road = omb.find_closest( *target_pos, "road", 3, false );

    if( omb.reveal_route( source_road, dest_road, 1, true ) ) {
        //reset the mission target to the refugee center entrance and reveal path from the road
        t.overmap_terrain = "refctr_S3e";
        t.reveal_radius = 3;
        target_pos = mission_util::assign_mission_target( t, d );
        const tripoint_abs_omt dest_refugee_center = omb.find_closest( *target_pos,
            "evac_center_18", 1, false );
        omb.reveal_route( dest_road, dest_refugee_center, 1, false );

        who.add_msg_if_player( _( "You mark the refugee center and the road that leads to it…" ) );
    } else {
        who.add_msg_if_player(
            _( "You mark the refugee center, but you have no idea how to get there by road…" ) );
    }
}
