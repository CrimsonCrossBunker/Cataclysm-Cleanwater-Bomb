#include "domains/game/game_internal.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_session_state.h"
#include "sim/prompts/session_prompt_port.h"

#include <algorithm>
#include <climits>
#include <functional>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "activities/activity_item_handling.h"
#include "activities/activity_type.h"
#include "domains/items/auto_pickup.h"
#include "domains/character/avatar_action.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/cata_variant.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "sim/prompts/movement_prompt_port.h"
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
#include "domains/map/line.h"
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
#include "domains/creatures/mtype.h"
#include "domains/worldgen/north_america.h"
#include "domains/npc/npctrade.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "domains/items/pickup.h"
#include "activities/player_activity.h"
#include "domains/systems/profession.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/safemode_ui.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/combat/weakpoint.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/game/sim_world.h"

static const bionic_id bio_jointservo( "bio_jointservo" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_docile( "docile" );
static const efftype_id effect_laserlocked( "laserlocked" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_winded( "winded" );
static const flag_id json_flag_LEVITATION( "LEVITATION" );
static const itype_id fuel_type_muscle( "muscle" );
static const itype_id itype_towel( "towel" );
static const itype_id itype_towel_wet( "towel_wet" );
static const json_character_flag json_flag_ALL_TERRAIN_NAVIGATION( "ALL_TERRAIN_NAVIGATION" );
static const json_character_flag json_flag_ITEM_WATERPROOFING( "ITEM_WATERPROOFING" );
static const move_mode_id move_mode_walk( "walk" );
static const mtype_id mon_manhack( "mon_manhack" );
static const trait_id trait_PROF_CHURL( "PROF_CHURL" );
static const trap_str_id tr_thick_ice( "tr_thick_ice" );

namespace ccb::domains::game
{

bool check_safe_mode_allowed( ccb::sim::WorldRuntime &wr, bool repeat_safe_mode_warnings )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( !repeat_safe_mode_warnings && sw.safe_mode_warning_logged ) {
        // Already warned player since safe_mode_warning_logged is set.
        return false;
    }

    const std::string msg_ignore = lowercase_first_letter( press_x( ACTION_IGNORE_ENEMY ) );

    if( sw.u.has_effect( effect_laserlocked ) ) {
        // Automatic and mandatory safemode.  Make BLOODY sure the player notices!
        if( sw.u.get_int_base() < 5 || sw.u.has_trait( trait_PROF_CHURL ) ) {
            ccb::sim::messages::push( &wr,  game_message_params{ m_warning, gmf_bypass_cooldown },
                     _( "There's an angry red dot on your body, %s to brush it off." ), msg_ignore );
        } else {
            ccb::sim::messages::push( &wr,  game_message_params{ m_warning, gmf_bypass_cooldown },
                     _( "You are being laser-targeted, %s to ignore." ), msg_ignore );
        }
        sw.safe_mode_warning_logged = true;
        return false;
    }
    if( sw.safe_mode != SAFE_MODE_STOP ) {
        return true;
    }
    // Currently driving around, ignore the monster, they have no chance against a proper car anyway (-:
    if( sw.u.body_state().controlling_vehicle &&
        !options_manager::get_option<bool>( wr.options(), "SAFEMODEVEH" ) ) {
        return true;
    }
    // Monsters around and we don't want to run
    std::string spotted_creature_text;
    const monster_visible_info &mon_visible = ccb::domains::character::get_mon_visible( sw.u );
    const std::vector<shared_ptr_fast<monster>> &new_seen_mon = mon_visible.new_seen_mon;

    const nc_color mon_color = c_red;
    const nc_color dir_color = c_light_blue;
    if( new_seen_mon.empty() ) {
        // naming consistent with code in game::mon_info
        spotted_creature_text = colorize( _( "a survivor" ), mon_color );
        get_safemode().lastmon_whitelist = get_safemode().npc_type_name();
    } else if( new_seen_mon.size() == 1 ) {
        const shared_ptr_fast<monster> &mon = new_seen_mon.back();
        const std::string dist_text = string_format( _( "%d tiles" ), rl_dist( sw.u.pos_bub(),
            mon->pos_bub() ) );
        //~ %s: Cardinal/ordinal direction ("east")
        const std::string dir_text = string_format( _( "to the %s" ),
            colorize( direction_name( direction_from( sw.u.pos_bub(), mon->pos_bub() ) ), dir_color ) );
        //~ %1$s: Name of monster spotted ("headless zombie")
        //~ %2$s: Distance to monster ("17 tiles")
        //~ %3$s: Description of where the monster is ("to the east")
        spotted_creature_text = string_format( pgettext( "monster description", "%1$s %2$s %3$s" ),
                                               colorize( mon->name(), mon_color ),
                                               dist_text,
                                               dir_text );
        get_safemode().lastmon_whitelist = mon->name();
    } else {
        // We've got multiple monsters to inform about.
        // Find the range of distances.
        int min_dist = INT_MAX;
        int max_dist = 0;
        // Find the most frequent type to call out by name.
        std::unordered_map<std::string, std::vector<const monster *>> mons_by_name;
        for( const shared_ptr_fast<monster> &mon : new_seen_mon ) {
            min_dist = std::min( min_dist, rl_dist( sw.u.pos_bub(), mon->pos_bub() ) );
            max_dist = std::max( min_dist, rl_dist( sw.u.pos_bub(), mon->pos_bub() ) );
            mons_by_name[mon->name()].push_back( mon.get() );
        }
        const std::vector<const monster *> &most_frequent_mon = std::max_element( mons_by_name.begin(),
        mons_by_name.end(), []( const auto & a, const auto & b ) {
            return a.second.size() < b.second.size();
        } )->second;

        const monster *const mon = most_frequent_mon.back();
        const std::string most_frequent_mon_text = colorize( most_frequent_mon.size() > 1 ?
            string_format( "%d %s",
                           most_frequent_mon.size(), mon->name( most_frequent_mon.size() ) ) : mon->name(), mon_color );

        const std::string dist_text = min_dist == max_dist ?
                                      //~ %d: Distance to all monsters ("7")
                                      string_format( _( "%d tiles" ), max_dist ) :
                                      //~ %d, %d: Minimum and Maximum distance to the monsters ("5"; "20")
                                      string_format( _( "%d-%d tiles" ), min_dist, max_dist );

        // If they're all in one or two directions, let's call that out.
        // Otherwise, we can say they're in "various directions", so it's clear they aren't clustered.
        std::set<direction> most_frequent_mon_dirs;
        std::transform( most_frequent_mon.begin(), most_frequent_mon.end(),
                        std::inserter( most_frequent_mon_dirs,
        most_frequent_mon_dirs.begin() ), [&]( const monster * const mon ) {
            return direction_from( sw.u.pos_bub(), mon->pos_bub() );
        } );
        std::string dir_text;
        if( most_frequent_mon_dirs.size() == 1 ) {
            //~ %s: Cardinal/ordinal direction ("east")
            dir_text = string_format( _( "to the %s" ),
                                      colorize( direction_name( *most_frequent_mon_dirs.begin() ), dir_color ) );
        } else if( most_frequent_mon_dirs.size() == 2 ) {
            //~ %s, %s: Cardinal/ordinal directions ("east"; "southwest")
            dir_text = string_format( _( "to the %s and %s" ),
                                      colorize( direction_name( *most_frequent_mon_dirs.begin() ), dir_color ),
                                      colorize( direction_name( *std::next( most_frequent_mon_dirs.begin() ) ), dir_color ) );
        } else {
            dir_text = colorize( _( "in various directions" ), dir_color );
        }

        // Finally, let's mention that there are other monsters around that we didn't name explicitly.
        const size_t other_mon_count = new_seen_mon.size() - most_frequent_mon.size();
        std::string other_mon_text;
        if( other_mon_count > 0 ) {
            //~ %s: Description of other monster count ("4 others"), %d: How many other monsters there are
            other_mon_text = string_format( _( " and %s" ),
                                            colorize( string_format( n_gettext( _( "%d other" ),  _( "%d others" ),
                                                other_mon_count ), other_mon_count ), mon_color ) );
        }

        //~ %1$s: Description of primary monster spotted ("3 fat zombies")
        //~ %2$s: Description of how far away the monsters are ("7 tiles" or "5-20 tiles")
        //~ %3$s: Description of where the primary monster is ("to the east and south")
        //~ %4$s: Description of any other monsters spotted (" and 4 others")
        spotted_creature_text = string_format( _( "%1$s %2$s %3$s%4$s" ),  most_frequent_mon_text,
                                               dist_text,
                                               dir_text,
                                               other_mon_text );
        get_safemode().lastmon_whitelist = mon->name();
    }

    std::string whitelist;
    if( !get_safemode().empty() ) {
        whitelist = string_format( _( ", or %s to whitelist the monster" ),
                                   press_x( ACTION_WHITELIST_ENEMY ) );
    }

    const std::string msg_safe_mode = press_x( ACTION_TOGGLE_SAFEMODE );
    ccb::sim::messages::push( &wr,  game_message_params{ m_warning, gmf_bypass_cooldown },
             _( "Spotted %1$s -- safe mode is on!  (%2$s to turn it off, %3$s to ignore monster%4$s)" ),
             spotted_creature_text, msg_safe_mode, msg_ignore, whitelist );
    sw.safe_mode_warning_logged = true;
    return false;
}

void set_safe_mode( ccb::sim::WorldRuntime &wr, safe_mode_type mode )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    sw.safe_mode = mode;
    sw.safe_mode_warning_logged = false;
}

bool disable_robot( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &p )
{
    monster *const mon_ptr = wr.creatures()->creature_at<monster>( p );
    if( !mon_ptr ) {
        return false;
    }
    monster &critter = *mon_ptr;
    if( !disable_activity_actor::can_disable_or_reprogram( critter ) ) {
        return false;
    }

    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const mtype_id mid = critter.type->id;
    const itype_id mon_item_id = critter.type->revert_to_itype;
    if( !mon_item_id.is_empty() ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                &wr,
                ccb::protocol::ChoiceSpec::confirm(
                    "game::disable_robot",
                    string_format( _( "Deactivate the %s?" ), critter.name() ), false ) );
        if( ans == nullptr ) {
            return false;
        }
        if( !ans->cancelled && ans->confirmed ) {
            const disable_activity_actor actor( p,
                                                disable_activity_actor::get_disable_turns( sw.u ), false );
            sw.u.assign_activity( actor );
            return true;
        }
    }
    // Manhacks are special, they have their own menu here.
    if( mid == mon_manhack ) {
        const std::string title = _( "Reprogram the manhack?" );
        const std::string opt_label = critter.has_effect( effect_docile )
                                      ? _( "Engage targets." )
                                      : _( "Follow me." );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                &wr,
                ccb::protocol::ChoiceSpec::select_one(
                    "game::reprogram_manhack", title,
                    { ccb::protocol::ChoiceOption{ "0", opt_label, true } }, true ) );
        if( ans != nullptr && !ans->cancelled &&
            ( ans->selected_id == "0" || ( ans->selected_index && *ans->selected_index == 0 ) ) ) {
            sw.u.assign_activity( disable_activity_actor(
                                     p, disable_activity_actor::get_disable_turns( sw.u ), true ) );
        }
    }
    return false;
}

