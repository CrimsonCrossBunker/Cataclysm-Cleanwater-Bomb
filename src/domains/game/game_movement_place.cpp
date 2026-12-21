#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"

#include <array>
#include <chrono>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/activity_item_handling.h"
#include "activities/activity_type.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/butchery.h"
#include "domains/crafting/butchery_requirements.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_search.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "domains/map/level_cache.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/monexamine.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monstergenerator.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/map/power_network.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/game/sim_world.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"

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
static const ter_str_id ter_t_rock( "t_rock" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );
static const trait_id trait_ILLITERATE( "ILLITERATE" );
static const trait_id trait_INFRESIST( "INFRESIST" );
static const trait_id trait_THICKSKIN( "THICKSKIN" );
static const trait_id trait_WAYFARER( "WAYFARER" );
static const zone_type_id zone_type_NO_AUTO_PICKUP( "NO_AUTO_PICKUP" );

namespace
{

void autopulp_or_butcher( Character &u )
{
    ccb::sim::WorldRuntime *const world = u.world();
    const std::string pulp_butcher = options_manager::get_option<std::string>
                                     ( world != nullptr ? world->options() : nullptr, "AUTO_PULP_BUTCHER" );
    if( pulp_butcher == "off" || world == nullptr ) {
        return;
    }

    enum class AUTO_AREA : int { CENTER, ADJACENT };
    enum class AUTO_TYPE : int { BUTCHER_QUICK, PULP, PULP_OR_DISMEMBER };
    enum class AUTO_WHO : int { ALL, ZOMBIES };

    struct auto_mode {
        const char *name;
        AUTO_AREA area;
        AUTO_TYPE type;
        AUTO_WHO who;
    };
    static constexpr std::array<auto_mode, 9> modes = { {
            { "butcher", AUTO_AREA::CENTER, AUTO_TYPE::BUTCHER_QUICK, AUTO_WHO::ALL },
            { "pulp", AUTO_AREA::CENTER, AUTO_TYPE::PULP, AUTO_WHO::ALL },
            { "pulp_adjacent", AUTO_AREA::ADJACENT, AUTO_TYPE::PULP, AUTO_WHO::ALL },
            { "pulp_zombie_only", AUTO_AREA::CENTER, AUTO_TYPE::PULP, AUTO_WHO::ZOMBIES },
            { "pulp_adjacent_zombie_only", AUTO_AREA::ADJACENT, AUTO_TYPE::PULP, AUTO_WHO::ZOMBIES },
            { "pulp_or_dismember", AUTO_AREA::CENTER, AUTO_TYPE::PULP_OR_DISMEMBER, AUTO_WHO::ALL },
            { "pulp_or_dismember_adjacent", AUTO_AREA::ADJACENT, AUTO_TYPE::PULP_OR_DISMEMBER, AUTO_WHO::ALL },
            { "pulp_or_dismember_zombies_only", AUTO_AREA::CENTER, AUTO_TYPE::PULP_OR_DISMEMBER, AUTO_WHO::ZOMBIES },
            { "pulp_or_dismember_zombies_only_adjacent", AUTO_AREA::ADJACENT, AUTO_TYPE::PULP_OR_DISMEMBER, AUTO_WHO::ZOMBIES },
        }
    };

    map &here = world->active_map_context() != nullptr ? world->current_map() : *world->primary_map();
    AUTO_AREA area{};
    AUTO_TYPE type{};
    AUTO_WHO who{};
    for( const auto_mode &m : modes ) {
        if( pulp_butcher == m.name ) {
            area = m.area;
            type = m.type;
            who = m.who;
            break;
        }
    }

    std::vector<tripoint_bub_ms> target;
    switch( area ) {
        case AUTO_AREA::CENTER:
            target.push_back( u.pos_bub() );
            break;
        case AUTO_AREA::ADJACENT:
            target.reserve( eight_horizontal_neighbors.size() );
            for( const tripoint &dir : eight_horizontal_neighbors ) {
                target.emplace_back( u.pos_bub() + dir );
            }
            break;
    }

    std::vector<item_location> corpses;
    for( const tripoint_bub_ms &pos : target ) {
        for( item &it : here.i_at( pos ) ) {
            if( !ccb::domains::items::can_revive( it ) ) {
                continue;
            }
            if( who == AUTO_WHO::ZOMBIES &&
                !ccb::domains::items::get_mtype( it )->has_flag( mon_flag_REVIVES ) ) {
                continue;
            }
            corpses.emplace_back( map_cursor( here, pos ), &it );
        }
    }

    if( corpses.empty() ) {
        return;
    }
    switch( type ) {
        case AUTO_TYPE::BUTCHER_QUICK: {
            std::vector<butchery_data> butchery_list;
            for( item_location corpse : corpses ) {
                butchery_list.emplace_back( corpse, butcher_type::QUICK );
            }
            if( !butchery_list.empty() ) {
                u.assign_activity( butchery_activity_actor( butchery_list ) );
            }
            return;
        }
        case AUTO_TYPE::PULP:
            u.assign_activity( pulp_activity_actor( corpses ) );
            return;
        case AUTO_TYPE::PULP_OR_DISMEMBER: {
            std::vector<item_location> to_be_pulped;
            std::vector<butchery_data> to_be_butchered;
            to_be_pulped.reserve( corpses.size() );
            to_be_butchered.reserve( corpses.size() );
            for( item_location &loc : corpses ) {
                if( ccb::domains::game::can_pulp_corpse( *world, u,
                        *ccb::domains::items::get_mtype( *( loc.get_item() ) ) ) ) {
                    to_be_pulped.emplace_back( loc );
                } else {
                    to_be_butchered.emplace_back( loc, butcher_type::DISMEMBER );
                }
            }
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

namespace
{
bool apply_sharp_terrain_hazard( map &here, Character &who, const tripoint_bub_ms &dest_loc,
                                 const character_action_guard &lifetime,
                                 const tripoint_abs_ms &original_position )
{
    const auto still_at_origin = [&]() {
        return lifetime && who.pos_abs() == original_position;
    };
    if( !here.has_flag( ter_furn_flag::TFLAG_SHARP, dest_loc ) ||
        ccb::sim::random::chance( who.world(), 3 ) ||
        who.has_flag( json_flag_ALL_TERRAIN_NAVIGATION ) ||
        ccb::sim::random::ratio( who.world(), 1 + who.get_dex() / 2.0, 40 ) ||
        who.body_state().in_vehicle || here.veh_at( dest_loc ) ||
        ( who.has_proficiency( proficiency_prof_parkour ) &&
          !ccb::sim::random::chance( who.world(), 4 ) ) ||
        ( who.has_trait( trait_THICKSKIN ) && ccb::sim::random::chance( who.world(), 8 ) ) ) {
        return still_at_origin();
    }
    const int sharp_damage = ccb::sim::random::range( who.world(), 1, 10 );
    if( who.is_mounted() ) {
        if( who.body_state().mounted_creature->get_armor_type( damage_cut,
                bodypart_id( "torso" ) ) < sharp_damage &&
            who.body_state().mounted_creature->get_hp() > sharp_damage ) {
            who.add_msg_if_player( _( "Your %s gets cut!" ), who.body_state().mounted_creature->get_name() );
            who.body_state().mounted_creature->apply_damage( nullptr, bodypart_id( "torso" ), sharp_damage );
        }
        return still_at_origin();
    }
    if( who.get_hp() > sharp_damage ) {
        const bodypart_id bp = who.get_random_body_part();
        if( who.deal_damage( nullptr, bp, damage_instance( damage_cut,
                sharp_damage ) ).total_damage() > 0 ) {
            if( !still_at_origin() ) {
                return false;
            }
            //~ 1$s - bodypart name in accusative, 2$s is terrain name.
            who.add_msg_if_player( m_bad, _( "You cut your %1$s on the %2$s!" ),
                                   body_part_name_accusative( bp ),
                                   here.has_flag_ter( ter_furn_flag::TFLAG_SHARP, dest_loc ) ?
                                   here.tername( dest_loc ) : here.furnname( dest_loc ) );
            if( !who.has_flag( json_flag_INFECTION_IMMUNE ) ) {
                const int chance_in = who.has_trait( trait_INFRESIST ) ? 1024 : 256;
                if( ccb::sim::random::chance( who.world(), chance_in ) ) {
                    who.add_effect( effect_tetanus, 1_turns, true );
                }
            }
        }
    }
    return still_at_origin();
}
} // namespace

bool apply_destination_markings_and_hazards( map &here, Character &who,
        const tripoint_bub_ms &dest_loc, const optional_vpart_position &vp1,
        const character_action_guard &lifetime, const tripoint_abs_ms &original_position )
{
    const auto still_at_origin = [&]() {
        return lifetime && who.pos_abs() == original_position;
    };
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
    if( ccb::domains::maps::has_graffiti_at( here, dest_loc ) ) {
        if( !who.has_trait( trait_ILLITERATE ) ) {
            who.add_msg_if_player( m_info, _( "Written here: %s" ), ccb::domains::maps::graffiti_at( here,
                    dest_loc ) );
        } else {
            who.add_msg_if_player( m_info, _( "Something is written here, but you are unable to read it." ) );
        }
    }
    if( here.has_flag( ter_furn_flag::TFLAG_ROUGH, dest_loc ) && !who.body_state().in_vehicle &&
        !who.is_mounted() && !who.has_flag( json_flag_ALL_TERRAIN_NAVIGATION ) ) {
        if( ccb::sim::random::chance( who.world(),  5 ) &&
            who.get_armor_type( damage_bash, bodypart_id( "foot_l" ) ) < ccb::sim::random::range( who.world(),
                    2, 5 ) ) {
            who.add_msg_if_player( m_bad, _( "You hurt your left foot on the %s!" ),
                                   here.has_flag_ter( ter_furn_flag::TFLAG_ROUGH, dest_loc ) ?
                                   here.tername( dest_loc ) : here.furnname( dest_loc ) );
            who.deal_damage( nullptr, bodypart_id( "foot_l" ), damage_instance( damage_cut, 1 ) );
            if( !still_at_origin() ) {
                return false;
            }
        }
        if( ccb::sim::random::chance( who.world(),  5 ) &&
            who.get_armor_type( damage_bash, bodypart_id( "foot_r" ) ) < ccb::sim::random::range( who.world(),
                    2, 5 ) ) {
            who.add_msg_if_player( m_bad, _( "You hurt your right foot on the %s!" ),
                                   here.has_flag_ter( ter_furn_flag::TFLAG_ROUGH, dest_loc ) ?
                                   here.tername( dest_loc ) : here.furnname( dest_loc ) );
            who.deal_damage( nullptr, bodypart_id( "foot_r" ), damage_instance( damage_cut, 1 ) );
            if( !still_at_origin() ) {
                return false;
            }
        }
    }
    if( !still_at_origin() ) {
        return false;
    }
    if( !apply_sharp_terrain_hazard( here, who, dest_loc, lifetime, original_position ) ) {
        return false;
    }
    if( here.has_flag( ter_furn_flag::TFLAG_UNSTABLE, dest_loc ) &&
        !who.is_mounted() && !ccb::domains::maps::has_vehicle_floor( here, dest_loc ) ) {
        who.add_effect( effect_bouldering, 1_turns, true );
    } else if( who.has_effect( effect_bouldering ) ) {
        who.remove_effect( effect_bouldering );
    }
    if( !still_at_origin() ) {
        return false;
    }
    if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_NO_SIGHT, dest_loc ) ) {
        who.add_effect( effect_no_sight, 1_turns, true );
    } else if( who.has_effect( effect_no_sight ) ) {
        who.remove_effect( effect_no_sight );
    }
    if( !still_at_origin() ) {
        return false;
    }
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
    return still_at_origin();
}

bool displace_monster_at_dest( ccb::sim::WorldRuntime &wr, map &here, Character &who,
                               const tripoint_bub_ms &dest_loc )
{
    const auto mon_ptr = wr.creatures()->find( here.get_abs( dest_loc ) );
    if( !mon_ptr ) {
        return true;
    }
    monster &critter = *mon_ptr;
    if( critter.is_underwater() && here.has_flag( ter_furn_flag::TFLAG_SWIM_UNDER, dest_loc ) ) {
        return true;
    }
    if( !critter.has_effect( effect_ridden ) ) {
        if( who.is_mounted() ) {
            std::vector<tripoint_bub_ms> maybe_valid;
            for( const tripoint_bub_ms &jk : here.points_in_radius( critter.pos_bub(), 1 ) ) {
                if( ccb::domains::game::is_empty( wr, jk ) ) {
                    maybe_valid.push_back( jk );
                }
            }
            bool moved = false;
            while( !maybe_valid.empty() ) {
                if( critter.move_to( random_entry_removed( who.world(),  maybe_valid ) ) ) {
                    who.add_msg_if_player( _( "You push the %s out of the way." ), critter.name() );
                    moved = true;
                }
            }
            if( !moved ) {
                who.add_msg_if_player( _( "There is no room to push the %s out of the way." ), critter.name() );
                return false;
            }
        } else {
            const bool moved = critter.move_to( who.pos_bub(), /*force=*/false, /*step_on_critter=*/true );
            if( moved ) {
                who.add_msg_if_player( _( "You displace the %s." ), critter.name() );
            } else {
                who.add_msg_if_player( _( "You cannot move the %s out of the way." ), critter.name() );
                return false;
            }
        }
    } else if( !who.has_effect( effect_riding ) ) {
        who.add_msg_if_player( _( "You cannot move the %s out of the way." ), critter.name() );
        return false;
    }
    return true;
}

void run_auto_forage( map &here, Character &who )
{
    static constexpr std::array<direction, 8> adjacentDir = {
        direction::NORTH, direction::NORTHEAST, direction::EAST, direction::SOUTHEAST,
        direction::SOUTH, direction::SOUTHWEST, direction::WEST, direction::NORTHWEST
    };
    const ccb::sim::WorldRuntime *const world = who.world() != nullptr ? who.world() : here.world();
    const std::string forage_type = options_manager::get_option<std::string>
                                    ( world != nullptr ? world->options() : nullptr, "AUTO_FORAGING" );
    if( forage_type == "off" ) {
        return;
    }
    const bool forage_everything = forage_type == "all";
    const bool forage_bushes = forage_everything || forage_type == "bushes";
    const bool forage_trees = forage_everything || forage_type == "trees";
    const bool forage_crops = forage_everything || forage_type == "crops";
    for( const direction &elem : adjacentDir ) {
        const tripoint_bub_ms pos = who.pos_bub() + displace_XY( elem );
        const ter_t &xter_t = *here.ter( pos );
        const furn_t &xfurn_t = *here.furn( pos );
        if( !xter_t.can_examine( here, pos ) && !xfurn_t.can_examine( here, pos ) ) {
            continue;
        }
        if( ( forage_bushes && xter_t.has_examine( iexamine::shrub_marloss ) ) ||
            ( forage_bushes && xter_t.has_examine( iexamine::shrub_wildveggies ) ) ||
            ( forage_bushes && xter_t.has_examine( iexamine::harvest_ter_nectar ) ) ||
            ( forage_trees && xter_t.has_examine( iexamine::tree_marloss ) ) ||
            ( forage_trees && xter_t.has_examine( iexamine::harvest_ter ) ) ||
            ( forage_trees && xter_t.has_examine( iexamine::harvest_ter_nectar ) ) ||
            ( forage_crops && xter_t.has_examine( iexamine::harvest_plant_ex ) ) ) {
            xter_t.examine( who, pos );
        } else if( ( forage_everything && xfurn_t.has_examine( iexamine::harvest_furn ) ) ||
                   ( forage_everything && xfurn_t.has_examine( iexamine::harvest_furn_nectar ) ) ||
                   ( forage_crops && xfurn_t.has_examine( iexamine::harvest_plant_ex ) ) ) {
            xfurn_t.examine( who, pos );
        }
    }
}

void list_items_at_character( const ccb::sim::WorldRuntime &wr, map &here, Character &who )
{
    if( !options_manager::get_option<bool>( wr.options(),
                                            "NO_AUTO_PICKUP_ZONES_LIST_ITEMS" ) &&
        ccb::domains::game::check_zone( wr, zone_type_NO_AUTO_PICKUP, who.pos_bub() ) ) {
        return;
    }
    const map_stack &ms = here.i_at( who.pos_bub() );
    if( who.is_blind() && !ms.empty() ) {
        who.add_msg_if_player( _( "There's something here, but you can't see what it is." ) );
        return;
    }
    if( !here.has_items( who.pos_bub() ) ) {
        return;
    }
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
            names.push_back( by_charges ? tmpitem.tname( tmpitem.charges ) : tmpitem.display_name( 1 ) );
            counts.push_back( by_charges ? tmpitem.charges : 1 );
            items.push_back( tmpitem );
        }
        if( names.size() > 10 ) {
            break;
        }
    }
    for( size_t i = 0; i < names.size(); ++i ) {
        names[i] = items[i].count_by_charges() ? items[i].tname( counts[i] ) :
                   items[i].display_name( counts[i] );
    }
    int and_the_rest = 0;
    for( size_t i = 0; i < names.size(); ++i ) {
        //~ number of items: "<number> <item>"
        std::string fmt = n_gettext( "%1$d %2$s", "%1$d %2$s", counts[i] );
        names[i] = string_format( fmt, counts[i], names[i] );
        if( i > 1 ) {
            and_the_rest += counts[i];
        }
    }
    if( options_manager::get_option<bool>( wr.options(), "LOG_ITEMS_ON_THE_GROUND" ) ) {
        if( names.size() == 1 ) {
            who.add_msg_if_player( _( "You see here %s." ), names[0] );
        } else if( names.size() == 2 ) {
            who.add_msg_if_player( _( "You see here %s and %s." ), names[0], names[1] );
        } else if( names.size() == 3 ) {
            who.add_msg_if_player( _( "You see here %s, %s, and %s." ), names[0], names[1], names[2] );
        } else if( and_the_rest < 7 ) {
            who.add_msg_if_player( n_gettext( "You see here %s, %s and %d more item.",
                                              "You see here %s, %s and %d more items.", and_the_rest ),
                                   names[0], names[1], and_the_rest );
        } else {
            who.add_msg_if_player( _( "You see here %s and many more items." ), names[0] );
        }
    }
}

