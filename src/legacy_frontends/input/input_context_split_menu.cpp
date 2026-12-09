#include "legacy_frontends/input/input_context_internal.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <exception>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#if defined(__ANDROID__)
    #include "legacy_frontends/menus/android_native_ui.h"
#endif
#include "core/android_ui_mode.h"
#include "domains/game/action.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/options.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "legacy_frontends/imgui/cata_imgui.h"
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/menus/popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/sdl/sdl_gamepad.h"

using namespace ccb::legacy_frontends::input_detail;

bool input_context::resolve_conflicts( const std::vector<input_event> &events,
                                       const std::string &ignore_action )
{
    std::map<std::string, std::vector<input_event>> conflicting_actions_events;
    for( const input_event &event : events ) {
        const std::string conflicting_action = get_conflicts( event, ignore_action );
        if( !conflicting_action.empty() ) {
            conflicting_actions_events[conflicting_action].emplace_back( event );
        }
    }
    std::string conflict_list;
    for( const auto &[action, evs] : conflicting_actions_events ) {
        conflict_list += action + ": ";
        std::string sep;
        for( const input_event &event : evs ) {
            conflict_list += sep + event.long_description();
            sep = ", ";
        }
        conflict_list += "\n";
    }
    if( !conflicting_actions_events.empty() &&
        !query_yn(
            _( "Conflict.  The following keybinding(s) will be removed from the respective action(s):\n" )
            + conflict_list + "\n" + _( "Continue?" ) ) ) {
        return false;
    }
    for( const auto &action_events : conflicting_actions_events ) {
        for( const input_event &event : action_events.second ) {
            clear_conflicting_keybindings( event, ignore_action );
        }
    }
    return true;
}

bool input_context::action_reset( const std::string &action_id )
{
    std::vector<input_event> conflicting_events;
    std::array<std::reference_wrapper<const std::string>, 2> contexts = { default_context_id, category };
    for( const std::string &context : contexts ) {
        auto iter_basic = inp_mngr.basic_action_contexts.find( context );
        if( iter_basic == inp_mngr.basic_action_contexts.end() ) {
            continue;
        }
        auto iter_action = iter_basic->second.find( action_id );
        if( iter_action == iter_basic->second.end() ) {
            continue;
        }
        for( const input_event &event : iter_action->second.input_events ) {
            conflicting_events.emplace_back( event );
        }
    }
    if( !resolve_conflicts( conflicting_events, action_id ) ) {
        return false;
    }

    for( const std::string &context : contexts ) {
        auto iter_cus = inp_mngr.action_contexts.find( context );
        if( iter_cus != inp_mngr.action_contexts.end() &&
            iter_cus->second.find( action_id ) != iter_cus->second.end() ) {
            inp_mngr.remove_input_for_action( action_id, context );
        }
        auto iter_def = inp_mngr.basic_action_contexts.find( context );
        if( iter_def == inp_mngr.basic_action_contexts.end() ) {
            continue;
        }
        auto iter_action = iter_def->second.find( action_id );
        if( iter_action == iter_def->second.end() ) {
            continue;
        }
        if( iter_action->second.input_events.empty() ) {
            inp_mngr.get_or_create_event_list( action_id, context );
            continue;
        }
        for( const input_event &event : iter_action->second.input_events ) {
            inp_mngr.add_input_for_action( action_id, context, event );
        }
    }
    return true;
}

bool input_context::action_remove( const std::string &name, const std::string &action_id,
                                   bool is_local, bool is_empty )
{
    if( get_option<bool>( "QUERY_KEYBIND_REMOVAL" ) &&
        !query_yn( is_local && is_empty
                   ? _( "Reset to global bindings for %s?" )
                   : _( "Clear keys for %s?" ), name ) ) {
        return false;
    }
    const std::string category_to_access = is_local ? category : default_context_id;
    input_manager::t_action_contexts old_action_contexts( inp_mngr.action_contexts );
    const bool uncovered_global = inp_mngr.remove_input_for_action( action_id, category_to_access );
    if( uncovered_global ) {
        const std::vector<input_event> &conflicting_events =
            inp_mngr.get_or_create_event_list( action_id, default_context_id );
        if( !resolve_conflicts( conflicting_events, action_id ) ) {
            inp_mngr.action_contexts.swap( old_action_contexts );
            return false;
        }
    }
    return true;
}

