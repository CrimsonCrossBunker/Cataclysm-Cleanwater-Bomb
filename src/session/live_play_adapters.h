#pragma once
#ifndef CATA_SRC_SESSION_LIVE_PLAY_ADAPTERS_H
#define CATA_SRC_SESSION_LIVE_PLAY_ADAPTERS_H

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

dispatch_result dispatch_live_play( const protocol::play_command_envelope &cmd,
                                    sim::prompt_queue &prompts );

dispatch_result dispatch_live_play( const protocol::play_command_envelope &cmd,
                                    sim::prompt_queue &prompts,
                                    sim::WorldRuntime &runtime,
                                    sim::CommandDispatcher &dispatcher );

} // namespace ccb::session

#endif // CATA_SRC_SESSION_LIVE_PLAY_ADAPTERS_H
