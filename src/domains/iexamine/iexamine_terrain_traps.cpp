#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <stdexcept>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "sim/prompts/camp_mission_prompt_port.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}
} // namespace

static const bionic_id bio_lockpick( "bio_lockpick" );
static const itype_id itype_petrified_eye( "petrified_eye" );
static const mtype_id mon_dark_wyrm( "mon_dark_wyrm" );
static const quality_id qual_LOCKPICK( "LOCKPICK" );
static const quality_id qual_PRY( "PRY" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_floor_blue( "t_floor_blue" );
static const ter_str_id ter_t_floor_green( "t_floor_green" );
static const ter_str_id ter_t_floor_red( "t_floor_red" );
static const ter_str_id ter_t_orifice( "t_orifice" );
static const ter_str_id ter_t_rock_blue( "t_rock_blue" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );
static const ter_str_id ter_t_rock_green( "t_rock_green" );
static const ter_str_id ter_t_rock_red( "t_rock_red" );
static const ter_str_id ter_t_switch_even( "t_switch_even" );
static const ter_str_id ter_t_switch_gb( "t_switch_gb" );
static const ter_str_id ter_t_switch_rb( "t_switch_rb" );
static const ter_str_id ter_t_switch_rg( "t_switch_rg" );

using ccb::internal::iexamine_split::submit_safe_interaction;
using ccb::internal::iexamine_split::submit_terrain_examine;

void iexamine::pit( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    terrain_examine_selection choice{ terrain_examine_action::cover_pit, you.pos_abs(),
                                      here.get_abs( examp ), here.ter( examp ).id(), std::nullopt };
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const item_location plank = ccb::internal::iexamine_split::query_nearby_or_inv_item(
                                    you, here, "iexamine::pit_plank", _( "Use which plank to cover the pit?" ),
                                    pickup_range, _( "You have no usable plank nearby." ),
    [&]( const item_location & loc ) {
        return lifetime && context && can_use_pit_plank( you, here, loc );
    } );
    if( lifetime && context && plank && you.pos_abs() == choice.origin ) {
        choice.plank = capture_item_source( you, plank );
        submit_terrain_examine( you, here, choice );
    }
}

/**
 * Prompt removing the 2x4 placed across the pit
 */
void iexamine::pit_covered( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const terrain_examine_selection choice{ terrain_examine_action::uncover_pit, you.pos_abs(),
                                            here.get_abs( examp ), here.ter( examp ).id(), std::nullopt };
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const std::string prompt_msg = _( "Remove cover?" );
    const std::optional<bool> remove_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::pit_covered", prompt_msg );
    if( !remove_ans || !*remove_ans ) {
        return;
    }
    if( lifetime && context && you.pos_abs() == choice.origin ) {
        submit_terrain_examine( you, here, choice );
    }
}

void iexamine::thin_ice( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const trap &tr = here.tr_at( examp );
    if( !ccb::domains::character::knows_trap( you,  examp ) ) {
        you.add_msg_if_player( m_warning, _( "The ice looks thin and won't support your weight." ) );
        ccb::domains::character::add_known_trap( you,  examp, tr );
    } else {
        you.add_msg_if_player( m_info, _( "The ice here is thin." ) );
    }
}

void iexamine::safe( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const bool has_tool = has_safecracking_tool( you );
    const safe_interaction choice{ has_tool ? safe_action::crack : safe_action::guess,
                                   you.pos_abs(), here.get_abs( examp ), here.furn( examp ).id() };
    if( !has_tool ) {
        submit_safe_interaction( you, here, choice );
        return;
    }

    if( you.is_deaf() ) {
        you.add_msg_if_player( m_info, _( "You can't crack a safe while deaf!" ) );
        return;
    }
    if( !can_hear_safe_lock( you ) ) {
        you.add_msg_if_player( m_info, _( "You can't crack a safe while listening to music!" ) );
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const std::string prompt_msg = _( "Attempt to crack the safe?" );
    const std::optional<bool> crack_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::safe_crack", prompt_msg );
    if( crack_ans && *crack_ans && lifetime && context && you.pos_abs() == choice.origin ) {
        submit_safe_interaction( you, here, choice );
    }
}

/**
 * Attempt to "hack" the gunsafe's electronic lock and open it.
 */
void iexamine::gunsafe_el( Character &you, const tripoint_bub_ms &examp )
{
    const std::string prompt_msg = _( "Attempt to hack this safe?" );
    const std::optional<bool> hack_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::gunsafe_el_hack", prompt_msg );
    if( hack_ans && *hack_ans ) {
        try_start_hacking( you, examp );
    }
}

/**
 * Checks whether PC has a crowbar then calls iuse.crowbar.
 */
void iexamine::locked_object( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    item &best_prying = ccb::domains::character::best_item_with_quality( you,  qual_PRY );
    item &best_lockpick = ccb::domains::character::best_item_with_quality( you,  qual_LOCKPICK );
    optional_vpart_position veh = here.veh_at( examp );
    int locked_part = -1;

    // Check if the locked thing is a lockable door part.
    if( veh ) {
        std::vector<vehicle_part *> parts_at_target = veh->vehicle().get_parts_at(
                &here, examp, "LOCKABLE_DOOR", part_status_flag::available );
        if( !parts_at_target.empty() ) {
            locked_part = ccb::domains::vehicles::interaction::next_part_to_unlock( veh->vehicle(), 
                              veh->vehicle().index_of_part( parts_at_target.front() ) );
        }
    }

    const std::string target_name = here.has_furn( examp ) ? here.furnname( examp ) :
                                    locked_part >= 0 ? veh->vehicle().part( locked_part ).name() :
                                    here.tername( examp );
    const bool has_prying = !best_prying.is_null();
    const bool can_pick = ( here.has_flag( ter_furn_flag::TFLAG_PICKABLE, examp ) ||
                            locked_part >= 0 ) &&
                          ( !best_lockpick.is_null() || you.has_bionic( bio_lockpick ) );
    enum act {
        pick = 0,
        pry = 1,
        none = 2
    };
    int action = act::none;

    if( has_prying && can_pick ) {
        const int pry_has = ccb::domains::items::get_quality( best_prying,  qual_PRY );
        const int pry_req = here.has_furn( examp ) ?
                            here.furn( examp )->prying->prying_data().prying_level :
                            here.ter( examp )->prying->prying_data().prying_level;
        if( pry_has < pry_req ) {
            action = act::pick;
        } else {
            const std::string prompt_text = string_format( _( "What to do with the %s?" ), target_name );
            const std::vector<ccb::protocol::ChoiceOption> options = {
                { "pick", _( "Pick the lock" ), true },
                { "pry", _( "Pry open" ), true },
            };
            const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                           you.world(), "iexamine::locked_object", prompt_text, options, true );
            if( chosen == "pick" ) {
                action = act::pick;
            } else if( chosen == "pry" ) {
                action = act::pry;
            } else {
                return;
            }
        }
    } else {
        action = has_prying ? act::pry : can_pick ? act::pick : act::none;
    }

    if( action == act::none ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "The %s is locked.  You could pry it open with the right tool…" ),
                                  target_name );
        return;
    } else if( action == act::pry ) {
        //~ %1$s: terrain/furniture name, %2$s: prying tool name
        you.add_msg_if_player( _( "You attempt to pry open the %1$s using your %2$s…" ),
                               target_name, best_prying.tname() );
        if( you.world() != nullptr && &you == &you.world()->player() &&
            you.world()->mp_hooks() != nullptr ) {
            const tripoint_abs_ms target_abs = here.get_abs( examp );
            if( you.world()->mp_hooks()->client_examine_pry(
                    *you.world(), item_location( you, &best_prying ),
                    ccb::protocol::world_coord{ target_abs.x(), target_abs.y(), target_abs.z() } ) ) {
                return;
            }
        }
        iuse::crowbar( &you, &best_prying, examp );
    } else if( action == act::pick ) {
        locked_object_pickable( you, examp );
    }
}

