#include "domains/game/world_ops.h"

#include <optional>

#include "domains/game/action.h"
#include "activities/activity_actor_definitions.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/map/line.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/movement/vertical_movement.h"

namespace ccb::domains::game
{

void execute_contextual_action( ccb::sim::WorldRuntime &wr, const action_id action,
                                const tripoint_bub_ms &target )
{
    map &here = wr.current_map();
    Character &player_character = wr.u();

    if( !can_interact_at( action, here, target ) ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "That action is no longer available at the selected tile." ) );
        return;
    }

    const bool vertical_action = action == ACTION_MOVE_UP || action == ACTION_MOVE_DOWN;
    if( ( vertical_action && target != player_character.pos_bub() ) ||
        ( !vertical_action && square_dist( target.xy(), player_character.pos_bub().xy() ) > 1 ) ) {
        ccb::sim::messages::push( player_character.world(),  m_info,
                                  _( "You are no longer close enough to perform that action." ) );
        return;
    }

    switch( action ) {
        case ACTION_OPEN:
            player_character.assign_activity( open_tile_activity_actor( target ) );
            break;
        case ACTION_CLOSE:
            if( player_character.is_mounted() &&
                !player_character.body_state().mounted_creature->has_flag( mon_flag_RIDEABLE_MECH ) ) {
                ccb::sim::messages::push( player_character.world(),  m_info,
                                          _( "You can't close things while you're riding." ) );
            } else {
                player_character.assign_activity( close_tile_activity_actor( target ) );
            }
            break;
        case ACTION_EXAMINE:
            examine( wr, target );
            break;
        case ACTION_PICKUP:
            pickup( wr, target );
            break;
        case ACTION_BUTCHER:
            butcher( wr, target );
            break;
        case ACTION_CHAT:
            chat( wr, target );
            break;
        case ACTION_MOVE_UP:
        case ACTION_MOVE_DOWN: {
            const int direction = action == ACTION_MOVE_UP ? 1 : -1;
            if( player_character.world() == nullptr ||
                player_character.world()->mp_hooks() == nullptr ||
                !player_character.world()->mp_hooks()->client_query_vertical_move(
                    *player_character.world(), direction, std::nullopt ) ) {
                if( const auto choice = query_vertical_move( player_character, here, direction ) ) {
                    execute_vertical_move( player_character, here, *choice );
                }
            }
            break;
        }
        default:
            ccb::sim::messages::push( player_character.world(),  m_info, _( "That action cannot be queued." ) );
            break;
    }
}

} // namespace ccb::domains::game
