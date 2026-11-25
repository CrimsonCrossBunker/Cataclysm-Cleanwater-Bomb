#include <cata_scope_helpers.h>
#include <item_uid.h>
#include <ret_val.h>
#include <safe_reference.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "activity_actor_definitions.h"
#include "activity_handlers.h"
#include "ammo.h"
#include "arc_furnace.h"
#include "autoclave.h"
#include "avatar.h"
#include "basecamp.h"
#include "bionic_activation.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "charcoal_kiln.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "condition.h"
#include "construction.h"
#include "coordinates.h"
#include "core/ui_prompt_hook.h"
#include "craft_command.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "crafting_enums.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "deployed_furniture.h"
#include "dialogue.h"
#include "dialogue_helpers.h"
#include "effect.h"
#include "effect_on_condition.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "farming.h"
#include "fermentation_vessel.h"
#include "field_type.h"
#include "finite_water.h"
#include "fireplace.h"
#include "flag.h"
#include "flat_set.h" // IWYU pragma: keep
#include "fungal_effects.h"
#include "furniture_reload.h"
#include "game.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "handle_liquid.h"
#include "harvest.h"
#include "iexamine.h"
#include "input_context.h"
#include "input_enums.h"
#include "input_popup.h"
#include "inventory.h"
#include "item.h"
#include "item_components.h"
#include "item_consumption.h"
#include "item_location.h"
#include "item_source.h"
#include "item_unload.h"
#include "itype.h"
#include "tool_activity_target.h"
#include "terrain_examine.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "keg.h"
#include "liquid_transfer.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic_teleporter_list.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "mill.h"
#include "mission_companion.h"
#include "mp_client_conn.h"
#include "mp_inventory_activity.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
#include "npc_class.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "recipe.h"
#include "requirements.h"
#include "rng.h"
#include "safecracking.h"
#include "smoking_rack.h"
#include "sounds.h"
#include "stook.h"
#include "string_formatter.h"
#include "talker.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "timed_event.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "try_parse_integer.h"
#include "ui_manager.h"
#include "uilist.h"
#include "uistate.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vehicle_selector.h"
#include "vertical_movement.h"
#include "visitable.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "weather.h"
#include "weather_type.h"

#include "domains/iexamine/iexamine_internal.h"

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
    map &here = get_map();
    terrain_examine_selection choice{ terrain_examine_action::cover_pit, you.pos_abs(),
                                      here.get_abs( examp ), here.ter( examp ).id(), std::nullopt };
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const item_location plank = game_menus::inv::titled_filter_menu(
    [&]( const item_location & loc ) {
        return lifetime && context && can_use_pit_plank( you, here, loc );
    }, you, _( "Use which plank to cover the pit?" ), pickup_range,
    _( "You have no usable plank nearby." ) );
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
    map &here = get_map();
    const terrain_examine_selection choice{ terrain_examine_action::uncover_pit, you.pos_abs(),
                                            here.get_abs( examp ), here.ter( examp ).id(), std::nullopt };
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const std::string prompt_msg = _( "Remove cover?" );
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "iexamine::pit_covered", prompt_msg );
    if( ans ? !*ans : !query_yn( prompt_msg ) ) {
        return;
    }
    if( lifetime && context && you.pos_abs() == choice.origin ) {
        submit_terrain_examine( you, here, choice );
    }
}

void iexamine::thin_ice( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    const trap &tr = here.tr_at( examp );
    if( !you.knows_trap( examp ) ) {
        you.add_msg_if_player( m_warning, _( "The ice looks thin and won't support your weight." ) );
        you.add_known_trap( examp, tr );
    } else {
        you.add_msg_if_player( m_info, _( "The ice here is thin." ) );
    }
}

void iexamine::safe( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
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
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "iexamine::safe_crack", prompt_msg );
    if( ( ans ? *ans : query_yn( prompt_msg ) ) && lifetime && context &&
        you.pos_abs() == choice.origin ) {
        submit_safe_interaction( you, here, choice );
    }
}