bool apply_post_place_effects( const ccb::sim::WorldRuntime &wr, map &here, Character &who,
                               const character_action_guard &lifetime, bool quick,
                               bool was_in_control_same_pos )
{
    if( !was_in_control_same_pos &&
        here.veh_at( who.pos_bub() ).part_with_feature( "BOARDABLE", true ) && !who.is_mounted() ) {
        ccb::domains::maps::board_vehicle( here, who.pos_bub(), &who );
    }
    ccb::domains::character::search_surroundings( who );
    if( who.is_mounted() ) {
        ccb::domains::maps::creature_on_trap( here, *who.body_state().mounted_creature );
    } else {
        ccb::domains::maps::creature_on_trap( here, who );
    }
    if( !lifetime ) {
        return false;
    }
    if( here.has_flag( ter_furn_flag::TFLAG_SWIMMABLE, who.pos_bub() ) &&
        !here.has_flag_furn( "BRIDGE", who.pos_bub() ) &&
        !( who.is_mounted() || ( who.body_state().in_vehicle && here.veh_at( who.pos_bub() ) &&
                                 here.veh_at( who.pos_bub() )->vehicle().can_float( here ) ) ) &&
        !who.has_flag( json_flag_WATERWALKING ) ) {
        ccb::domains::character::drench( who, 80, who.get_drenching_body_parts( false, false ), false );
    }
    if( !lifetime ) {
        return false;
    }
    if( &who == &( here.world() != nullptr ? here.world()->u() : wr.u() ) && !quick &&
        !here.has_flag( ter_furn_flag::TFLAG_SEALED, who.pos_bub() ) ) {
        list_items_at_character( wr, here, who );
    }
    if( !was_in_control_same_pos &&
        ( here.veh_at( who.pos_bub() ).part_with_feature( "CONTROL_ANIMAL", true ) ||
          here.veh_at( who.pos_bub() ).part_with_feature( "CONTROLS", true ) ) &&
        who.body_state().in_vehicle && !who.is_mounted() ) {
        who.add_msg_if_player( _( "There are vehicle controls here." ) );
        if( !who.has_trait( trait_WAYFARER ) ) {
            who.add_msg_if_player( m_info, _( "%s to drive." ), press_x( ACTION_CONTROL_VEHICLE ) );
        }
    } else if( here.veh_at( who.pos_bub() ).part_with_feature( "CONTROLS", true ) &&
               who.body_state().in_vehicle && who.is_mounted() ) {
        who.add_msg_if_player(
            _( "There are vehicle controls here but you cannot reach them whilst mounted." ) );
    }
    return true;
}