bool input_context::action_add( const std::string &name, const std::string &action_id,
                                bool is_local, kb_menu_status status )
{
    const input_event new_event = [&]() {
#if defined(TILES)
        gamepad::set_raw_input_mode( true );
        on_out_of_scope restore_gamepad_input_mode( []() {
            gamepad::set_raw_input_mode( false );
        } );
#endif
        return query_popup()
               .preferred_keyboard_mode( preferred_keyboard_mode )
               .message( _( "New key for %s" ), name )
               .allow_anykey( true )
               .query()
               .evt;
    }();

    if( action_uses_input( action_id, new_event ) &&
        ( status == kb_menu_status::add_global || is_local ) ) {
        popup_getkey( _( "This key is already used for %s." ), name );
        return false;
    }

    std::vector<input_event> new_events;
    new_events.push_back( new_event );
    if( !resolve_conflicts( new_events, action_id ) ) {
        return false;
    }

    const std::string category_to_access =
        status == kb_menu_status::add_global ? default_context_id : category;
    inp_mngr.add_input_for_action( action_id, category_to_access, new_event );
    return true;
}

namespace
{

input_context create_kb_display_context( const std::string &category, bool permit_execute_action )
{
    input_context ctxt( "HELP_KEYBINDINGS", keyboard_mode::keychar );
    for( const char *act : {
             "COORDINATE", "MOUSE_MOVE", "SELECT", "REMOVE", "RESET",
             "ADD_LOCAL", "ADD_GLOBAL", "TEXT.CLEAR", "TEXT.CONFIRM",
             "PAGE_UP", "PAGE_DOWN", "END", "HOME", "FILTER", "RESET_FILTER",
             "TEXT.INPUT_FROM_FILE", "UILIST.UP", "UILIST.DOWN"
         } ) {
        ctxt.register_action( act );
    }
    if( permit_execute_action ) {
        ctxt.register_action( "EXECUTE" );
    }
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "ANY_INPUT" );
    if( category != "HELP_KEYBINDINGS" ) {
        ctxt.register_action( "HELP_KEYBINDINGS" );
    }
    ctxt.set_timeout( 50 );
    return ctxt;
}

#if defined(__ANDROID__)
bool handle_android_kb_menu_action(
    input_context &self, keybindings_ui &kb_menu, const std::vector<std::string> &org_actions,
    const keybindings_action &imgui_action, std::string &action )
{
    switch( imgui_action.type ) {
        case keybindings_action_type::search: {
            const std::optional<std::string> value = android_native_ui::text_input(
                    _( "Search keybindings" ), kb_menu.get_filter(), 120 );
            if( value ) {
                kb_menu.set_filter( *value );
                kb_menu.filtered_registered_actions = self.filter_strings_by_phrase( org_actions, *value );
                kb_menu.imgui_selected_row = 0;
            }
            return true;
        }
        case keybindings_action_type::clear_search:
            kb_menu.set_filter( "" );
            kb_menu.filtered_registered_actions = org_actions;
            kb_menu.imgui_selected_row = 0;
            return true;
        case keybindings_action_type::remove:
            kb_menu.status = kb_menu_status::remove;
            action = "SELECT";
            break;
        case keybindings_action_type::add_local:
            kb_menu.status = kb_menu_status::add;
            action = "SELECT";
            break;
        case keybindings_action_type::add_global:
            kb_menu.status = kb_menu_status::add_global;
            action = "SELECT";
            break;
        case keybindings_action_type::reset:
            kb_menu.status = kb_menu_status::reset;
            action = "SELECT";
            break;
        case keybindings_action_type::close:
            action = "QUIT";
            break;
    }
    kb_menu.highlight_row_index = kb_menu.imgui_selected_row;
    return false;
}
#endif