/**
 * Attempt to "hack" the gunsafe's electronic lock and open it.
 */
void iexamine::gunsafe_el( Character &you, const tripoint_bub_ms &examp )
{
    const std::string prompt_msg = _( "Attempt to hack this safe?" );
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "iexamine::gunsafe_el_hack", prompt_msg );
    if( ans ? *ans : query_yn( prompt_msg ) ) {
        try_start_hacking( you, examp );
    }
}

/**
 * Checks whether PC has a crowbar then calls iuse.crowbar.
 */
void iexamine::locked_object( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    item &best_prying = you.best_item_with_quality( qual_PRY );
    item &best_lockpick = you.best_item_with_quality( qual_LOCKPICK );
    optional_vpart_position veh = here.veh_at( examp );
    int locked_part = -1;

    // Check if the locked thing is a lockable door part.
    if( veh ) {
        std::vector<vehicle_part *> parts_at_target = veh->vehicle().get_parts_at(
                &here, examp, "LOCKABLE_DOOR", part_status_flag::available );
        if( !parts_at_target.empty() ) {
            locked_part = veh->vehicle().next_part_to_unlock(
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
        const int pry_has = best_prying.get_quality( qual_PRY );
        const int pry_req = here.has_furn( examp ) ?
                            here.furn( examp )->prying->prying_data().prying_level :
                            here.ter( examp )->prying->prying_data().prying_level;
        if( pry_has < pry_req ) {
            action = act::pick;
        } else {
            const std::string prompt_text = string_format( _( "What to do with the %s?" ), target_name );
            const std::string opt_pick = _( "Pick the lock" );
            const std::string opt_pry = _( "Pry open" );
            int ret = UILIST_CANCEL;
            if( ccb::core::has_active_ui_prompt_hook() ) {
                const std::vector<ccb::core::ui_prompt_option> options = {
                    { act::pick, "pick", opt_pick, true },
                    { act::pry, "pry", opt_pry, true },
                };
                if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                        "iexamine::locked_object", prompt_text, options, true ) ) {
                    if( *chosen == act::pick || *chosen == act::pry ) {
                        ret = *chosen;
                    }
                }
            } else {
                uilist amenu;
                amenu.text = prompt_text;
                amenu.addentry( 0, true, 'l', opt_pick );
                amenu.addentry( 1, true, 'p', opt_pry );
                amenu.query();
                ret = amenu.ret;
            }
            if( ret < act::pick || ret > act::pry ) {
                return;
            }
            action = ret;
        }
    } else {
        action = has_prying ? act::pry : can_pick ? act::pick : act::none;
    }

    if( action == act::none ) {
        add_msg( m_info, _( "The %s is locked.  You could pry it open with the right tool…" ),
                 target_name );
        return;
    } else if( action == act::pry ) {
        //~ %1$s: terrain/furniture name, %2$s: prying tool name
        you.add_msg_if_player( _( "You attempt to pry open the %1$s using your %2$s…" ),
                               target_name, best_prying.tname() );
        if( you.is_avatar() && cata_mp::client_examine_pry(
                item_location( you, &best_prying ), here.get_abs( examp ) ) ) {
            return;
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
    map &here = get_map();
    const optional_vpart_position veh = here.veh_at( examp );
    int locked_part = -1;

    if( veh ) {
        const std::vector<vehicle_part *> parts_at_target = veh->vehicle().get_parts_at(
                &here, examp, "LOCKABLE_DOOR", part_status_flag::available );
        if( !parts_at_target.empty() ) {
            locked_part = veh->vehicle().next_part_to_unlock(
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
        add_msg( m_info, _( "The %s is locked.  If only you had something to pick its lock with…" ),
                 target_name );
        return;
    }

    // Sort by their picklock level.
    std::sort( picklocks.begin(), picklocks.end(), [&]( const item * a, const item * b ) {
        int a_quality = a->get_quality( qual_LOCKPICK );
        int b_quality = b->get_quality( qual_LOCKPICK );
        // Sort by durability to spend most broken item
        if( a_quality == b_quality ) {
            return a->damage() > b->damage();
        }
        return a_quality > b_quality;
    } );

    for( item *it : picklocks ) {
        int required_moves = lockpick_activity_actor::lockpicking_moves( item_location{you, it}, you );
        time_duration required_time = time_duration::from_turns( required_moves / you.get_speed() );
        const std::string time_string = colorize( to_string( required_time, true ), c_light_gray );
        std::string query = string_format( _( "Pick the lock of %1$s using your %2$s?" ),
                                           target_name, it->tname() );
        query += "\n";
        query += _( "Time to attempt: " );
        query += time_string;
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "iexamine::locked_object_pick", query );
        if( ans ? !*ans : !query_yn( query ) ) {
            return;
        }
        const use_function *iuse_fn = it->type->get_use( "PICK_LOCK" );
        you.add_msg_if_player( _( "You attempt to pick the lock of %1$s using your %2$s…" ),
                               target_name, it->tname() );
        const ret_val<void> can_use = iuse_fn->can_call( you, *it, examp );
        if( can_use.success() ) {
            std::string method = "PICK_LOCK";
            if( you.is_avatar() && cata_mp::client_activate_item(
                    item_location( you, it ), method, here.get_abs( examp ) ) ) {
                return;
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
    g->validate_camps();
    map &here = get_map();
    point_abs_omt omt( coords::project_to<coords::omt>( here.get_abs( examp ) ).xy() );
    std::optional<basecamp *> bcp = overmap_buffer.find_camp( omt );
    if( bcp ) {
        basecamp *temp_camp = *bcp;
        if( !temp_camp->allowed_access_by( you ) ) {
            if( !you.is_avatar() ) {
                return; // One day, NPCs may be able to use bulletin boards
            }
            // Checks the reality bubble for NPCs
            std::vector<shared_ptr_fast<npc>> nearby_npcs = overmap_buffer.get_npcs_near_player( HALF_MAPSIZE );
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
                const std::optional<bool> claim_ans = ccb::core::try_headless_confirm_yn(
                        "iexamine::bulletin_board_claim", claim_prompt );
                if( claim_ans ? *claim_ans : query_yn( claim_prompt ) ) {
                    const std::string plunder_prompt = string_format(
                                                           _( "Take whatever you can find from the stores?  This may anger %s and their allies." ),
                                                           temp_camp->get_owner()->get_name() );
                    const std::optional<bool> plunder_ans = ccb::core::try_headless_confirm_yn(
                            "iexamine::bulletin_board_plunder", plunder_prompt );
                    bool plunder = plunder_ans ? *plunder_ans : query_yn( plunder_prompt );
                    temp_camp->handle_takeover_by( you.get_faction()->id, plunder );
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
        temp_camp->set_by_radio( false );
        temp_camp->get_available_missions( mission_key, here );
        if( talk_function::display_and_choose_opts( mission_key, temp_camp->camp_omt_pos(),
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
    map &here = get_map();
    map_stack items = here.i_at( examp );
    if( !items.empty() ) {
        bool remove_eye = false;
        if( items.only_item().typeId() == itype_petrified_eye ) {
            const std::string prompt_msg = _( "Remove the petrified eye from the pedestal?" );
            const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                "iexamine::pedestal_wyrm", prompt_msg );
            remove_eye = ans ? *ans : query_yn( prompt_msg );
        }
        if( remove_eye ) {
            here.i_clear( examp );

            item eye( itype_petrified_eye );
            you.i_add_or_drop( eye );

            // Send in a few wyrms to start things off.
            get_event_bus().send<event_type::awakes_dark_wyrms>();
            for( const tripoint_bub_ms &p : here.points_on_zlevel() ) {
                if( here.ter( p ) == ter_t_orifice ) {
                    g->place_critter_around( mon_dark_wyrm, p, 1 );
                }
            }

            sounds::sound( examp, 80, sounds::sound_t::combat, _( "an ominous grinding noise…" ), true,
                           "misc", "stones_grinding" );
            add_msg( _( "The pedestal sinks into the ground…" ) );
            here.ter_set( examp, ter_t_rock_floor );
            get_timed_events().add( timed_event_type::SPAWN_WYRMS,
                                    calendar::turn + rng( 30_seconds, 60_seconds ) );
        } else {
            none( you, examp );
            add_msg( _( "You decided to leave the petrified eye on the pedestal…" ) );
            return;
        }
    }
}

/**
 * Put petrified eye on pedestal causing it to sink into ground and open temple.
 */
void iexamine::pedestal_temple( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    map_stack items = here.i_at( examp );
    if( !items.empty() && items.only_item().typeId() == itype_petrified_eye ) {
        add_msg( _( "The pedestal sinks into the ground…" ) );
        here.ter_set( examp, ter_t_dirt );
        here.i_clear( examp );
        get_timed_events().add( timed_event_type::TEMPLE_OPEN, calendar::turn + 10_seconds );
    } else if( you.has_amount( itype_petrified_eye, 1 ) ) {
        const std::string prompt_msg = _( "Place your petrified eye on the pedestal?" );
        const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                            "iexamine::pedestal_temple", prompt_msg );
        if( ans ? *ans : query_yn( prompt_msg ) ) {
            you.use_amount( itype_petrified_eye, 1 );
            add_msg( _( "The pedestal sinks into the ground…" ) );
            here.ter_set( examp, ter_t_dirt );
            get_timed_events().add( timed_event_type::TEMPLE_OPEN, calendar::turn + 10_seconds );
            return;
        }
        add_msg( _( "This pedestal is engraved in eye-shaped diagrams, and has a "
                    "large semi-spherical indentation at the top." ) );
    } else {
        add_msg( _( "This pedestal is engraved in eye-shaped diagrams, and has a "
                    "large semi-spherical indentation at the top." ) );
    }
}

/**
 * Unlock/open door or attempt to peek through peephole.
 */
void iexamine::door_peephole( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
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
    const std::string opt0 = _( "Peek through peephole." );
    const std::string opt1 = _( "Open door." );
    int choice = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        const std::vector<ccb::core::ui_prompt_option> options = {
            { 0, "peek", opt0, true },
            { 1, "open", opt1, true },
        };
        if( const std::optional<int> chosen = ccb::core::try_headless_choose(
                "iexamine::door_peephole", title, options, true ) ) {
            if( *chosen == 0 || *chosen == 1 ) {
                choice = *chosen;
            }
        }
    } else {
        choice = uilist( title, { opt0, opt1 } );
    }
    if( choice == 0 ) {
        // Peek
        g->peek( examp );
        you.add_msg_if_player( _( "You peek through the peephole." ) );
    } else if( choice == 1 ) {
        here.open_door( you, examp, true, false );
        you.add_msg_if_player( _( "You open the door." ) );
    } else {
        you.add_msg_if_player( _( "Never mind." ) );
    }
}

void iexamine::fswitch( Character &you, const tripoint_bub_ms &examp )
{
    map &here = get_map();
    const std::string prompt_msg = string_format( _( "Flip the %s?" ), here.tername( examp ) );
    const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                        "iexamine::fswitch", prompt_msg );
    if( ans ? !*ans : !query_yn( prompt_msg ) ) {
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
    add_msg( m_warning, _( "You hear the rumble of rock shifting." ) );
    get_timed_events().add( timed_event_type::TEMPLE_SPAWN, calendar::turn + 3_turns );
}
