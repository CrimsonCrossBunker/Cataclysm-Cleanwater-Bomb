#include "legacy_frontends/menus/choice_spec_ui.h"
#include "legacy_frontends/menus/choice_spec_ui_internal.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/coordinates.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_firearm_ops.h"
#include "game.h"
#include "domains/items/gun_mode.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/ranged_target_ui.h"
#include "legacy_frontends/menus/surroundings_menu.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "legacy_frontends/ui_prompt_hook.h"
#include "session/multiplayer/mp_gamestate.h"
#include "domains/map/map.h"
#include "activities/player_activity.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"

namespace ccb::legacy_frontends::menus
{
namespace
{

std::optional<protocol::world_coord> parse_world_coord( const std::string &s )
{
    int x = 0;
    int y = 0;
    int z = 0;
    char c1 = 0;
    char c2 = 0;
    std::istringstream iss( s );
    if( ( iss >> x >> c1 >> y >> c2 >> z ) && c1 == ',' && c2 == ',' ) {
        return protocol::world_coord{ x, y, z };
    }
    return std::nullopt;
}

protocol::ChoiceAnswer present_target_coord_spec( const protocol::ChoiceSpec &spec,
        const std::string &prompt )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    map &here = get_map();

    if( spec.prompt_key == "relative_dir" ) {
        const bool allow_vertical = spec.choice_id == "game::peek_dir";
        const std::optional<tripoint_rel_ms> dir =
            menus::prompt_push_direction( prompt, allow_vertical );
        if( !dir ) {
            ans.cancelled = true;
            return ans;
        }
        ans.confirmed = true;
        ans.target_coord = protocol::world_coord{ dir->x(), dir->y(), dir->z() };
        return ans;
    }

    if( spec.choice_id == "npctalk::query_omt" ) {
        return choice_ui_detail::present_overmap_coord_spec( spec, prompt );
    }

    if( spec.choice_id.rfind( "ranged::", 0 ) == 0 && g != nullptr ) {
        return choice_ui_detail::present_ranged_target_spec( spec, prompt );
    }

    if( choice_ui_detail::is_free_tile_look_around_choice( spec.choice_id ) ) {
        return choice_ui_detail::present_look_around_spec( spec, prompt );
    }

    if( spec.prompt_key == "climb_landing" && !spec.options.empty() ) {
        std::vector<tripoint_bub_ms> pts;
        for( const protocol::ChoiceOption &opt : spec.options ) {
            if( const std::optional<protocol::world_coord> c = parse_world_coord( opt.id ) ) {
                const tripoint_abs_ms abs_c( c->x, c->y, c->z );
                if( here.inbounds( abs_c ) ) {
                    pts.push_back( here.get_bub( abs_c ) );
                }
            }
        }
        tripoint_bub_ms origin = g != nullptr ? g->sim_world().u.pos_bub( here ) : tripoint_bub_ms::zero;
        if( spec.suggested_target ) {
            const tripoint_abs_ms abs_o( spec.suggested_target->x, spec.suggested_target->y,
                                         spec.suggested_target->z );
            if( here.inbounds( abs_o ) ) {
                origin = here.get_bub( abs_o );
            }
        }
        const std::optional<tripoint_bub_ms> picked = menus::select_point_menu( origin, pts, true );
        if( !picked ) {
            ans.cancelled = true;
            return ans;
        }
        const tripoint_abs_ms abs_p = here.get_abs( *picked );
        ans.confirmed = true;
        ans.target_coord = protocol::world_coord{ abs_p.x(), abs_p.y(), abs_p.z() };
        return ans;
    }

    if( !spec.options.empty() ) {
        std::set<tripoint_abs_ms> allowed;
        for( const protocol::ChoiceOption &opt : spec.options ) {
            if( opt.enabled ) {
                if( const std::optional<protocol::world_coord> c = parse_world_coord( opt.id ) ) {
                    allowed.emplace( c->x, c->y, c->z );
                }
            }
        }
        if( !allowed.empty() ) {
            const std::optional<tripoint_bub_ms> picked = ::choose_adjacent_highlight(
                        here, prompt, _( "No valid adjacent target." ),
            [&here, &allowed]( const tripoint_bub_ms & p ) {
                return allowed.count( here.get_abs( p ) ) > 0;
            }, false, false );
            if( !picked ) {
                ans.cancelled = true;
                return ans;
            }
            const tripoint_abs_ms abs_p = here.get_abs( *picked );
            ans.confirmed = true;
            ans.target_coord = protocol::world_coord{ abs_p.x(), abs_p.y(), abs_p.z() };
            return ans;
        }
    }