bool is_dangerous_tile( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc )
{
    return !get_dangerous_tile( wr, dest_loc, 1 ).empty();
}

bool prompt_dangerous_tile( const ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc,
                            std::vector<std::string> *harmful_stuff )
{
    return prompt_dangerous_tile( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dest_loc,
                                  harmful_stuff );
}

std::vector<std::string> get_dangerous_tile( const ccb::sim::WorldRuntime &wr,
        const tripoint_bub_ms &dest_loc, const size_t max )
{
    return get_dangerous_tile( wr, ccb::internal::game_split::sim_world_ref( wr ).u, dest_loc, max );
}

bool prompt_dangerous_tile( const ccb::sim::WorldRuntime &wr, Character &who,
                            const tripoint_bub_ms &dest_loc,
                            std::vector<std::string> *harmful_stuff )
{
    map &here = wr.current_map();

    if( who.has_effect( effect_stunned ) || who.has_effect( effect_psi_stunned ) ) {
        return true;
    }

    std::vector<std::string> dangerous_tile;
    if( harmful_stuff == nullptr ) {
        dangerous_tile = get_dangerous_tile( wr, who, dest_loc );
        harmful_stuff = &dangerous_tile;
    }

    // If the destination tile has a thick ice trap, skip the "Really step into..." prompt.
    bool skip_confirmation = false;
    const trap &tr = here.tr_at( dest_loc );
    if( !tr.is_null() && tr.id == tr_thick_ice ) {
        skip_confirmation = true;
    }

    if( !harmful_stuff->empty() && !skip_confirmation ) {
        bool proceed = ( &who != &ccb::internal::game_split::sim_world_ref( wr ).u );
        if( !proceed ) {
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    who.world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "game::prompt_dangerous_tile",
                        string_format( _( "Really step into %s?" ),
                                       enumerate_as_string( *harmful_stuff ) ), false ) );
            proceed = ans != nullptr && !ans->cancelled && ans->confirmed;
        }
        if( !proceed ) {
            return false;
        }
    }
    if( !harmful_stuff->empty() && who.is_mounted() && ccb::domains::maps::is_open_air( here,  dest_loc ) ) {
        who.add_msg_if_player( m_warning, _( "Your %s refuses to move over that ledge!" ),
                               who.body_state().mounted_creature->get_name() );
        return false;
    }
    return true;
}

