#pragma once
#ifndef CATA_SRC_SESSION_LIVE_PLAY_ADAPTERS_H
#define CATA_SRC_SESSION_LIVE_PLAY_ADAPTERS_H

#include <functional>
#include <optional>

#include "protocol/command.h"
#include "protocol/play_commands.h"
#include "session/command_router.h"
#include "sim/control/prompt_queue.h"

namespace ccb::sim
{
class CommandDispatcher;
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::session
{

using choice_resolver_fn =
    std::function<std::optional<protocol::ChoiceAnswer>( const protocol::ChoiceSpec & )>;

dispatch_result dispatch_live_play( const protocol::play_command_envelope &cmd,
                                    sim::prompt_queue &prompts,
                                    choice_resolver_fn choice_resolver = {} );

dispatch_result dispatch_live_play( const protocol::play_command_envelope &cmd,
                                    sim::prompt_queue &prompts,
                                    sim::WorldRuntime &runtime,
                                    sim::CommandDispatcher &commands,
                                    choice_resolver_fn choice_resolver = {} );

} // namespace ccb::session

#endif // CATA_SRC_SESSION_LIVE_PLAY_ADAPTERS_H