    const std::optional<tripoint_bub_ms> chosen = choose_adjacent( prompt );
    if( !chosen ) {
        ans.cancelled = true;
        return ans;
    }
    const tripoint_abs_ms abs_p = here.get_abs( *chosen );
    ans.confirmed = true;
    ans.target_coord = protocol::world_coord{ abs_p.x(), abs_p.y(), abs_p.z() };
    return ans;
}

void configure_choice_menu( uilist &menu, const protocol::ChoiceSpec &spec )
{
    menu.allow_cancel = spec.allow_cancel;
    menu.desc_enabled = std::any_of( spec.options.begin(), spec.options.end(),
    []( const protocol::ChoiceOption & option ) {
        return !option.description.empty();
    } );
    menu.hilight_disabled = menu.desc_enabled;
    const bool has_valid_default = spec.default_int.has_value() &&
                                   *spec.default_int >= 0 &&
                                   static_cast<std::size_t>( *spec.default_int ) < spec.options.size() &&
                                   spec.options[*spec.default_int].enabled;
    if( has_valid_default ) {
        menu.selected = *spec.default_int;
    } else {
        const auto first_enabled = std::find_if( spec.options.begin(), spec.options.end(),
        []( const protocol::ChoiceOption & option ) {
            return option.enabled;
        } );
        menu.selected = first_enabled == spec.options.end()
                        ? 0
                        : static_cast<int>( std::distance( spec.options.begin(), first_enabled ) );
    }
}

std::vector<tripoint_bub_ms> collect_choice_option_locations(
    const protocol::ChoiceSpec &spec, const std::size_t trailing_fallback_entries )
{
    if( g == nullptr || g->runtime().active_map_context() == nullptr ) {
        return {};
    }
    const bool has_location = std::any_of( spec.options.begin(), spec.options.end(),
    []( const protocol::ChoiceOption & option ) {
        return option.location.has_value();
    } );
    if( !has_location ) {
        return {};
    }
    map &here = get_map();
    const tripoint_bub_ms fallback = g->sim_world().u.pos_bub( here );
    std::vector<tripoint_bub_ms> locations;
    locations.reserve( spec.options.size() + trailing_fallback_entries );
    for( const protocol::ChoiceOption &opt : spec.options ) {
        if( opt.location ) {
            const tripoint_abs_ms abs_p( opt.location->x, opt.location->y, opt.location->z );
            locations.push_back( here.inbounds( abs_p ) ? here.get_bub( abs_p ) : fallback );
        } else {
            locations.push_back( fallback );
        }
    }
    locations.insert( locations.end(), trailing_fallback_entries, fallback );
    return locations;
}

protocol::ChoiceAnswer present_select_one( const protocol::ChoiceSpec &spec,
        const std::string &prompt )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    if( std::optional<protocol::ChoiceAnswer> rich =
            choice_ui_detail::try_present_rich_select_one( spec, prompt ) ) {
        return *rich;
    }
    const std::vector<tripoint_bub_ms> locations = collect_choice_option_locations( spec, 0 );
    std::optional<pointmenu_cb> point_cb;
    uilist menu;
    menu.text = prompt;
    configure_choice_menu( menu, spec );
    if( !locations.empty() ) {
        point_cb.emplace( locations );
        menu.callback = &*point_cb;
    }
    for( std::size_t i = 0; i < spec.options.size(); ++i ) {
        const protocol::ChoiceOption &opt = spec.options[i];
        menu.addentry_desc( static_cast<int>( i ), opt.enabled, MENU_AUTOASSIGN, opt.label,
                            opt.description );
    }
    if( !spec.options.empty() ) {
        menu.set_selected( menu.selected );
    }
    menu.query();
    if( menu.ret < 0 || static_cast<std::size_t>( menu.ret ) >= spec.options.size() ) {
        ans.cancelled = true;
        return ans;
    }
    ans.confirmed = true;
    ans.selected_index = menu.ret;
    ans.selected_id = spec.options[menu.ret].id;
    return ans;
}

