#pragma once
#ifndef CATA_SRC_SIM_WORLD_COMMAND_DISPATCHER_H
#define CATA_SRC_SIM_WORLD_COMMAND_DISPATCHER_H

#include <cstddef>
#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/command.h"
#include "sim/world/world_mutation_log.h"

namespace ccb::sim
{

class WorldRuntime;

/**
 * Authoritative dispatcher for typed WorldCommands into WorldRuntime +
 * WorldMutationLog, supporting authority validation and JSON entry points.
 */
class CommandDispatcher
{
    public:
        using AuthorityValidator = std::function <
                                   core::status( const WorldRuntime &, const protocol::WorldCommand & ) >;
        using ErasedHandler = std::function <
                              protocol::CommandResult( WorldRuntime &, WorldMutationLog &,
                                                       const protocol::WorldCommand & ) >;

        void set_authority_validator( AuthorityValidator validator );

        template<typename CmdT>
        void register_handler(
            std::function < protocol::CommandResult(
                WorldRuntime &, WorldMutationLog &,
                const protocol::WorldCommand &, const CmdT & ) > handler ) {
            static_assert( std::is_constructible_v<protocol::WorldCommandPayload, CmdT>,
                           "CmdT must belong to WorldCommandPayload" );
            const std::size_t idx = protocol::WorldCommandPayload( CmdT{} ).index();
            if( handlers_.size() <= idx ) {
                handlers_.resize( idx + 1 );
            }
            handlers_[idx] = [fn = std::move( handler )]( WorldRuntime & rt,
                                                          WorldMutationLog & log,
            const protocol::WorldCommand & cmd ) -> protocol::CommandResult {
                const auto *typed = std::get_if<CmdT>( &cmd.payload );
                if( typed == nullptr ) {
                    return protocol::CommandResult::rejected(
                        "payload_mismatch", "Command payload index mismatch" );
                }
                return fn( rt, log, cmd, *typed );
            };
        }

        protocol::CommandResult dispatch( WorldRuntime &runtime,
                                          WorldMutationLog &log,
                                          const protocol::WorldCommand &cmd ) const;

        protocol::CommandResult dispatch_json( WorldRuntime &runtime,
                                               WorldMutationLog &log,
                                               const std::string &json ) const;

    private:
        AuthorityValidator authority_validator_;
        std::vector<ErasedHandler> handlers_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_COMMAND_DISPATCHER_H