double slow_turn_threshold_ms()
{
    static const double threshold = []() {
        const char *const raw = std::getenv( "CCB_SLOW_TURN_MS" );
        char *end = nullptr;
        const double val = ( raw != nullptr && raw[0] != '\0' ) ? std::strtod( raw, &end ) : 0.0;
        return ( end != raw && val > 0.0 ) ? val : 0.0;
    }();
    return threshold;
}

struct PlaceStepProfiler {
    double slow_ms = slow_turn_threshold_ms();
    std::chrono::steady_clock::time_point started;
    std::chrono::steady_clock::time_point stage_start;
    double pre_ms = 0.0;
    double setpos_ms = 0.0;
    double update_map_ms = 0.0;
    double auto_ms = 0.0;
    double post_place_ms = 0.0;
    bool shifted = false;

    PlaceStepProfiler() {
        if( slow_ms > 0.0 ) {
            started = std::chrono::steady_clock::now();
            stage_start = started;
        }
    }
    void mark( double &slot ) {
        if( slow_ms > 0.0 ) {
            const auto now = std::chrono::steady_clock::now();
            slot += std::chrono::duration<double, std::milli>( now - stage_start ).count();
            stage_start = now;
        }
    }
    ~PlaceStepProfiler() {
        if( slow_ms <= 0.0 ) {
            return;
        }
        const double total_ms = std::chrono::duration<double, std::milli>(
                                    std::chrono::steady_clock::now() - started ).count();
        if( total_ms < slow_ms ) {
            return;
        }
        if( pre_ms == 0.0 && setpos_ms == 0.0 && update_map_ms == 0.0 &&
            auto_ms == 0.0 && post_place_ms == 0.0 ) {
            pre_ms = total_ms;
        }
        DebugLog( D_WARNING, D_MAIN )
                << "slow place_detail: total_ms=" << total_ms
                << " shifted=" << shifted
                << " pre_ms=" << pre_ms
                << " setpos_ms=" << setpos_ms
                << " update_map_ms=" << update_map_ms
                << " auto_ms=" << auto_ms
                << " post_place_ms=" << post_place_ms;
    }
};

} // namespace