/**
* Checks whether PC has picklocks then calls pick_lock iuse function OR assigns ACT_LOCKPICK
*/
void iexamine::locked_object_pickable( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const optional_vpart_position veh = here.veh_at( examp );
    int locked_part = -1;

    if( veh ) {
        const std::vector<vehicle_part *> parts_at_target = veh->vehicle().get_parts_at(
                &here, examp, "LOCKABLE_DOOR", part_status_flag::available );
        if( !parts_at_target.empty() ) {
            locked_part = ccb::domains::vehicles::interaction::next_part_to_unlock( veh->vehicle(), 
                              veh->vehicle().index_of_part( parts_at_target.front() ) );
        }
    }

    const std::string target_name = here.has_furn( examp ) ? here.furnname( examp ) :
                                    locked_part >= 0 ? veh->vehicle().part( locked_part ).name() : here.tername( examp );

    if( you.has_bionic( bio_lockpick ) ) {
        if( you.get_power_level() >= bio_lockpick->power_activate ) {
            const auto bio = you.find_bionic_by_type( bio_lockpick );
            const bionic_activation_choices choices{ here.get_abs( examp ) };
            if( bio && you.activate_bionic( **bio, false, nullptr, &choices ) ) {
                return;
            }
        } else {
            you.add_msg_if_player( m_info, _( "You don't have enough power to activate your %s." ),
                                   bio_lockpick->name );
        }
    }

    std::vector<item *> picklocks = you.items_with( [&you]( const item & it ) {
        // Don't include worn items such as hairpins
        if( !you.is_worn( it ) ) {
            return it.type->get_use( "PICK_LOCK" ) != nullptr;
        }
        return false;
    } );

    if( picklocks.empty() ) {
        ccb::sim::messages::push( you.world(),  m_info,
                                  _( "The %s is locked.  If only you had something to pick its lock with…" ),
                                  target_name );
        return;
    }

    // Sort by their picklock level.
    std::sort( picklocks.begin(), picklocks.end(), [&]( const item * a, const item * b ) {
        int a_quality = ccb::domains::items::get_quality( *(a),  qual_LOCKPICK );
        int b_quality = ccb::domains::items::get_quality( *(b),  qual_LOCKPICK );
        // Sort by durability to spend most broken item
        if( a_quality == b_quality ) {
            return a->damage() > b->damage();
        }
        return a_quality > b_quality;
    } );

    for( size_t idx = 0; idx < picklocks.size(); ++idx ) {
        item *const it = picklocks[idx];
        int required_moves = lockpick_activity_actor::lockpicking_moves( item_location{you, it}, you );
        time_duration required_time = time_duration::from_turns( required_moves / you.get_speed() );
        const std::string time_string = colorize( to_string( you.world(), required_time, true ),
                                        c_light_gray );
        std::string query = string_format( _( "Pick the lock of %1$s using your %2$s?" ),
                                           target_name, it->tname() );
        query += "\n";
        query += _( "Time to attempt: " );
        query += time_string;
        const std::string choice_id = idx == 0 ?
                                      std::string( "iexamine::locked_object_pick" ) :
                                      string_format( "iexamine::locked_object_pick_%zu", idx );
        const std::optional<bool> pick_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), choice_id, query );
        if( !pick_ans || !*pick_ans ) {
            return;
        }
        const use_function *iuse_fn = it->type->get_use( "PICK_LOCK" );
        you.add_msg_if_player( _( "You attempt to pick the lock of %1$s using your %2$s…" ),
                               target_name, it->tname() );
        const ret_val<void> can_use = iuse_fn->can_call( you, *it, examp );
        if( can_use.success() ) {
            std::string method = "PICK_LOCK";
            if( you.world() != nullptr && &you == &you.world()->player() &&
                you.world()->mp_hooks() != nullptr ) {
                const tripoint_abs_ms target_abs = here.get_abs( examp );
                if( you.world()->mp_hooks()->client_activate_item(
                        *you.world(), item_location( you, it ), method,
                        ccb::protocol::world_coord{ target_abs.x(), target_abs.y(), target_abs.z() },
                        nullptr ) ) {
                    return;
                }
            }
            iuse_fn->call( &you, *it, examp );
            return;
        } else {
            you.add_msg_if_player( m_bad, can_use.str() );
        }
    }
}

