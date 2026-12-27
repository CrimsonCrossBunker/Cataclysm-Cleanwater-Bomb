#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <list>
#include <optional>
#include <string>

#include "domains/game/action.h"
#include "activities/actor_defs_build_camp.h"
#include "activities/actor_defs_common.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/movement/movement_system.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_sim_ops.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/game/sim_world.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

static const bionic_id bio_probability_travel( "bio_probability_travel" );
static const trait_id trait_CENOBITE( "CENOBITE" );
static const trait_id trait_MASOCHIST( "MASOCHIST" );
static const trait_id trait_MASOCHIST_MED( "MASOCHIST_MED" );

namespace ccb::domains::game
{

bool phasing_move( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc,
                   const bool via_ramp )
{
    return phasing_move( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dest_loc, via_ramp );
}

bool phasing_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms &dest_loc,
                   const bool via_ramp )
{
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return false;
    }
    map &here = wr.current_map();
    const tripoint_bub_ms pos = who.pos_bub( here );
    if( !here.inbounds( dest_loc ) || dest_loc == pos ) {
        return false;
    }

    const units::energy trigger_cost = bio_probability_travel->power_trigger;

    if( !ccb::domains::character::has_active_bionic( who,  bio_probability_travel ) ||
        who.get_power_level() < trigger_cost ) {
        return false;
    }

    if( dest_loc.z() != pos.z() && !via_ramp ) {
        // No vertical phasing yet
        return false;
    }

    //probability travel through walls but not water
    tripoint_bub_ms dest = dest_loc;
    // tile is impassable
    int tunneldist = 0;
    const point_rel_ms d( sgn( dest.x() - pos.x() ), sgn( dest.y() - pos.y() ) );
    creature_tracker &creatures = *wr.creatures();
    while( here.inbounds( dest ) && ( here.impassable( dest ) ||
                                      ( creatures.creature_at( dest ) != nullptr && tunneldist > 0 ) ) ) {
        //add 1 to tunnel distance for each impassable tile in the line
        tunneldist += 1;
        //Being dimensionally anchored prevents quantum shenanigans.
        if( who.worn_with_flag( flag_DIMENSIONAL_ANCHOR ) ||
            who.has_flag( flag_DIMENSIONAL_ANCHOR ) ) {
            who.add_msg_if_player( m_info, _( "You are repelled by the barrier!" ) );
            ccb::domains::character::mod_power_level( who,  -trigger_cost ); //cost of tunneling one tile.
            return false;
        }
        if( tunneldist * trigger_cost >
            who.get_power_level() ) { //oops, not enough energy! Tunneling costs 250 bionic power per impassable tile
            who.add_msg_if_player(
                _( "You try to quantum tunnel through the barrier but are reflected!  Try again with more energy!" ) );
            ccb::domains::character::mod_power_level( who,  -trigger_cost );
            return false;
        }
        if( tunneldist > 24 ) {
            who.add_msg_if_player( m_info, _( "It's too dangerous to tunnel that far!" ) );
            ccb::domains::character::mod_power_level( who,  -trigger_cost );
            return false;
        }
        dest.raw() += d.raw(); // TODO: Make += etc. work with relative coordinates.
    }

    if( !here.inbounds( dest ) ) {
        return false;
    }

    if( tunneldist != 0 ) {
        if( who.body_state().in_vehicle ) {
            ccb::domains::maps::unboard_vehicle( here,  pos );
        }

        who.add_msg_if_player( _( "You quantum tunnel through the %d-tile wide barrier!" ), tunneldist );
        //tunneling costs 250 bionic power per impassable tile
        ccb::domains::character::mod_power_level( who,  -( tunneldist * trigger_cost ) );
        who.mod_moves( -to_moves<int>( 1_seconds ) ); //tunneling takes exactly one second
        who.setpos( here, dest );
        if( !lifetime ) {
            return true;
        }

        if( here.veh_at( who.pos_bub( here ) ).part_with_feature( "BOARDABLE", true ) ) {
            ccb::domains::maps::board_vehicle( here,  who.pos_bub( here ), &who );
        }

        who.grab( object_type::NONE );
        on_move_effects( wr, who );
        if( !lifetime ) {
            return true;
        }
        ccb::domains::maps::creature_on_trap( here,  who );
        if( lifetime && &who == &ccb::internal::game_split::sim_world_ref( wr ).u ) {
            wr.events()->send<event_type::phase_move>( tunneldist, true );
        }
        return true;
    }

    return false;
}

