#include "domains/movement/vertical_movement.h"
#include "domains/map/deployed_furniture.h"
#include "domains/map/map_lazy_z.h"
#include "domains/map/submap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

#include "domains/game/action.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/character/character_action_guard.h"
#include "domains/movement/climbing.h"
#include "domains/game/game_internal.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/mtype.h"
#include "domains/character/player_control.h"
#include "domains/map/line.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/weather.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"

#include "domains/movement/vertical_movement_internal.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static bool can_glide_from_ledge( const Character &who )
{
    return who.has_flag( json_character_flag( "GLIDE" ) ) ||
           who.has_flag( json_character_flag( "WING_GLIDE" ) ) ||
           ccb::domains::character::has_bodypart_with_flag( who,  json_character_flag( "WING_ARMS" ) );
}

std::optional<tripoint_abs_ms> ledge_peek_position( const Character &who, const map &here,
        const tripoint_abs_ms &ledge_position )
{
    if( !here.inbounds( ledge_position ) || !here.inbounds( who.pos_abs() ) ) {
        return std::nullopt;
    }
    const auto ledge = here.get_bub( ledge_position );
    const auto origin = who.pos_bub( here );
    if( ledge.z() != origin.z() || square_dist( ledge.xy(), origin.xy() ) != 1 ||
        !ccb::domains::maps::is_open_air( here,  ledge ) ||
        !ccb::domains::maps::valid_move( here,  origin, ledge, false, true ) ) {
        return std::nullopt;
    }
    auto where = ledge;
    auto below = where + tripoint::below;
    while( here.inbounds( below ) ) {
        if( &here == &here.bubble_map() ) {
            if( const submap *const probe_sm = here.unsafe_get_submap_at( below );
                probe_sm != nullptr && probe_sm->is_deferred_mapgen() ) {
                ccb::domains::maps::materialize_deferred_at_bub( here.bubble_map(), below );
            }
        }
        if( !ccb::domains::maps::valid_move( here,  where, below, false, true ) ) {
            break;
        }
        where = below;
        below += tripoint::below;
    }
    return where == ledge ? std::nullopt : std::make_optional( here.get_abs( where ) );
}

namespace ccb::internal::vertical_movement_split
{

bool is_yieldable_stair_occupant( const Creature &blocker )
{
    return blocker.yields_stairs_passage();
}

} // namespace ccb::internal::vertical_movement_split

std::vector<tripoint_abs_ms> peek_destinations( const Character &who, const map &here,
        int direction )
{
    std::vector<tripoint_abs_ms> result;
    const auto origin = who.pos_bub( here );
    if( !here.inbounds( origin ) || direction < -1 || direction > 1 ) {
        return result;
    }
    const auto append = [&]( const tripoint_bub_ms & p ) {
        if( here.inbounds( p ) && here.passable( p ) ) {
            result.push_back( here.get_abs( p ) );
        }
    };
    if( direction == 0 ) {
        for( const auto &p : here.points_in_radius( origin, 1 ) ) {
            append( p );
        }
        return result;
    }
    const tripoint_bub_ms vertical( origin.xy(), origin.z() + direction );
    if( !here.inbounds( vertical ) || who.has_flag( json_character_flag( "CANNOT_MOVE" ) ) ||
        who.is_mounted() ) {
        return result;
    }
    if( const auto ladder = ccb::domains::maps::vehicle_ladder_destination( here,  origin,
                            direction ) ) {
        append( *ladder );
        return result;
    }
    if( who.body_state().in_vehicle || ccb::domains::maps::has_vehicle_ladder_at( here,  origin ) ) {
        return result;
    }
    const auto stairs_flag = direction > 0 ? ter_furn_flag::TFLAG_GOES_UP :
                             ter_furn_flag::TFLAG_GOES_DOWN;
    if( here.has_flag( stairs_flag, origin ) ) {
        if( const submap *const probe_sm = here.unsafe_get_submap_at( vertical );
            probe_sm != nullptr && probe_sm->is_deferred_mapgen() &&
            &here == &here.bubble_map() ) {
            ccb::domains::maps::materialize_deferred_at_bub( here.bubble_map(), vertical );
        }
        ccb::sim::WorldRuntime *const wr = who.world();
        cata_assert( wr != nullptr );
        if( const auto stairs = ccb::domains::game::find_stairs( *wr, here, vertical.z(), origin ) ) {
            const Creature *blocker = wr->creatures() != nullptr ?
                                      wr->creatures()->creature_at( *stairs ) :
                                      nullptr;
            if( !blocker || blocker == &who ||
                ccb::internal::vertical_movement_split::is_yieldable_stair_occupant( *blocker ) ) {
                append( *stairs );
            }
        }
        return result;
    }
    if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, origin ) &&
        here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, vertical ) &&
        ccb::domains::maps::valid_move( here,  origin, vertical, false, true ) ) {
        append( vertical );
        return result;
    }
    if( direction < 0 || ccb::domains::maps::has_floor_or_support( here,  vertical ) ) {
        return result;
    }
    const bool flying = who.has_flag( json_character_flag( "CLIMB_FLYING" ) );
    const bool ladder = here.has_flag( ter_furn_flag::TFLAG_LADDER, origin );
    const auto weapon = who.get_wielded_item();
    if( !flying && !ladder && ( ccb::domains::character::get_working_arm_count( who ) < 1 ||
                                ( weapon && ccb::domains::items::is_two_handed( *( weapon ),  who ) ) ) ) {
        return result;
    }
    bool adjacent_climb = false;
    for( const auto &p : here.points_in_radius( origin, 2 ) ) {
        adjacent_climb |= here.has_flag( ter_furn_flag::TFLAG_CLIMB_ADJACENT, p );
    }
    if( flying || adjacent_climb ||
        ccb::domains::character::climbing_cost( who,  origin, vertical ) > 0 ||
        who.has_flag( json_character_flag( "CLIMB_NO_LADDER" ) ) ||
        who.has_flag( json_character_flag( "WALL_CLING" ) ) ) {
        for( const auto &p : climb_up_destinations( who, here, vertical ) ) {
            append( p );
        }
    }
    return result;
}

