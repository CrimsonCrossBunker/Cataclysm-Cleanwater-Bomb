#include "legacy_frontends/menus/surroundings_menu.h"

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>
#include "domains/game/view_action.h"
#include <algorithm>
#include <cfloat>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <set>
#include <tuple>
#include <utility>

#include "domains/game/action.h"
#if defined(TILES)
    #include "legacy_frontends/imgui/adaptive_imgui_dialog.h"
#endif
#if defined(__ANDROID__)
    #include "core/android_ui_mode.h"
#endif
#include "avatar.h"
#include "domains/character/avatar_action.h"
#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "game.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "legacy_frontends/menus/game_ui.h"
#include "legacy_frontends/game_windows.h"
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/map_draw_ui.h"
#include "domains/systems/input_enums.h"
#include "legacy_frontends/menus/input_popup.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_search.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/map/map.h"
#include "domains/map/map_entity_stack.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#ifdef MP_ENABLED
    #include "session/multiplayer/mp_gamestate.h"
#endif
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/menus/panels.h"
#include "domains/map/point.h"
#include "legacy_frontends/menus/popup.h"
#include "domains/systems/safemode_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/combat/sling.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "legacy_frontends/menus/ui_extended_description.h"
#include "legacy_frontends/menus/ui_iteminfo.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/uistate.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_display_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vision_ops.h"