bool poll_kb_menu_input(
    input_context &self, input_context &ctxt, keybindings_ui &kb_menu,
    const std::vector<std::string> &org_actions, std::string &action, int &raw_input_char )
{
#if defined(__ANDROID__)
    if( android_ui_mode::is_new_ui_build() ) {
        if( const std::optional<keybindings_action> imgui_action = kb_menu.take_imgui_action() ) {
            raw_input_char = 0;
            if( handle_android_kb_menu_action( self, kb_menu, org_actions, *imgui_action, action ) ) {
                return false;
            }
            return true;
        }
    }
#else
    ( void )self;
    ( void )org_actions;
#endif
    if( kb_menu.has_button_action() ) {
        action = kb_menu.get_button_action();
        raw_input_char = 0;
    } else {
        action = ctxt.handle_input();
        raw_input_char = ctxt.get_raw_input().get_first_input();
    }
    return true;
}

enum class kb_loop_step {
    handled,
    select_action,
    quit_loop
};

kb_loop_step handle_kb_menu_nav_or_mode(
    keybindings_ui &kb_menu, input_context &ctxt, const std::vector<std::string> &org_actions,
    const std::string &action, int raw_input_char, bool permit_execute_action )
{
    if( kb_menu.status == kb_menu_status::filter ) {
        if( action == "QUIT" ) {
            kb_menu.clear_filter();
            kb_menu.status = kb_menu_status::show;
        } else if( action == "TEXT.CONFIRM" ) {
            kb_menu.status = kb_menu_status::show;
        }
        return kb_loop_step::handled;
    }
    const bool has_rows = !kb_menu.filtered_registered_actions.empty();
    if( ( action == "ADD_LOCAL" || raw_input_char == fallback_keys.at( fallback_action::add_local ) ) &&
        has_rows ) {
        kb_menu.status = kb_menu_status::add;
    } else if( ( action == "ADD_GLOBAL" ||
                 raw_input_char == fallback_keys.at( fallback_action::add_global ) ) && has_rows ) {
        kb_menu.status = kb_menu_status::add_global;
    } else if( ( action == "REMOVE" || raw_input_char == fallback_keys.at( fallback_action::remove ) ) &&
               has_rows ) {
        kb_menu.status = kb_menu_status::remove;
    } else if( ( action == "RESET" || raw_input_char == fallback_keys.at( fallback_action::reset ) ) &&
               has_rows ) {
        kb_menu.status = kb_menu_status::reset;
    } else if( ( action == "EXECUTE" || raw_input_char == fallback_keys.at( fallback_action::execute ) ) &&
               permit_execute_action && has_rows ) {
        kb_menu.status = kb_menu_status::execute;
    } else if( action == "PAGE_UP" ) {
        kb_menu.keybinds_scroll = cataimgui::scroll::page_up;
    } else if( action == "PAGE_DOWN" ) {
        kb_menu.keybinds_scroll = cataimgui::scroll::page_down;
    } else if( action == "HOME" ) {
        kb_menu.keybinds_scroll = cataimgui::scroll::begin;
    } else if( action == "END" ) {
        kb_menu.keybinds_scroll = cataimgui::scroll::end;
    } else if( action == "UILIST.UP" ) {
        kb_menu.keybinds_scroll = cataimgui::scroll::line_up;
    } else if( action == "UILIST.DOWN" ) {
        kb_menu.keybinds_scroll = cataimgui::scroll::line_down;
    } else if( action == "TEXT.CLEAR" || action == "RESET_FILTER" ) {
        kb_menu.clear_filter();
        kb_menu.filtered_registered_actions = org_actions;
    } else if( !kb_menu.get_is_open() ) {
        return kb_loop_step::quit_loop;
    } else if( action == "FILTER" ) {
        kb_menu.status = kb_menu_status::filter;
    } else if( action == "QUIT" ) {
        if( kb_menu.status != kb_menu_status::show ) {
            kb_menu.status = kb_menu_status::show;
        } else {
            return kb_loop_step::quit_loop;
        }
    } else if( action == "HELP_KEYBINDINGS" ) {
        kb_menu.hotkeys = ctxt.get_available_single_char_hotkeys( display_help_hotkeys );
    } else if( has_rows && kb_menu.status != kb_menu_status::show ) {
        return kb_loop_step::select_action;
    }
    return kb_loop_step::handled;
}

} // namespace