std::vector<std::string> get_dangerous_tile( const ccb::sim::WorldRuntime &wr,
        const Character &who, const tripoint_bub_ms &dest_loc, const size_t max )
{
    map &here = wr.current_map();

    if( who.is_blind() ) {
        return {}; // blinded players don't see dangerous tiles
    }

    std::vector<std::string> harmful_stuff;
    const field fields_here = here.field_at( who.pos_bub() );
    const auto veh_here = here.veh_at( who.pos_bub() ).part_with_feature( "BOARDABLE", true );
    const auto veh_dest = here.veh_at( dest_loc ).part_with_feature( "BOARDABLE", true );
    const bool veh_here_inside = veh_here && veh_here->is_inside();
    const bool veh_dest_inside = veh_dest && veh_dest->is_inside();

    for( const std::pair<const field_type_id, field_entry> &e : here.field_at( dest_loc ) ) {
        if( ( e.first.obj().has_acid &&
              !options_manager::get_option<bool>( wr.options(), "ACID_DANGER_WARNING" ) ) ||
            !who.is_dangerous_field( e.second ) ) {
            continue;
        }

        const bool has_field_here = fields_here.find_field( e.first ) != nullptr;
        const bool empty_effects = e.second.field_effects().empty();

        // if the field is dangerous but has no effects apparently this
        // means effects are hardcoded in map_field.cpp so we should...
        bool danger_dest = empty_effects; // ... warn if effects are empty
        bool danger_here = has_field_here && empty_effects;
        for( const field_effect &fe : e.second.field_effects() ) {
            if( !danger_dest ) {
                danger_dest = true;
                if( fe.immune_in_vehicle && veh_dest ) { // NOLINT(bugprone-branch-clone)
                    danger_dest = false;
                } else if( fe.immune_inside_vehicle && veh_dest_inside ) {
                    danger_dest = false;
                } else if( fe.immune_outside_vehicle && !veh_dest_inside ) {
                    danger_dest = false;
                } else if( who.is_immune_effect( fe.id ) || who.check_immunity_data( fe.immunity_data ) ) {
                    danger_dest = false;
                }
            }
            if( has_field_here && !danger_here ) {
                danger_here = true;
                if( fe.immune_in_vehicle && veh_here ) { // NOLINT(bugprone-branch-clone)
                    danger_here = false;
                } else if( fe.immune_inside_vehicle && veh_here_inside ) {
                    danger_here = false;
                } else if( fe.immune_outside_vehicle && !veh_here_inside ) {
                    danger_here = false;
                } else if( who.is_immune_effect( fe.id ) || who.check_immunity_data( fe.immunity_data ) ) {
                    danger_here = false;
                }
            }
        }

        // don't warn if already in a field of the same type
        if( !danger_dest || danger_here ) {
            continue;
        }

        harmful_stuff.push_back( e.second.name() );
        if( harmful_stuff.size() == max ) {
            return harmful_stuff;
        }
    }

    if( ccb::domains::maps::is_open_air( here,  dest_loc ) ) {
        if( !veh_dest && !who.has_effect_with_flag( json_flag_LEVITATION ) ) {
            harmful_stuff.emplace_back( "ledge" );
            if( harmful_stuff.size() == max ) {
                return harmful_stuff;
            }
        }
    }

    const trap &tr = here.tr_at( dest_loc );

    if( tr.can_see( dest_loc, who ) && !tr.is_benign() && !veh_dest ) {
        harmful_stuff.push_back( tr.name() );
        if( harmful_stuff.size() == max ) {
            return harmful_stuff;
        }
    }

    static const std::set< bodypart_str_id > sharp_bps = {
        body_part_eyes, body_part_mouth, body_part_head,
        body_part_leg_l, body_part_leg_r, body_part_foot_l,
        body_part_foot_r, body_part_arm_l, body_part_arm_r,
        body_part_hand_l, body_part_hand_r, body_part_torso
    };

    const auto sharp_bp_check = [&who]( bodypart_id bp ) {
        return ccb::domains::character::immune_to( who,  bp, { damage_cut, 10 } );
    };

    // For future reference... It turns out that 78 is exactly the dex required to avoid all damage at the function call used elsewhere.
    // That function call is:
    // x_in_y(1+who.get_dex()/2, 40)
    const int magic_number_78 = 78;

    if( here.has_flag( ter_furn_flag::TFLAG_ROUGH, dest_loc ) &&
        !here.has_flag( ter_furn_flag::TFLAG_ROUGH, who.pos_bub() ) &&
        !who.has_flag( json_flag_ALL_TERRAIN_NAVIGATION ) &&
        !veh_dest &&
        ( who.get_armor_type( damage_bash, bodypart_id( "foot_l" ) ) < 5 ||
          who.get_armor_type( damage_bash,
                              bodypart_id( "foot_r" ) ) < 5 ) ) { // NOLINT(bugprone-branch-clone)
        harmful_stuff.emplace_back( here.name( dest_loc ) );
    } else if( here.has_flag( ter_furn_flag::TFLAG_SHARP, dest_loc ) &&
               !here.has_flag( ter_furn_flag::TFLAG_SHARP, who.pos_bub() ) &&
               !who.has_flag( json_flag_ALL_TERRAIN_NAVIGATION ) &&
               !( who.body_state().in_vehicle || here.veh_at( dest_loc ) ) &&
               who.get_dex() < magic_number_78 &&
               !( who.is_mounted() &&
                  who.body_state().mounted_creature->get_armor_type( damage_cut, bodypart_id( "torso" ) ) >= 10 ) &&
               !std::all_of( sharp_bps.begin(), sharp_bps.end(), sharp_bp_check ) ) {
        harmful_stuff.push_back( here.name( dest_loc ) );
    }

    return harmful_stuff;
}
void on_move_effects( ccb::sim::WorldRuntime &wr )
{
    on_move_effects( wr, ccb::internal::game_split::sim_world_ref( wr ).u );
}

