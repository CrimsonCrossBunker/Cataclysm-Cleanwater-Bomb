#include "domains/movement/movement_system.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/movement/climbing.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npc_lifetime.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_uid.h"
#include "domains/movement/vertical_movement.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"

namespace ccb::domains::movement
{
namespace
{

const climbing_aid_id climbing_aid_ability_WALL_CLING( "ability_WALL_CLING" );
const climbing_aid_id climbing_aid_default( "default" );
const climbing_aid_id climbing_aid_furn_CLIMBABLE( "furn_CLIMBABLE" );

const efftype_id effect_gliding( "gliding" );
const efftype_id effect_led_by_leash( "led_by_leash" );
const efftype_id effect_ridden( "ridden" );
const efftype_id effect_tied( "tied" );

const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
const flag_id json_flag_WATERWALKING( "WATERWALKING" );

const furn_str_id furn_f_rope_up( "f_rope_up" );
const furn_str_id furn_f_vine_up( "f_vine_up" );
const furn_str_id furn_f_web_up( "f_web_up" );

const itype_id itype_manhole_cover( "manhole_cover" );
const itype_id itype_swim_fins( "swim_fins" );

const json_character_flag json_flag_CLIMB_FLYING( "CLIMB_FLYING" );
const json_character_flag json_flag_CLIMB_NO_LADDER( "CLIMB_NO_LADDER" );
const json_character_flag json_flag_VINE_RAPPEL( "VINE_RAPPEL" );
const json_character_flag json_flag_WALL_CLING( "WALL_CLING" );
const json_character_flag json_flag_WEB_RAPPEL( "WEB_RAPPEL" );

const ter_str_id ter_t_manhole( "t_manhole" );
const ter_str_id ter_t_manhole_cover( "t_manhole_cover" );

std::optional<tripoint_bub_ms> find_empty_spot_nearby( const map &here, creature_tracker &creatures,
        const tripoint_bub_ms &pos )
{
    for( const tripoint_bub_ms &p : here.points_in_radius( pos, 1 ) ) {
        if( p != pos && !here.impassable( p ) && !creatures.creature_at( p ) ) {
            return p;
        }
    }
    return std::nullopt;
}

std::optional<tripoint_bub_ms> prompt_climb_up_landing(
    Character &who, map &here, const tripoint_bub_ms &pos,
    const std::vector<tripoint_bub_ms> &pts )
{
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.reserve( pts.size() );
    for( const tripoint_bub_ms &pt : pts ) {
        const tripoint_abs_ms abs_pt = here.get_abs( pt );
        opts.push_back( {
            string_format( "%d,%d,%d", abs_pt.x(), abs_pt.y(), abs_pt.z() ),
            here.ter( pt )->name(), true
        } );
    }
    ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
                                         "move::vertical_climb_landing", _( "Climb where?" ), std::move( opts ) );
    spec.prompt_key = "climb_landing";
    const tripoint_abs_ms abs_origin = here.get_abs( pos );
    spec.suggested_target = ccb::protocol::world_coord{
        abs_origin.x(), abs_origin.y(), abs_origin.z()
    };
    const ccb::protocol::ChoiceAnswer *ans =
        ccb::sim::ChoiceSession::query_active( who.world(), std::move( spec ) );
    if( ans == nullptr || ans->cancelled || !ans->target_coord ) {
        return std::nullopt;
    }
    const tripoint_abs_ms picked_abs(
        ans->target_coord->x, ans->target_coord->y, ans->target_coord->z );
    return here.inbounds( picked_abs )
           ? std::optional<tripoint_bub_ms>( here.get_bub( picked_abs ) )
           : std::nullopt;
}

bool handle_climb_up_prep( Character &who, map &here, const tripoint_bub_ms &pos,
                           tripoint_bub_ms &stairs, const bool local_input,
                           const vertical_move_choices *const choices,
                           const std::function<bool()> &at_origin,
                           bool &climbing, climbing_aid_id &climbing_aid, int &move_cost )
{
    bool adjacent_climb = false;
    for( const tripoint_bub_ms &p : here.points_in_radius( pos, 2 ) ) {
        if( here.has_flag( ter_furn_flag::TFLAG_CLIMB_ADJACENT, p ) ) {
            adjacent_climb = true;
        }
    }
    if( ccb::domains::maps::has_floor_or_support( here,  stairs ) ) {
        tripoint_bub_ms dest_phase = pos;
        dest_phase.z() += 1;
        if( !ccb::internal::game_split::phasing_move_enchant(
                who, dest_phase, who.calculate_by_enchantment( 0, enchant_vals::mod::PHASE_DISTANCE ) ) ) {
            who.add_msg_if_player( m_info, _( "You can't climb here - there's a ceiling above your head." ) );
        }
        return false;
    }
    const bool wall_cling = who.has_flag( json_flag_WALL_CLING );
    const bool climb_flying = who.has_flag( json_flag_CLIMB_FLYING );
    if( !climb_flying && who.get_working_arm_count() < 1 &&
        !here.has_flag( ter_furn_flag::TFLAG_LADDER, pos ) ) {
        who.add_msg_if_player( m_info,
                               _( "You can't climb because your arms are too damaged or encumbered." ) );
        return false;
    }
    const int cost = ccb::domains::character::climbing_cost( who,  pos, stairs );
    add_msg_debug( debugmode::DF_GAME, "Climb cost %d", cost );
    const bool can_climb_here = cost > 0 || who.has_flag( json_flag_CLIMB_NO_LADDER ) ||
                                wall_cling || climb_flying;
    if( !can_climb_here && !adjacent_climb ) {
        who.add_msg_if_player( m_info,
                               _( "You can't climb here - you need walls and/or furniture to brace against." ) );
        return false;
    }
    const item_location weapon = who.get_wielded_item();
    if( !climb_flying && !here.has_flag( ter_furn_flag::TFLAG_LADDER, pos ) && weapon &&
        ccb::domains::items::is_two_handed( *( weapon ),  who ) ) {
        if( choices ) {
            if( !choices->unwield || weapon->uid().get_value() != choices->wielded_uid ||
                !execute_item_disposition( who, weapon, *choices->unwield ) || !at_origin() ||
                who.get_wielded_item() ) {
                return false;
            }
        } else if( local_input ) {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                        who.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "move::vertical_unwield",
                            string_format(
                                _( "You can't climb because you have to wield a %s with both hands.\n\nPut it away?" ),
                                weapon->tname() ) ) );
            if( ans == nullptr || !ans->confirmed || ans->cancelled ||
                !ccb::domains::character::unwield( who ) ) {
                return false;
            }
        } else {
            return false;
        }
    }

    const std::vector<tripoint_bub_ms> pts = climb_up_destinations( who, here, stairs );
    if( pts.empty() ) {
        who.add_msg_if_player( m_info,
                               _( "You can't climb here - there is no terrain above you that would support your weight." ) );
        return false;
    }

    climbing = true;
    climbing_aid = climbing_aid_furn_CLIMBABLE;
    if( climb_flying ) {
        ccb::domains::character::set_activity_level( who,  MODERATE_EXERCISE );
        move_cost = 100;
    } else {
        ccb::domains::character::set_activity_level( who,  EXTRA_EXERCISE );
        move_cost = cost == 0 ? 1000 : cost + 500;
    }

    const std::optional<tripoint_bub_ms> pnt = choices
            ? ( choices->landing && here.inbounds( *choices->landing )
                ? std::make_optional( here.get_bub( *choices->landing ) ) : std::nullopt )
            : ( local_input ? prompt_climb_up_landing( who, here, pos, pts ) : std::nullopt );
    if( !at_origin() || !pnt || std::find( pts.begin(), pts.end(), *pnt ) == pts.end() ) {
        return false;
    }
    if( here.dangerous_field_at( *pnt ) ) {
        bool danger_ok = choices ? choices->allow_danger : false;
        if( !choices && local_input ) {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                        who.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "move::vertical_danger_climb",
                            _( "There appears to be a dangerous field at your destination.  Continue?" ) ) );
            danger_ok = ans != nullptr && ans->confirmed && !ans->cancelled;
        }
        if( !danger_ok ) {
            return false;
        }
    }
    stairs = *pnt;
    return true;
}

