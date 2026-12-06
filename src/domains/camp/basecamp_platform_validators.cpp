#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/string_formatter.h"

using namespace ccb::internal::camp_split;

namespace
{

bool validate_positive_resource_changes(
    const std::vector<basecamp_platform_resource_change> &changes,
    const std::string_view label, std::string &error )
{
    for( std::size_t index = 0; index < changes.size(); ++index ) {
        const basecamp_platform_resource_change &change = changes[index];
        if( change.resource_id.is_null() || !change.resource_id.is_valid() ) {
            error = std::string( label ) + " contains an invalid resource id";
            return false;
        }
        if( change.delta <= 0 ||
            change.delta > maximum_platform_resource_work_amount ) {
            error = std::string( label ) + " amounts must be positive and bounded";
            return false;
        }
        for( std::size_t prior = 0; prior < index; ++prior ) {
            if( changes[prior].resource_id == change.resource_id ) {
                error = std::string( label ) + " contains a duplicate resource key";
                return false;
            }
        }
    }
    return true;
}


bool resource_work_has_effect( const basecamp_platform_resource_work &work )
{
    return !work.resource_inputs.empty() || !work.resource_outputs.empty() ||
           work.food_input_kcal.has_value() || work.food_output_kcal.has_value();
}


const std::array<basecamp_platform_task_kind_executor, 4> &platform_task_executors()
{
    static const std::array<basecamp_platform_task_kind_executor, 4> executors = {{
            {
                basecamp_platform_worker_reservation_kind,
                "empty",
                true,
                true,
                true,
                true,
                true,
                validate_empty_platform_task_parameters,
                dispatch_worker_reservation_task
            },
            {
                basecamp_platform_resource_work_kind,
                "resource_work_v1",
                true,
                true,
                true,
                true,
                true,
                validate_resource_work_parameters,
                dispatch_resource_work_task
            },
            {
                basecamp_platform_recipe_work_kind,
                "recipe_work_v1",
                true,
                true,
                true,
                true,
                true,
                validate_recipe_work_parameters,
                dispatch_recipe_work_task
            },
            {
                basecamp_platform_upgrade_work_kind,
                "upgrade_work_v1",
                true,
                true,
                true,
                true,
                true,
                validate_upgrade_work_parameters,
                dispatch_upgrade_work_task
            }
        }
    };
    return executors;
}

std::string_view platform_task_operation_name( const basecamp_platform_task_operation operation )
{
    switch( operation ) {
        case basecamp_platform_task_operation::preflight:
            return "preflight";
        case basecamp_platform_task_operation::resolve:
            return "resolve";
        case basecamp_platform_task_operation::start:
            return "start";
        case basecamp_platform_task_operation::cancel:
            return "cancel";
        case basecamp_platform_task_operation::complete:
            return "complete";
    }
    return "unknown";
}

bool platform_task_operation_supported( const basecamp_platform_task_kind_executor &executor,
                                        const basecamp_platform_task_operation operation )
{
    switch( operation ) {
        case basecamp_platform_task_operation::preflight:
            return executor.supports_preflight;
        case basecamp_platform_task_operation::resolve:
            return executor.supports_resolve;
        case basecamp_platform_task_operation::start:
            return executor.supports_start;
        case basecamp_platform_task_operation::cancel:
            return executor.supports_cancel;
        case basecamp_platform_task_operation::complete:
            return executor.supports_complete;
    }
    return false;
}


} // namespace

