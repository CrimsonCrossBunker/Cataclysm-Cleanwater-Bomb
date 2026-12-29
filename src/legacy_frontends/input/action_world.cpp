#include "domains/movement/grappling.h"
#define MP_ENABLED


#include "domains/combat/combat_internal.h"
#include "domains/game/world_ops.h"
#include "game.h"
#include "legacy_frontends/frontend_lifecycle.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "sim/session/sim_ui_marshal_port.h"

#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <list>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>

#include "domains/game/action.h"
#include "core/android_ui_mode.h" // IWYU pragma: keep
#include "domains/systems/auto_note.h"
#include "domains/items/auto_pickup.h"
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/character/bodygraph.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_action_guard.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/map/clzones.h"
#include "domains/systems/color.h"
#include "domains/crafting/construction.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/character/diary.h"
#include "domains/systems/distraction_manager.h"
#include "domains/game/do_turn.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/game/gamemode.h"
#include "domains/movement/grab.h"
#include "domains/items/gun_mode.h"
#include "domains/items/hauling.h"
#include "domains/systems/help.h"
#include "domains/systems/input_enums.h"
#include "sim/session/viewport_presentation_port.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/prompts/combat_prompt_port.h"
#include "sim/prompts/item_prompt_port.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/level_cache.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_iterator.h"
#include "domains/map/mapdata.h"
#include "domains/combat/melee.h"
#include "domains/map/mapsharing.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/messages.h"
#include "domains/movement/move_mode.h"
#include "session/multiplayer/mp_inventory_activity.h"
#include "session/multiplayer/mp_world_session.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/systems/ret_val.h"
#include "domains/map/point.h"
#include "domains/systems/profiling.h"
#include "domains/vehicles/radio_car_control.h"
#include "domains/combat/ranged.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/movement/walking.h"
#include "domains/character/sleep.h"
#include "domains/combat/sling.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/uistate.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/worldfactory.h"

#include "session/multiplayer/mp_client_conn.h"
#include "session/multiplayer/mp_equipment.h"
#include "session/multiplayer/mp_gamestate.h"
#include "session/multiplayer/mp_melee.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/map/map_items_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/map/map.h"

enum class direction : unsigned int;

namespace
{

struct deferred_options_save_state {
    std::mutex mutex;
    bool dirty = false;
    std::chrono::steady_clock::time_point dirty_since{};
};

deferred_options_save_state &options_save_state()
{
    static deferred_options_save_state state;
    return state;
}

} // namespace

