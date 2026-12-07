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

#include "domains/systems/achievement.h"
#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/movement/climbing.h"
#include "domains/map/clzones.h"
#include "domains/computer/computer.h"
#include "domains/dialogue/condition.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug_capture.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json-inl.h"
#include "domains/map/gates.h"
#include "domains/systems/global_vars.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/systems/json.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_viewpoint.h"
#include "domains/map/mapbuffer.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/systems/output_text.h"
#include "domains/systems/path_info.h"
#include "domains/map/pathfinding.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/systems/scenario.h"
#include "domains/creatures/scent_map.h"
#include "domains/worldgen/start_location.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/timed_event.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/vehicles/veh_appliance.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/movement/vertical_movement.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/movement/walking.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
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
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            you.world(),
            ccb::protocol::ChoiceSpec::confirm(
                "game::cancel_auto_move",
                string_format( _( "%s Cancel auto move?" ), text ), false ) );
    if( ans != nullptr && !ans->cancelled && ans->confirmed ) {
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