vertical_move_prompt make_peek_prompt( const Character &who, const map &here, int direction )
{
    vertical_move_prompt prompt;
    prompt.origin = who.pos_abs();
    prompt.title = _( "Peek where?" );
    for( const auto &p : peek_destinations( who, here, direction ) ) {
        vertical_move_option option;
        option.selection.origin = prompt.origin;
        option.selection.target = p;
        option.selection.direction = direction;
        option.selection.action = "peek";
        option.label = direction_name( direction_from( who.pos_bub( here ).xy(), here.get_bub( p ).xy() ) );
        prompt.options.push_back( std::move( option ) );
    }
    return prompt;
}

vertical_move_prompt make_ledge_move_prompt( Character &who, map &here,
        const tripoint_bub_ms &ledge )
{
    const restore_on_out_of_scope restore_rng( ccb::sim::random::engine( who.world() ) );
    auto prompt = make_climb_down_prompt( who, here, ledge );
    prompt.title = _( "There is a ledge here.  What do you want to do?" );
    const auto pos = who.pos_bub( here );
    if( !here.inbounds( ledge ) || ledge.z() != pos.z() ||
        square_dist( ledge.xy(), pos.xy() ) != 1 || !ccb::domains::maps::is_open_air( here,  ledge ) ||
        !ccb::domains::maps::valid_move( here,  pos, ledge, false, true ) || who.body_state().in_vehicle ||
        who.is_mounted() ) {
        prompt.options.clear();
        prompt.title = _( "You can't reach that ledge." );
        return prompt;
    }
    if( ledge_peek_position( who, here, here.get_abs( ledge ) ) ) {
        vertical_move_option peek;
        peek.selection.origin = prompt.origin;
        peek.selection.target = here.get_abs( ledge );
        peek.selection.action = "ledge_peek";
        peek.selection.direction = -1;
        peek.label = _( "Peek down." );
        prompt.options.push_back( std::move( peek ) );
    }
    const auto below = ledge + tripoint::below;
    if( here.inbounds( below ) ) {
        ccb::domains::maps::materialize_deferred_at_bub( here, below );
        const deployed_furniture_selection furniture{ who.pos_abs(), here.get_abs( below ), here.furn( below ).id() };
        if( can_take_down_deployed_furniture( who, here, furniture ) ) {
            vertical_move_option reach;
            reach.selection.origin = prompt.origin;
            reach.selection.target = furniture.target;
            reach.selection.furniture = furniture.furniture;
            reach.selection.action = "ledge_reach";
            reach.selection.direction = -1;
            reach.label = string_format( _( "Reach for the %s below." ), furniture.furniture.obj().name() );
            reach.confirmation = string_format( _( "Pull up the %s?" ), furniture.furniture.obj().name() );
            prompt.options.push_back( std::move( reach ) );
        }
    }
    const auto heading = tripoint_rel_ms( sgn( ledge.x() - pos.x() ), sgn( ledge.y() - pos.y() ), 0 );
    const auto landing = pos + heading * 2;
    vertical_move_option entry;
    entry.selection.origin = who.pos_abs();
    entry.selection.target = here.get_abs( ledge );
    entry.selection.direction = -1;
    entry.selection.action = "ledge_jump";
    entry.selection.choices.landing = here.get_abs( landing );
    entry.enabled = here.inbounds( landing ) && !ccb::domains::maps::is_open_air( here,  landing );
    entry.label = entry.enabled ? _( "Jump across." ) : _( "Can't jump across (need a small gap)." );
    prompt.options.push_back( entry );
    entry.selection.action = "ledge_fall";
    entry.selection.choices.landing.reset();
    entry.label = _( "Fall down." );
    entry.enabled = true;
    entry.one_way = true;
    entry.confirmation = _( "Climbing might be safer.  Really fall from the ledge?" );
    prompt.options.push_back( entry );
    if( can_glide_from_ledge( who ) ) {
        entry.selection.action = "ledge_glide";
        entry.enabled = ccb::domains::character::can_glide( who );
        entry.label = entry.enabled ? _( "Glide away." ) : _( "You can't glide in your current state" );
        entry.one_way = false;
        entry.confirmation.clear();
        prompt.options.push_back( std::move( entry ) );
    }
    return prompt;
}

