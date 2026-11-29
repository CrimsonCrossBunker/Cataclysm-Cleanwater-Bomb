#define MP_ENABLED
#include "domains/game/game_internal.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "action.h"
#include "activity_actor_definitions.h"
#include "activity_item_handling.h"
#include "activity_type.h"
#include "auto_pickup.h"
#include "avatar.h"
#include "avatar_action.h"
#include "basecamp.h"
#include "bodypart.h"
#include "butchery.h"
#include "butchery_requirements.h"
#include "calendar.h"
#include "cata_path.h"
#include "cata_utility.h"
#include "character_action_guard.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "clzones.h"
#include "computer.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "damage.h"
#include "dialogue.h"
#include "legacy_frontends/menus/editmap.h"
#include "enums.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flexbuffer_json-inl.h"
#include "game_inventory.h"
#include "gates.h"
#include "iexamine.h"
#include "inventory.h"
#include "item_activation.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_disposition.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_search.h"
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
#include "mp_inventory_activity.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "npctrade.h"
#include "omdata.h"
#include "options.h"
#include "overmap.h"
#include "overmapbuffer.h"
#include "legacy_frontends/menus/panels.h"
#include "path_info.h"
#include "pathfinding.h"
#include "pickup.h"
#include "player_activity.h"
#include "power_network.h"
#include "profession.h"
#include "recipe.h"
#include "rng.h"
#include "safe_reference.h"
#include "scent_map.h"
#include "sounds.h"
#include "start_location.h"
#include "string_formatter.h"
#include "legacy_frontends/menus/surroundings_menu.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "uistate.h"
#include "veh_appliance.h"
#include "legacy_frontends/menus/veh_interact.h"
#include "veh_type.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "walking.h"
#include "weakpoint.h"
#include "weather.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#ifdef MP_ENABLED
    #include "mp_gamestate.h"
    #include "mp_melee.h"
    #include "mp_unload.h"
    #include "mp_equipment.h"
#endif