namespace ccb::internal::combat_split
{

void action_pldrive( const tripoint_rel_ms &p )
{
    if( g->check_safe_mode_allowed() ) {
        ccb::protocol::WorldCommand cmd;
        cmd.actor = ccb::protocol::ActorRef::from_character(
                        get_avatar().getID().get_value() );
        cmd.authority = ccb::protocol::command_authority::player;
        cmd.payload = ccb::protocol::DriveVehicleCmd{ "pldrive", p.x(), p.y(), p.z() };
        ccb::legacy_frontends::menus::dispatch_interactive_command(
            g->runtime(), g->runtime().mutation_log(), std::move( cmd ) );
    }
}

void action_pldrive( point_rel_ms d )
{
    action_pldrive( tripoint_rel_ms( d, 0 ) );
}

static std::optional<tripoint_bub_ms> try_autoselect_subtile_close_target(
    map &here, const Character &who )
{
    if( !get_option<bool>( "AUTOSELECT_SINGLE_VALID_TARGET" ) ) {
        return std::nullopt;
    }
    const tripoint_bub_ms u_pos = who.pos_bub( here );
    const optional_vpart_position vp_u = here.veh_at( u_pos );
    if( !vp_u || !vp_u->vehicle().is_subtile() ) {
        return std::nullopt;
    }
    vehicle &veh = vp_u->vehicle();
    int unique_part = -1;
    std::optional<tripoint_bub_ms> best_tile;
    for( const tripoint_bub_ms &cand : here.points_in_radius( u_pos, 1 ) ) {
        if( !can_interact_at( ACTION_CLOSE, here, cand ) ) {
            continue;
        }
        if( here.close_door( cand, !here.is_outside( u_pos ), true ) ) {
            return std::nullopt;
        }
        const optional_vpart_position cvp = here.veh_at( cand );
        if( cvp && &cvp->vehicle() != &veh ) {
            return std::nullopt;
        }
        int cpart = veh.find_directional_door_part( who, cand.xy() - u_pos.xy(), false );
        if( cpart < 0 && cvp ) {
            cpart = ccb::domains::vehicles::interaction::next_part_to_close(
                        veh, cvp->part_index(), false );
        }
        if( cpart < 0 ) {
            return std::nullopt;
        }
        if( unique_part < 0 ) {
            unique_part = cpart;
            best_tile = cand;
        } else if( unique_part != cpart ) {
            return std::nullopt;
        } else if( cand == u_pos ) {
            best_tile = cand;
        }
    }
    return best_tile;
}

void action_close( const std::optional<tripoint_bub_ms> &p )
{
    map &here = get_map();
    Character &who = get_player_character();

    std::optional<tripoint_bub_ms> pnt = p;
    if( !pnt ) {
        pnt = try_autoselect_subtile_close_target( here, who );
    }
    if( !pnt ) {
        if( const std::optional<ccb::protocol::world_coord> wc =
                ccb::sim::prompts::choose_adjacent_highlight_action(
                    here, _( "Close where?" ),
                    pgettext( "no door, gate, etc.", "There is nothing that can be closed nearby." ),
                    ACTION_CLOSE, false ) ) {
            pnt = tripoint_bub_ms( wc->x, wc->y, wc->z );
        }
    }

    if( pnt ) {
        ccb::domains::game::start_close_tile_activity( who, *pnt );
    }
}

void action_set_next_option( const std::string &option )
{
    options_manager &opts = get_options();
    options_manager::cOpt &opt = opts.get_option( option );
    opt.setNext();
    opts.update_options_cache();
    {
        deferred_options_save_state &state = options_save_state();
        std::lock_guard<std::mutex> lock( state.mutex );
        state.dirty = true;
        state.dirty_since = std::chrono::steady_clock::now();
    }
    add_msg( _( "Set %s to %s." ), opt.getMenuText(), opt.getValueName() );
}

void action_auto_features_warn()
{
    if( !get_option<bool>( "AUTO_FEATURES" ) ) {
        const options_manager::cOpt &auto_features = get_options().get_option( "AUTO_FEATURES" );
        add_msg( _( "Warning: Options > %s > %s > %s set to %s." ),
                 auto_features.getPage(),
                 auto_features.getGroupName(),
                 auto_features.getMenuText(),
                 auto_features.getValueName()  // false in locale
               );
    }
}

// Collect UI choices without changing the world. Local and remote players use
// the same native operation; remote clients wait for its authoritative result.
void action_grab( const std::optional<tripoint_bub_ms> &p )
{
    avatar &who = get_avatar();
    std::optional<tripoint_bub_ms> target = p;
    if( who.get_grab_type() != object_type::NONE || ccb::domains::grappling::holding( who ) ) {
        target = who.pos_bub();
    } else if( !target ) {
        if( const std::optional<ccb::protocol::world_coord> wc =
                ccb::sim::prompts::choose_adjacent_tile( _( "Grab where?" ) ) ) {
            target = tripoint_bub_ms( wc->x, wc->y, wc->z );
        }
    }
    if( !target ) {
        return;
    }
    const auto choice = ccb::legacy_frontends::menus::run_with_interactive_choices(
    g->runtime(), [&]() {
        return query_grab( who, get_map(), *target );
    } );
    if( !choice ) {
        return;
    }
#ifdef MP_ENABLED
    if( ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
    return cata_mp::client_grab( *choice );
    } ) ) {
        return;
    }
#endif
    execute_grab( who, get_map(), *choice );
}