bool phasing_move_enchant( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc,
                           const int phase_distance )
{
    return phasing_move_enchant( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dest_loc,
                                 phase_distance );
}

bool phasing_move_enchant( ccb::sim::WorldRuntime &wr, Character &who,
                           const tripoint_bub_ms &dest_loc, const int phase_distance )
{
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return false;
    }
    map &here = wr.current_map();
    const tripoint_bub_ms pos = who.pos_bub( here );
    if( !here.inbounds( dest_loc ) || dest_loc == pos ) {
        return false;
    }

    if( phase_distance < 1 ) {
        return false;
    }

    // phasing only applies to impassible tiles such as walls
    // enforce a height cost for z level changes
    const int z_level_height = 4;
    int tunneldist = 0;
    tripoint_bub_ms dest = dest_loc;
    const tripoint_rel_ms d( sgn( dest.x() - pos.x() ), sgn( dest.y() - pos.y() ),
                             sgn( dest.z() - pos.z() ) );
    creature_tracker &creatures = *wr.creatures();

    while( here.inbounds( dest ) && ( here.impassable( dest ) ||
                                      ( creatures.creature_at( dest ) != nullptr && tunneldist > 0 ) ) ) {
        tunneldist += d.z() != 0 ? z_level_height : 1;
        if( tunneldist > phase_distance ) {
            return false;
        }
        if( tunneldist > 48 ) {
            return false;
        }
        dest += d;
    }

    // vertical handling for adjacent tiles
    if( d.z() != 0 && !here.impassable( dest_loc ) && tunneldist == 0 ) {
        tunneldist += z_level_height;
    }

    if( !here.inbounds( dest ) ) {
        return false;
    }

    if( tunneldist != 0 && tunneldist <= phase_distance ) {
        if( who.body_state().in_vehicle ) {
            ccb::domains::maps::unboard_vehicle( here,  pos );
        }

        if( &who == &ccb::internal::game_split::sim_world_ref( wr ).u && dest.z() != pos.z() ) {
            // calling vertical_shift here doesn't actually move the character for some reason, but it does perform other necessary tasks for vertical movement
            vertical_shift( wr, dest.z() );
        }

        const bool is_diagonal = d.x() != 0 && d.y() != 0;
        const int phase_move_cost = ccb::domains::character::run_cost( who,  100, is_diagonal );
        who.mod_moves( -phase_move_cost );
        ccb::domains::character::burn_move_stamina( who,  phase_move_cost );
        who.setpos( here, dest );
        if( !lifetime ) {
            return true;
        }

        if( here.veh_at( who.pos_bub( here ) ).part_with_feature( "BOARDABLE", true ) ) {
            ccb::domains::maps::board_vehicle( here,  who.pos_bub( here ), &who );
        }

        who.grab( object_type::NONE );
        on_move_effects( wr, who );
        if( !lifetime ) {
            return true;
        }
        ccb::domains::maps::creature_on_trap( here,  who );

        if( lifetime && &who == &ccb::internal::game_split::sim_world_ref( wr ).u ) {
            wr.events()->send<event_type::phase_move>( tunneldist, false );
        }
        return true;
    }

    return false;
}

bool can_move_furniture( ccb::sim::WorldRuntime &wr, tripoint_bub_ms fdest,
                         const tripoint_rel_ms &dp )
{
    return can_move_furniture( wr, ccb::internal::game_split::sim_world_ref( wr ).u, fdest, dp );
}

int grabbed_furn_move_time( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp )
{
    return grabbed_furn_move_time( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dp );
}

bool grabbed_furn_move( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp )
{
    return grabbed_furn_move( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dp );
}

