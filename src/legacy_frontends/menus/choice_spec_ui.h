#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_CHOICE_SPEC_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_CHOICE_SPEC_UI_H

#include <optional>
#include <type_traits>
#include <utility>
#include <vector>

#include "protocol/command.h"
#include "sim/world/choice_session.h"

namespace ccb::sim
{
class CommandDispatcher;
class WorldMutationLog;
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::legacy_frontends::menus
{

/**
 * Render a pure L0 ChoiceSpec using the legacy interactive UI and return the
 * player's ChoiceAnswer. Called strictly from L3 legacy_frontends code so SIM
 * rules remain 100% non-blocking and UI-free.
 */
protocol::ChoiceAnswer present_choice_spec( const protocol::ChoiceSpec &spec );

/**
 * Execute a WorldCommand interactively from the legacy frontend: dispatches via
 * CommandDispatcher and, whenever CommandStatus::need_choice is returned, renders
 * the ChoiceSpec locally, appends the ChoiceAnswer, and re-dispatches.
 */
protocol::CommandResult dispatch_interactive_command(
    sim::WorldRuntime &runtime,
    sim::WorldMutationLog &log,
    protocol::WorldCommand cmd );

/**
 * Run a non-blocking SIM action interactively from L3 legacy_frontends: binds a
 * pure-L1 ChoiceSession, and whenever SIM emits a pending ChoiceSpec without
 * mutating state, renders it via present_choice_spec, appends the ChoiceAnswer,
 * and re-invokes the SIM action.
 */
template<typename Fn>
auto run_with_interactive_choices( sim::WorldRuntime &rt, Fn &&fn ) -> decltype( fn() )
{
    std::vector<protocol::ChoiceAnswer> answers;
    for( int step = 0; step < 32; ++step ) {
        sim::ChoiceSession session( answers );
        const sim::ScopedChoiceSession bind( rt, &session );
        if constexpr( std::is_void_v<decltype( fn() )> ) {
            fn();
            if( !session.has_pending_choice() ) {
                return;
            }
        } else {
            auto result = fn();
            if( !session.has_pending_choice() ) {
                return result;
            }
        }
        std::optional<protocol::ChoiceSpec> spec = session.take_pending_choice();
        if( !spec ) {
            break;
        }
        answers.push_back( present_choice_spec( *spec ) );
    }
    if constexpr( !std::is_void_v<decltype( fn() )> ) {
        sim::ChoiceSession session( answers );
        const sim::ScopedChoiceSession bind( rt, &session );
        return fn();
    }
}

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_CHOICE_SPEC_UI_H