std::optional<tripoint_rel_ms> choose_direction( const std::string &message,
        const bool allow_vertical, const bool allow_mouse, const int timeout,
        const std::function<std::pair<bool, std::optional<tripoint_rel_ms>>(
            const input_context &ctxt, const std::string &action )> &action_cb )
{
    input_context ctxt( "DEFAULTMODE", keyboard_mode::keycode );
    if( timeout >= 0 ) {
        ctxt.set_timeout( timeout );
    }
    ctxt.set_iso( true );
    ctxt.register_directions();
    ctxt.register_action( "pause" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    if( allow_vertical ) {
        ctxt.register_action( "LEVEL_UP" );
        ctxt.register_action( "LEVEL_DOWN" );
    }
    if( allow_mouse ) {
        ctxt.register_action( "COORDINATE" );
        ctxt.register_action( "MOUSE_MOVE" );
        ctxt.register_action( "SELECT" );
    }

    static_popup popup;
    popup.message( allow_mouse
                   ? _( "%s (Direction button or mouse)" )
                   : _( "%s (Direction button)" ), message ).on_top( true );

    temp_hide_advanced_inv();
    std::string action;
    bool done = false;
    do {
        ui_manager::redraw();
        action = ctxt.handle_input();
        if( std::optional<tripoint_rel_ms> vec = ctxt.get_direction_rel_ms( action ) ) {
            FacingDirection &facing = get_player_character().facing;
            if( vec->x() > 0 ) {
                facing = FacingDirection::RIGHT;
            } else if( vec->x() < 0 ) {
                facing = FacingDirection::LEFT;
            }
            return vec;
        } else if( action == "pause" ) {
            return tripoint_rel_ms::zero;
        } else if( action == "LEVEL_UP" ) {
            return tripoint_rel_ms::above;
        } else if( action == "LEVEL_DOWN" ) {
            return tripoint_rel_ms::below;
        } else if( action == "QUIT" ) {
            done = true;
        }
        if( !done && action_cb ) {
            const std::pair<bool, std::optional<tripoint_rel_ms>> ret = action_cb( ctxt, action );
            done = ret.first;
            if( done && ret.second.has_value()
                && ret.second->x() <= 1 && ret.second->x() >= -1
                && ret.second->y() <= 1 && ret.second->y() >= -1 && ( allow_vertical
                        ? ret.second->z() <= 1 && ret.second->z() >= -1 : ret.second->z() == 0 ) ) {
                return ret.second;
            }
        }
    } while( !done );

    add_msg( _( "Never mind." ) );
    return std::nullopt;
}

std::optional<tripoint_bub_ms> choose_adjacent( const std::string &message,
        const bool allow_vertical )
{
    return choose_adjacent( get_player_character().pos_bub(), message, allow_vertical );
}

std::optional<tripoint_bub_ms> choose_adjacent( const tripoint_bub_ms &pos,
        const std::string &message, bool allow_vertical, int timeout,
        const std::function<std::pair<bool, std::optional<tripoint_bub_ms>>(
            const input_context &ctxt, const std::string &action )> &action_cb )
{
    const std::optional<tripoint_rel_ms> dir = choose_direction(
            message, allow_vertical, true, timeout,
    [&]( const input_context & ctxt, const std::string & action ) {
        if( action == "SELECT" ) {
            const std::optional<tripoint_bub_ms> mouse_pos = ctxt.get_coordinates(
                    game_windows( *g ).w_terrain, g->ter_view_p.raw().xy(), true );
            if( mouse_pos ) {
                const tripoint_rel_ms vec = *mouse_pos - pos;
                if( vec.x() >= -1 && vec.x() <= 1
                    && vec.y() >= -1 && vec.y() <= 1
                    && ( allow_vertical ? vec.z() >= -1 && vec.y() <= 1 : vec.z() == 0 ) ) {
                    return std::pair<bool, std::optional<tripoint_rel_ms>>( true, vec );
                }
            }
        }
        if( action_cb ) {
            const std::pair<bool, std::optional<tripoint_bub_ms>> ret = action_cb( ctxt, action );
            if( ret.second.has_value() ) {
                return std::pair<bool, std::optional<tripoint_rel_ms>>( ret.first, *ret.second - pos );
            } else {
                return std::pair<bool, std::optional<tripoint_rel_ms>>( ret.first, std::nullopt );
            }
        }
        return std::pair<bool, std::optional<tripoint_rel_ms>>( false, std::nullopt );
    } );
    if( dir ) {
        return pos + *dir;
    } else {
        return std::nullopt;
    }
}

std::optional<tripoint_bub_ms> choose_adjacent_highlight( map &here, const std::string &message,
        const std::string &failure_message, const action_id action,
        const bool allow_vertical, const bool allow_autoselect )
{
    const std::function<bool( const tripoint_bub_ms & )> f = [&action,
        &here]( const tripoint_bub_ms & p ) {
        return can_interact_at( action, here, p );
    };
    return choose_adjacent_highlight( here, message, failure_message, f, allow_vertical,
                                      allow_autoselect );
}

std::optional<tripoint_bub_ms> choose_adjacent_highlight( map &here, const std::string &message,
        const std::string &failure_message, const std::function<bool( const tripoint_bub_ms & )> &allowed,
        const bool allow_vertical, const bool allow_autoselect )
{
    return choose_adjacent_highlight( here, get_avatar().pos_bub( here ), message, failure_message,
                                      allowed,
                                      allow_vertical, allow_autoselect );
}

std::optional<tripoint_bub_ms> choose_adjacent_highlight( map &here, const tripoint_bub_ms &pos,
        const std::string &message,
        const std::string &failure_message, const std::function<bool( const tripoint_bub_ms & )> &allowed,
        bool allow_vertical, bool allow_autoselect )
{
    std::vector<tripoint_bub_ms> valid;
    if( allowed ) {
        for( const tripoint_bub_ms &pos : here.points_in_radius( pos, 1 ) ) {
            if( allowed( pos ) ) {
                valid.emplace_back( pos );
            }
        }
    }

    const bool auto_select = allow_autoselect && get_option<bool>( "AUTOSELECT_SINGLE_VALID_TARGET" );
    if( valid.empty() && auto_select ) {
        add_msg( failure_message );
        return std::nullopt;
    } else if( valid.size() == 1 && auto_select ) {
        return valid.back();
    }

    shared_ptr_fast<game::draw_callback_t> hilite_cb;
    if( !valid.empty() ) {
        hilite_cb = make_shared_fast<game::draw_callback_t>( [&]() {
            for( const tripoint_bub_ms &pos : valid ) {
                map_draw_ui::drawsq( here, game_windows( *g ).w_terrain, pos, drawsq_params().highlight( true ) );
            }
        } );
        g->add_draw_callback( hilite_cb );
    }

    const std::optional<tripoint_bub_ms> chosen = choose_adjacent( pos, message, allow_vertical );
    if( std::find( valid.begin(), valid.end(), chosen ) != valid.end() ) {
        return chosen;
    }

    return std::nullopt;
}