action_id input_context::display_menu( bool permit_execute_action )
{
    action_id action_to_execute = ACTION_NULL;
    input_context ctxt = create_kb_display_context( category, permit_execute_action );
    bool changed = false;
    input_manager::t_action_contexts old_action_contexts( inp_mngr.action_contexts );
    std::vector<std::string> org_registered_actions( registered_actions );
    org_registered_actions.erase( std::remove_if( org_registered_actions.begin(),
    org_registered_actions.end(), []( const std::string & a ) {
        return a == "ANY_INPUT" || a == "COORDINATE";
    } ), org_registered_actions.end() );

    std::string action;
    keybindings_ui kb_menu( permit_execute_action, this );
    kb_menu.filtered_registered_actions = org_registered_actions;
    kb_menu.hotkeys = ctxt.get_available_single_char_hotkeys( display_help_hotkeys );
    kb_menu.init();
    int raw_input_char = 0;

    while( true ) {
        kb_menu.highlight_row_index = -1;
        ui_manager::redraw();
        if( !poll_kb_menu_input( *this, ctxt, kb_menu, org_registered_actions, action, raw_input_char ) ) {
            continue;
        }
        for( const std::pair<const fallback_action, int> &v : fallback_keys ) {
            if( v.second == raw_input_char ) {
                action.clear();
            }
        }
        kb_menu.filtered_registered_actions =
            filter_strings_by_phrase( org_registered_actions, kb_menu.get_filter() );

        const kb_loop_step step = handle_kb_menu_nav_or_mode(
            kb_menu, ctxt, org_registered_actions, action, raw_input_char, permit_execute_action );
        if( step == kb_loop_step::quit_loop ) {
            break;
        }
        if( step == kb_loop_step::handled ) {
            continue;
        }

        size_t action_index = SIZE_MAX;
        if( action == "SELECT" && kb_menu.highlight_row_index != -1 ) {
            action_index = kb_menu.highlight_row_index;
        } else {
            const size_t hotkey_index = kb_menu.hotkeys.find_first_of( raw_input_char );
            if( hotkey_index == std::string::npos ) {
                continue;
            }
            action_index = hotkey_index + kb_menu.scroll_offset;
        }
        if( action_index >= kb_menu.filtered_registered_actions.size() ) {
            continue;
        }
        const std::string &action_id = kb_menu.filtered_registered_actions[action_index];
        bool is_local = false;
        const action_attributes &actions = inp_mngr.get_action_attributes( action_id, category, &is_local );
        const bool is_empty = actions.input_events.empty();
        const std::string name = get_action_name( action_id );

        if( kb_menu.status == kb_menu_status::remove && ( is_local || !is_empty ) ) {
            changed = action_remove( name, action_id, is_local, is_empty );
        } else if( kb_menu.status == kb_menu_status::reset ) {
            changed = action_reset( action_id );
        } else if( kb_menu.status == kb_menu_status::add_global && is_local ) {
            popup( _( "There are already local keybindings defined for this action, please remove them first." ) );
        } else if( kb_menu.status == kb_menu_status::add || kb_menu.status == kb_menu_status::add_global ) {
            changed = action_add( name, action_id, is_local, kb_menu.status );
        } else if( kb_menu.status == kb_menu_status::execute && permit_execute_action ) {
            action_to_execute = look_up_action( action_id );
            break;
        }
        kb_menu.status = kb_menu_status::show;
    }

    if( changed && query_yn( _( "Save changes?" ) ) ) {
        try {
            inp_mngr.save();
        } catch( std::exception &err ) {
            popup( _( "saving keybindings failed: %s" ), err.what() );
        }
    } else if( changed ) {
        inp_mngr.action_contexts.swap( old_action_contexts );
    }
    return action_to_execute;
}