bool basecamp_upgrade_orientation_flags( const recipe_id &recipe,
        const point_rel_omt &direction,
        bool &mirror_horizontal, bool &mirror_vertical, int &rotation,
        const std::string_view base_error_message, const std::string &actor )
{
    mirror_horizontal = recipe->has_flag( "MAP_MIRROR_HORIZONTAL" );
    mirror_vertical = recipe->has_flag( "MAP_MIRROR_VERTICAL" );
    rotation = 0;
    std::string direction_string;

    const auto check_rotation = [&]( const std::string & flag, const int rotation_value ) {
        if( !recipe->has_flag( flag ) ) {
            return true;
        }
        if( rotation != 0 ) {
            debugmsg( "%s, the blueprint specifies multiple concurrent rotations, which is not supported",
                      string_format( base_error_message, actor, recipe->get_blueprint().str() ) );
            return false;
        }
        rotation = rotation_value;
        return true;
    };

    if( !check_rotation( "MAP_ROTATE_90", 1 ) ||
        !check_rotation( "MAP_ROTATE_180", 2 ) ||
        !check_rotation( "MAP_ROTATE_270", 3 ) ) {
        return false;
    }

    if( direction == point_rel_omt::north_west ) {
        direction_string = "NW";
    } else if( direction == point_rel_omt::north ) {
        direction_string = "N";
    } else if( direction == point_rel_omt::north_east ) {
        direction_string = "NE";
    } else if( direction == point_rel_omt::west ) {
        direction_string = "W";
    } else if( direction == point_rel_omt::zero ) {
        direction_string.clear();
    } else if( direction == point_rel_omt::east ) {
        direction_string = "E";
    } else if( direction == point_rel_omt::south_west ) {
        direction_string = "SW";
    } else if( direction == point_rel_omt::south ) {
        direction_string = "S";
    } else if( direction == point_rel_omt::south_east ) {
        direction_string = "SE";
    } else {
        debugmsg( "%s, the blueprint direction is not a supported camp direction",
                  string_format( base_error_message, actor, recipe->get_blueprint().str() ) );
        return false;
    }

    const auto check_mirror = [&]( const std::string & flag, bool & target,
    const char *axis ) {
        if( !recipe->has_flag( flag ) ) {
            return true;
        }
        if( target ) {
            debugmsg( "%s, the blueprint specifies multiple concurrent %s mirroring, which is not supported",
                      string_format( base_error_message, actor, recipe->get_blueprint().str() ), axis );
            return false;
        }
        target = true;
        return true;
    };
    if( !check_mirror( "MAP_MIRROR_HORIZONTAL_IF_" + direction_string,
                       mirror_horizontal, "horizontal" ) ||
        !check_mirror( "MAP_MIRROR_VERTICAL_IF_" + direction_string,
                       mirror_vertical, "vertical" ) ) {
        return false;
    }
    return check_rotation( "MAP_ROTATE_90_IF_" + direction_string, 1 ) &&
           check_rotation( "MAP_ROTATE_180_IF_" + direction_string, 2 ) &&
           check_rotation( "MAP_ROTATE_270_IF_" + direction_string, 3 );
}

bool validate_basecamp_platform_resource_work(
    const basecamp_platform_resource_work &work, std::string &error )
{
    if( !validate_positive_resource_changes(
            work.resource_inputs, "resource_work resource_inputs", error ) ||
        !validate_positive_resource_changes(
            work.resource_outputs, "resource_work resource_outputs", error ) ) {
        return false;
    }
    const auto validate_food = [&error]( const std::optional<std::int64_t> &value,
    const char *label ) {
        if( value && ( *value <= 0 || *value > maximum_platform_resource_work_amount ) ) {
            error = std::string( "resource_work " ) + label +
                    " must be positive and bounded";
            return false;
        }
        return true;
    };
    if( !validate_food( work.food_input_kcal, "food_input_kcal" ) ||
        !validate_food( work.food_output_kcal, "food_output_kcal" ) ) {
        return false;
    }
    if( work.duration_turns <= 0 ||
        work.duration_turns > maximum_platform_resource_work_duration ) {
        error = "resource_work duration must be positive and bounded";
        return false;
    }
    if( !resource_work_has_effect( work ) ) {
        error = "resource_work must have a non-zero resource or food effect";
        return false;
    }
    error.clear();
    return true;
}

bool validate_basecamp_platform_recipe_work(
    const basecamp_platform_recipe_work &work, std::string &error )
{
    if( work.recipe_id.empty() || !::recipe_id( work.recipe_id ).is_valid() ) {
        error = "recipe_work requires a valid concrete recipe id";
        return false;
    }
    if( work.batch <= 0 || work.batch > maximum_platform_recipe_batch ) {
        error = "recipe_work batch is outside its bound";
        return false;
    }
    if( work.duration_turns <= 0 ||
        work.duration_turns > maximum_platform_recipe_duration ) {
        error = "recipe_work duration must be positive and bounded";
        return false;
    }
    if( work.source_holders.empty() ||
        work.source_holders.size() > maximum_platform_recipe_holders ) {
        error = "recipe_work requires 1..16 explicit source holders";
        return false;
    }
    for( std::size_t index = 0; index < work.source_holders.size(); ++index ) {
        const basecamp_platform_recipe_holder &holder = work.source_holders[index];
        if( !validate_recipe_holder( holder, "recipe_work source holder", error ) ) {
            return false;
        }
        for( std::size_t prior = 0; prior < index; ++prior ) {
            if( recipe_holders_equal( holder, work.source_holders[prior] ) ) {
                error = "recipe_work source holders cannot repeat";
                return false;
            }
        }
    }
    if( !validate_recipe_holder( work.destination_holder,
                                 "recipe_work destination holder", error ) ||
        work.destination_holder.slot != "inventory" ) {
        error = "recipe_work destination must be an explicit Character inventory holder";
        return false;
    }
    const ::recipe_id recipe_ident( work.recipe_id );
    const recipe &making = recipe_ident.obj();
    if( making.result().is_null() || making.is_blueprint() || making.is_nested() ||
        making.is_practice() || making.obsolete || making.is_blacklisted() ) {
        error = "recipe_work only accepts a concrete non-obsolete recipe";
        return false;
    }
    if( making.has_steps() ) {
        error = "recipe_work step recipes are not yet safely expressible as one escrow transaction";
        return false;
    }
    error.clear();
    return true;
}