bool handle_vertical_water_step( Character &who, const map &here, const tripoint_bub_ms &pos,
                                 const int movez, bool &swimming, bool &surfacing,
                                 bool &submerging )
{
    if( !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos ) ) {
        return true;
    }
    if( !who.has_flag( json_flag_WATERWALKING ) ) {
        swimming = true;
    }
    const ter_id &target_ter = here.ter( pos + tripoint( 0, 0, movez ) );
    if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, pos ) &&
        !here.has_flag( ter_furn_flag::TFLAG_WATER_CUBE, pos ) ) {
        if( movez == -1 ) {
            if( who.is_underwater() ) {
                if( target_ter->has_flag( ter_furn_flag::TFLAG_WATER_CUBE ) ) {
                    who.add_msg_if_player( _( "You swim down." ) );
                    return true;
                }
                who.add_msg_if_player( m_info,
                                       _( "You are already underwater and there is no more water beneath you to swim down!" ) );
                return false;
            }
            if( who.worn_with_flag( flag_FLOTATION ) ) {
                who.add_msg_if_player( m_info, _( "You can't dive while wearing a flotation device." ) );
                return false;
            }
            if( who.has_flag( json_flag_WATERWALKING ) ) {
                who.add_msg_if_player( m_info, _( "You can't dive while walking on water." ) );
                return false;
            }
            ccb::domains::character::set_underwater( who,  true );
            who.add_msg_if_player( _( "You dive underwater!" ) );
            submerging = true;
        } else if( movez == 1 && who.is_underwater() ) {
            if( ccb::domains::character::swim_speed( who ) < 500 ||
                ccb::domains::character::shoe_type_count( who,  itype_swim_fins ) ) {
                ccb::domains::character::set_underwater( who,  false );
                who.add_msg_if_player( _( "You surface." ) );
                surfacing = true;
            } else {
                who.add_msg_if_player( m_info, _( "You try to surface but can't!" ) );
                return false;
            }
        }
    } else if( here.has_flag( ter_furn_flag::TFLAG_WATER_CUBE, pos ) ) {
        if( !who.is_underwater() ) {
            ccb::domains::character::set_underwater( who,  true );
        }
        if( movez == -1 ) {
            if( target_ter->has_flag( ter_furn_flag::TFLAG_WATER_CUBE ) ) {
                who.add_msg_if_player( _( "You swim down." ) );
            } else {
                who.add_msg_if_player( m_info,
                                       _( "You are already underwater and there is no more water beneath you to swim down!" ) );
                return false;
            }
        } else if( movez == 1 ) {
            if( target_ter->has_flag( ter_furn_flag::TFLAG_WATER_CUBE ) ||
                target_ter->has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
                who.add_msg_if_player( _( "You swim up." ) );
            } else {
                who.add_msg_if_player( m_info,
                                       _( "You are already underwater and there is no water above you to swim up!" ) );
                return false;
            }
        }
    }
    return true;
}