void on_move_effects( ccb::sim::WorldRuntime &wr, Character &who )
{
    const character_action_guard lifetime( who );
    if( !lifetime ) {
        return;
    }
    if( !who.is_mounted() ) {
        // FIXME: stop initializing new items every time this runs.
        // Can't make it static, itype can change if we quit to menu and load a different set of mods...
        const item muscle( fuel_type_muscle );
        for( const bionic_id &bid : ccb::domains::character::get_bionic_fueled_with_muscle( who ) ) {
            if( ccb::domains::character::has_active_bionic( who,  bid ) ) {// active power gen
                ccb::domains::character::mod_power_level( who,  ccb::domains::items::fuel_energy( muscle ) * bid->fuel_efficiency );
            } else {// passive power gen
                ccb::domains::character::mod_power_level( who,  ccb::domains::items::fuel_energy( muscle ) * bid->passive_fuel_efficiency );
            }
        }
        if( !lifetime ) {
            return;
        }
        if( ccb::domains::character::has_active_bionic( who,  bio_jointservo ) ) {
            if( who.is_running() ) {
                ccb::domains::character::mod_power_level( who,  -bio_jointservo->power_trigger * 1.55 );
            } else {
                ccb::domains::character::mod_power_level( who,  -bio_jointservo->power_trigger );
            }

            if( !lifetime ) {
                return;
            }
            // If there's not enough power to run Joint Servo, forcefully turn it off
            if( who.get_power_level() <= 0_mJ ) {
                if( const auto servo = who.find_bionic_by_type( bio_jointservo ) ) {
                    ccb::domains::character::force_bionic_deactivation( who,  **servo );
                }
                if( !lifetime ) {
                    return;
                }
                who.add_msg_if_player( m_bad, _( "Your Joint Servo bionic powers down." ) );
            }
        }
    }

    if( who.is_running() ) {
        // If mounted, don't break trot
        if( !who.is_mounted() && !ccb::domains::character::can_run( who ) ) {
            who.set_movement_mode( move_mode_walk );
        }
        if( !lifetime ) {
            return;
        }
        if( who.get_stamina() <= 0 ) {
            who.add_effect( effect_winded, 10_turns );
        }
    }

    if( !lifetime ) {
        return;
    }
    // apply martial art move bonuses
    who.progression().martial_arts_data->ma_onmove_effects( who );

    if( lifetime && &who == &ccb::internal::game_split::sim_world_ref( wr ).u ) {
        sfx::do_ambient( who.world() );
    }
}
void water_affect_items( const ccb::sim::WorldRuntime &, Character &ch )
{
    bool gear_waterproofed = ch.has_flag( json_flag_ITEM_WATERPROOFING );

    for( item_location &loc : ch.all_items_loc() ) {
        if( gear_waterproofed ) {
            break;
        }
        // check flag first because its cheaper
        if( loc->has_flag( flag_WATER_DISSOLVE ) && !loc.protected_from_liquids() ) {
            add_msg_if_player_sees( ch.world(), ch.pos_bub(), m_bad, _( "%1$s %2$s dissolved in the water!" ),
                                    ch.disp_name( true, true ), loc->display_name() );
            loc.remove_item();
        } else if( loc->has_flag( flag_WATER_BREAK ) && !loc->is_broken()
                   && !loc.protected_from_liquids() ) {

            add_msg_if_player_sees( ch.world(), ch.pos_bub(), m_bad, _( "The water destroyed %1$s %2$s!" ),
                                    ch.disp_name( true ), loc->display_name() );
            loc->deactivate();
            // TODO: Maybe different types of wet faults? But I can't think of any.
            // This just means it's still too wet to use.
            // TODO2: add fault types to electronics, remove `force` argument from here
            ccb::domains::items::set_random_fault_of_type( *(loc),  "wet", true );
            // An electronic item in water is also shorted.
            if( loc->has_flag( flag_ELECTRONIC ) ) {
                ccb::domains::items::set_random_fault_of_type( *(loc),  "shorted", true );
            }
        } else if( loc->has_flag( flag_WATER_BREAK_ACTIVE ) && !loc->is_broken()
                   && !loc.protected_from_liquids() ) {
            const int wetness_add = 5100 * std::log10( units::to_milliliter( loc->volume() ) );
            loc->wetness += wetness_add;
            loc->wetness = std::min( loc->wetness, 5 * wetness_add );
        } else if( loc->typeId() == itype_towel && !loc.protected_from_liquids() ) {
            loc->convert( itype_towel_wet, &ch ).active = true;
        }
    }
}
void start_hauling( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &pos )
{
    start_hauling( wr, ccb::internal::game_split::sim_world_ref( wr ).u, pos );
}