void iexamine::bulletin_board( Character &you, const tripoint_bub_ms &examp )
{
    if( you.world() == nullptr || you.world()->overmaps() == nullptr ) {
        return;
    }
    ccb::domains::game::validate_camps( *you.world() );
    map &here = target_map( you );
    overmapbuffer &omb = *you.world()->overmaps();
    point_abs_omt omt( coords::project_to<coords::omt>( here.get_abs( examp ) ).xy() );
    std::optional<basecamp *> bcp = omb.find_camp( omt );
    if( bcp ) {
        basecamp *temp_camp = *bcp;
        if( !temp_camp->allowed_access_by( you ) ) {
            if( &you != &you.world()->player() ) {
                return; // One day, NPCs may be able to use bulletin boards
            }
            // Checks the reality bubble for NPCs
            std::vector<shared_ptr_fast<npc>> nearby_npcs = omb.get_npcs_near_player( HALF_MAPSIZE );
            bool unoccupied_camp = true;
            for( npc_ptr &some_guy : nearby_npcs ) {
                if( !some_guy ) {
                    continue;
                } else if( some_guy->get_faction()->id == temp_camp->get_owner() ) {
                    unoccupied_camp = false;
                }
            }
            if( unoccupied_camp ) {
                const std::string claim_prompt = string_format(
                                                     _( "There's nobody here to protect %s.  Do you want to claim ownership?" ),
                                                     temp_camp->camp_name() );
                const std::optional<bool> claim_ans = ccb::internal::iexamine_split::query_confirm(
                        you.world(), "iexamine::bulletin_board_claim", claim_prompt );
                if( !claim_ans ) {
                    return;
                }
                if( *claim_ans ) {
                    const std::string owner_name =
                        temp_camp->fac() != nullptr ? temp_camp->fac()->get_name() :
                        temp_camp->get_owner().str();
                    const std::string plunder_prompt = string_format(
                                                           _( "Take whatever you can find from the stores?  This may anger %s and their allies." ),
                                                           owner_name );
                    const std::optional<bool> plunder_ans = ccb::internal::iexamine_split::query_confirm(
                            you.world(), "iexamine::bulletin_board_plunder", plunder_prompt );
                    if( !plunder_ans ) {
                        return;
                    }
                    temp_camp->handle_takeover_by( you.get_faction()->id, *plunder_ans );
                    return;
                }
            }
            you.add_msg_if_player( _( "You don't run this camp, the board is useless to you." ) );
            return;
        }

        temp_camp->validate_bb_pos( here.get_abs( examp ) );
        temp_camp->validate_assignees();
        temp_camp->validate_sort_points();
        temp_camp->scan_pseudo_items();

        const std::string title = "Base Missions";
        mission_data mission_key;
        mission_key.bind_world( here.world() != nullptr ? here.world() : you.world() );
        temp_camp->set_by_radio( false );
        temp_camp->get_available_missions( mission_key, here );
        const tripoint_abs_omt camp_omt = temp_camp->camp_omt_pos();
        if( ccb::sim::prompts::display_and_choose_mission_opts(
                mission_key,
                ccb::protocol::world_coord{ camp_omt.x(), camp_omt.y(), camp_omt.z() },
                "FACTION_CAMP", title ) ) {
            temp_camp->handle_mission( mission_key.cur_key.id );
        }
    } else {
        you.add_msg_if_player( _( "This bulletin board is not inside a camp." ) );
    }
}

