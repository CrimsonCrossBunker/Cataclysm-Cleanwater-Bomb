#include "domains/game/game_internal.h"
#include "game.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "activity_item_handling.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "cata_utility.h"
#include "character.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "climbing.h"
#include "clzones.h"
#include "computer.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "debug_capture.h"
#include "dialogue.h"
#include "editmap.h"
#include "enums.h"
#include "event_bus.h"
#include "faction.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json-inl.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "gates.h"
#include "iexamine.h"
#include "inventory.h"
#include "item.h"
#include "item_activation.h"
#include "item_contents.h"
#include "item_disposition.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "level_cache.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "messages.h"
#include "mission.h"
#include "monexamine.h"
#include "monster.h"
#include "monstergenerator.h"
#include "move_mode.h"
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "north_america.h"
#include "npc.h"
#include "npc_lifetime.h"
#include "npctrade.h"
#include "omdata.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "panels.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "power_network.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "string_input_popup.h"
#include "surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "veh_appliance.h"
#include "veh_interact.h"
#include "veh_type.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "walking.h"
#include "weather.h"

static const climbing_aid_id climbing_aid_ability_WALL_CLING( "ability_WALL_CLING" );
static const climbing_aid_id climbing_aid_default( "default" );
static const climbing_aid_id climbing_aid_furn_CLIMBABLE( "furn_CLIMBABLE" );
static const efftype_id effect_gliding( "gliding" );
static const efftype_id effect_led_by_leash( "led_by_leash" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_tied( "tied" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const flag_id json_flag_WATERWALKING( "WATERWALKING" );
static const furn_str_id furn_f_rope_up( "f_rope_up" );
static const furn_str_id furn_f_vine_up( "f_vine_up" );
static const furn_str_id furn_f_web_up( "f_web_up" );
static const itype_id itype_manhole_cover( "manhole_cover" );
static const itype_id itype_swim_fins( "swim_fins" );
static const json_character_flag json_flag_CLIMB_FLYING( "CLIMB_FLYING" );
static const json_character_flag json_flag_CLIMB_NO_LADDER( "CLIMB_NO_LADDER" );
static const json_character_flag json_flag_VINE_RAPPEL( "VINE_RAPPEL" );
static const json_character_flag json_flag_WALL_CLING( "WALL_CLING" );
static const json_character_flag json_flag_WEB_RAPPEL( "WEB_RAPPEL" );
static const ter_str_id ter_t_manhole( "t_manhole" );
static const ter_str_id ter_t_manhole_cover( "t_manhole_cover" );

static std::optional<tripoint_bub_ms> find_empty_spot_nearby( const tripoint_bub_ms &pos )
{
    map &here = get_map();
    creature_tracker &creatures = get_creature_tracker();
    for( const tripoint_bub_ms &p : here.points_in_radius( pos, 1 ) ) {
        if( p == pos ) {
            continue;
        }
        if( here.impassable( p ) ) {
            continue;
        }
        if( creatures.creature_at( p ) ) {
            continue;
        }
        return p;
    }
    return std::nullopt;
}

void game::vertical_move( int movez, bool force, bool peeking )
{
    vertical_move( get_avatar(), movez, force, peeking );
}

void game::vertical_move( Character &who, int movez, bool force, bool peeking,
                          const vertical_move_choices *choices )
{
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return;
    }
    const bool local_input = who.is_avatar() && !choices;
    const tripoint_abs_ms origin = who.pos_abs();
    const auto mount = who.mounted_creature;
    const auto at_origin = [&]() {
        return lifetime && who.pos_abs() == origin && who.mounted_creature == mount;
    };
    const int64_t requested_z = static_cast<int64_t>( who.posz() ) + movez;
    if( requested_z < -OVERMAP_DEPTH || requested_z > OVERMAP_HEIGHT ) {
        who.add_msg_if_player( _( "The way is blocked off." ) );
        return;
    }
    if( who.has_flag( json_flag_CANNOT_MOVE ) ) {
        return;
    }

    if( who.is_mounted() ) {
        monster *mons = who.mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            if( !mons->check_mech_powered() ) {
                who.add_msg_if_player( m_bad, _( "Your %s refuses to move as its batteries have been drained." ),
                                       mons->get_name() );
                return;
            }
        }
    }

    map &here = get_map();
    const auto map_context = here.get_context_reference();
    tripoint_bub_ms pos = who.pos_bub( here );
    const optional_vpart_position vehicle_here = here.veh_at( pos );
    const std::optional<tripoint_bub_ms> vehicle_stairs = !force && vehicle_here ?
        vehicle_here->vehicle().deck_transition( here, pos, movez ) : std::nullopt;
    const int64_t deck_vehicle_uid = vehicle_stairs ? vehicle_here->vehicle().uid().get_value() : 0;
    if( vehicle_stairs && ( who.is_mounted() ||
                            get_creature_tracker().creature_at( *vehicle_stairs ) ) ) {
        who.add_msg_if_player( m_info, _( "The vehicle stairs are blocked." ) );
        return;
    }

    // Force means we're going down, even if there's no staircase, etc.
    bool climbing = false;
    climbing_aid_id climbing_aid = climbing_aid_default;
    int move_cost = 100;
    tripoint_bub_ms stairs = vehicle_stairs.value_or(
                                 tripoint_bub_ms( pos.xy(), pos.z() + movez ) );
    bool wall_cling = who.has_flag( json_flag_WALL_CLING );
    bool adjacent_climb = false;
    bool climb_flying = who.has_flag( json_flag_CLIMB_FLYING );
    if( !force && !vehicle_stairs && movez == 1 &&
        !here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos ) &&
        !who.is_underwater() ) {
        // Climbing

        for( const tripoint_bub_ms &p : here.points_in_radius( pos, 2 ) ) {
            if( here.has_flag( ter_furn_flag::TFLAG_CLIMB_ADJACENT, p ) ) {
                adjacent_climb = true;
            }
        }
        if( here.has_floor_or_support( stairs ) ) {
            tripoint_bub_ms dest_phase = pos;
            dest_phase.z() += 1;
            if( phasing_move_enchant( who, dest_phase, who.calculate_by_enchantment( 0,
                    enchant_vals::mod::PHASE_DISTANCE ) ) ) {
                return;
            } else {
                who.add_msg_if_player( m_info, _( "You can't climb here - there's a ceiling above your head." ) );
                return;
            }
        }

        if( !climb_flying && ( who.get_working_arm_count() < 1 &&
                               !here.has_flag( ter_furn_flag::TFLAG_LADDER, pos ) ) ) {
            who.add_msg_if_player( m_info,
                                   _( "You can't climb because your arms are too damaged or encumbered." ) );
            return;
        }

        const int cost = who.climbing_cost( pos, stairs );
        add_msg_debug( debugmode::DF_GAME, "Climb cost %d", cost );
        const bool can_climb_here = cost > 0 ||
                                    who.has_flag( json_flag_CLIMB_NO_LADDER ) || wall_cling || climb_flying;
        if( !can_climb_here && !adjacent_climb ) {
            who.add_msg_if_player( m_info,
                                   _( "You can't climb here - you need walls and/or furniture to brace against." ) );
            return;
        }

        const item_location weapon = who.get_wielded_item();
        if( !climb_flying && !here.has_flag( ter_furn_flag::TFLAG_LADDER, pos ) && weapon &&
            weapon->is_two_handed( who ) ) {
            if( choices ) {
                if( !choices->unwield || weapon->uid().get_value() != choices->wielded_uid ||
                    !execute_item_disposition( who, weapon, *choices->unwield ) || !at_origin() ||
                    who.get_wielded_item() ) {
                    return;
                }
            } else if( local_input && ccb::internal::game_split::confirm_yn_or_headless(
                           "game::vertical_move_unwield",
                           string_format(
                               _( "You can't climb because you have to wield a %s with both hands.\n\nPut it away?" ),
                               weapon->tname() ) ) ) {
                if( !who.unwield() ) {
                    return;
                }
            } else {
                return;
            }
        }

        const auto pts = climb_up_destinations( who, here, stairs );

        if( pts.empty() ) {
            who.add_msg_if_player( m_info,
                                   _( "You can't climb here - there is no terrain above you that would support your weight." ) );
            return;
        } else {
            // TODO: Make it an extended action
            climbing = true;
            climbing_aid = climbing_aid_furn_CLIMBABLE;

            if( climb_flying ) {
                who.set_activity_level( MODERATE_EXERCISE );
                move_cost = 100;
            } else {
                who.set_activity_level( EXTRA_EXERCISE );
                move_cost = cost == 0 ? 1000 : cost + 500;
            }

            // climbing up, select which tile to climb to
            const std::optional<tripoint_bub_ms> pnt = choices ?
                ( choices->landing && here.inbounds( *choices->landing ) ?
                  std::make_optional( here.get_bub( *choices->landing ) ) : std::nullopt ) :
                local_input ? point_selection_menu( pts ) : std::nullopt;
            if( !at_origin() || !pnt || std::find( pts.begin(), pts.end(), *pnt ) == pts.end() ) {
                return;
            }
            if( here.dangerous_field_at( *pnt ) &&
                !( choices ? choices->allow_danger : local_input &&
                   ccb::internal::game_split::confirm_yn_or_headless(
                       "game::vertical_move_danger_climb",
                       _( "There appears to be a dangerous field at your destination.  Continue?" ) ) ) ) {
                return;
            }
            stairs = *pnt;
        }
    }

    if( !force && !vehicle_stairs && movez == -1 &&
        !here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, pos ) &&
        !who.is_underwater() && !here.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER, pos ) &&
        !who.has_effect( effect_gliding ) ) {
        tripoint_bub_ms dest_phase = pos;
        dest_phase.z() -= 1;

        if( wall_cling && !here.has_floor_or_support( pos ) ) {
            climbing = true;
            climbing_aid = climbing_aid_ability_WALL_CLING;
            who.set_activity_level( EXTRA_EXERCISE );
            who.burn_energy_all( -750 );
            move_cost += 500;
        } else if( phasing_move_enchant( who, dest_phase, who.calculate_by_enchantment( 0,
                enchant_vals::mod::PHASE_DISTANCE ) ) ) {
            return;
        } else {
            who.add_msg_if_player( m_info, _( "You can't go down here!" ) );
            return;
        }
    } else if( !climbing && !force && !vehicle_stairs && movez == 1 &&
               !here.has_flag( ter_furn_flag::TFLAG_GOES_UP, pos ) && !who.is_underwater() ) {
        who.add_msg_if_player( m_info, _( "You can't go up here!" ) );
        return;
    }

    if( force ) {
        // Let go of a grabbed cart.
        who.grab( object_type::NONE );
    }

    const int z_after = static_cast<int>( requested_z );
    if( z_after < -OVERMAP_DEPTH ) {
        who.add_msg_if_player( m_info, _( "Halfway down, the way down becomes blocked off." ) );
        return;
    } else if( z_after > OVERMAP_HEIGHT ) {
        who.add_msg_if_player( m_info, _( "Halfway up, the way up becomes blocked off." ) );
        return;
    }

    if( !who.move_effects( false ) && !force ) {
        // move_effects determined we could not move, waste all moves
        if( lifetime ) {
            who.set_moves( 0 );
        }
        return;
    }

    if( !at_origin() ) {
        return;
    }
    if( climbing &&
        slip_down( who, movez > 0 ? climb_maneuver::up : climb_maneuver::down, climbing_aid ) ) {
        return;
    }

    bool swimming = false;
    bool surfacing = false;
    bool submerging = false;
    // > and < are used for diving underwater.
    if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, pos ) ) {
        if( !who.has_flag( json_flag_WATERWALKING ) ) {
            swimming = true;
        }
        const ter_id &target_ter = here.ter( pos + tripoint( 0, 0, movez ) );

        // If we're in a water tile that has both air above and deep enough water to submerge in...
        if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, pos ) &&
            !here.has_flag( ter_furn_flag::TFLAG_WATER_CUBE, pos ) ) {
            // ...and we're trying to swim down
            if( movez == -1 ) {
                // ...and we're already submerged
                if( who.is_underwater() ) {
                    // ...and there's more water beneath us.
                    if( target_ter->has_flag( ter_furn_flag::TFLAG_WATER_CUBE ) ) {
                        // Then go ahead and move down.
                        who.add_msg_if_player( _( "You swim down." ) );
                    } else {
                        // There's no more water beneath us.
                        who.add_msg_if_player( m_info,
                                               _( "You are already underwater and there is no more water beneath you to swim down!" ) );
                        return;
                    }
                }
                // ...and we're not already submerged.
                else {
                    // Check for a flotation device or the WATERWALKING flag first before allowing us to submerge.
                    if( who.worn_with_flag( flag_FLOTATION ) ) {
                        who.add_msg_if_player( m_info, _( "You can't dive while wearing a flotation device." ) );
                        return;
                    }
                    if( who.has_flag( json_flag_WATERWALKING ) ) {
                        who.add_msg_if_player( m_info, _( "You can't dive while walking on water." ) );
                        return;
                    }

                    // Then dive under the surface.
                    who.set_underwater( true );
                    who.add_msg_if_player( _( "You dive underwater!" ) );
                    submerging = true;
                }
            }
            // ...and we're trying to surface
            else if( movez == 1 ) {
                // ... and we're already submerged
                if( who.is_underwater() ) {
                    if( who.swim_speed() < 500 || who.shoe_type_count( itype_swim_fins ) ) {
                        who.set_underwater( false );
                        who.add_msg_if_player( _( "You surface." ) );
                        surfacing = true;
                    } else {
                        who.add_msg_if_player( m_info, _( "You try to surface but can't!" ) );
                        return;
                    }
                }
            }
        }
        // If we're in a water tile that is entirely water
        else if( here.has_flag( ter_furn_flag::TFLAG_WATER_CUBE, pos ) ) {
            // If you're at this point, you should already be underwater, but force that to be the case.
            if( !who.is_underwater() ) {
                who.set_underwater( true );
            }

            // ...and we're trying to swim down
            if( movez == -1 ) {
                // ...and there's more water beneath us.
                if( target_ter->has_flag( ter_furn_flag::TFLAG_WATER_CUBE ) ) {
                    // Then go ahead and move down.
                    who.add_msg_if_player( _( "You swim down." ) );
                } else {
                    who.add_msg_if_player( m_info,
                                           _( "You are already underwater and there is no more water beneath you to swim down!" ) );
                    return;
                }
            }
            // ...and we're trying to move up
            else if( movez == 1 ) {
                // ...and there's more water above us us.
                if( target_ter->has_flag( ter_furn_flag::TFLAG_WATER_CUBE ) ||
                    target_ter->has_flag( ter_furn_flag::TFLAG_DEEP_WATER ) ) {
                    // Then go ahead and move up.
                    who.add_msg_if_player( _( "You swim up." ) );
                } else {
                    who.add_msg_if_player( m_info,
                                           _( "You are already underwater and there is no water above you to swim up!" ) );
                    return;
                }
            }
        }
    }

    // Find the corresponding staircase
    bool rope_ladder = false;
    // TODO: Remove the stairfinding, make the mapgen gen aligned maps
    if( !force && !climbing && !swimming && !vehicle_stairs ) {
        const std::optional<tripoint_bub_ms> pnt = find_or_make_stairs( who, here, z_after, rope_ladder,
            peeking,
            pos, choices );
        if( !pnt ) {
            return;
        }
        stairs = *pnt;
    }

    if( !force && !climbing && here.dangerous_field_at( stairs ) &&
        !( choices ? choices->allow_danger : local_input &&
           ccb::internal::game_split::confirm_yn_or_headless(
               "game::vertical_move_danger",
               _( "There appears to be a dangerous field at your destination.  Continue?" ) ) ) ) {
        return;
    }

    if( !at_origin() || ( vehicle_stairs && !map_context ) || !here.inbounds( stairs ) ) {
        return;
    }
    if( const Character *other = get_creature_tracker().creature_at<Character>( stairs ) ) {
        if( other != &who && ( other->is_avatar() || other->is_player_controlled() ) ) {
            who.add_msg_if_player( _( "Another player is blocking the stairs." ) );
            return;
        }
    }
    // LAST CHANCE TO ABORT! Everything past here assumes the movement is going ahead.
    if( vehicle_stairs ) {
        const optional_vpart_position source = here.veh_at( pos );
        if( !source || source->vehicle().uid().get_value() != deck_vehicle_uid ||
            source->vehicle().deck_transition( here, pos, movez ) != vehicle_stairs ||
            get_creature_tracker().creature_at( stairs ) ) {
            return;
        }
        if( who.in_vehicle ) {
            here.unboard_vehicle( pos );
            if( !at_origin() || !map_context ) {
                return;
            }
        }
    }

    std::vector<shared_ptr_fast<monster>> monsters_following;
    if( std::abs( movez ) == 1 ) {
        bool ladder = here.has_flag( ter_furn_flag::TFLAG_DIFFICULT_Z, pos );
        for( monster &critter : all_monsters() ) {
            if( ladder && !critter.climbs() ) {
                continue;
            }
            // TODO: just check if it's going for the avatar's location, it's simpler
            Creature *target = critter.attack_target();
            if( ( target == &who ) || ( !critter.has_effect( effect_ridden ) &&
                                        ( critter.is_pet_follow() || critter.has_effect( effect_led_by_leash ) ) &&
                                        !critter.has_effect( effect_tied ) && critter.sees( here, who ) ) ) {
                monsters_following.push_back( get_creature_tracker().find( critter.pos_abs() ) );
            }
        }
    }

    if( who.is_mounted() ) {
        monster *crit = who.mounted_creature.get();
        if( crit->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            crit->use_mech_power( who.current_movement_mode()->mech_power_use() + 1_kJ );
        }
    } else if( !who.in_vehicle ) {
        who.mod_moves( -move_cost );
        who.burn_energy_all( -move_cost );
    }

    if( surfacing || submerging ) {
        // Surfacing and submerging don't actually move us anywhere, and just
        // toggle our underwater state in the same location.
        return;
    }

    tripoint_bub_ms old_pos = pos;
    const tripoint_abs_ms old_abs_pos = here.get_abs( old_pos );
    // if an NPC or monster is on the stairs when player ascends/descends
    // they may end up merged on the same tile, do some displacement to resolve that.
    creature_tracker &creatures = get_creature_tracker();
    npc *blocking_npc = creatures.creature_at<npc>( stairs, true );
    if( blocking_npc == &who ) {
        blocking_npc = nullptr;
    }
    if( blocking_npc || creatures.creature_at<monster>( stairs, true ) ) {
        std::string crit_name;
        bool player_displace = false;
        std::optional<tripoint_bub_ms> displace = find_empty_spot_nearby( stairs );
        if( !displace.has_value() ) {
            // They can always move to the previous location of the player.
            displace = old_pos;
        }
        npc *guy = blocking_npc;
        if( guy ) {
            const character_action_guard blocker_lifetime( *guy );
            crit_name = guy->get_name();
            tripoint_bub_ms old_pos = guy->pos_bub( here );
            if( !guy->is_enemy() ) {
                guy->move_away_from( stairs, true );
                if( !at_origin() ) {
                    return;
                }
                if( !blocker_lifetime ) {
                    guy = nullptr;
                } else if( old_pos == guy->pos_bub( here ) ) {
                    player_displace = true;
                } else {
                    who.add_msg_if_player( _( "%s moves out of the way for you." ), guy->get_name() );
                }
            } else {
                player_displace = true;
            }
        }
        const auto blocking_monster = creatures.find( here.get_abs( stairs ) );
        monster *mon = blocking_monster.get();
        // if the monster is ridden by the player or an NPC:
        // Dont displace them. If they are mounted by a friendly NPC,
        // then the NPC will already have been displaced just above.
        // if they are ridden by the player, we want them to coexist on same tile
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
        if( !at_origin() ) {
            return;
        }
    }

    if( !at_origin() ) {
        return;
    }
    const tripoint_abs_ms destination = here.get_abs( stairs );
    const bool z_level_changed = who.is_avatar() ? vertical_shift( destination.z() ) :
                                 destination.z() != origin.z();
    who.setpos( destination, false );
    if( !lifetime ) {
        return;
    }
    if( who.is_avatar() && !force ) {
        update_map( who, z_level_changed );
    }
    const auto landing_context = here.get_context_reference();
    pos = who.pos_bub( here );
    old_pos = here.get_bub( old_abs_pos );
    stairs = here.get_bub( destination );

    if( who.grab_point != tripoint_rel_ms::zero ) {
        who.grab_point.z() = who.grab_point.z() - movez;
        std::optional<tripoint_rel_ms> dir;
        if( choices ) {
            dir = choices->drag_direction;
        } else if( local_input ) {
            dir = choose_direction( _( "Select a direction to push grabbed object towards." ) );
        }
        if( !dir ) {
            who.grab( object_type::NONE );
        } else { // Try to vertically move whatever we're grabbing.
            const tripoint_rel_ms new_rel = pos - old_pos - who.grab_point;
            if( dir->z() == 0 && std::abs( dir->x() ) <= 1 && std::abs( dir->y() ) <= 1 &&
                *dir != tripoint_rel_ms::zero ) {
                grabbed_move( who, new_rel + *dir, false, true );
            }
        }
    }

    if( !lifetime ) {
        return;
    }
    // Now that we know the player's destination position, we can move their mount as well
    if( who.is_mounted() ) {
        who.mounted_creature->setpos( here, pos );
    }

    // This ugly check is here because of stair teleport bullshit
    // TODO: Remove stair teleport bullshit
    if( rl_dist( pos, old_pos ) <= 1 ) {
        for( const auto &follower : monsters_following ) {
            if( follower && !follower->is_dead() &&
                get_creature_tracker().find( follower->pos_abs() ) == follower ) {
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
        here.spawn_item( stairs + point( rng( -1, 1 ), rng( -1, 1 ) ), itype_manhole_cover );
        here.ter_set( stairs, ter_t_manhole );
    }

    if( !lifetime ) {
        return;
    }
    if( who.is_hauling() ) {
        start_hauling( who, old_pos );
    }

    if( !lifetime ) {
        return;
    }
    here.invalidate_map_cache( who.posz() );
    here.build_map_cache( who.posz() );
    if( vehicle_stairs && landing_context && !who.in_vehicle && who.pos_abs() == destination ) {
        const optional_vpart_position landing = here.veh_at( who.pos_bub( here ) );
        if( landing && landing->vehicle().uid().get_value() == deck_vehicle_uid &&
            landing.part_with_feature( VPFLAG_BOARDABLE, true ) ) {
            here.board_vehicle( who.pos_bub( here ), &who );
        }
    }
    if( lifetime ) {
        who.gravity_check();
    }

    if( !lifetime ) {
        return;
    }
    who.recoil = MAX_RECOIL;

    cata_event_dispatch::character_moves( old_abs_pos, who, here );
}