void start_hauling( ccb::sim::WorldRuntime &wr, Character &who, const tripoint_bub_ms &pos )
{
    map &here = wr.current_map();

    std::vector<item_location> candidate_items = ccb::domains::maps::get_haulable_items( here,  pos );
    candidate_items.erase( std::remove_if( candidate_items.begin(), candidate_items.end(),
    [&]( const item_location & candidate ) {
        return activity_helpers::activity_item_reserved_for_other( *candidate, who );
    } ), candidate_items.end() );
    // Find target items and quantities thereof for the new activity
    ccb::domains::character::trim_haul_list( who,  candidate_items );
    std::vector<item_location> target_items = who.inventory_state().haul_list;

    if( ccb::domains::character::is_autohauling( who ) && !who.inventory_state().suppress_autohaul ) {
        for( const item_location &item : who.inventory_state().haul_list ) {
            candidate_items.erase( std::remove( candidate_items.begin(), candidate_items.end(), item ),
                                   candidate_items.end() );
        }
        if( who.inventory_state().hauling_filter.empty() ) {
            target_items.insert( target_items.end(), candidate_items.begin(), candidate_items.end() );
        } else {
            std::function<bool( const item & )> filter = item_filter_from_string( who.inventory_state().hauling_filter );
            std::copy_if( candidate_items.begin(), candidate_items.end(), std::back_inserter( target_items ),
            [&filter]( const item_location & item ) {
                return filter( *item );
            } );
        }
    }

    who.inventory_state().suppress_autohaul = false;
    who.inventory_state().haul_list.clear();

    // Quantity of 0 means move all
    const std::vector<int> quantities( target_items.size(), 0 );

    if( target_items.empty() ) {
        // Nothing to haul
        if( !ccb::domains::character::is_autohauling( who ) ) {
            ccb::domains::character::stop_hauling( who );
        }
        return;
    }

    // Whether the destination is inside a vehicle (not supported)
    const bool to_vehicle = false;
    // Destination relative to the player
    const tripoint_rel_ms relative_destination{};

    const move_items_activity_actor actor( target_items, quantities, to_vehicle, relative_destination,
                                           true );
    player_activity activity( actor );
    activity.set_execution( who.mind().activity.execution() );
    who.assign_activity( activity );
}

} // namespace ccb::domains::game