bool validate_basecamp_platform_upgrade_work(
    const basecamp_platform_upgrade_work &work, std::string &error )
{
    if( work.upgrade_id.empty() || !::recipe_id( work.upgrade_id ).is_valid() ) {
        error = "upgrade_work requires a valid blueprint recipe id";
        return false;
    }
    const ::recipe_id upgrade_ident( work.upgrade_id );
    const recipe &upgrade = upgrade_ident.obj();
    if( upgrade.result().str() != work.upgrade_id || !upgrade.is_blueprint() ||
        upgrade.is_nested() || upgrade.is_practice() || upgrade.obsolete ||
        upgrade.is_blacklisted() ) {
        error = "upgrade_work requires a concrete non-obsolete blueprint recipe";
        return false;
    }
    if( work.blueprint_id.empty() ||
        work.blueprint_id != upgrade.get_blueprint().str() ||
        !update_mapgen_id( work.blueprint_id ).is_valid() ) {
        error = "upgrade_work blueprint id does not match the authoritative recipe";
        return false;
    }
    if( work.target_position.is_invalid() || work.target_terrain.empty() ||
        !oter_id( work.target_terrain ).is_valid() ) {
        error = "upgrade_work requires an exact target position and terrain";
        return false;
    }
    switch( work.target_kind ) {
        case basecamp_platform_upgrade_target_kind::camp_core:
            if( work.target_core_generation == 0 || work.target_expansion_id != 0 ||
                work.target_expansion_generation != 0 ) {
                error = "upgrade_work camp-core target requires its exact core generation";
                return false;
            }
            break;
        case basecamp_platform_upgrade_target_kind::expansion:
            if( work.target_core_generation != 0 || work.target_expansion_id == 0 ||
                work.target_expansion_generation == 0 ) {
                error = "upgrade_work expansion target requires an exact token identity";
                return false;
            }
            break;
        default:
            error = "upgrade_work target kind is invalid";
            return false;
    }
    if( work.duration_turns <= 0 ||
        work.duration_turns > maximum_platform_upgrade_duration ) {
        error = "upgrade_work duration must be positive and bounded";
        return false;
    }
    const auto requirement_it = upgrade.blueprint_build_reqs().reqs_by_parameters.find(
                                    work.mapgen_args );
    if( requirement_it == upgrade.blueprint_build_reqs().reqs_by_parameters.end() ) {
        error = "upgrade_work mapgen arguments do not select an authoritative blueprint requirement";
        return false;
    }
    if( requirement_it->second.time <= 0 ||
        to_turns<std::int64_t>( time_duration::from_moves( requirement_it->second.time ) ) !=
        work.duration_turns ) {
        error = "upgrade_work duration does not match the authoritative blueprint requirement";
        return false;
    }
    if( work.source_holders.empty() ||
        work.source_holders.size() > maximum_platform_recipe_holders ) {
        error = "upgrade_work requires 1..16 explicit source holders";
        return false;
    }
    for( std::size_t index = 0; index < work.source_holders.size(); ++index ) {
        if( !validate_recipe_holder( work.source_holders[index],
                                     "upgrade_work source holder", error ) ) {
            return false;
        }
        for( std::size_t prior = 0; prior < index; ++prior ) {
            if( recipe_holders_equal( work.source_holders[index],
                                      work.source_holders[prior] ) ) {
                error = "upgrade_work source holders cannot repeat";
                return false;
            }
        }
    }
    if( !validate_recipe_holder( work.destination_holder,
                                 "upgrade_work destination holder", error ) ||
        work.destination_holder.slot != "inventory" ) {
        error = "upgrade_work destination must be an explicit Character inventory holder";
        return false;
    }
    if( work.mapgen_args.map.size() > 64 ) {
        error = "upgrade_work mapgen arguments exceed their bound";
        return false;
    }
    for( const auto &[key, value] : work.mapgen_args.map ) {
        if( key.empty() || key.size() > 64 || key.find( '\0' ) != std::string::npos ||
            !value.is_valid() ) {
            error = "upgrade_work mapgen arguments contain an invalid key or value";
            return false;
        }
    }
    error.clear();
    return true;
}