namespace
{

bool execute_ledge_jump( Character &who, map &here, ccb::sim::WorldRuntime &wr,
                         const vertical_move_selection &choice, const tripoint_bub_ms &pos,
                         const tripoint_bub_ms &ledge, const character_action_guard &lifetime,
                         const std::function<bool()> &at_origin )
{
    if( !who.move_effects( false ) ) {
        if( lifetime ) {
            who.mod_moves( -to_moves<int>( 1_seconds ) );
        }
        return false;
    }
    if( !at_origin() ) {
        return false;
    }
    const auto heading = tripoint_rel_ms( sgn( ledge.x() - pos.x() ), sgn( ledge.y() - pos.y() ), 0 );
    const auto landing = pos + heading * 2;
    if( who.get_str() < 4 ) {
        who.add_msg_if_player( m_warning, _( "You are too weak to jump over an obstacle." ) );
    } else if( who.weight_carried() * 100 > who.weight_capacity() * 25 ) {
        who.add_msg_if_player( m_warning, _( "You are too burdened to jump over an obstacle." ) );
    } else if( !here.inbounds( landing ) || !choice.choices.landing ||
               *choice.choices.landing != here.get_abs( landing ) ||
               !ccb::domains::maps::is_open_air( here, ledge ) ||
               !ccb::domains::maps::valid_move( here, pos, ledge, false, true ) ||
               !ccb::domains::maps::valid_move( here, ledge, landing, false, true ) ) {
        who.add_msg_if_player( m_warning,
                               _( "You cannot jump over an obstacle - something is blocking the way." ) );
    } else if( const Creature *blocker = wr.creatures() != nullptr ?
                                         wr.creatures()->creature_at( landing ) : nullptr ) {
        who.add_msg_if_player( m_warning,
                               _( "You cannot jump over an obstacle - there is %s blocking the way." ), blocker->disp_name() );
    } else if( ccb::domains::maps::is_open_air( here, landing ) ) {
        who.add_msg_if_player( m_warning,
                               _( "You are not going to jump over an obstacle only to fall down." ) );
    } else {
        who.add_msg_if_player( m_info, _( "You jump over an obstacle." ) );
        ccb::domains::character::set_activity_level( who, BRISK_EXERCISE );
        ccb::domains::game::place_character( wr, who, landing );
        return true;
    }
    return false;
}

bool execute_ledge_fall( Character &who, map &here, ccb::sim::WorldRuntime &wr,
                         const vertical_move_selection &choice, const tripoint_bub_ms &pos,
                         const tripoint_bub_ms &ledge, const character_action_guard &lifetime,
                         const std::function<bool()> &at_origin )
{
    if( !choice.choices.allow_one_way ||
        ( wr.creatures() != nullptr && wr.creatures()->creature_at( ledge ) != nullptr ) ) {
        return false;
    }
    who.mod_moves( -to_moves<int>( 1_seconds ) );
    if( !who.move_effects( false ) || !at_origin() ) {
        return false;
    }
    if( !ccb::domains::maps::is_open_air( here, ledge ) ||
        !ccb::domains::maps::valid_move( here, pos, ledge, false, true ) ||
        ( wr.creatures() != nullptr && wr.creatures()->creature_at( ledge ) != nullptr ) ) {
        return false;
    }
    if( who.has_effect_with_flag( json_character_flag( "LEVITATION" ) ) ) {
        who.add_effect( efftype_id( "slow_descent" ), 1_seconds, false );
    }
    if( !at_origin() ) {
        return false;
    }
    who.setpos( here, here.get_bub( choice.target ) );
    if( lifetime && who.pos_abs() == choice.target ) {
        who.gravity_check();
    }
    return true;
}

bool execute_ledge_glide( Character &who, ccb::sim::WorldRuntime &wr,
                          const vertical_move_selection &choice, const tripoint_bub_ms &pos,
                          const tripoint_bub_ms &ledge, const character_action_guard &lifetime,
                          const std::function<bool()> &at_origin )
{
    if( !can_glide_from_ledge( who ) ||
        ( wr.creatures() != nullptr && wr.creatures()->creature_at( ledge ) != nullptr ) ) {
        return false;
    }
    if( !ccb::domains::character::can_fly( who ) ) {
        if( lifetime ) {
            who.mod_moves( -to_moves<int>( 1_seconds ) );
        }
        return false;
    }
    if( !at_origin() ) {
        return false;
    }
    static const std::array<tripoint_rel_ms, 8> headings = {{
            tripoint_rel_ms::south, tripoint_rel_ms::south_west, tripoint_rel_ms::west,
            tripoint_rel_ms::north_west, tripoint_rel_ms::north, tripoint_rel_ms::north_east,
            tripoint_rel_ms::east, tripoint_rel_ms::south_east
        }
    };
    const auto heading = tripoint_rel_ms( sgn( ledge.x() - pos.x() ), sgn( ledge.y() - pos.y() ), 0 );
    const auto found = std::find( headings.begin(), headings.end(), heading );
    if( found == headings.end() ) {
        return false;
    }
    const int direction = std::distance( headings.begin(), found );
    cata_assert( wr.weather() != nullptr );
    const weather_manager &weather = *wr.weather();
    int distance = 5;
    int difference = std::abs( weather.winddirection - direction * 45 );
    difference = std::min( difference, 360 - difference );
    if( difference <= 45 && weather.windspeed >= 12 ) {
        who.add_msg_if_player( m_warning, _( "Your glide is aided by a tailwind." ) );
        ++distance;
    } else if( difference >= 135 && weather.windspeed >= 12 ) {
        who.add_msg_if_player( m_warning, _( "Your glide is hindered by a headwind." ) );
        --distance;
    }
    if( direction % 2 != 0 ) {
        distance = std::round( 0.7 * distance );
    }
    who.assign_activity( glide_activity_actor( who, choice.target, direction, distance ) );
    if( lifetime && who.mind().activity.id() != activity_id( "ACT_GLIDE" ) &&
        who.has_effect( efftype_id( "gliding" ) ) ) {
        // The activity-start callback may replace the newly started flight.
        // Remove only its effect; never clear the callback's successor activity.
        who.remove_effect( efftype_id( "gliding" ) );
        if( lifetime && !who.has_effect( efftype_id( "gliding" ) ) ) {
            who.gravity_check();
        }
    }
    if( lifetime && who.mind().activity.id() == activity_id( "ACT_GLIDE" ) ) {
        who.add_msg_if_player( m_info, _( "You soar away from the ledge." ) );
        return true;
    }
    return false;
}

} // namespace