protocol::ChoiceAnswer present_select_many( const protocol::ChoiceSpec &spec,
        const std::string &prompt )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    const bool has_enabled = std::any_of( spec.options.begin(), spec.options.end(),
    []( const protocol::ChoiceOption & option ) {
        return option.enabled;
    } );
    const std::vector<tripoint_bub_ms> locations =
        collect_choice_option_locations( spec, has_enabled ? 2 : 1 );
    std::optional<pointmenu_cb> point_cb;
    if( !locations.empty() ) {
        point_cb.emplace( locations );
    }
    std::vector<int> picked;
    int last_idx = 0;
    bool has_last_idx = false;
    while( true ) {
        uilist menu;
        menu.text = prompt;
        configure_choice_menu( menu, spec );
        if( point_cb ) {
            menu.callback = &*point_cb;
        }
        if( has_last_idx ) {
            menu.selected = last_idx;
        }
        for( std::size_t i = 0; i < spec.options.size(); ++i ) {
            const protocol::ChoiceOption &opt = spec.options[i];
            const bool is_picked =
                std::find( picked.begin(), picked.end(), static_cast<int>( i ) ) != picked.end();
            menu.addentry_desc( static_cast<int>( i ), opt.enabled, MENU_AUTOASSIGN,
                                ( is_picked ? "* " : "" ) + opt.label, opt.description );
        }
        const int toggle_all_ret = static_cast<int>( spec.options.size() );
        const int done_ret = toggle_all_ret + ( has_enabled ? 1 : 0 );
        if( has_enabled ) {
            const bool all_picked =
                choice_ui_detail::are_all_enabled_options_selected( spec, picked );
            menu.addentry( toggle_all_ret, true, 't',
                           all_picked ? _( "Deselect all" ) : _( "Select all" ) );
        }
        menu.addentry( done_ret, true, 'f', _( "Finish selection" ) );
        menu.query();
        if( menu.ret < 0 ) {
            ans.cancelled = true;
            return ans;
        }
        if( menu.ret == done_ret ) {
            break;
        }
        has_last_idx = true;
        last_idx = menu.ret;
        if( has_enabled && menu.ret == toggle_all_ret ) {
            choice_ui_detail::toggle_all_enabled_options( spec, picked );
            continue;
        }
        auto it = std::find( picked.begin(), picked.end(), menu.ret );
        if( it != picked.end() ) {
            picked.erase( it );
        } else {
            picked.push_back( menu.ret );
        }
    }
    ans.confirmed = true;
    ans.selected_indices = std::move( picked );
    return ans;
}

protocol::ChoiceAnswer present_text_input_spec( const protocol::ChoiceSpec &spec,
        const std::string &prompt )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    const choice_ui_detail::text_input_popup_layout layout =
        choice_ui_detail::build_text_input_popup_layout( spec, prompt, TERMX );
    string_input_popup_imgui pop( layout.width, spec.default_text, layout.title );
    if( !layout.description.empty() ) {
        pop.set_description(
            layout.description, layout.description_color, layout.description_monofont );
    }
    if( !layout.identifier.empty() ) {
        pop.set_identifier( layout.identifier );
    }
    const std::string entered = pop.query();
    if( pop.cancelled() ) {
        ans.cancelled = true;
        return ans;
    }
    ans.confirmed = true;
    ans.text_value = entered;
    return ans;
}

} // namespace

namespace choice_ui_detail
{

bool are_all_enabled_options_selected( const protocol::ChoiceSpec &spec,
                                       const std::vector<int> &picked )
{
    bool saw_enabled = false;
    for( std::size_t i = 0; i < spec.options.size(); ++i ) {
        if( !spec.options[i].enabled ) {
            continue;
        }
        saw_enabled = true;
        if( std::find( picked.begin(), picked.end(), static_cast<int>( i ) ) == picked.end() ) {
            return false;
        }
    }
    return saw_enabled;
}

void toggle_all_enabled_options( const protocol::ChoiceSpec &spec, std::vector<int> &picked )
{
    if( are_all_enabled_options_selected( spec, picked ) ) {
        picked.clear();
        return;
    }
    picked.clear();
    for( std::size_t i = 0; i < spec.options.size(); ++i ) {
        if( spec.options[i].enabled ) {
            picked.push_back( static_cast<int>( i ) );
        }
    }
}

text_input_popup_layout build_text_input_popup_layout(
    const protocol::ChoiceSpec &spec, const std::string &prompt, const int screen_cols )
{
    text_input_popup_layout layout;
    const bool is_loot_filter = ( spec.choice_id == "clzones::query_loot" );
    const int base_width = is_loot_filter ? 70 : 55;
    layout.width = screen_cols > 0
                   ? std::min( base_width, std::max( 40, screen_cols - 4 ) )
                   : base_width;

    const int max_title_width = std::max( 16, layout.width - 6 );
    const std::size_t nl = prompt.find( '\n' );
    if( nl != std::string::npos ) {
        const std::string first_line = prompt.substr( 0, nl );
        const std::string rest = prompt.substr( nl + 1 );
        const bool first_fits_title = !first_line.empty() &&
                                      first_line.find( "<color" ) == std::string::npos &&
                                      utf8_width( first_line, true ) <= max_title_width;
        if( first_fits_title ) {
            layout.title = first_line;
            layout.description = rest;
        } else {
            layout.description = prompt;
        }
    } else {
        const bool fits_title = prompt.find( "<color" ) == std::string::npos &&
                                utf8_width( prompt, true ) <= max_title_width;
        if( fits_title ) {
            layout.title = prompt;
        } else {
            layout.description = prompt;
            layout.description_color = c_light_red;
        }
    }

    if( is_loot_filter ) {
        layout.description_color = c_white;
        layout.description_monofont = true;
        layout.identifier = "item_filter";
    }
    return layout;
}

} // namespace choice_ui_detail