bool can_move_furniture( ccb::sim::WorldRuntime &wr, Character &who, tripoint_bub_ms fdest,
                         const tripoint_rel_ms &dp, const bool stairs_move )
{
    map &here = wr.current_map();

    const bool pulling_furniture = !stairs_move && dp.xy() == -who.body_state().grab_point.xy();
    const bool has_floor = ccb::domains::maps::has_floor_or_water( here,  fdest );
    creature_tracker &creatures = *wr.creatures();
    bool is_ramp_or_road = here.has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, fdest ) ||
                           here.has_flag( ter_furn_flag::TFLAG_RAMP_UP, fdest ) ||
                           here.has_flag( ter_furn_flag::TFLAG_ROAD, fdest );
    if( !here.passable( fdest ) ) {
        return false;
    }
    if( const Creature *occupant = creatures.creature_at( fdest ) ) {
        if( occupant != &who || !pulling_furniture ) {
            return false;
        }
    }
    if( !( !pulling_furniture || is_empty( wr, who.pos_bub() + dp ) ) &&
        ( !has_floor || here.has_flag( ter_furn_flag::TFLAG_FLAT, fdest ) ||
          is_ramp_or_road ) ) {
        return false;
    }
    if( here.has_furn( fdest ) ) {
        return false;
    }
    if( here.veh_at( fdest ) ) {
        if( !here.veh_at( fdest )->can_load_furniture() ) {
            return false;
        }
    }
    if( !( !has_floor || here.tr_at( fdest ).is_null() ) ) {
        return false;
    }
    return true;
}

int grabbed_furn_move_time( ccb::sim::WorldRuntime &wr, Character &who,
                            const tripoint_rel_ms &dp, const bool stairs_move )
{
    map &here = wr.current_map();
    if( !ccb::domains::character::validate_grab( who,  here ) ) {
        return 0;
    }

    // Furniture: pull, push, or standing still and nudging object around.
    // Can push furniture out of reach.
    tripoint_bub_ms fpos = who.pos_bub() + who.body_state().grab_point;
    // supposed position of grabbed furniture
    if( !here.has_furn( fpos ) ) {
        return 0;
    }

    tripoint_bub_ms fdest = fpos + dp; // intended destination of furniture.

    const bool canmove = can_move_furniture( wr, who, fdest, dp, stairs_move );
    const furn_t &furntype = here.furn( fpos ).obj();
    const map_stack &ms = here.i_at( fdest );
    const int dst_items = ms.size();

    const bool only_liquid_items = std::all_of( ms.begin(), ms.end(),
    [&]( const item & liquid_item ) {
        return liquid_item.made_of_from_type( phase_id::LIQUID );
    } );

    const bool dst_item_ok = !here.has_flag( ter_furn_flag::TFLAG_NOITEM, fdest ) &&
                             !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, fdest ) &&
                             !here.has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, fdest ) &&
                             only_liquid_items;
    const furn_t &fo = here.furn( fpos ).obj();
    const bool src_item_ok = fo.has_flag( ter_furn_flag::TFLAG_CONTAINER ) ||
                             fo.has_flag( ter_furn_flag::TFLAG_FIRE_CONTAINER ) ||
                             fo.has_flag( ter_furn_flag::TFLAG_SEALED );

    int str_req = furntype.move_str_req;
    // Factor in weight of items contained in the furniture.
    units::mass furniture_contents_weight = 0_gram;
    for( item &contained_item : here.i_at( fpos ) ) {
        furniture_contents_weight += contained_item.weight();
    }
    str_req += furniture_contents_weight / 4_kilogram;
    //ARM_STR affects dragging furniture
    int str = ccb::domains::character::get_arm_str( who );

    const float weary_mult = 1.0f / ccb::domains::character::exertion_adjusted_move_multiplier( who );
    if( !canmove ) { // NOLINT(bugprone-branch-clone)
        return 50 * weary_mult;
    } else if( str_req > str &&
               ccb::sim::random::chance( who.world(),  std::max( 20 - ( str_req - str ), 2 ) ) ) {
        return 100 * weary_mult;
    } else if( !src_item_ok && !dst_item_ok && dst_items > 0 ) {
        return 50 * weary_mult;
    }
    int moves_total = 0;
    moves_total = str_req * 10;
    // Additional penalty if we can't comfortably move it.
    if( str_req > str ) {
        int move_penalty = std::pow( str_req, 2.0 ) + 100.0;
        if( move_penalty <= 1000 ) {
            if( str >= str_req - 3 ) {
                moves_total += std::max( 3000, move_penalty * 10 ) * weary_mult;
            } else {
                moves_total += 100 * weary_mult;
                return moves_total;
            }
        }
        moves_total += move_penalty;
    }
    return moves_total;
}

} // namespace ccb::domains::game