bool displace_vertical_stairs_blockers( Character &who, map &here, creature_tracker &creatures,
                                        const tripoint_bub_ms &old_pos, tripoint_bub_ms &stairs,
                                        const std::function<bool()> &at_origin )
{
    const npc *blocking_npc = creatures.creature_at<npc>( stairs, true );
    const bool has_npc_blocker = blocking_npc != nullptr && blocking_npc != &who;
    const auto blocking_monster = creatures.find( here.get_abs( stairs ) );
    if( !has_npc_blocker && !blocking_monster ) {
        return true;
    }

    std::string crit_name;
    bool player_displace = false;
    std::optional<tripoint_bub_ms> displace = find_empty_spot_nearby( here, creatures, stairs );
    if( !displace.has_value() ) {
        displace = old_pos;
    }
    if( has_npc_blocker && default_movement_system().try_displace_friendly_npc(
            who, creatures, here, stairs, crit_name, player_displace ) ) {
        if( !at_origin() ) {
            return false;
        }
    }
    monster *mon = blocking_monster.get();
    if( mon && !mon->mounted_player ) {
        crit_name = mon->get_name();
        if( mon->friendly == -1 ) {
            mon->setpos( here, *displace );
            who.add_msg_if_player( _( "Your %s moves out of the way for you." ), mon->get_name() );
        } else {
            player_displace = true;
        }
    }
    if( player_displace ) {
        stairs = *displace;
        who.mod_moves( -to_moves<int>( 1_seconds ) * 0.2 );
        who.add_msg_if_player( _( "You push past %s blocking the way." ), crit_name );
    }
    return at_origin();
}