bool ccb::internal::vertical_movement_split::execute_ledge_move(
    Character &who, map &here, const vertical_move_selection &choice )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr );
    const character_action_guard lifetime( who );
    const auto origin = who.pos_abs();
    const auto map_origin = here.get_abs_sub();
    const auto at_origin = [&]() {
        return lifetime && who.pos_abs() == origin && here.get_abs_sub() == map_origin;
    };
    const auto pos = who.pos_bub( here );
    const auto ledge = here.get_bub( choice.target );
    if( choice.direction != -1 || !here.inbounds( choice.target ) || ledge.z() != pos.z() ||
        square_dist( ledge.xy(), pos.xy() ) != 1 || !ccb::domains::maps::is_open_air( here, ledge ) ||
        !ccb::domains::maps::valid_move( here, pos, ledge, false, true ) || who.body_state().in_vehicle ||
        who.is_mounted() ) {
        return false;
    }
    if( choice.action == "ledge_jump" ) {
        return execute_ledge_jump( who, here, *wr, choice, pos, ledge, lifetime, at_origin );
    }
    if( choice.action == "ledge_fall" ) {
        return execute_ledge_fall( who, here, *wr, choice, pos, ledge, lifetime, at_origin );
    }
    if( choice.action != "ledge_glide" ) {
        return false;
    }
    return execute_ledge_glide( who, *wr, choice, pos, ledge, lifetime, at_origin );
}