namespace ccb::domains::game
{

point_rel_sm place_player( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc, bool quick )
{
    return place_character( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dest_loc, quick );
}

point_rel_sm place_character( ccb::sim::WorldRuntime &wr, Character &who,
                              const tripoint_bub_ms &dest_loc, bool quick )
{
    PlaceStepProfiler prof;
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    const character_action_guard lifetime( who );
    if( !here.inbounds( dest_loc ) || !lifetime ) {
        return point_rel_sm::zero;
    }
    if( const Character *occupant = wr.creatures()->creature_at<Character>( dest_loc ) ) {
        if( occupant != &who ) {
            return point_rel_sm::zero;
        }
    }
    const tripoint_abs_ms original_position = who.pos_abs();
    const optional_vpart_position vp1 = here.veh_at( dest_loc );
    if( &who == &sw.u && who.has_destination() && who.is_hauling() &&
        ( !here.can_put_items( dest_loc ) ||
          here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, dest_loc ) || vp1 ) ) {
        if( ccb::internal::game_split::cancel_auto_move( who, _( "You're about to stop hauling!" ) ) ) {
            return point_rel_sm::zero;
        }
        const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( &wr );
        if( session != nullptr && session->has_pending_choice() ) {
            return point_rel_sm::zero;
        }
    }
    if( !apply_destination_markings_and_hazards( here, who, dest_loc, vp1, lifetime,
            original_position ) ) {
        return point_rel_sm::zero;
    }
    if( !displace_monster_at_dest( wr, here, who, dest_loc ) ||
        !lifetime || who.pos_abs() != original_position ) {
        return point_rel_sm::zero;
    }
    bool was_in_control_same_pos = false;
    if( who.body_state().in_vehicle ) {
        if( who.pos_bub() == dest_loc ) {
            was_in_control_same_pos = true;
        } else if( here.veh_at( who.pos_bub() ).part_with_feature( "BOARDABLE", true ) ) {
            ccb::domains::maps::unboard_vehicle( here, who.pos_bub() );
        } else {
            who.body_state().in_vehicle = false;
            who.body_state().controlling_vehicle = false;
        }
    }
    bool z_level_changed = false;
    if( &who == &sw.u && dest_loc.z() != here.get_abs_sub().z() ) {
        z_level_changed = vertical_shift( wr, dest_loc.z() );
    }
    if( who.is_hauling() && ( !here.can_put_items( dest_loc ) ||
                              here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, dest_loc ) || vp1 ) ) {
        ccb::domains::character::stop_hauling( who );
    }
    prof.mark( prof.pre_ms );
    who.setpos( here, dest_loc );
    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    if( who.is_mounted() ) {
        monster *mon = who.body_state().mounted_creature.get();
        mon->setpos( here, who.pos_bub() );
        mon->process_triggers();
        ccb::domains::maps::creature_in_field( here, *mon );
    }
    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    prof.mark( prof.setpos_ms );
    const point_rel_sm submap_shift = &who == &sw.u ?
                                      update_map( wr, who, z_level_changed ) : point_rel_sm::zero;
    prof.shifted = submap_shift != point_rel_sm::zero;
    prof.mark( prof.update_map_ms );
    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    if( &who == &sw.u && !quick &&
        options_manager::get_option<bool>( wr.options(), "AUTO_FEATURES" ) &&
        sw.mostseen == 0 && !who.is_mounted() ) {
        run_auto_forage( here, who );
        autopulp_or_butcher( who );
    }
    if( !lifetime ) {
        return point_rel_sm::zero;
    }
    const monster_visible_info *mvi = who.get_mon_visible_ptr();
    if( &who == &sw.u && !quick && !who.is_mounted() &&
        options_manager::get_option<bool>( wr.options(), "AUTO_PICKUP" ) &&
        !who.is_hauling() &&
        ( !options_manager::get_option<bool>( wr.options(), "AUTO_PICKUP_SAFEMODE" ) ||
          !mvi || !mvi->has_dangerous_creature_in_proximity ) &&
        ( here.has_items( who.pos_bub() ) ||
          options_manager::get_option<bool>( wr.options(), "AUTO_PICKUP_ADJACENT" ) ) ) {
        Pickup::autopickup( wr, who.pos_bub() );
    }
    prof.mark( prof.auto_ms );
    if( !lifetime ||
        !apply_post_place_effects( wr, here, who, lifetime, quick, was_in_control_same_pos ) ) {
        return point_rel_sm::zero;
    }
    prof.mark( prof.post_place_ms );
    return submap_shift;
}