std::vector<shared_ptr_fast<monster>> collect_vertical_followers( const Character &who,
                                   const map &here, creature_tracker &creatures,
                                   const tripoint_bub_ms &pos, const int movez )
{
    std::vector<shared_ptr_fast<monster>> monsters_following;
    if( std::abs( movez ) != 1 ) {
        return monsters_following;
    }
    const bool ladder = here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, pos );
    for( const shared_ptr_fast<monster> &critter_ptr : creatures.get_monsters_list() ) {
        if( !critter_ptr || critter_ptr->is_dead() ) {
            continue;
        }
        monster &critter = *critter_ptr;
        if( ladder && !critter.climbs() ) {
            continue;
        }
        Creature *target = critter.attack_target();
        if( ( target == &who ) || ( !critter.has_effect( effect_ridden ) &&
                                    ( critter.is_pet_follow() || critter.has_effect( effect_led_by_leash ) ) &&
                                    !critter.has_effect( effect_tied ) && critter.sees( here, who ) ) ) {
            monsters_following.push_back( critter_ptr );
        }
    }
    return monsters_following;
}

void finalize_vertical_landing( Character &who, map &here, creature_tracker &creatures,
                                const tripoint_abs_ms &old_abs_pos,
                                const tripoint_abs_ms &destination, const int movez,
                                const bool rope_ladder, const bool has_vehicle_stairs,
                                const int64_t deck_vehicle_uid,
                                const std::vector<shared_ptr_fast<monster>> &monsters_following,
                                const std::optional<tripoint_rel_ms> &push_dir,
                                const character_action_guard &lifetime )
{
    const auto landing_context = here.get_context_reference();
    const tripoint_bub_ms pos = who.pos_bub( here );
    const tripoint_bub_ms old_pos = here.get_bub( old_abs_pos );
    const tripoint_bub_ms stairs = here.get_bub( destination );

    if( who.body_state().grab_point != tripoint_rel_ms::zero ) {
        who.body_state().grab_point.z() -= movez;
        if( !push_dir ) {
            who.grab( object_type::NONE );
        } else {
            const tripoint_rel_ms new_rel = pos - old_pos - who.body_state().grab_point;
            if( push_dir->z() == 0 && std::abs( push_dir->x() ) <= 1 && std::abs( push_dir->y() ) <= 1 &&
                *push_dir != tripoint_rel_ms::zero ) {
                ccb::internal::game_split::dispatch_grabbed_move( who, new_rel + *push_dir, false, true,
                        nullptr );
            }
        }
    }
    if( !lifetime ) {
        return;
    }
    if( who.is_mounted() ) {
        who.body_state().mounted_creature->setpos( here, pos );
    }
    if( rl_dist( pos, old_pos ) <= 1 ) {
        for( const auto &follower : monsters_following ) {
            if( follower && !follower->is_dead() &&
                creatures.find( follower->pos_abs() ) == follower ) {
                follower->set_dest( who.pos_abs() );
            }
        }
    }
    if( !lifetime ) {
        return;
    }
    if( rope_ladder ) {
        if( who.has_flag( json_flag_WEB_RAPPEL ) ) {
            here.furn_set( pos, furn_f_web_up );
        } else if( who.has_flag( json_flag_VINE_RAPPEL ) ) {
            here.furn_set( pos, furn_f_vine_up );
        } else {
            here.furn_set( pos, furn_f_rope_up );
        }
    }
    if( here.ter( stairs ) == ter_t_manhole_cover ) {
        here.spawn_item( stairs + point( ccb::sim::random::range( who.world(),  -1, 1 ),
                                         ccb::sim::random::range( who.world(),  -1, 1 ) ), itype_manhole_cover );
        here.ter_set( stairs, ter_t_manhole );
    }
    if( !lifetime ) {
        return;
    }
    if( who.is_hauling() ) {
        ccb::internal::game_split::start_hauling( who, old_pos );
    }
    if( !lifetime ) {
        return;
    }
    here.invalidate_map_cache( who.posz() );
    ccb::domains::maps::build_map_cache( here,  who.posz() );
    if( has_vehicle_stairs && landing_context && !who.body_state().in_vehicle &&
        who.pos_abs() == destination ) {
        const optional_vpart_position landing = here.veh_at( who.pos_bub( here ) );
        if( landing && landing->vehicle().uid().get_value() == deck_vehicle_uid &&
            landing.standing_part() ) {
            ccb::domains::maps::board_vehicle( here,  who.pos_bub( here ), &who );
        }
    }
    if( lifetime ) {
        who.gravity_check();
    }
    if( !lifetime ) {
        return;
    }
    who.body_state().recoil = MAX_RECOIL;
    cata_event_dispatch::character_moves( old_abs_pos, who, here );
}

