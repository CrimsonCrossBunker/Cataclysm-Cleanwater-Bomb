#include "sim/crafting/craft_ops.h"

#include <utility>
#include <variant>

namespace ccb::sim::crafting
{

craft_op_result execute_craft_command( const protocol::play_command_envelope &cmd,
                                       craft_world_iface &world )
{
    if( !cmd.actor.is_valid() ) {
        return craft_op_result{
            core::status::failure( core::status_code::invalid_argument,
            "Craft command requires a valid actor_handle" ),
            {},
            std::nullopt
        };
    }

    const auto *craft = std::get_if<protocol::craft_recipe_cmd>( &cmd.payload );
    if( craft == nullptr ) {
        return craft_op_result{
            core::status::failure( core::status_code::unsupported,
            "Unsupported command payload for craft_ops" ),
            {},
            std::nullopt
        };
    }

    if( craft->recipe_id.empty() ) {
        return craft_op_result{
            core::status::failure( core::status_code::invalid_argument,
            "craft_recipe_cmd requires a non-empty recipe_id" ),
            {},
            std::nullopt
        };
    }

    if( craft->batch <= 0 ) {
        return craft_op_result{
            core::status::failure( core::status_code::invalid_argument,
            "craft_recipe_cmd batch must be positive" ),
            {},
            std::nullopt
        };
    }

    std::string error;
    if( !world.start_or_run_craft( cmd.actor, craft->recipe_id, craft->batch, error ) ) {
        return craft_op_result{
            core::status::failure( core::status_code::precondition_failed,
            error.empty() ? std::string( "Failed to craft recipe" ) : std::move( error ) ),
            {},
            std::nullopt
        };
    }

    protocol::crafting_view_model view_model;
    view_model.owner = cmd.actor;
    view_model.recipes = world.list_recipes( cmd.actor );

    return craft_op_result{
        core::status::success(),
        {},
        std::move( view_model )
    };
}

} // namespace ccb::sim::crafting