namespace
{

bool check_furn_move_constraints( Character &who, const furn_t &furntype, bool canmove,
                                  int str_req, int str, bool src_item_ok,
                                  bool only_liquid_items, int dst_items )
{
    if( !canmove ) {
        // TODO: What is something?
        who.add_msg_if_player( _( "The %s collides with something." ), furntype.name() );
        return true;
    } else if( str_req > str && who.get_perceived_pain() > 40 &&
               !who.has_trait( trait_CENOBITE ) && !who.has_trait( trait_MASOCHIST ) &&
               !who.has_trait( trait_MASOCHIST_MED ) ) {
        who.add_msg_if_player( m_bad, _( "You are in too much pain to try moving the heavy %s!" ),
                               furntype.name() );
        return true;
    } else if( str_req > str && who.get_perceived_pain() > 50 &&
               ( who.has_trait( trait_MASOCHIST ) || who.has_trait( trait_MASOCHIST_MED ) ) ) {
        who.add_msg_if_player( m_bad,
                               _( "Even with your appetite for pain, you are in too much pain to try moving the heavy %s!" ),
                               furntype.name() );
        return true;
        ///\EFFECT_STR determines ability to drag furniture
    } else if( str_req > str &&
               ccb::sim::random::chance( who.world(),  std::max( 20 - str_req - str, 2 ) ) ) {
        who.add_msg_if_player( m_bad, _( "You strain yourself trying to move the heavy %s!" ),
                               furntype.name() );
        who.mod_pain( 1 ); // Hurt ourselves.
        return true; // furniture and or obstacle wins.
    } else if( !src_item_ok && !only_liquid_items && dst_items > 0 ) {
        who.add_msg_if_player( _( "There's stuff in the way." ) );
        return true;
    }

    // Additional penalty if we can't comfortably move it.
    if( str_req > str ) {
        int move_penalty = std::pow( str_req, 2.0 ) + 100.0;
        if( move_penalty <= 1000 ) {
            if( str >= str_req - 3 ) {
                who.add_msg_if_player( m_bad, _( "The %s is really heavy!" ), furntype.name() );
                if( ccb::sim::random::chance( who.world(),  3 ) ) {
                    who.add_msg_if_player( m_bad, _( "You fail to move the %s." ), furntype.name() );
                    return true;
                }
            } else {
                who.add_msg_if_player( m_bad, _( "The %s is too heavy for you to budge." ), furntype.name() );
                return true;
            }
        }
        if( move_penalty > 500 ) {
            who.add_msg_if_player( _( "Moving the heavy %s is taking a lot of time!" ),
                                   furntype.name() );
        } else if( move_penalty > 200 ) {
            if( ccb::sim::random::chance( who.world(),  3 ) ) { // Nag only occasionally.
                who.add_msg_if_player( _( "It takes some time to move the heavy %s." ),
                                       furntype.name() );
            }
        }
    }
    return false;
}

bool finish_furn_ground_move( const ccb::sim::WorldRuntime &wr, map &here, Character &who,
                              const tripoint_bub_ms &fpos, const tripoint_bub_ms &fdest,
                              const tripoint_rel_ms &dp, const furn_t &furntype,
                              int src_items, int dst_items, bool src_item_ok, bool dst_item_ok,
                              bool only_liquid_items, int fire_intensity, time_duration fire_age,
                              bool pulling_furniture, bool pushing_furniture,
                              bool shifting_furniture )
{
    // Actually move the furniture.
    here.furn_set( fdest, here.furn( fpos ), false, false, true );
    here.furn_set( fpos, furn_str_id::NULL_ID(), true );
    ccb::domains::character::rebind_grab( who, here, fdest );

    if( fire_intensity == 1 && !pulling_furniture ) {
        here.remove_field( fpos, fd_fire );
        ccb::domains::maps::set_field_intensity( here, fdest, fd_fire, fire_intensity );
        ccb::domains::maps::set_field_age( here, fdest, fd_fire, fire_age );
    }

    // Is there is only liquids on the ground, remove them after moving furniture.
    if( dst_items > 0 && only_liquid_items ) {
        here.i_clear( fdest );
    }

    if( src_items > 0 ) { // Move the stuff inside.
        if( dst_item_ok && src_item_ok ) {
            // Assume contents of both cells are legal, so we can just swap contents.
            std::list<item> temp;
            map_stack ms = here.i_at( fpos );
            std::move( ms.begin(), ms.end(), std::back_inserter( temp ) );
            here.i_clear( fpos );
            map_stack destination = here.i_at( fdest );
            for( item &cur_item : temp ) {
                destination.insert( cur_item );
            }
        } else {
            who.add_msg_if_player( _( "Stuff spills from the %s!" ), furntype.name() );
        }
    }

    if( !ccb::domains::maps::has_floor_or_water( here, fdest ) &&
        !here.has_flag( ter_furn_flag::TFLAG_FLAT, fdest ) ) {
        std::string danger_tile = enumerate_as_string( ccb::domains::game::get_dangerous_tile( wr,
                                  fdest ) );
        who.add_msg_if_player( _( "You let go of the %1$s as it falls down the %2$s." ), furntype.name(),
                               danger_tile );
        who.grab( object_type::NONE );
        return true;
    }

    if( shifting_furniture ) {
        // We didn't move
        tripoint_rel_ms d_sum = who.body_state().grab_point + dp;
        if( std::abs( d_sum.x() ) < 2 && std::abs( d_sum.y() ) < 2 && std::abs( d_sum.z() ) < 2 ) {
            who.body_state().grab_point = d_sum; // furniture moved relative to us
        } else { // we pushed furniture out of reach
            who.add_msg_if_player( _( "You let go of the %s." ), furntype.name() );
            who.grab( object_type::NONE );
        }
        return true; // We moved furniture but stayed still.
    }

    if( pushing_furniture && here.impassable( fpos ) ) {
        // Not sure how that chair got into a wall, but don't let player follow.
        who.add_msg_if_player( _( "You let go of the %1$s as it slides past %2$s." ),
                               furntype.name(), here.tername( fdest ) );
        who.grab( object_type::NONE );
        return true;
    }
    return false;
}

} // namespace