bool prepare_vertical_descent_or_reject( Character &who, map &here, const tripoint_bub_ms &pos,
        const int movez, const bool force, const bool has_vehicle_stairs, const bool wall_cling,
        bool &climbing, climbing_aid_id &climbing_aid, int &move_cost )
{
    if( !force && !has_vehicle_stairs && movez == -1 &&
        !here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pos ) &&
        !who.is_underwater() && !here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER, pos ) &&
        !who.has_effect( effect_gliding ) ) {
        tripoint_bub_ms dest_phase = pos;
        dest_phase.z() -= 1;
        if( wall_cling && !ccb::domains::maps::has_floor_or_support( here, pos ) ) {
            climbing = true;
            climbing_aid = climbing_aid_ability_WALL_CLING;
            ccb::domains::character::set_activity_level( who, EXTRA_EXERCISE );
            ccb::domains::character::burn_energy_all( who, -750 );
            move_cost += 500;
            return true;
        }
        if( ccb::internal::game_split::phasing_move_enchant(
                who, dest_phase, who.calculate_by_enchantment( 0, enchant_vals::mod::PHASE_DISTANCE ) ) ) {
            return false;
        }
        who.add_msg_if_player( m_info, _( "You can't go down here!" ) );
        return false;
    }
    if( !climbing && !force && !has_vehicle_stairs && movez == 1 &&
        !here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos ) && !who.is_underwater() ) {
        who.add_msg_if_player( m_info, _( "You can't go up here!" ) );
        return false;
    }
    return true;
}

template<typename AtOriginFn, typename MapContext>
bool resolve_and_validate_vertical_target( Character &who, map &here, creature_tracker &creatures,
        const tripoint_bub_ms &pos, const int movez, const int z_after, const bool force,
        const bool climbing, const bool swimming, const bool peeking, const bool local_input,
        const vertical_move_choices *const choices,
        const std::optional<tripoint_bub_ms> &vehicle_stairs, const int64_t deck_vehicle_uid,
        const AtOriginFn &at_origin, const MapContext &map_context,
        bool &rope_ladder, tripoint_bub_ms &stairs )
{
    if( !force && !climbing && !swimming && !vehicle_stairs ) {
        const std::optional<tripoint_bub_ms> pnt =
            ccb::internal::game_split::find_or_make_stairs(
                who, here, z_after, rope_ladder, peeking, pos, choices );
        if( !pnt ) {
            return false;
        }
        stairs = *pnt;
    }
    if( !force && !climbing && here.dangerous_field_at( stairs ) ) {
        bool danger_ok = choices ? choices->allow_danger : false;
        if( !choices && local_input ) {
            const ccb::protocol::ChoiceAnswer *ans = ccb::sim::ChoiceSession::query_active(
                        who.world(),
                        ccb::protocol::ChoiceSpec::confirm(
                            "move::vertical_danger",
                            _( "There appears to be a dangerous field at your destination.  Continue?" ) ) );
            danger_ok = ans != nullptr && ans->confirmed && !ans->cancelled;
        }
        if( !danger_ok ) {
            return false;
        }
    }
    if( !at_origin() || ( vehicle_stairs && !map_context ) || !here.inbounds( stairs ) ) {
        return false;
    }
    if( const Character *other = creatures.creature_at<Character>( stairs ) ) {
        if( other != &who &&
            ( other->has_native_player_control() ||
              ( other->world() != nullptr && other->world()->controls() != nullptr &&
                other->world()->controls()->controlled( *other ) ) ) ) {
            who.add_msg_if_player( _( "Another player is blocking the stairs." ) );
            return false;
        }
    }
    if( vehicle_stairs ) {
        const optional_vpart_position source = here.veh_at( pos );
        if( !source || source->vehicle().uid().get_value() != deck_vehicle_uid ||
            ccb::domains::vehicles::topology::deck_transition( source->vehicle(), here, pos, movez ) !=
            vehicle_stairs ||
            creatures.creature_at( stairs ) ) {
            return false;
        }
        if( who.body_state().in_vehicle ) {
            ccb::domains::maps::unboard_vehicle( here, pos );
            if( !at_origin() || !map_context ) {
                return false;
            }
        }
    }
    return true;
}

