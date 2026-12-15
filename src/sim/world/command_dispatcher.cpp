#include "sim/world/command_dispatcher.h"

#include <cstddef>
#include <optional>
#include <string>
#include <utility>

#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace ccb::sim
{

void CommandDispatcher::set_authority_validator( AuthorityValidator validator )
{
    authority_validator_ = std::move( validator );
}

protocol::CommandResult CommandDispatcher::dispatch( WorldRuntime &runtime,
        WorldMutationLog &log,
        const protocol::WorldCommand &cmd ) const
{
    if( !cmd.actor.is_valid() ) {
        return protocol::CommandResult::rejected( "invalid_actor",
                                                  "Command actor is invalid" );
    }
    if( authority_validator_ ) {
        const core::status auth = authority_validator_( runtime, cmd );
        if( !auth.ok() ) {
            return protocol::CommandResult::rejected(
                "unauthorized", auth.message.empty() ? "Command rejected by authority" : auth.message );
        }
    }
    const std::size_t idx = cmd.payload.index();
    if( idx >= handlers_.size() || !handlers_[idx] ) {
        return protocol::CommandResult::rejected(
            "unsupported_command",
            std::string( "No handler registered for command: " ) + cmd.kind_name() );
    }
    const ScopedNonBlockingChoices force_non_blocking( runtime );
    ChoiceSession choice_session( cmd.choices );
    const ScopedChoiceSession bind_choices( runtime, &choice_session );
    protocol::CommandResult res = handlers_[idx]( runtime, log, cmd );
    if( std::optional<protocol::ChoiceSpec> pending = choice_session.take_pending_choice() ) {
        return protocol::CommandResult::need_choice( std::move( *pending ) );
    }
    return res;
}

protocol::CommandResult CommandDispatcher::dispatch_json( WorldRuntime &runtime,
        WorldMutationLog &log,
        const std::string &json ) const
{
    std::string err;
    const std::optional<protocol::WorldCommand> parsed =
        protocol::world_command_from_json( json, &err );
    if( !parsed ) {
        return protocol::CommandResult::rejected( "invalid_json", std::move( err ) );
    }
    return dispatch( runtime, log, *parsed );
}

} // namespace ccb::sim