namespace ccb::domains::game
{

bool grabbed_furn_move( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_rel_ms &dp,
                        const bool stairs_move )
{
    map &here = wr.current_map();
    if( !ccb::domains::character::validate_grab( who, here ) ) {
        who.grab( object_type::NONE );
        return false;
    }
    // Furniture: pull, push, or standing still and nudging object around.
    // Can push furniture out of reach.
    tripoint_bub_ms fpos = ( who.pos_bub() + who.body_state().grab_point );
    // supposed position of grabbed furniture
    if( !here.has_furn( fpos ) ) {
        // Where did it go? We're grabbing thin air so reset.
        who.add_msg_if_player( m_info, _( "No furniture at grabbed point." ) );
        who.grab( object_type::NONE );
        return false;
    }

    const bool pushing_furniture = !stairs_move && dp.xy() == who.body_state().grab_point.xy();
    const bool pulling_furniture = !stairs_move && dp.xy() == -who.body_state().grab_point.xy();
    const bool shifting_furniture = stairs_move || ( !pushing_furniture && !pulling_furniture );
    const tripoint_bub_ms fdest = fpos + dp;
    const bool canmove = can_move_furniture( wr, who, fdest, dp, stairs_move );

    const furn_t furntype = here.furn( fpos ).obj();
    const int src_items = here.i_at( fpos ).size();
    const map_stack &dst_ms = here.i_at( fdest );
    const int dst_items = dst_ms.size();
    const bool only_liquid_items = std::all_of( dst_ms.begin(), dst_ms.end(),
    [&]( const item & liquid_item ) {
        return liquid_item.made_of_from_type( phase_id::LIQUID );
    } );
    const bool dst_item_ok = !here.has_flag( ter_furn_flag::TFLAG_NOITEM, fdest ) &&
                             !here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, fdest ) &&
                             !here.has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, fdest );
    const furn_t &fo = here.furn( fpos ).obj();
    const bool src_item_ok = fo.has_flag( ter_furn_flag::TFLAG_CONTAINER ) ||
                             fo.has_flag( ter_furn_flag::TFLAG_FIRE_CONTAINER ) ||
                             fo.has_flag( ter_furn_flag::TFLAG_SEALED );
    const int fire_intensity = here.get_field_intensity( fpos, fd_fire );
    const time_duration fire_age = here.get_field_age( fpos, fd_fire );

    int str_req = furntype.move_str_req;
    units::mass furniture_contents_weight = 0_gram;
    for( item &contained_item : here.i_at( fpos ) ) {
        furniture_contents_weight += contained_item.weight();
    }
    str_req += furniture_contents_weight / 4_kilogram;
    const int str = ccb::domains::character::get_arm_str( who );

    if( check_furn_move_constraints( who, furntype, canmove, str_req, str, src_item_ok,
                                     only_liquid_items, dst_items ) ) {
        if( stairs_move ) {
            who.grab( object_type::NONE );
        }
        return true;
    }

    sounds::sound( &wr, fdest, furntype.move_str_req * 2, sounds::sound_t::movement,
                   _( "a scraping noise." ), true, "misc", "scraping" );

    if( here.veh_at( fdest ) ) {
        who.grab( object_type::NONE );
        here.veh_at( fdest )->part_with_feature( "FURNITURE_TIEDOWN", true )->part().load_furniture( here,
                fpos );
        here.furn_set( fpos, furn_str_id::NULL_ID(), true );
        ccb::domains::vehicles::kinematics::invalidate_mass( here.veh_at( fdest )->vehicle() );
        who.add_msg_if_player( _( "You load the furniture onto the vehicle." ) );
        tripoint_rel_ms new_grab_pt( fdest - ( who.pos_bub() +
                                               ( shifting_furniture ? tripoint_rel_ms::zero : dp ) ) );
        if( std::abs( new_grab_pt.x() ) < 2 && std::abs( new_grab_pt.y() ) < 2 &&
            std::abs( new_grab_pt.z() ) < 2 ) {
            who.grab( object_type::FURNITURE_ON_VEHICLE, new_grab_pt );
            ccb::domains::character::rebind_grab( who, here, fdest );
        }
        return shifting_furniture;
    }
    return finish_furn_ground_move( wr, here, who, fpos, fdest, dp, furntype, src_items,
                                    dst_items, src_item_ok, dst_item_ok, only_liquid_items,
                                    fire_intensity, fire_age, pulling_furniture,
                                    pushing_furniture, shifting_furniture );
}