void place_player_overmap( ccb::sim::WorldRuntime &wr, const tripoint_abs_omt &om_dest,
                           bool move_player, bool debug_landing )
{
    const bool atlas = north_america::elevation_active( &wr );
    if( atlas &&
        !north_america::within_altitude_limits( north_america::altitude_at( &wr, om_dest ) ) ) {
        ccb::sim::messages::push(
            &wr, m_bad, _( "The destination is outside the supported elevation range." ) );
        return;
    }
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();

    // if player is teleporting around, they don't bring their horse with them
    if( sw.u.is_mounted() ) {
        sw.u.remove_effect( effect_riding );
        sw.u.body_state().mounted_creature->remove_effect( effect_ridden );
        sw.u.body_state().mounted_creature = nullptr;
    }
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool hosting = hooks != nullptr && hooks->is_hosting( wr ) &&
                         here.is_reality_bubble();
    if( hosting ) {
        hooks->refresh_resident_regions( wr, true );
    }
    if( !hosting || !hooks->has_regions( wr ) ) {
        unload_npcs( wr );
        for( monster &critter : all_monsters( wr ) ) {
            despawn_monster( wr, critter );
        }
    }
    if( sw.u.body_state().in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( here,  sw.u.pos_bub() );
    }
    for( int z = here.min_z(); z <= here.max_z(); z++ ) {
        ccb::domains::maps::clear_vehicle_list( here,  z );
    }
    ccb::domains::maps::rebuild_vehicle_level_caches( here );
    here.access_cache( here.get_abs_sub().z() ).map_memory_cache_dec.reset();
    here.access_cache( here.get_abs_sub().z() ).map_memory_cache_ter.reset();
    // offset because load_map expects the coordinates of the top left corner, but the
    // player will be centered in the middle of the map.
    const tripoint_abs_sm map_sm_pos =
        project_to<coords::sm>( om_dest ) - point( HALF_MAPSIZE, HALF_MAPSIZE );
    const tripoint_bub_ms previous_local_pos( sw.u.pos_bub().xy(), map_sm_pos.z() );
    load_map( wr, map_sm_pos );
    const tripoint_bub_ms player_pos = atlas && debug_landing ?
                                       here.get_bub( project_to<coords::ms>( om_dest ) + point( SEEX, SEEY ) ) :
                                       previous_local_pos;
    if( move_player ) {
        // Reserve the landing before loading creatures: the old absolute position
        // is no longer inside this bubble. Apply landing effects after population.
        sw.u.setpos( here, player_pos, false );
    }
    if( hosting ) {
        unload_creatures_outside_resident_maps( wr );
    }
    load_npcs( wr );
    if( hosting ) {
        hooks->spawn_monsters_with_regions( wr, here );
    } else {
        here.spawn_monsters( true ); // Static monsters
    }
    if( move_player ) {
        if( debug_landing && atlas && om_dest.z() < -OVERMAP_DEPTH &&
            here.ter( player_pos ) == ter_t_rock.id() ) {
            here.ter_set( player_pos, ter_t_rock_floor.id() );
        }
        if( debug_landing ) {
            if( const shared_ptr_fast<monster> blocker = sw.critter_tracker->find( here.get_abs(
                    player_pos ) ) ) {
                remove_zombie( wr, *blocker );
            }
        }
        place_player( wr, player_pos );
    }
    update_overmap_seen( wr );
    // update weather now as it could be different on the new location
    sw.weather.set_nextweather( calendar::now( wr ) );
}

} // namespace ccb::domains::game
