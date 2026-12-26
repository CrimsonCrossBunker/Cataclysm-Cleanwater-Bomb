#include "domains/game/world_ops.h"

#include <optional>

#include "domains/game/action.h"
#include "activities/actor_defs_combat_tech.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_craft_farm.h"
#include "activities/actor_defs_mining_daily.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/game/game_internal.h"
#include "domains/game/gamemode.h"
#include "domains/game/sim_world.h"
#include "domains/items/item_location.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/systems/magic.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "sim/world/world_session_hooks.h"
#include "domains/creatures/mtype.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/movement/move_mode.h"
#include "domains/movement/vertical_movement.h"
#include "domains/map/map.h"

namespace
{
const character_modifier_id character_modifier_move_mode_move_cost_mod(
    "move_mode_move_cost_mod" );
const efftype_id effect_laserlocked( "laserlocked" );
const flag_id json_flag_MOP( "MOP" );
const trait_id trait_PROF_CHURL( "PROF_CHURL" );
} // namespace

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

int apply_desired_move_mode_before_action( ccb::sim::WorldRuntime &wr,
        const bool is_move_mode_action )
{
    Character &player_character = wr.u();
    if( is_move_mode_action || !character::is_waiting_to_change_mode_mode( player_character ) ) {
        return 0;
    }
    const move_mode_id desired_move = character::get_desired_move_mode( player_character );
    if( !character::can_switch_to( player_character, desired_move ) ) {
        return 0;
    }
    // A step would force the actor straight back down. Keep the requested
    // mode queued until the legs heal or the actor wields a walking aid.
    if( !player_character.is_mounted() && desired_move->type() != move_mode_type::PRONE &&
        !character::has_leg_support( player_character ) ) {
        return 0;
    }
    const int cost = character::move_mode_switch_cost( player_character,
                     player_character.current_movement_mode(), desired_move );
    player_character.set_movement_mode( desired_move );
    if( player_character.current_movement_mode() != desired_move ) {
        debugmsg( "Player unable to change from move_mode(%s) to desired_move_mode(%s)",
                  player_character.current_movement_mode().c_str(), desired_move.c_str() );
        return 0;
    }
    player_character.mod_moves( -cost );
    return cost;
}

void start_open_tile_activity( Character &who )
{
    who.assign_activity( open_tile_activity_actor( std::nullopt ) );
}

void start_close_tile_activity( Character &who, const tripoint_bub_ms &pos )
{
    who.assign_activity( close_tile_activity_actor( pos ) );
}

void start_bash_tile_activity( Character &who, const tripoint_bub_ms &pos )
{
    who.assign_activity( bash_activity_actor( pos ) );
}

void start_workout_activity( Character &who )
{
    who.assign_activity( workout_activity_actor( who.pos_bub() ) );
}

void toggle_auto_travel_mode( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    sw.auto_travel_mode = !sw.auto_travel_mode;
    ccb::sim::messages::push( &wr, m_info,
                              sw.auto_travel_mode ? _( "Auto travel mode ON!" ) :
                              _( "Auto travel mode OFF!" ) );
}

void toggle_safe_mode_action( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    Character &player_character = sw.u;
    if( sw.safe_mode == SAFE_MODE_OFF ) {
        set_safe_mode( wr, SAFE_MODE_ON );
        sw.mostseen = 0;
        ccb::sim::messages::push( &wr, m_info, _( "Safe mode ON!" ) );
    } else {
        sw.turnssincelastmon = 0_turns;
        set_safe_mode( wr, SAFE_MODE_OFF );
        const bool autosafe = options_manager::get_option<bool>( wr.options(), "AUTOSAFEMODE" );
        ccb::sim::messages::push( &wr, m_info, autosafe
                                  ? _( "Safe mode OFF!  (Auto safe mode still enabled!)" )
                                  : _( "Safe mode OFF!" ) );
    }
    if( player_character.has_effect( effect_laserlocked ) ) {
        player_character.remove_effect( effect_laserlocked );
        sw.safe_mode_warning_logged = false;
    }
}

void ignore_enemy_or_laser_safe_mode( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    Character &player_character = sw.u;
    if( sw.safe_mode == SAFE_MODE_STOP ) {
        ccb::sim::messages::push( &wr, m_info, _( "Ignoring enemy!" ) );
        for( auto &elem : ccb::domains::character::get_mon_visible( player_character ).new_seen_mon ) {
            monster &critter = *elem;
            critter.ignoring = rl_dist( player_character.pos_bub(), critter.pos_bub() );
        }
        set_safe_mode( wr, SAFE_MODE_ON );
    } else if( player_character.has_effect( effect_laserlocked ) ) {
        if( player_character.has_trait( trait_PROF_CHURL ) ) {
            ccb::sim::messages::push( &wr, m_warning, _( "You make the sign of the cross." ) );
        } else {
            ccb::sim::messages::push( &wr, m_info, _( "Ignoring laser targeting!" ) );
        }
        player_character.remove_effect( effect_laserlocked );
        sw.safe_mode_warning_logged = false;
    }
}