bool grabbed_move( ccb::sim::WorldRuntime &wr, const tripoint_rel_ms &dp, const bool via_ramp,
                   bool stairs_move )
{
    return grabbed_move( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dp, via_ramp,
                         stairs_move );
}

bool grabbed_move( ccb::sim::WorldRuntime &, Character &who, const tripoint_rel_ms &dp,
                   const bool via_ramp, bool stairs_move, const walk_move_choices *choices )
{
    if( who.get_grab_type() == object_type::NONE ) {
        return false;
    }

    // vehicle: pulling, pushing, or moving around the grabbed object.
    if( who.get_grab_type() == object_type::VEHICLE ) {
        return ccb::internal::game_split::dispatch_grabbed_veh_move( who, dp, stairs_move );
    }

    if( who.get_grab_type() == object_type::FURNITURE ||
        who.get_grab_type() == object_type::FURNITURE_ON_VEHICLE ) {
        const activity_execution execution = who.mind().activity.execution();
        const character_action_guard lifetime( who );
        who.assign_activity( move_furniture_activity_actor( dp, via_ramp,
                             choices ? std::make_optional( *choices ) : std::nullopt,
                             stairs_move ) );
        if( lifetime ) {
            who.mind().activity.set_execution( execution );
        }
        return true;
    }

    who.add_msg_if_player( m_info, _( "Nothing at grabbed point %d,%d,%d or bad grabbed object type." ),
                           who.body_state().grab_point.x(), who.body_state().grab_point.y(), who.body_state().grab_point.z() );
    who.grab( object_type::NONE );
    return false;
}

