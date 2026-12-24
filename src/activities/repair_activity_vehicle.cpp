#include "activities/repair_activity.h"
#include "activities/repair_activity_internal.h"
#include <set>
#include <utility>
#include "domains/character/character_action_guard.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_session_hooks.h"
#include "activities/player_activity.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

namespace
{
std::optional<repair_tool_source> mounted_source( vehicle &target, const tripoint_abs_ms &position,
        const itype_id &type, const std::string &method )
{
    repair_tool_source result;
    result.vehicle_id = target.uid().get_value();
    result.position = position;
    result.tool = type.str();
    result.method = method;
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( part.pos_abs() != position || !part.part().is_available() ) {
            continue;
        }
        result.part = part.part().get_base().uid().get_value();
        result.installed_tool = 0;
        if( repair_activity_detail::supplies( target, part.part(), result ) ) {
            return result;
        }
        for( const item &installed : target.get_tools( part.part() ) ) {
            if( installed.typeId() == type ) {
                result.installed_tool = installed.uid().get_value();
                return result;
            }
        }
    }
    return std::nullopt;
}
} // namespace

bool valid_vehicle_repair( Character &who, map &, vehicle &target,
                           const tripoint_abs_ms &position, const repair_tool_source &source )
{
    return source.vehicle_id == target.uid().get_value() && source.position == position &&
           repair_activity_detail::has_valid_prepared_tool( who, source );
}

bool execute_vehicle_repair( Character &who, const repair_tool_source &source )
{
    if( !source.vehicle_id || !repair_activity_detail::has_valid_prepared_tool( who, source ) ) {
        return false;
    }
    repair_activity_actor actor;
    actor.source = source;
    const character_action_guard lifetime( who );
    who.assign_activity( actor );
    if( lifetime ) {
        who.mind().activity.set_execution( activity_execution::authoritative );
    }
    return true;
}

namespace
{
std::set<std::pair<itype_id, std::string>> repair_tools( const vehicle &target,
                                        const tripoint_abs_ms &position )
{
    std::set<std::pair<itype_id, std::string>> result;
    const auto add = [&]( const itype_id & type ) {
        for( const auto &method : type->use_methods ) {
            if( method.second.get_actor_ptr() && method.second.get_actor_ptr()->is_repair_actor() ) {
                result.emplace( type, method.first );
            }
        }
    };
    for( const vpart_reference &part : target.get_all_parts() ) {
        if( part.pos_abs() != position || !part.part().is_available() ) {
            continue;
        }
        for( const auto &tool : part.part().info().get_pseudo_tools() ) {
            add( tool.first );
        }
        for( const item &tool : target.get_tools( part.part() ) ) {
            add( tool.typeId() );
        }
    }
    return result;
}
} // namespace

bool has_vehicle_repair_tool( const vehicle &target, const tripoint_abs_ms &position )
{
    return !repair_tools( target, position ).empty();
}

std::optional<vehicle_control_selection> query_vehicle_repair( Character &who, map &here,
        vehicle &target, const tripoint_abs_ms &position )
{
    const auto found = repair_tools( target, position );
    const std::vector<std::pair<itype_id, std::string>> options( found.begin(), found.end() );
    if( options.empty() ) {
        return std::nullopt;
    }
    int selected = 0;
    if( options.size() > 1 ) {
        ccb::sim::prompts::PromptMenuConfig cfg;
        cfg.title = _( "Select a repair tool" );
        std::vector<ccb::sim::prompts::PromptMenuOption> menu_opts;
        menu_opts.reserve( options.size() );
        for( size_t i = 0; i < options.size(); ++i ) {
            menu_opts.push_back( {
                static_cast<int>( i ), std::to_string( i ),
                string_format( "%s: %s", options[i].first->nname( 1 ),
                               options[i].first->get_use( options[i].second )->get_name() ),
                true, -1
            } );
        }
        selected = ccb::sim::prompts::choose_gameplay_menu(
                       "repair_activity::query_vehicle_repair", cfg, menu_opts );
    }
    if( selected < 0 || static_cast<size_t>( selected ) >= options.size() ) {
        return std::nullopt;
    }
    auto request = query_vehicle_control( who, here, target, position, "repair" );
    if( request ) {
        request->repair = mounted_source( target, position, options[selected].first,
                                          options[selected].second );
    }
    return request;
}

bool query_mounted_repair( Character &who, const item &tool, const tripoint_bub_ms &position,
                           const std::string &method )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr || &who != &wr->u() ) {
        return false;
    }
    map &here = repair_activity_detail::target_map( who );
    const optional_vpart_position part = here.veh_at( position );
    if( !part ) {
        return false;
    }
    auto request = query_vehicle_control( who, here, part->vehicle(), here.get_abs( position ),
                                          "repair" );
    if( !request ) {
        return false;
    }
    request->repair = mounted_source( part->vehicle(), request->position, tool.typeId(), method );
    return request->repair &&
           ( ( wr->mp_hooks() != nullptr && wr->mp_hooks()->client_vehicle_control( *wr, *request ) ) ||
             execute_vehicle_control( who, here, *request ) );
}
