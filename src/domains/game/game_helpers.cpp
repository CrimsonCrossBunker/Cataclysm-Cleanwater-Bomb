#define MP_ENABLED
#include "domains/game/game_internal.h"
#include "sim/session/viewport_presentation_port.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "achievement.h"
#include "action.h"
#include "activity_actor_definitions.h"
#include "avatar_action.h"
#include "cata_utility.h"
#include "character_attire.h"
#include "climbing.h"
#include "clzones.h"
#include "computer.h"
#include "condition.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug_capture.h"
#include "sim/world/world_runtime.h"
#include "enums.h"
#include "event_bus.h"
#include "flag.h"
#include "flexbuffer_json-inl.h"
#include "gates.h"
#include "global_vars.h"
#include "iexamine.h"
#include "inventory.h"
#include "item_contents.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_stack.h"
#include "item_wakeup.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "json.h"
#include "sim/prompts/item_prompt_port.h"
#include "magic_enchantment.h"
#include "map_selector.h"
#include "map_viewpoint.h"
#include "mapbuffer.h"
#include "memorial_logger.h"
#include "messages.h"
#include "mission.h"
#include "mod_manager.h"
#include "monster.h"
#include "domains/systems/output_text.h"
#include "path_info.h"
#include "pathfinding.h"
#include "player_activity.h"
#include "rng.h"
#include "scenario.h"
#include "scent_map.h"
#include "start_location.h"
#include "stats_tracker.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "timed_event.h"
#include "tool_activity_target.h"
#include "translations.h"
#include "trap.h"
#include "veh_appliance.h"
#include "vehicle_control.h"
#include "vertical_movement.h"
#include "viewer.h"
#include "vpart_position.h"
#include "walking.h"
#include "weather.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"
#ifdef MP_ENABLED
#include "domains/game/sim_world.h"
#endif

namespace ccb::internal::game_split
{
bool cancel_auto_move( Character &you, const std::string &text )
{
    if( !you.has_destination() ) {
        return false;
    }
    ccb::sim::session::invalidate_main_ui();
    if( ccb::sim::prompts::confirm_gameplay_yn( "game::cancel_auto_move",
                                string_format( _( "%s Cancel auto move?" ), text ) ) ) {
        ccb::sim::messages::push( you.world(),  m_warning, _( "%s Auto move canceled." ), text );
        ccb::domains::character::abort_automove( you );
        return true;
    }
    return false;
}
static const flag_id json_flag_NO_RELOAD( "NO_RELOAD" );

hint_rating rate_action_insert( const Character &you, const item_location &loc )
{
    if( ccb::domains::items::will_spill_if_unsealed( *(loc) )
        && loc.where() != item_location::type::map
        && !you.is_wielding( *loc ) ) {

        return hint_rating::cant;
    }
    if( loc.get_item()->has_flag( json_flag_NO_RELOAD ) ) {
        return hint_rating::cant;
    }
    return hint_rating::good;
}

bool is_vehicle_ladder_aid( const climbing_aid &aid )
{
    return aid.base_condition.cat == climbing_aid::category::veh &&
           aid.base_condition.flag == "LADDER";
}

int effective_vehicle_ladder_climb_height( const climbing_aid &aid,
        const climbing_aid::condition_list &conditions, const int base_height )
{
    if( !is_vehicle_ladder_aid( aid ) ) {
        return base_height;
    }

    for( const climbing_aid::condition &cond : conditions ) {
        if( cond.cat == aid.base_condition.cat && cond.flag == aid.base_condition.flag &&
            cond.range > 0 ) {
            return std::min( base_height, cond.range );
        }
    }

    return 0;
}
} // namespace ccb::internal::game_split