static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_bouldering( "bouldering" );
static const efftype_id effect_no_sight( "no_sight" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_riding( "riding" );
static const efftype_id effect_tetanus( "tetanus" );
static const flag_id json_flag_WATERWALKING( "WATERWALKING" );
static const json_character_flag json_flag_ALL_TERRAIN_NAVIGATION( "ALL_TERRAIN_NAVIGATION" );
static const json_character_flag json_flag_INFECTION_IMMUNE( "INFECTION_IMMUNE" );
static const proficiency_id proficiency_prof_parkour( "prof_parkour" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );
static const trait_id trait_INFRESIST( "INFRESIST" );
static const trait_id trait_THICKSKIN( "THICKSKIN" );
static const trait_id trait_WAYFARER( "WAYFARER" );
static const zone_type_id zone_type_NO_AUTO_PICKUP( "NO_AUTO_PICKUP" );

static void autopulp_or_butcher( Character &u )
{

    const std::string pulp_butcher = get_option<std::string>( "AUTO_PULP_BUTCHER" );

    if( pulp_butcher == "off" ) {
        return;
    }

    enum class AUTO_AREA : int {
        CENTER,
        ADJACENT
    };

    enum class AUTO_TYPE : int {
        BUTCHER_QUICK,
        PULP,
        PULP_OR_DISMEMBER
    };

    enum class AUTO_WHO : int {
        ALL,
        ZOMBIES
    };

    map &here = get_map();
    AUTO_AREA area{};
    AUTO_TYPE type{};
    AUTO_WHO who{};

    // probably replace this with enum
    if( pulp_butcher == "butcher" ) {
        area = AUTO_AREA::CENTER;
        type = AUTO_TYPE::BUTCHER_QUICK;
        who = AUTO_WHO::ALL;
    } else if( pulp_butcher == "pulp" ) {
        area = AUTO_AREA::CENTER;
        type = AUTO_TYPE::PULP;
        who = AUTO_WHO::ALL;
    } else if( pulp_butcher == "pulp_adjacent" ) {
        area = AUTO_AREA::ADJACENT;
        type = AUTO_TYPE::PULP;
        who = AUTO_WHO::ALL;
    } else if( pulp_butcher == "pulp_zombie_only" ) {
        area = AUTO_AREA::CENTER;
        type = AUTO_TYPE::PULP;
        who = AUTO_WHO::ZOMBIES;
    } else if( pulp_butcher == "pulp_adjacent_zombie_only" ) {
        area = AUTO_AREA::ADJACENT;
        type = AUTO_TYPE::PULP;
        who = AUTO_WHO::ZOMBIES;
    } else if( pulp_butcher == "pulp_or_dismember" ) {
        area = AUTO_AREA::CENTER;
        type = AUTO_TYPE::PULP_OR_DISMEMBER;
        who = AUTO_WHO::ALL;
    } else if( pulp_butcher == "pulp_or_dismember_adjacent" ) {
        area = AUTO_AREA::ADJACENT;
        type = AUTO_TYPE::PULP_OR_DISMEMBER;
        who = AUTO_WHO::ALL;
    } else if( pulp_butcher == "pulp_or_dismember_zombies_only" ) {
        area = AUTO_AREA::CENTER;
        type = AUTO_TYPE::PULP_OR_DISMEMBER;
        who = AUTO_WHO::ZOMBIES;
    } else if( pulp_butcher == "pulp_or_dismember_zombies_only_adjacent" ) {
        area = AUTO_AREA::ADJACENT;
        type = AUTO_TYPE::PULP_OR_DISMEMBER;
        who = AUTO_WHO::ZOMBIES;
    }

    std::vector<tripoint_bub_ms> target;
    switch( area ) {
        case AUTO_AREA::CENTER: {
            target.push_back( u.pos_bub() );
            break;
        }
        case AUTO_AREA::ADJACENT: {
            target.reserve( eight_horizontal_neighbors.size() );
            for( const tripoint &dir : eight_horizontal_neighbors ) {
                target.emplace_back( u.pos_bub() + dir );
            }
            break;
        }
    }

    std::vector<item_location> corpses;
    for( const tripoint_bub_ms &pos : target ) {
        for( item &it : here.i_at( pos ) ) {
            // skip not corpses or corpses that are already pulped
            if( !ccb::domains::items::can_revive( it ) ) {
                continue;
            }
            if( who == AUTO_WHO::ZOMBIES && !ccb::domains::items::get_mtype( it )->has_flag( mon_flag_REVIVES ) ) {
                continue;
            }
            const item_location corpse_loc( map_cursor( pos ), &it );
            corpses.push_back( corpse_loc );
        }
    }

    if( corpses.empty() ) {
        return;
    }
    switch( type ) {
        case AUTO_TYPE::BUTCHER_QUICK: {
            std::vector<butchery_data> butchery_list;
            for( item_location corpse : corpses ) {
                butchery_data bd( corpse, butcher_type::QUICK );
                butchery_list.emplace_back( bd );
            }
            if( !butchery_list.empty() ) {
                u.assign_activity( butchery_activity_actor( butchery_list ) );
            }
            return;
        }
        case AUTO_TYPE::PULP: {
            if( !corpses.empty() ) {
                u.assign_activity( pulp_activity_actor( corpses ) );
            }
            return;
        }
        case AUTO_TYPE::PULP_OR_DISMEMBER: {

            std::vector<item_location> to_be_pulped;
            std::vector<butchery_data> to_be_butchered;
            to_be_pulped.reserve( corpses.size() );
            to_be_butchered.reserve( corpses.size() );
            for( item_location &loc : corpses ) {
                if( g->can_pulp_corpse( u, *ccb::domains::items::get_mtype( *(loc.get_item()) ) ) ) {
                    to_be_pulped.emplace_back( loc );
                } else {
                    butchery_data bd( loc, butcher_type::DISMEMBER );
                    to_be_butchered.emplace_back( bd );
                }
            }

            // what happens right now is that whatever activity is assigned last is one that actually fires
            // it would be nice to make it to store activity in backlog and fire from it
            // (doesn't work because in this case activity starts from the middle, bypassing ::start() function)
            // or some another reasonable alternative
            // but this would suffice
            if( !to_be_butchered.empty() ) {
                u.assign_activity( player_activity( butchery_activity_actor( to_be_butchered ) ) );
            }
            if( !to_be_pulped.empty() ) {
                u.assign_activity( player_activity( pulp_activity_actor( to_be_pulped ) ) );
            }
            return;
        }
    }
}

point_rel_sm game::place_player( const tripoint_bub_ms &dest_loc, bool quick )
{
    return place_character( u, dest_loc, quick );
}

point_rel_sm game::place_character( Character &who, const tripoint_bub_ms &dest_loc, bool quick )
{
    map &here = get_map();
    const character_action_guard lifetime( who );
    if( !here.inbounds( dest_loc ) || !lifetime ) {
        return point_rel_sm::zero;
    }
    if( const Character *occupant = get_creature_tracker().creature_at<Character>( dest_loc ) ) {
        if( occupant != &who ) {
            return point_rel_sm::zero;
        }
    }
    const tripoint_abs_ms original_position = who.pos_abs();
    const auto still_at_origin = [&]() {
        return lifetime && who.pos_abs() == original_position;
    };
    const optional_vpart_position vp1 = here.veh_at( dest_loc );
    if( const std::optional<std::string> label = vp1.get_label() ) {
        who.add_msg_if_player( m_info, _( "Label here: %s" ), *label );
    }
    std::string signage = here.get_signage( dest_loc );
    if( !signage.empty() ) {
        if( !who.has_trait( trait_ILLITERATE ) ) {
            who.add_msg_if_player( m_info, _( "The sign says: %s" ), signage );
        } else {
            who.add_msg_if_player( m_info, _( "There is a sign here, but you are unable to read it." ) );
        }
    }
    if( ccb::domains::maps::has_graffiti_at( here,  dest_loc ) ) {
        if( !who.has_trait( trait_ILLITERATE ) ) {
            who.add_msg_if_player( m_info, _( "Written here: %s" ), ccb::domains::maps::graffiti_at( here,  dest_loc ) );
        } else {
            who.add_msg_if_player( m_info, _( "Something is written here, but you are unable to read it." ) );
        }
    }
    // Environmental effects belong to the body being placed.
    if( here.has_flag( ter_furn_flag::TFLAG_ROUGH, dest_loc ) && ( !who.body_state().in_vehicle ) &&
        ( !who.is_mounted() ) && !who.has_flag( json_flag_ALL_TERRAIN_NAVIGATION ) ) {
        if( one_in( 5 ) && who.get_armor_type( damage_bash, bodypart_id( "foot_l" ) ) < rng( 2, 5 ) ) {
            who.add_msg_if_player( m_bad, _( "You hurt your left foot on the %s!" ),
                                   here.has_flag_ter( ter_furn_flag::TFLAG_ROUGH,
                                           dest_loc ) ? here.tername( dest_loc ) : here.furnname(
                                       dest_loc ) );
            who.deal_damage( nullptr, bodypart_id( "foot_l" ), damage_instance( damage_cut, 1 ) );
            if( !still_at_origin() ) {
                return point_rel_sm::zero;
            }
        }
        if( one_in( 5 ) && who.get_armor_type( damage_bash, bodypart_id( "foot_r" ) ) < rng( 2, 5 ) ) {
            who.add_msg_if_player( m_bad, _( "You hurt your right foot on the %s!" ),
                                   here.has_flag_ter( ter_furn_flag::TFLAG_ROUGH,
                                           dest_loc ) ? here.tername( dest_loc ) : here.furnname(
                                       dest_loc ) );
            who.deal_damage( nullptr, bodypart_id( "foot_r" ), damage_instance( damage_cut, 1 ) );
            if( !still_at_origin() ) {
                return point_rel_sm::zero;
            }
        }
    }
    if( !still_at_origin() ) {
        return point_rel_sm::zero;
    }
    ///\EFFECT_DEX increases chance of avoiding cuts on sharp terrain
    if( here.has_flag( ter_furn_flag::TFLAG_SHARP, dest_loc ) && !one_in( 3 ) &&
        !who.has_flag( json_flag_ALL_TERRAIN_NAVIGATION ) &&
        !x_in_y( 1 + who.get_dex() / 2.0, 40 ) &&
        ( !who.body_state().in_vehicle && !here.veh_at( dest_loc ) ) &&
        ( !who.has_proficiency( proficiency_prof_parkour ) ||
          one_in( 4 ) ) && ( who.has_trait( trait_THICKSKIN ) ? !one_in( 8 ) : true ) ) {
        const int sharp_damage = rng( 1, 10 );
        if( who.is_mounted() ) {
            if( who.body_state().mounted_creature->get_armor_type( damage_cut, bodypart_id( "torso" ) ) < sharp_damage &&
                who.body_state().mounted_creature->get_hp() > sharp_damage ) {
                who.add_msg_if_player( _( "Your %s gets cut!" ), who.body_state().mounted_creature->get_name() );
                who.body_state().mounted_creature->apply_damage( nullptr, bodypart_id( "torso" ), sharp_damage );
            }
        } else {
            if( who.get_hp() > sharp_damage ) {
                const bodypart_id bp = who.get_random_body_part();
                if( who.deal_damage( nullptr, bp,
                                     damage_instance( damage_cut, sharp_damage ) ).total_damage() > 0 ) {
                    if( !still_at_origin() ) {
                        return point_rel_sm::zero;
                    }
                    //~ 1$s - bodypart name in accusative, 2$s is terrain name.
                    who.add_msg_if_player( m_bad, _( "You cut your %1$s on the %2$s!" ),
                                           body_part_name_accusative( bp ),
                                           here.has_flag_ter( ter_furn_flag::TFLAG_SHARP,
                                                   dest_loc ) ? here.tername( dest_loc ) : here.furnname(
                                               dest_loc ) );
                    if( !who.has_flag( json_flag_INFECTION_IMMUNE ) ) {
                        const int chance_in = who.has_trait( trait_INFRESIST ) ? 1024 : 256;
                        if( one_in( chance_in ) ) {
                            who.add_effect( effect_tetanus, 1_turns, true );
                        }
                    }
                }
            }
        }
    }
    if( !still_at_origin() ) {
        return point_rel_sm::zero;
    }
    if( here.has_flag( ter_furn_flag::TFLAG_UNSTABLE, dest_loc ) &&
        !who.is_mounted() && !ccb::domains::maps::has_vehicle_floor( here,  dest_loc ) ) {
        who.add_effect( effect_bouldering, 1_turns, true );
    } else if( who.has_effect( effect_bouldering ) ) {
        who.remove_effect( effect_bouldering );
    }
    if( !still_at_origin() ) {
        return point_rel_sm::zero;
    }
    if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_SIGHT, dest_loc ) ) {
        who.add_effect( effect_no_sight, 1_turns, true );
    } else if( who.has_effect( effect_no_sight ) ) {
        who.remove_effect( effect_no_sight );
    }

    if( !still_at_origin() ) {
        return point_rel_sm::zero;
    }
    // If we moved out of the nonant, we need update our map data
    if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, dest_loc ) && who.has_effect( effect_onfire ) ) {
        who.add_msg_if_player( _( "The water puts out the flames!" ) );
        who.remove_effect( effect_onfire );
        if( who.is_mounted() ) {
            monster *mon = who.body_state().mounted_creature.get();
            if( mon->has_effect( effect_onfire ) ) {
                mon->remove_effect( effect_onfire );
            }
        }
    }

    if( !still_at_origin() ) {
        return point_rel_sm::zero;
    }
    if( const auto mon_ptr = get_creature_tracker().find( here.get_abs( dest_loc ) ) ) {
        monster &critter = *mon_ptr;
        // Creatures under a solid surface coexist with the player on the tile
        if( critter.is_underwater() &&
            here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, dest_loc ) ) {
            // Fish stays under the walkway/ice, no displacement needed
        } else {
            // We displaced a monster. It's probably a bug if it wasn't a friendly mon...
            // Immobile monsters can't be displaced.
            // TODO: handling for ridden creatures other than players mount.
            if( !critter.has_effect( effect_ridden ) ) {
                if( who.is_mounted() ) {
                    std::vector<tripoint_bub_ms> maybe_valid;
                    for( const tripoint_bub_ms &jk : here.points_in_radius( critter.pos_bub(), 1 ) ) {
                        if( is_empty( jk ) ) {
                            maybe_valid.push_back( jk );
                        }
                    }
                    bool moved = false;
                    while( !maybe_valid.empty() ) {
                        if( critter.move_to( random_entry_removed( maybe_valid ) ) ) {
                            who.add_msg_if_player( _( "You push the %s out of the way." ), critter.name() );
                            moved = true;
                        }
                    }
                    if( !moved ) {
                        who.add_msg_if_player( _( "There is no room to push the %s out of the way." ), critter.name() );
                        return point_rel_sm::zero;
                    }
                } else {
                    // Force the movement even though the player is there right now.
                    const bool moved = critter.move_to( who.pos_bub(), /*force=*/false, /*step_on_critter=*/true );
                    if( moved ) {
                        who.add_msg_if_player( _( "You displace the %s." ), critter.name() );
                    } else {
                        who.add_msg_if_player( _( "You cannot move the %s out of the way." ), critter.name() );
                        return point_rel_sm::zero;
                    }
                }
            } else if( !who.has_effect( effect_riding ) ) {
                who.add_msg_if_player( _( "You cannot move the %s out of the way." ), critter.name() );
                return point_rel_sm::zero;
            }
        }
    }

    if( !still_at_origin() ) {
        return point_rel_sm::zero;
    }
    // If the player is in a vehicle, unboard them from the current part
    bool was_in_control_same_pos = false;
    if( who.body_state().in_vehicle ) {
        if( who.pos_bub() == dest_loc ) {
            was_in_control_same_pos = true;
        } else {
            if( here.veh_at( who.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
                ccb::domains::maps::unboard_vehicle( here,  who.pos_bub() );
            } else {
                who.body_state().in_vehicle = false;
                who.body_state().controlling_vehicle = false;
            }
        }
    }
    // Move the player
    // Start with z-level, to make it less likely that old functions (2D ones) freak out
    bool z_level_changed = false;
    if( who.capabilities().requires_prompts && dest_loc.z() != here.get_abs_sub().z() ) {
        z_level_changed = vertical_shift( dest_loc.z() );
    }

    if( who.is_hauling() && ( !here.can_put_items( dest_loc ) ||
                              here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, dest_loc ) ||
                              vp1 ) ) {
        // returns false if not automoving in the first place
        if( who.capabilities().requires_prompts &&
            ccb::internal::game_split::cancel_auto_move( who, _( "You're about to stop hauling!" ) ) ) {
            return point_rel_sm::zero;
        } else {
            ccb::domains::character::stop_hauling( who );
        }
    }
    who.setpos( here, dest_loc );
    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    if( who.is_mounted() ) {
        monster *mon = who.body_state().mounted_creature.get();
        mon->setpos( here, who.pos_bub() );
        mon->process_triggers();
        ccb::domains::maps::creature_in_field( here,  *mon );
    }
    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    const point_rel_sm submap_shift = is_primary_player( who ) ?
                                      update_map( who, z_level_changed ) : point_rel_sm::zero;
    // Important: don't use dest_loc after this line. `update_map` may have shifted the map
    // and dest_loc was not adjusted and therefore is still in the un-shifted system and probably wrong.
    // If you must use it you can calculate the position in the new, shifted system with
    // adjusted_pos = ( old_pos.x - submap_shift.x * SEEX, old_pos.y - submap_shift.y * SEEY, old_pos.z )

    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    //Auto pulp or butcher and Auto foraging
    if( is_primary_player( who ) && !quick && get_option<bool>( "AUTO_FEATURES" )  && mostseen == 0 &&
        !who.is_mounted() ) {
        static constexpr std::array<direction, 8> adjacentDir = {
            direction::NORTH, direction::NORTHEAST, direction::EAST, direction::SOUTHEAST,
            direction::SOUTH, direction::SOUTHWEST, direction::WEST, direction::NORTHWEST
        };

        const std::string forage_type = get_option<std::string>( "AUTO_FORAGING" );
        if( forage_type != "off" ) {
            const auto forage = [&]( const tripoint_bub_ms & pos ) {
                const ter_t &xter_t = *here.ter( pos );
                const furn_t &xfurn_t = *here.furn( pos );
                const bool forage_everything = forage_type == "all";
                const bool forage_bushes = forage_everything || forage_type == "bushes";
                const bool forage_trees = forage_everything || forage_type == "trees";
                const bool forage_crops = forage_everything || forage_type == "crops";
                if( !xter_t.can_examine( pos ) && !xfurn_t.can_examine( pos ) ) {
                    return;
                } else if( ( forage_bushes && xter_t.has_examine( iexamine::shrub_marloss ) ) ||
                           ( forage_bushes && xter_t.has_examine( iexamine::shrub_wildveggies ) ) ||
                           ( forage_bushes && xter_t.has_examine( iexamine::harvest_ter_nectar ) ) ||
                           ( forage_trees && xter_t.has_examine( iexamine::tree_marloss ) ) ||
                           ( forage_trees && xter_t.has_examine( iexamine::harvest_ter ) ) ||
                           ( forage_trees && xter_t.has_examine( iexamine::harvest_ter_nectar ) ) ||
                           ( forage_crops && xter_t.has_examine( iexamine::harvest_plant_ex ) )
                         ) {
                    xter_t.examine( who, pos );
                } else if( ( forage_everything && xfurn_t.has_examine( iexamine::harvest_furn ) ) ||
                           ( forage_everything && xfurn_t.has_examine( iexamine::harvest_furn_nectar ) ) ||
                           ( forage_crops && xfurn_t.has_examine( iexamine::harvest_plant_ex ) )
                         ) {
                    xfurn_t.examine( who, pos );
                }
            };

            for( const direction &elem : adjacentDir ) {
                forage( who.pos_bub() + displace_XY( elem ) );
            }
        }

        autopulp_or_butcher( who );
    }

    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    // Auto pickup
    const monster_visible_info *mvi = who.get_mon_visible_ptr();
    if( is_primary_player( who ) && !quick && !who.is_mounted() && get_option<bool>( "AUTO_PICKUP" ) &&
        !who.is_hauling() &&
        ( !get_option<bool>( "AUTO_PICKUP_SAFEMODE" ) ||
          !mvi || !mvi->has_dangerous_creature_in_proximity ) &&
        ( here.has_items( who.pos_bub() ) || get_option<bool>( "AUTO_PICKUP_ADJACENT" ) ) ) {
        Pickup::autopickup( who.pos_bub() );
    }

    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    // If the new tile is a boardable part, board it
    if( !was_in_control_same_pos &&
        here.veh_at( who.pos_bub() ).part_with_feature( "BOARDABLE", true ) && !who.is_mounted() ) {
        ccb::domains::maps::board_vehicle( here,  who.pos_bub(), &who );
    }

    // Traps!
    // Try to detect.
    ccb::domains::character::search_surroundings( who );
    if( who.is_mounted() ) {
        ccb::domains::maps::creature_on_trap( here,  *who.body_state().mounted_creature );
    } else {
        ccb::domains::maps::creature_on_trap( here,  who );
    }
    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    // Drench the player if swimmable
    if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, who.pos_bub() ) &&
        !here.has_flag_furn( "BRIDGE", who.pos_bub() ) &&
        !( who.is_mounted() || ( who.body_state().in_vehicle && here.veh_at( who.pos_bub() ) &&
                                 here.veh_at( who.pos_bub() )->vehicle().can_float( here ) ) ) &&
        !who.has_flag( json_flag_WATERWALKING ) ) {
        ccb::domains::character::drench( who,  80, who.get_drenching_body_parts( false, false ),
                    false );
    }

    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    // List items here
    if( who.capabilities().requires_prompts && !quick && !here.has_flag( ter_furn_flag::TFLAG_SEALED, who.pos_bub() ) ) {
        if( get_option<bool>( "NO_AUTO_PICKUP_ZONES_LIST_ITEMS" ) ||
            !check_zone( zone_type_NO_AUTO_PICKUP, who.pos_bub() ) ) {
            const map_stack &ms = here.i_at( who.pos_bub() );
            if( who.is_blind() && !ms.empty() ) {
                who.add_msg_if_player( _( "There's something here, but you can't see what it is." ) );
            } else if( here.has_items( who.pos_bub() ) ) {
                std::vector<std::string> names;
                std::vector<size_t> counts;
                std::vector<item> items;
                for( const item &tmpitem : ms ) {

                    std::string next_tname = tmpitem.tname();
                    std::string next_dname = tmpitem.display_name();
                    bool by_charges = tmpitem.count_by_charges();
                    bool got_it = false;
                    for( size_t i = 0; i < names.size(); ++i ) {
                        if( by_charges && next_tname == names[i] ) {
                            counts[i] += tmpitem.charges;
                            got_it = true;
                            break;
                        } else if( next_dname == names[i] ) {
                            counts[i] += 1;
                            got_it = true;
                            break;
                        }
                    }
                    if( !got_it ) {
                        if( by_charges ) {
                            names.push_back( tmpitem.tname( tmpitem.charges ) );
                            counts.push_back( tmpitem.charges );
                        } else {
                            names.push_back( tmpitem.display_name( 1 ) );
                            counts.push_back( 1 );
                        }
                        items.push_back( tmpitem );
                    }
                    if( names.size() > 10 ) {
                        break;
                    }
                }
                for( size_t i = 0; i < names.size(); ++i ) {
                    if( !items[i].count_by_charges() ) {
                        names[i] = items[i].display_name( counts[i] );
                    } else {
                        names[i] = items[i].tname( counts[i] );
                    }
                }
                int and_the_rest = 0;
                for( size_t i = 0; i < names.size(); ++i ) {
                    //~ number of items: "<number> <item>"
                    std::string fmt = n_gettext( "%1$d %2$s", "%1$d %2$s", counts[i] );
                    names[i] = string_format( fmt, counts[i], names[i] );
                    // Skip the first two.
                    if( i > 1 ) {
                        and_the_rest += counts[i];
                    }
                }

                if( get_option<bool>( "LOG_ITEMS_ON_THE_GROUND" ) ) {
                    if( names.size() == 1 ) {
                        who.add_msg_if_player( _( "You see here %s." ), names[0] );
                    } else if( names.size() == 2 ) {
                        who.add_msg_if_player( _( "You see here %s and %s." ), names[0], names[1] );
                    } else if( names.size() == 3 ) {
                        who.add_msg_if_player( _( "You see here %s, %s, and %s." ), names[0], names[1], names[2] );
                    } else if( and_the_rest < 7 ) {
                        who.add_msg_if_player( n_gettext( "You see here %s, %s and %d more item.",
                                                          "You see here %s, %s and %d more items.",
                                                          and_the_rest ),
                                               names[0], names[1], and_the_rest );
                    } else {
                        who.add_msg_if_player( _( "You see here %s and many more items." ), names[0] );
                    }
                }
            }
        }
    }

    if( !was_in_control_same_pos &&
        ( here.veh_at( who.pos_bub() ).part_with_feature( "CONTROL_ANIMAL", true ) ||
          here.veh_at( who.pos_bub() ).part_with_feature( "CONTROLS", true ) ) && who.body_state().in_vehicle &&
        !who.is_mounted() ) {
        who.add_msg_if_player( _( "There are vehicle controls here." ) );
        if( !who.has_trait( trait_WAYFARER ) ) {
            who.add_msg_if_player( m_info, _( "%s to drive." ), press_x( ACTION_CONTROL_VEHICLE ) );
        }
    } else if( here.veh_at( who.pos_bub() ).part_with_feature( "CONTROLS", true ) && who.body_state().in_vehicle &&
               who.is_mounted() ) {
        who.add_msg_if_player(
            _( "There are vehicle controls here but you cannot reach them whilst mounted." ) );
    }
    return submap_shift;
}