const basecamp_platform_task_kind_executor *find_basecamp_platform_task_executor(
    const std::string_view kind ) noexcept
{
    for( const basecamp_platform_task_kind_executor &executor : platform_task_executors() ) {
        if( executor.kind == kind ) {
            return &executor;
        }
    }
    return nullptr;
}

bool validate_basecamp_platform_task_kind(
    const std::string_view kind, const std::string_view parameters,
    const basecamp_platform_task_operation operation, std::string &error )
{
    const basecamp_platform_task_kind_executor *executor =
        find_basecamp_platform_task_executor( kind );
    if( executor == nullptr ) {
        error = "unsupported Platform camp task kind '" + std::string( kind ) + "'";
        return false;
    }
    if( executor->validate_parameters == nullptr ||
        !executor->validate_parameters( parameters, error ) ) {
        return false;
    }
    if( !platform_task_operation_supported( *executor, operation ) ) {
        error = "Platform camp task kind '" + std::string( kind ) +
                "' does not support " +
                std::string( platform_task_operation_name( operation ) ) + "";
        return false;
    }
    if( executor->dispatch == nullptr ) {
        error = "Platform camp task kind '" + std::string( kind ) +
                "' has no executor dispatch";
        return false;
    }
    error.clear();
    return true;
}

bool dispatch_basecamp_platform_task(
    const std::string_view kind, const basecamp_platform_task_operation operation,
    basecamp_platform_task_execution_context &context, std::string &error )
{
    const basecamp_platform_task_kind_executor *executor =
        find_basecamp_platform_task_executor( kind );
    if( executor == nullptr ) {
        error = "unsupported Platform camp task kind '" + std::string( kind ) + "'";
        return false;
    }
    if( !platform_task_operation_supported( *executor, operation ) ) {
        error = "Platform camp task kind '" + std::string( kind ) +
                "' does not support " +
                std::string( platform_task_operation_name( operation ) );
        return false;
    }
    if( executor->dispatch == nullptr ) {
        error = "Platform camp task kind '" + std::string( kind ) +
                "' has no executor dispatch";
        return false;
    }
    return executor->dispatch( operation, context, error );
}

void reserve_platform_task_id( const std::uint64_t id )
{
    reserve_platform_task_id_impl( id );
}

void reserve_platform_expansion_id( const std::uint64_t id )
{
    reserve_platform_expansion_id_impl( id );
}

std::string basecamp_platform_task_state_name( const basecamp_platform_task_state state )
{
    switch( state ) {
        case basecamp_platform_task_state::pending:
            return "pending";
        case basecamp_platform_task_state::running:
            return "running";
        case basecamp_platform_task_state::refund_pending:
            return "refund_pending";
        case basecamp_platform_task_state::completed_unclaimed:
            return "completed_unclaimed";
        case basecamp_platform_task_state::completed:
            return "completed";
        case basecamp_platform_task_state::cancelled:
            return "cancelled";
    }
    return "invalid";
}

std::optional<basecamp_platform_task_state>
basecamp_platform_task_state_from_name( const std::string_view name )
{
    if( name == "pending" ) {
        return basecamp_platform_task_state::pending;
    }
    if( name == "running" ) {
        return basecamp_platform_task_state::running;
    }
    if( name == "refund_pending" ) {
        return basecamp_platform_task_state::refund_pending;
    }
    if( name == "completed_unclaimed" ) {
        return basecamp_platform_task_state::completed_unclaimed;
    }
    if( name == "completed" ) {
        return basecamp_platform_task_state::completed;
    }
    if( name == "cancelled" ) {
        return basecamp_platform_task_state::cancelled;
    }
    return std::nullopt;
}