/**
 * Spawn 1d4 wyrms and sink pedestal into ground.
 */
void iexamine::pedestal_wyrm( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    map_stack items = here.i_at( examp );
    if( !items.empty() ) {
        bool remove_eye = false;
        if( items.only_item().typeId() == itype_petrified_eye ) {
            const std::string prompt_msg = _( "Remove the petrified eye from the pedestal?" );
            const std::optional<bool> eye_ans = ccb::internal::iexamine_split::query_confirm(
                    you.world(), "iexamine::pedestal_wyrm", prompt_msg );
            if( !eye_ans ) {
                return;
            }
            remove_eye = *eye_ans;
        }
        if( remove_eye ) {
            here.i_clear( examp );

            item eye( itype_petrified_eye );
            you.i_add_or_drop( eye );

            // Send in a few wyrms to start things off.
            if( you.world() != nullptr && you.world()->events() != nullptr ) {
                you.world()->events()->send<event_type::awakes_dark_wyrms>();
            }
            for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
                if( here.ter( p ) == ter_t_orifice && you.world() != nullptr ) {
                    ccb::domains::game::place_critter_around( *you.world(), mon_dark_wyrm, p, 1 );
                }
            }

            sounds::sound( you.world(), examp, 80, sounds::sound_t::combat, _( "an ominous grinding noise…" ),
                           true, "misc", "stones_grinding" );
            ccb::sim::messages::push( you.world(),  _( "The pedestal sinks into the ground…" ) );
            here.ter_set( examp, ter_t_rock_floor );
            if( you.world() != nullptr && you.world()->timed_events() != nullptr ) {
                you.world()->timed_events()->add( timed_event_type::SPAWN_WYRMS,
                                                  calendar::now( you.world() ) + ccb::sim::random::range( you.world(),  30_seconds, 60_seconds ) );
            }
        } else {
            none( you, examp );
            ccb::sim::messages::push( you.world(),
                                      _( "You decided to leave the petrified eye on the pedestal…" ) );
            return;
        }
    }
}