void game::place_player_overmap( const tripoint_abs_omt &om_dest, bool move_player )
{
    map &here = get_map();

    // if player is teleporting around, they don't bring their horse with them
    if( u.is_mounted() ) {
        u.remove_effect( effect_riding );
        u.body_state().mounted_creature->remove_effect( effect_ridden );
        u.body_state().mounted_creature = nullptr;
    }
    const bool hosting = cata_mp::is_hosting() && &here == &reality_bubble();
    if( hosting ) {
        cata_mp::refresh_resident_regions( true );
    }
    if( !hosting || !multiplayer_session().has_regions() ) {
        unload_npcs();
        for( monster &critter : all_monsters() ) {
            despawn_monster( critter );
        }
    }
    if( u.body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here,  u.pos_bub() );
    }
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
        ccb::domains::maps::clear_vehicle_list( here,  z );
    }
    ccb::domains::maps::rebuild_vehicle_level_caches( here );
    here.access_cache( here.get_abs_sub().z() ).map_memory_cache_dec.reset();
    here.access_cache( here.get_abs_sub().z() ).map_memory_cache_ter.reset();
    // offset because load_map expects the coordinates of the top left corner, but the
    // player will be centered in the middle of the map.
    const tripoint_abs_sm map_sm_pos =
        project_to<coords::sm>( om_dest ) - point( HALF_MAPSIZE, HALF_MAPSIZE );
    const tripoint_bub_ms player_pos( u.pos_bub().xy(), map_sm_pos.z() );
    load_map( map_sm_pos );
    if( hosting ) {
        unload_creatures_outside_resident_maps();
    }
    load_npcs();
    if( hosting && multiplayer_session().has_regions() ) {
        const map_simulation_regions regions = multiplayer_session().simulation_regions( here );
        here.spawn_monsters( true, false, &regions );
    } else {
        here.spawn_monsters( true ); // Static monsters
    }
    update_overmap_seen();
    // update weather now as it could be different on the new location
    weather.set_nextweather( calendar::turn );
    if( move_player ) {
        place_player( player_pos );
    }
}