void action_haul()
{
    Character &player_character = get_player_character();

    bool hauling = player_character.is_hauling();
    bool autohaul = ccb::domains::character::is_autohauling( player_character );
    std::vector<item_location> &haul_list = player_character.inventory_state().haul_list;
    std::vector<item_location> haulable_items = ccb::domains::maps::get_haulable_items( get_map(),
            player_character.pos_bub() );
    int haul_qty = haul_list.size();
    std::string &haul_filter = player_character.inventory_state().hauling_filter;


    std::string help_header =
        _( "Select items on current tile to haul with you as you move.\nIf autohaul is enabled, you will automatically add encountered items to the haul.\nYou can set a filter to limit which items are automatically added." );

    std::string status_header;
    if( hauling && autohaul ) {
        if( haul_qty == 0 ) {
            status_header =
                _( "You are currently not hauling any items, but autohaul is enabled, so any new items encountered on the ground will be hauled." );
        } else {
            status_header = string_format(
                                _( "You are currently hauling %d items.\nAutohaul is enabled, so any new items encountered on the ground will be hauled." ),
                                haul_qty );
        }
    }

    if( hauling && !autohaul ) {
        if( haul_qty == 0 ) {
            status_header = _( "You are currently hauling nothing.\nAutohaul is disabled." );
        } else {
            status_header = string_format( _( "You are currently hauling %d items.\nAutohaul is disabled." ),
                                           haul_qty );
        }
    }

    if( !hauling ) {
        status_header =
            _( "You are currently not hauling.  Select items to haul or enable autohaul to start." );
    }

    if( status_header.empty() ) {
        debugmsg( "Failed to construct status header for haul interface" );
    }

    status_header += haul_filter.empty() ? _( "\nAutohaul filter not set." ) : string_format(
                         _( "\nAutohaul filter: %s" ), haul_filter );

    const std::string menu_text = help_header + "\n\n" + status_header;
    const std::string autohaul_label = autohaul ? _( "Disable autohaul" ) : _( "Enable autohaul" );

    const int haul_key = ccb::sim::session::default_mode_first_bound_key( "haul", '\\' );
    const std::vector<ccb::sim::prompts::PromptMenuOption> menu_options = {
        { 0, "stop", _( "Stop hauling" ), hauling, hauling ? haul_key : 'h' },
        { 1, "all", _( "Haul everything here" ), !haulable_items.empty(), !hauling ? haul_key : 'h' },
        { 2, "select", _( "Choose items to haul" ), !haulable_items.empty(), 'p' },
        { 3, "autohaul", autohaul_label, true, 'a' },
        { 4, "filter", _( "Edit autohaul filter" ), true, 'f' },
        { 9, "cancel", _( "Cancel" ), true, 'c' },
    };
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = menu_text;
    cfg.allow_cancel = true;
    const int menu_ret = ccb::sim::prompts::choose_combat_menu(
                             "handle_action", cfg, menu_options );

    hauling_selection choice;
    choice.position = player_character.pos_abs();
    switch( menu_ret ) {
        case 0:
            choice.action = "stop";
            break;
        case 1:
            choice.action = "all";
            break;
        case 2: {
            const tripoint_bub_ms haul_pos = player_character.pos_bub();
            drop_locations result;
            ccb::sim::prompts::prompt_haul_items_into(
                player_character, { haul_pos.x(), haul_pos.y(), haul_pos.z() },
                player_character.inventory_state().haul_list,
                _( "Select items to haul" ),
                _( "To select items, type a number before selecting." ),
            [&result]( const item_location & loc, const int qty ) {
                result.emplace_back( loc, qty );
            } );
            choice.action = "select";
            for( const drop_location &entry : result ) {
                choice.items.push_back( { capture_item_source( player_character, entry.first ), entry.second } );
            }
            break;
        }
        case 3:
            choice.action = "autohaul";
            choice.enable_autohaul = !autohaul;
            break;
        case 4: {
            choice.action = "filter";
            choice.filter = ccb::sim::prompts::prompt_combat_filter_text(
                                "handle_action", 50, player_character.inventory_state().hauling_filter,
                                _( "Filter:" ), "item_filter" );
            break;
        }
        default:
            return;
    }
#ifdef MP_ENABLED
    if( cata_mp::client_hauling( choice ) ) {
        return;
    }
#endif
    execute_hauling( player_character, get_map(), choice );
}

void action_haul_toggle()
{
    Character &who = get_player_character();
    hauling_selection choice;
    choice.position = who.pos_abs();
    choice.action = who.is_hauling() ? "stop" : "all";
    choice.enable_autohaul = !who.is_hauling();
#ifdef MP_ENABLED
    if( cata_mp::client_hauling( choice ) ) {
        return;
    }
#endif
    execute_hauling( who, get_map(), choice );
}

void action_smash( const std::optional<tripoint_bub_ms> &p )
{
    const bool allow_floor_bash = debug_mode && !cata_mp::is_client_mode();
    std::optional<tripoint_bub_ms> smashp_ = p;
    if( !smashp_ ) {
        if( const std::optional<ccb::protocol::world_coord> wc =
                ccb::sim::prompts::choose_adjacent_tile( _( "Smash where?" ), allow_floor_bash ) ) {
            smashp_ = tripoint_bub_ms( wc->x, wc->y, wc->z );
        }
    }
    if( !smashp_ ) {
        return;
    }
    tripoint_bub_ms smashp = *smashp_;
    if( cata_mp::is_client_mode() ) {
        ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
            cata_mp::client_start_smash( smashp );
        } );
        return;
    }

    map &here = get_map();
    if( !melee::has_revivable_corpse( here, smashp ) &&
    !ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
    return g->warn_player_maybe_anger_local_faction( true );
    } ) ) {
        return;
    }

    avatar &player_character = get_avatar();
    Character::smash_result res = ccb::legacy_frontends::menus::run_with_interactive_choices(
    g->runtime(), [&]() {
        return ccb::domains::character::smash( player_character, here, smashp );
    } );
    if( res.did_smash && !res.success && res.can_smash ) {
        if( ccb::sim::prompts::confirm_combat_yn(
                "handle_action", _( "Keep smashing until destroyed?" ) ) ) {
            ccb::domains::game::start_bash_tile_activity( player_character, smashp );
        }
    }
}

} // namespace ccb::internal::combat_split

namespace ccb::legacy_frontends
{

bool has_pending_deferred_options_save()
{
    deferred_options_save_state &state = options_save_state();
    std::lock_guard<std::mutex> lock( state.mutex );
    return state.dirty;
}

bool flush_deferred_options_save( const bool force )
{
    constexpr auto debounce = std::chrono::milliseconds( 500 );
    deferred_options_save_state &state = options_save_state();
    {
        std::lock_guard<std::mutex> lock( state.mutex );
        if( !state.dirty ) {
            return false;
        }
        if( !force && std::chrono::steady_clock::now() - state.dirty_since < debounce ) {
            return false;
        }
        state.dirty = false;
    }
    ccb::sim::session::marshal_to_ui_if_on_sim( []() {
        get_options().save();
    } );
    return true;
}

} // namespace ccb::legacy_frontends