/**
 * Put petrified eye on pedestal causing it to sink into ground and open temple.
 */
void iexamine::pedestal_temple( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    map_stack items = here.i_at( examp );
    if( !items.empty() && items.only_item().typeId() == itype_petrified_eye ) {
        ccb::sim::messages::push( you.world(),  _( "The pedestal sinks into the ground…" ) );
        here.ter_set( examp, ter_t_dirt );
        here.i_clear( examp );
        if( you.world() != nullptr && you.world()->timed_events() != nullptr ) {
            you.world()->timed_events()->add( timed_event_type::TEMPLE_OPEN,
                                              calendar::now( you.world() ) + 10_seconds );
        }
    } else if( you.has_amount( itype_petrified_eye, 1 ) ) {
        const std::string prompt_msg = _( "Place your petrified eye on the pedestal?" );
        const std::optional<bool> place_ans = ccb::internal::iexamine_split::query_confirm(
                you.world(), "iexamine::pedestal_temple", prompt_msg );
        if( !place_ans ) {
            return;
        }
        if( *place_ans ) {
            you.use_amount( itype_petrified_eye, 1 );
            ccb::sim::messages::push( you.world(),  _( "The pedestal sinks into the ground…" ) );
            here.ter_set( examp, ter_t_dirt );
            if( you.world() != nullptr && you.world()->timed_events() != nullptr ) {
                you.world()->timed_events()->add( timed_event_type::TEMPLE_OPEN,
                                                  calendar::now( you.world() ) + 10_seconds );
            }
            return;
        }
        ccb::sim::messages::push( you.world(),
                                  _( "This pedestal is engraved in eye-shaped diagrams, and has a "
                                     "large semi-spherical indentation at the top." ) );
    } else {
        ccb::sim::messages::push( you.world(),
                                  _( "This pedestal is engraved in eye-shaped diagrams, and has a "
                                     "large semi-spherical indentation at the top." ) );
    }
}

/**
 * Unlock/open door or attempt to peek through peephole.
 */
void iexamine::door_peephole( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    if( here.is_outside( you.pos_bub() ) ) {
        // if door is a locked type attempt to open
        if( here.has_flag( ter_furn_flag::TFLAG_OPENCLOSE_INSIDE, examp ) ) {
            locked_object( you, examp );
        } else {
            you.add_msg_if_player( _( "You cannot look through the peephole from the outside." ) );
        }

        return;
    }

    // Peek through the peephole, or open the door.
    const std::string title = _( "Do what with the door?" );
    const std::vector<ccb::protocol::ChoiceOption> options = {
        { "peek", _( "Peek through peephole." ), true },
        { "open", _( "Open door." ), true },
    };
    const std::string chosen = ccb::internal::iexamine_split::query_menu_id(
                                   you.world(), "iexamine::door_peephole", title, options, true );
    if( chosen == "peek" ) {
        // Peek
        if( you.world() != nullptr ) {
            ccb::domains::game::peek( *you.world(), examp );
        }
        you.add_msg_if_player( _( "You peek through the peephole." ) );
    } else if( chosen == "open" ) {
        here.open_door( you, examp, true, false );
        you.add_msg_if_player( _( "You open the door." ) );
    } else {
        const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( you.world() );
        if( session == nullptr || !session->has_pending_choice() ) {
            you.add_msg_if_player( _( "Never mind." ) );
        }
    }
}