namespace ccb::internal::game_split
{

std::vector<std::string> get_dangerous_tile( Character &who, const tripoint_bub_ms &dest_loc )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        return ccb::domains::game::get_dangerous_tile( *world, who, dest_loc );
    }
    return {};
}

bool prompt_dangerous_tile( Character &who, const tripoint_bub_ms &dest_loc,
                            std::vector<std::string> *const harmful_stuff )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        return ccb::domains::game::prompt_dangerous_tile( *world, who, dest_loc, harmful_stuff );
    }
    return true;
}

bool check_safe_mode_allowed( ccb::sim::WorldRuntime &wr )
{
    return ccb::domains::game::check_safe_mode_allowed( wr );
}

bool has_no_seen_monsters( ccb::sim::WorldRuntime &wr )
{
    return wr.sim_world()->mostseen == 0;
}

bool disable_robot( ccb::sim::WorldRuntime &wr, const tripoint_bub_ms &dest_loc )
{
    return ccb::domains::game::disable_robot( wr, dest_loc );
}

void on_move_effects( Character &who )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        ccb::domains::game::on_move_effects( *world, who );
    }
}

void start_hauling( Character &who, const tripoint_bub_ms &oldpos )
{
    if( ccb::sim::WorldRuntime *const world = who.world() ) {
        ccb::domains::game::start_hauling( *world, who, oldpos );
    }
}

