#include "legacy_frontends/menus/choice_spec_ui.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/coordinates.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_firearm_ops.h"
#include "game.h"
#include "domains/items/gun_mode.h"
#include "legacy_frontends/menus/input_popup.h"
#include "legacy_frontends/menus/legacy_prompt_helpers.h"
#include "legacy_frontends/menus/ranged_target_ui.h"
#include "legacy_frontends/menus/string_input_popup.h"
#include "legacy_frontends/menus/surroundings_menu.h"
#include "legacy_frontends/menus/uilist.h"
#include "legacy_frontends/output_ui.h"
#include "legacy_frontends/legacy_world_globals.h"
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

    if( spec.choice_id.rfind( "ranged::", 0 ) == 0 && g != nullptr ) {
        avatar &you = g->sim_world().u;
        int range = 60;
        for( const protocol::ChoiceOption &opt : spec.options ) {
            if( opt.id == "range" ) {
                try {
                    range = std::stoi( opt.label );
                } catch( ... ) {
                    range = 60;
                }
            }
        }
        ccb::internal::combat_split::target_ui ui;
        ui.you = &you;
        ui.range = range;
        ui.mode = ccb::internal::combat_split::target_ui::TargetMode::SelectOnly;
        if( spec.choice_id == "ranged::mode_fire" && you.mind().activity &&
            you.mind().activity.actor ) {
            if( auto *aim = dynamic_cast<aim_activity_actor *>( you.mind().activity.actor.get() ) ) {
                item_location weap = aim->get_weapon( you );
                if( weap ) {
                    gun_mode gmode = ccb::domains::items::gun_current_mode( *weap );
                    ui.mode = ccb::internal::combat_split::target_ui::TargetMode::Fire;
                    ui.activity = aim;
                    ui.abort_if_no_targets = aim->abort_if_no_targets;
                    ui.sweeping = aim->sweeping;
                    ui.relevant = &*weap;
                    if( gmode ) {
                        ui.range = ccb::domains::items::gun_range( *( gmode.target ), &you );
                        ui.ammo = ccb::domains::items::ammo_data( *gmode );
                    }
                }
            }
        }
        const target_handler::trajectory traj = ui.run();
        if( traj.empty() ) {
            ans.cancelled = true;
            return ans;
        }
        const tripoint_abs_ms abs_p = here.get_abs( traj.back() );
        ans.confirmed = true;
        ans.target_coord = protocol::world_coord{ abs_p.x(), abs_p.y(), abs_p.z() };
        return ans;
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

} // namespace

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
        case protocol::ChoiceKind::text_input: {
            std::string text = spec.default_text;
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

void game::vertical_move( int movez, bool force, bool peeking )
{
    ccb::legacy_frontends::menus::run_with_interactive_choices( g->runtime(), [&]() {
        vertical_move( sim_world().u, movez, force, peeking );
    } );
}
