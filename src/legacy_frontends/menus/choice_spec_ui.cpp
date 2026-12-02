#include "legacy_frontends/menus/choice_spec_ui.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>

#include "coordinates.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output_ui.h"
#include "map.h"
#include "sim/world/command_dispatcher.h"
#include "sim/world/world_mutation_log.h"
#include "sim/world/world_runtime.h"
#include "translations.h"

namespace ccb::legacy_frontends::menus
{

protocol::ChoiceAnswer present_choice_spec( const protocol::ChoiceSpec &spec )
{
    protocol::ChoiceAnswer ans;
    ans.choice_id = spec.choice_id;
    const std::string prompt = !spec.prompt_fallback.empty()
                               ? spec.prompt_fallback
                               : spec.prompt_key;

    switch( spec.kind ) {
        case protocol::ChoiceKind::confirm: {
            ans.confirmed = query_yn( "%s", prompt );
            ans.cancelled = !ans.confirmed;
            return ans;
        }
        case protocol::ChoiceKind::select_one: {
            uilist menu;
            menu.text = prompt;
            menu.allow_cancel = spec.allow_cancel;
            for( std::size_t i = 0; i < spec.options.size(); ++i ) {
                const protocol::ChoiceOption &opt = spec.options[i];
                menu.addentry( static_cast<int>( i ), opt.enabled, MENU_AUTOASSIGN, opt.label );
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
        case protocol::ChoiceKind::select_many: {
            std::vector<int> picked;
            int last_idx = 0;
            for( int iter = 0; iter < 256; ++iter ) {
                uilist menu;
                menu.text = prompt;
                menu.allow_cancel = spec.allow_cancel;
                menu.selected = last_idx;
                for( std::size_t i = 0; i < spec.options.size(); ++i ) {
                    const protocol::ChoiceOption &opt = spec.options[i];
                    const bool is_picked =
                        std::find( picked.begin(), picked.end(), static_cast<int>( i ) ) != picked.end();
                    menu.addentry( static_cast<int>( i ), opt.enabled, MENU_AUTOASSIGN,
                                   ( is_picked ? "* " : "" ) + opt.label );
                }
                const int done_ret = static_cast<int>( spec.options.size() );
                menu.addentry( done_ret, true, 'f', _( "Finish selection" ) );
                menu.query();
                if( menu.ret < 0 ) {
                    ans.cancelled = true;
                    return ans;
                }
                if( menu.ret == done_ret ) {
                    break;
                }
                last_idx = menu.ret;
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
        case protocol::ChoiceKind::target_coord: {
            const std::optional<tripoint_bub_ms> chosen = choose_adjacent( prompt );
            if( !chosen ) {
                ans.cancelled = true;
                return ans;
            }
            const tripoint_abs_ms abs_p = get_map().get_abs( *chosen );
            ans.confirmed = true;
            ans.target_coord = protocol::world_coord{ abs_p.x(), abs_p.y(), abs_p.z() };
            return ans;
        }
        case protocol::ChoiceKind::integer_input: {
            int val = 0;
            number_input_popup<int> pop( 55, val, prompt );
            pop.query();
            if( pop.cancelled() ) {
                ans.cancelled = true;
                return ans;
            }
            ans.confirmed = true;
            ans.int_value = val;
            return ans;
        }
        case protocol::ChoiceKind::text_input: {
            std::string text;
            string_input_popup pop;
            pop.title( prompt ).text( text ).query();
            if( pop.canceled() ) {
                ans.cancelled = true;
                return ans;
            }
            ans.confirmed = true;
            ans.text_value = pop.text();
            return ans;
        }
    }
    ans.cancelled = true;
    return ans;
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
