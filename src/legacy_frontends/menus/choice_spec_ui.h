#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_MENUS_CHOICE_SPEC_UI_H
#define CATA_SRC_LEGACY_FRONTENDS_MENUS_CHOICE_SPEC_UI_H

#include <optional>
#include <utility>

#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace ccb::sim
{
class CommandDispatcher;
class WorldMutationLog;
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
 * Mount present_choice_spec onto the local single-player WorldRuntime when
 * running in interactive frontend mode (never called by headless/tests/server).
 */
void bind_local_interactive_choices() noexcept;

/**
 * Returns true when interactive legacy L3 UI should present rich native menus
 * (e.g., the ImGui crafting screen) instead of pre-populating ChoiceSpec options.
 */
bool use_rich_interactive_choices( const sim::WorldRuntime *rt ) noexcept;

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
 * Run a SIM action interactively from L3 legacy_frontends: ensures the
 * interactive ChoiceSpec handler is mounted on `rt` and invokes `fn()` ONCE
 * without outer replay loops. Headless tests and CommandDispatcher::dispatch
 * stay 100% non-blocking via ScopedNonBlockingChoices.
 */
template<typename Fn>
auto run_with_interactive_choices( sim::WorldRuntime &rt, Fn &&fn ) -> decltype( fn() )
{
    std::optional<sim::ScopedInteractiveChoiceHandler> bind;
    if( !rt.has_interactive_choice_handler() ) {
        bind.emplace( rt, present_choice_spec, use_rich_interactive_choices( &rt ) );
    }
    return fn();
}

} // namespace ccb::legacy_frontends::menus

#endif // CATA_SRC_LEGACY_FRONTENDS_MENUS_CHOICE_SPEC_UI_H