bool check_vertical_move_allowed( Character &who, map &here, const int movez,
                                  const int64_t requested_z, const bool force )
{
    if( ( requested_z < here.min_z() || requested_z > here.max_z() ) &&
        ( ( who.world() == nullptr || who.is_npc() || who.world()->primary_character() != &who ) ||
          std::abs( movez ) > 2 ||
          !here.ensure_z_in_window(
              tripoint_bub_ms( who.pos_bub( here ).xy(), static_cast<int>( requested_z ) ) ) ) ) {
        who.add_msg_if_player( _( "The way is blocked off." ) );
        return false;
    }
    if( north_america::elevation_active( here.world() ) &&
        !north_america::within_altitude_limits(
            north_america::altitude_at(
                here, tripoint_bub_ms( who.pos_bub( here ).xy(),
                                       static_cast<int>( requested_z ) ) ) ) ) {
        who.add_msg_if_player( _( "The way is blocked off." ) );
        return false;
    }
    if( !force && who.has_flag( json_flag_CANNOT_MOVE ) ) {
        return false;
    }
    if( who.is_mounted() ) {
        monster *mons = who.body_state().mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) && !mons->check_mech_powered() ) {
            who.add_msg_if_player( m_bad, _( "Your %s refuses to move as its batteries have been drained." ),
                                   mons->get_name() );
            return false;
        }
    }
    return true;
}

bool preflight_vertical_push_choice( const Character &who, const bool force,
                                     const bool local_input,
                                     const vertical_move_choices *const choices,
                                     std::optional<tripoint_rel_ms> &push_dir )
{
    push_dir.reset();
    if( force || who.body_state().grab_point == tripoint_rel_ms::zero ) {
        return true;
    }
    if( choices != nullptr ) {
        push_dir = choices->drag_direction;
        return true;
    }
    if( !local_input ) {
        return true;
    }
    ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::target_coord(
                                         "move::vertical_push_dir",
                                         _( "Select a direction to push grabbed object towards." ) );
    spec.prompt_key = "relative_dir";
    spec.allow_cancel = false;
    ccb::sim::WorldRuntime *const rt = who.world();
    const ccb::protocol::ChoiceAnswer *const ans =
        ccb::sim::ChoiceSession::query_active( rt, std::move( spec ) );
    ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( rt );
    if( session != nullptr && session->has_pending_choice() ) {
        return false;
    }
    if( ans != nullptr && !ans->cancelled && ans->target_coord ) {
        push_dir = tripoint_rel_ms(
                       ans->target_coord->x, ans->target_coord->y, ans->target_coord->z );
    }
    return true;
}

void spend_vertical_move_cost( Character &who, const int move_cost )
{
    if( who.is_mounted() ) {
        monster *crit = who.body_state().mounted_creature.get();
        if( crit->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            crit->use_mech_power( who.current_movement_mode()->mech_power_use() + 1_kJ );
        }
    } else if( !who.body_state().in_vehicle ) {
        who.mod_moves( -move_cost );
        ccb::domains::character::burn_energy_all( who, -move_cost );
    }
}

} // namespace