autopeek_outcome evaluate_avatar_autopeek( Character &you, map &here,
        const tripoint_bub_ms &dest_loc, const tripoint_abs_ms &old_abs_pos )
{
    ccb::sim::WorldRuntime *const world = you.world() != nullptr ? you.world() : here.world();
    if( world == nullptr || world->sim_world()->safe_mode != SAFE_MODE_ON ) {
        return autopeek_outcome::continue_move;
    }
    ccb::domains::maps::build_map_cache( here,  dest_loc.z() );
    here.update_visibility_cache( dest_loc.z() );
    ccb::domains::game::mon_info_update( *world );
    if( ccb::domains::game::check_safe_mode_allowed( *world ) || you.is_hauling() ) {
        return autopeek_outcome::continue_move;
    }
    const bool ignore_enemy = ccb::sim::prompts::run_autopeek_prompt( [&]() {
        const tripoint_bub_ms src_loc = here.get_bub( old_abs_pos );
        tripoint_bub_ms center( src_loc.x(), src_loc.y(), dest_loc.z() );
        ccb::sim::prompts::LookAroundRequest req;
        req.show_window = false;
        req.center_bub = { center.x(), center.y(), center.z() };
        req.start_point_bub = req.center_bub;
        req.has_first_point = false;
        req.select_zone = false;
        req.peeking = true;
        ccb::sim::prompts::LookAroundResponse res;
        ccb::sim::prompts::look_around_ext_into( req, res );
        return res.peek_action == PA_MOVE;
    } );
    if( !ignore_enemy ) {
        return autopeek_outcome::revert_move;
    }
    you.add_msg_if_player( m_info, _( "Ignoring enemy!" ) );
    if( const monster_visible_info *mvi = you.get_mon_visible_ptr() ) {
        for( const auto &elem : mvi->new_seen_mon ) {
            monster &critter = *elem;
            critter.ignoring = rl_dist( you.pos_bub(), critter.pos_bub() );
        }
    }
    ccb::domains::game::set_safe_mode( *world, SAFE_MODE_ON );
    return autopeek_outcome::ignored_enemy;
}

} // namespace ccb::internal::game_split