protocol::ChoiceAnswer present_choice_spec( const protocol::ChoiceSpec &spec )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    const std::string prompt = !spec.prompt_fallback.empty()
                               ? spec.prompt_fallback
                               : spec.prompt_key;

    switch( spec.kind ) {
        case protocol::ChoiceKind::confirm: {
            if( spec.allow_cancel ) {
                const query_ynq_result yn = query_ynq( "%s", prompt );
                ans.confirmed = ( yn == query_ynq_result::yes );
                ans.cancelled = ( yn == query_ynq_result::quit );
                return ans;
            }
            ans.confirmed = query_yn( "%s", prompt );
            ans.cancelled = false;
            return ans;
        }
        case protocol::ChoiceKind::select_one:
            return present_select_one( spec, prompt );
        case protocol::ChoiceKind::select_many:
            return present_select_many( spec, prompt );
        case protocol::ChoiceKind::target_coord: {
            return present_target_coord_spec( spec, prompt );
        }
        case protocol::ChoiceKind::integer_input: {
            const int default_val = spec.default_int.value_or( 0 );
            number_input_popup<int> pop( 55, default_val, prompt );
            const int entered_val = pop.query();
            if( pop.cancelled() ) {
                ans.cancelled = true;
                return ans;
            }
            ans.confirmed = true;
            ans.int_value = entered_val;
            return ans;
        }
        case protocol::ChoiceKind::text_input:
            return present_text_input_spec( spec, prompt );
        case protocol::ChoiceKind::notice: {
            const int flags = spec.default_int.value_or( 0 );
            menus::notify_popup( spec.choice_id.c_str(), prompt, flags, /*headless_add_msg=*/true );
            ans.confirmed = true;
            ans.cancelled = false;
            return ans;
        }
    }
    ans.cancelled = true;
    return ans;
}

bool use_rich_interactive_choices( const sim::WorldRuntime *const rt ) noexcept
{
    return rt != nullptr && !test_mode && !ccb::core::has_active_ui_prompt_hook();
}

void bind_local_interactive_choices() noexcept
{
    if( g != nullptr && !cata_mp::is_server_mode() ) {
        g->runtime().set_interactive_choice_handler(
            present_choice_spec, use_rich_interactive_choices( &g->runtime() ) );
    }
}

protocol::CommandResult dispatch_interactive_command(
    sim::WorldRuntime &runtime,
    sim::WorldMutationLog &log,
    protocol::WorldCommand cmd )
{
    const sim::CommandDispatcher &dispatcher = runtime.commands();
    for( int step = 0; step < 32; ++step ) {
        protocol::CommandResult res = dispatcher.dispatch( runtime, log, cmd );
        if( res.status != protocol::CommandStatus::need_choice || !res.choice ) {
            return res;
        }
        protocol::ChoiceAnswer answer = present_choice_spec( *res.choice );
        if( answer.cancelled && res.choice->allow_cancel ) {
            return protocol::CommandResult::rejected( "cancelled", "Player cancelled choice" );
        }
        cmd.choices.push_back( std::move( answer ) );
    }
    return protocol::CommandResult::rejected( "choice_loop_limit",
            "Exceeded interactive choice step limit" );
}

} // namespace ccb::legacy_frontends::menus

void game::vertical_move( int movez, bool force, bool peeking )
{
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        vertical_move( sim_world().u, movez, force, peeking );
    } );
}