void MovementSystem::execute_vertical( Character &who, const int movez, const bool force,
                                       const bool peeking, const vertical_move_choices *const choices,
                                       ccb::sim::WorldMutationLog *const log ) const
{
    const character_action_guard lifetime( who );
    if( !lifetime || who.world() == nullptr || who.world()->creatures() == nullptr ) {
        return;
    }
    const bool local_input = !choices && who.world()->primary_character() == &who;
    const tripoint_abs_ms origin = who.pos_abs();
    const auto mount = who.body_state().mounted_creature;
    const auto at_origin = [&]() {
        return lifetime && who.pos_abs() == origin && who.body_state().mounted_creature == mount;
    };
    map &here = who.active_map();
    const int64_t requested_z = static_cast<int64_t>( who.posz() ) + movez;
    if( !check_vertical_move_allowed( who, here, movez, requested_z, force ) ) {
        return;
    }

    creature_tracker &creatures = *who.world()->creatures();
    const auto map_context = here.get_context_reference();
    tripoint_bub_ms pos = who.pos_bub( here );
    const optional_vpart_position vehicle_here = here.veh_at( pos );
    const std::optional<tripoint_bub_ms> vehicle_stairs = !force && vehicle_here
            ? ccb::domains::vehicles::topology::deck_transition( vehicle_here->vehicle(), here, pos, movez )
            : std::nullopt;
    const int64_t deck_vehicle_uid = vehicle_stairs ? vehicle_here->vehicle().uid().get_value() : 0;
    if( vehicle_stairs && ( who.is_mounted() || creatures.creature_at( *vehicle_stairs ) ) ) {
        who.add_msg_if_player( m_info, _( "The vehicle stairs are blocked." ) );
        return;
    }

    bool climbing = false;
    climbing_aid_id climbing_aid = climbing_aid_default;
    int move_cost = 100;
    tripoint_bub_ms stairs = vehicle_stairs.value_or(
                                 tripoint_bub_ms( pos.xy(), pos.z() + movez ) );
    const bool wall_cling = who.has_flag( json_flag_WALL_CLING );
    if( !force && !vehicle_stairs && movez == 1 &&
        !here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos ) && !who.is_underwater() &&
        !handle_climb_up_prep( who, here, pos, stairs, local_input, choices, at_origin,
                               climbing, climbing_aid, move_cost ) ) {
        return;
    }
    if( !prepare_vertical_descent_or_reject( who, here, pos, movez, force, vehicle_stairs.has_value(),
            wall_cling, climbing, climbing_aid, move_cost ) ) {
        return;
    }
    if( force ) {
        who.grab( object_type::NONE );
    }
    const int z_after = static_cast<int>( requested_z );
    if( z_after < here.min_z() ) {
        who.add_msg_if_player( m_info, _( "Halfway down, the way down becomes blocked off." ) );
        return;
    }
    if( z_after > here.max_z() ) {
        who.add_msg_if_player( m_info, _( "Halfway up, the way up becomes blocked off." ) );
        return;
    }
    if( !who.move_effects( false ) && !force ) {
        if( lifetime ) {
            who.set_moves( 0 );
        }
        return;
    }
    if( !at_origin() || ( climbing &&
                          ccb::internal::game_split::slip_down( who, movez > 0, climbing_aid ) ) ) {
        return;
    }

    bool swimming = false;
    bool surfacing = false;
    bool submerging = false;
    if( !handle_vertical_water_step( who, here, pos, movez, swimming, surfacing, submerging ) ) {
        return;
    }

    bool rope_ladder = false;
    if( !resolve_and_validate_vertical_target( who, here, creatures, pos, movez, z_after, force,
            climbing, swimming, peeking, local_input, choices, vehicle_stairs, deck_vehicle_uid,
            at_origin, map_context, rope_ladder, stairs ) ) {
        return;
    }

    const std::vector<shared_ptr_fast<monster>> monsters_following =
                collect_vertical_followers( who, here, creatures, pos, movez );

    std::optional<tripoint_rel_ms> push_dir;
    if( !preflight_vertical_push_choice( who, force, local_input, choices, push_dir ) ) {
        return;
    }

    spend_vertical_move_cost( who, move_cost );
    if( surfacing || submerging ) {
        return;
    }

    const tripoint_bub_ms old_pos = pos;
    const tripoint_abs_ms old_abs_pos = here.get_abs( old_pos );
    if( !displace_vertical_stairs_blockers( who, here, creatures, old_pos, stairs, at_origin ) ) {
        return;
    }
    const tripoint_abs_ms destination = here.get_abs( stairs );
    const bool z_level_changed = ( who.world() != nullptr &&
                                   who.world()->primary_character() == &who )
                                 ? ccb::domains::game::vertical_shift( *who.world(), destination.z() )
                                 : destination.z() != origin.z();
    who.setpos( destination, false );
    if( !lifetime ) {
        return;
    }
    detail::record_move_mutation( log, who, old_abs_pos, who.pos_abs() );
    if( who.world() != nullptr && who.world()->primary_character() == &who && !force ) {
        ccb::domains::game::update_map( *who.world(), who, z_level_changed );
    }
    finalize_vertical_landing( who, here, creatures, old_abs_pos, destination, movez,
                               rope_ladder, vehicle_stairs.has_value(), deck_vehicle_uid,
                               monsters_following, push_dir, lifetime );
}

} // namespace ccb::domains::movement