bool try_whitelist_last_seen_enemy( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    safemode &sm = get_safemode( wr );
    if( sw.safe_mode == SAFE_MODE_STOP && !sm.empty() ) {
        sm.add_rule( sm.lastmon_whitelist, Creature::Attitude::ANY, 0,
                     rule_state::WHITELISTED );
        ccb::sim::messages::push( &wr, m_info, _( "Creature whitelisted: %s" ),
                                  sm.lastmon_whitelist );
        set_safe_mode( wr, SAFE_MODE_ON );
        sw.mostseen = 0;
        return true;
    }
    return false;
}

void commit_avatar_suicide( ccb::sim::WorldRuntime &wr )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    map &here = wr.current_map();
    sw.u.set_moves( 0 );
    ccb::domains::character::place_corpse( sw.u, &here );
    sw.uquit = QUIT_SUICIDE;
}

void finalize_avatar_quit( ccb::sim::WorldRuntime &wr, const quit_status status,
                           const bool use_local_memory )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    if( use_local_memory ) {
        ccb::domains::character::use_local_map_memory( sw.u );
    }
    sw.u.set_moves( 0 );
    sw.uquit = status;
}

void consume_avatar_moves_for_mp_dispatch( Character &who )
{
    who.set_moves( 0 );
}

void post_avatar_walk_effects( ccb::sim::WorldRuntime &wr, const int pre_walk_moves,
                               const int desired_move_mode_cost, const item_location &weapon )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    Character &player_character = sw.u;
    map &here = wr.current_map();

    // QQ#183: while auto-moving (auto travel mode or destination
    // travel), pace to the slowest following NPC so the party stays
    // together.  If a follower slower than the avatar has fallen
    // behind, spend the rest of the turn waiting for it to catch up
    // instead of stepping away again.
    if( player_character.is_auto_moving() && !player_character.body_state().in_vehicle ) {
        npc *slowest_follower = nullptr;
        int worst_lag = 0;
        const int player_speed = player_character.get_speed();
        if( wr.creatures() != nullptr ) {
            for( npc *guy : wr.creatures()->get_npcs_if( []( const npc & n ) {
            return n.is_walking_with() && n.can_follow_player_now();
            } ) ) {
                if( guy->get_speed() >= player_speed ) {
                    continue;
                }
                const int lag = rl_dist( guy->pos_bub(), player_character.pos_bub() );
                if( lag > worst_lag ) {
                    worst_lag = lag;
                    slowest_follower = guy;
                }
            }
        }
        if( slowest_follower != nullptr ) {
            const int threshold =
                std::max( slowest_follower->desired_follow_radius() + 1, 4 );
            // Only pace while the follower is still on the way; a far-away
            // or stuck follower must not stop travel forever.
            if( worst_lag > threshold && worst_lag < 20 ) {
                player_character.set_moves( 0 );
                ccb::sim::messages::push( &wr, m_info, _( "You slow down to let %s catch up." ),
                                          slowest_follower->get_name() );
            }
        }
    }

    // if we changed move modes this action, refund half the cost of changing move mode
    // if their move action was an easy movement to represent combining the two actions
    if( desired_move_mode_cost > 0 ) {
        const int moves_delta = pre_walk_moves - player_character.get_moves();
        // add 10% to the easy movement threshold to allow for some minor encumbrance
        // add 20% if going prone because it has an extra 20% crawling mod
        const int easy_moves = 110 /
                               ccb::domains::character::get_modifier(
                                   player_character, character_modifier_move_mode_move_cost_mod ) *
                               ( player_character.is_prone() ? 1.2 : 1 );

        if( moves_delta > 0 && moves_delta <= easy_moves ) {
            player_character.mod_moves( desired_move_mode_cost / 2 );
        }
    }

    if( options_manager::get_option<bool>( wr.options(), "AUTO_FEATURES" ) &&
        options_manager::get_option<bool>( wr.options(), "AUTO_MOPPING" ) &&
        weapon && weapon->has_flag( json_flag_MOP ) ) {
        const bool is_blind = player_character.is_blind();
        for( const tripoint_bub_ms &point : here.points_in_radius( player_character.pos_bub(), 1 ) ) {
            bool did_mop = false;
            if( is_blind ) {
                // blind character have a 1/3 chance of actually mopping
                if( ccb::sim::random::chance( &wr, 3 ) ) {
                    did_mop = ccb::domains::maps::mop_spills( here, point );
                } else {
                    did_mop = ccb::domains::maps::terrain_moppable( here, point );
                }
            } else {
                did_mop = ccb::domains::maps::mop_spills( here, point );
            }
            // iuse::mop costs 15 moves per use
            if( did_mop ) {
                player_character.mod_moves( -15 );
            }
        }
    }
}

bool finalize_avatar_action_turn( ccb::sim::WorldRuntime &wr, const action_id act,
                                  const int before_action_moves, const int elapsed_timeout_moves )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    Character &player_character = sw.u;
    if( elapsed_timeout_moves != 0 ) {
        player_character.mod_moves( -elapsed_timeout_moves );
    }
    if( act != ACTION_PAUSE ) {
        player_character.progression().magic->break_channeling( player_character );
    }
    sw.gamemode->post_action( act, &wr );
    ccb::domains::character::movecounter( player_character ) =
        ( !player_character.is_dead_state()
          ? ( before_action_moves - player_character.get_moves() ) : 0 );
    return !player_character.is_dead_state();
}

} // namespace ccb::domains::game
