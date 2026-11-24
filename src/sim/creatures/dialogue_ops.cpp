#include "sim/creatures/dialogue_ops.h"

#include <utility>
#include <variant>

namespace ccb::sim::creatures
{

dialogue_op_result execute_dialogue_command(
    const protocol::play_command_envelope &cmd,
    dialogue_world_iface &world )
{
    if( !cmd.actor.is_valid() ) {
        return {
            core::status::failure( core::status_code::invalid_argument,
            "Dialogue command requires a valid actor_handle" ),
            std::nullopt
        };
    }

    const auto *select = std::get_if<protocol::dialogue_select_cmd>( &cmd.payload );
    if( select == nullptr ) {
        return {
            core::status::failure( core::status_code::unsupported,
            "Unsupported command payload for dialogue_ops" ),
            std::nullopt
        };
    }

    if( select->session_id == 0 ) {
        return {
            core::status::failure( core::status_code::invalid_argument,
            "dialogue_select_cmd requires a non-zero session_id" ),
            std::nullopt
        };
    }

    if( select->response_index < 0 ) {
        return {
            core::status::failure( core::status_code::invalid_argument,
            "dialogue_select_cmd requires a non-negative response_index" ),
            std::nullopt
        };
    }

    std::string err;
    std::optional<protocol::dialogue_view_model> next_view = world.advance_dialogue(
            cmd.actor, select->session_id, select->response_index, err );
    if( !err.empty() ) {
        return {
            core::status::failure( core::status_code::precondition_failed, std::move( err ) ),
            std::nullopt
        };
    }

    return {
        core::status::success(),
        std::move( next_view )
    };
}

} // namespace ccb::sim::creatures