bool walk_move( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc, const bool via_ramp,
                const bool furniture_move )
{
    return walk_move( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dest_loc, via_ramp,
                      furniture_move );
}

bool walk_move( ccb::sim::WorldRuntime &, Character &who, const tripoint_bub_ms &dest_loc,
                const bool via_ramp, const bool furniture_move, const walk_move_choices *choices )
{
    return ccb::domains::movement::default_movement_system().execute_walk(
               who, dest_loc, via_ramp, furniture_move, choices );
}

void vertical_move( ccb::sim::WorldRuntime &, Character &who, int movez, bool force, bool peeking,
                    const vertical_move_choices *choices )
{
    ccb::domains::movement::default_movement_system().execute_vertical(
        who, movez, force, peeking, choices );
}

} // namespace ccb::domains::game

namespace ccb::internal::game_split
{

bool dispatch_grabbed_move( Character &who, const tripoint_rel_ms &dp, const bool via_ramp,
                            const bool stairs_move, const walk_move_choices *const choices )
{
    if( who.get_grab_type() == object_type::NONE ) {
        return false;
    }
    if( who.get_grab_type() == object_type::VEHICLE ) {
        return ccb::internal::game_split::dispatch_grabbed_veh_move( who, dp, stairs_move );
    }
    if( who.get_grab_type() == object_type::FURNITURE ||
        who.get_grab_type() == object_type::FURNITURE_ON_VEHICLE ) {
        const activity_execution execution = who.mind().activity.execution();
        const character_action_guard lifetime( who );
        who.assign_activity( move_furniture_activity_actor( dp, via_ramp,
                             choices ? std::make_optional( *choices ) : std::nullopt,
                             stairs_move ) );
        if( lifetime ) {
            who.mind().activity.set_execution( execution );
        }
        return true;
    }
    who.add_msg_if_player( m_info, _( "Nothing at grabbed point %d,%d,%d or bad grabbed object type." ),
                           who.body_state().grab_point.x(), who.body_state().grab_point.y(), who.body_state().grab_point.z() );
    who.grab( object_type::NONE );
    return false;
}

bool phasing_move( Character &who, const tripoint_bub_ms &dest_loc, const bool via_ramp )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        return ccb::domains::game::phasing_move( *world, who, dest_loc, via_ramp );
    }
    return false;
}

bool phasing_move_enchant( Character &who, const tripoint_bub_ms &dest_loc,
                           const int phase_distance )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        if( world->sim_ops() != nullptr ) {
            const ccb::protocol::world_coord coord{ dest_loc.x(), dest_loc.y(), dest_loc.z() };
            return world->sim_ops()->phasing_move_enchant( who, coord, phase_distance );
        }
    }
    return false;
}

point_rel_sm place_character( Character &who, const tripoint_bub_ms &dest_loc )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        return ccb::domains::game::place_character( *world, who, dest_loc );
    }
    return point_rel_sm::zero;
}

bool vertical_shift( ccb::sim::WorldRuntime &wr, const int dest_z )
{
    return ccb::domains::game::vertical_shift( wr, dest_z );
}

void update_map( Character &who, const bool z_level_changed )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        ccb::domains::game::update_map( *world, who, z_level_changed );
    }
}

} // namespace ccb::internal::game_split