void iexamine::fswitch( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const std::string prompt_msg = string_format( _( "Flip the %s?" ), here.tername( examp ) );
    const std::optional<bool> flip_ans = ccb::internal::iexamine_split::query_confirm(
            you.world(), "iexamine::fswitch", prompt_msg );
    if( !flip_ans ) {
        return;
    }
    if( !*flip_ans ) {
        none( you, examp );
        return;
    }
    const ter_id &terid = here.ter( examp );
    you.mod_moves( -to_moves<int>( 1_seconds ) );
    tripoint_bub_ms tmp;
    tmp.z() = examp.z();
    for( tmp.y() = examp.y(); tmp.y() <= examp.y() + 5; tmp.y()++ ) {
        for( tmp.x() = 0; tmp.x() < MAPSIZE_X; tmp.x()++ ) {
            const ter_id &nearby_ter = here.ter( tmp );
            if( terid == ter_t_switch_rg ) {
                if( nearby_ter == ter_t_rock_red ) {
                    here.ter_set( tmp, ter_t_floor_red );
                } else if( nearby_ter == ter_t_floor_red ) {
                    here.ter_set( tmp, ter_t_rock_red );
                } else if( nearby_ter == ter_t_rock_green ) {
                    here.ter_set( tmp, ter_t_floor_green );
                } else if( nearby_ter == ter_t_floor_green ) {
                    here.ter_set( tmp, ter_t_rock_green );
                }
            } else if( terid == ter_t_switch_gb ) {
                if( nearby_ter == ter_t_rock_blue ) {
                    here.ter_set( tmp, ter_t_floor_blue );
                } else if( nearby_ter == ter_t_floor_blue ) {
                    here.ter_set( tmp, ter_t_rock_blue );
                } else if( nearby_ter == ter_t_rock_green ) {
                    here.ter_set( tmp, ter_t_floor_green );
                } else if( nearby_ter == ter_t_floor_green ) {
                    here.ter_set( tmp, ter_t_rock_green );
                }
            } else if( terid == ter_t_switch_rb ) {
                if( nearby_ter == ter_t_rock_blue ) {
                    here.ter_set( tmp, ter_t_floor_blue );
                } else if( nearby_ter == ter_t_floor_blue ) {
                    here.ter_set( tmp, ter_t_rock_blue );
                } else if( nearby_ter == ter_t_rock_red ) {
                    here.ter_set( tmp, ter_t_floor_red );
                } else if( nearby_ter == ter_t_floor_red ) {
                    here.ter_set( tmp, ter_t_rock_red );
                }
            } else if( terid == ter_t_switch_even ) {
                if( ( tmp.y() - examp.y() ) % 2 == 1 ) {
                    if( nearby_ter == ter_t_rock_red ) {
                        here.ter_set( tmp, ter_t_floor_red );
                    } else if( nearby_ter == ter_t_floor_red ) {
                        here.ter_set( tmp, ter_t_rock_red );
                    } else if( nearby_ter == ter_t_rock_green ) {
                        here.ter_set( tmp, ter_t_floor_green );
                    } else if( nearby_ter == ter_t_floor_green ) {
                        here.ter_set( tmp, ter_t_rock_green );
                    } else if( nearby_ter == ter_t_rock_blue ) {
                        here.ter_set( tmp, ter_t_floor_blue );
                    } else if( nearby_ter == ter_t_floor_blue ) {
                        here.ter_set( tmp, ter_t_rock_blue );
                    }
                }
            }
        }
    }
    ccb::sim::messages::push( you.world(),  m_warning, _( "You hear the rumble of rock shifting." ) );
    if( you.world() != nullptr && you.world()->timed_events() != nullptr ) {
        you.world()->timed_events()->add( timed_event_type::TEMPLE_SPAWN,
                                          calendar::now( you.world() ) + 3_turns );
    }
}
