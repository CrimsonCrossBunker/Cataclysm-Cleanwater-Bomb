#include "npc_internal.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const flag_id json_flag_MARLOSS( "MARLOSS" );
static const trait_id trait_SAPROPHAGE( "SAPROPHAGE" );
static const trait_id trait_SAPROVORE( "SAPROVORE" );

namespace ccb::internal::npc_split

{



// item id from group "<class-name>_<what>" or from fallback group
// may still be a null item!
item random_item_from( const time_point &now, const npc_class_id &type, const std::string &what,
                       const item_group_id &fallback,
                       const ccb::sim::WorldRuntime *const world )
{
    item result = item_group::item_from( item_group_id( type.str() + "_" + what ), now, world );
    if( result.is_null() ) {
        result = item_group::item_from( fallback, now, world );
    }
    return result;
}

// item id from "<class-name>_<what>" or from "npc_<what>"
item random_item_from( const time_point &now, const npc_class_id &type, const std::string &what,
                       const ccb::sim::WorldRuntime *const world )
{
    return random_item_from( now, type, what, item_group_id( "npc_" + what ), world );
}



std::string npc_action_name( npc_action action )
{
    switch( action ) {
        case npc_undecided:
            return "Undecided";
        case npc_pause:
            return "Pause";
        case npc_worker_downtime:
            return "Relaxing";
        case npc_reload:
            return "Reload";
        case npc_investigate_sound:
            return "Investigate sound";
        case npc_return_to_guard_pos:
            return "Returning to guard position";
        case npc_sleep:
            return "Sleep";
        case npc_pickup:
            return "Pick up items";
        case npc_heal:
            return "Heal self";
        case npc_use_painkiller:
            return "Use painkillers";
        case npc_drop_items:
            return "Drop items";
        case npc_flee:
            return "Flee";
        case npc_melee:
            return "Melee";
        case npc_reach_attack:
            return "Reach attack";
        case npc_aim:
            return "Aim";
        case npc_shoot:
            return "Shoot";
        case npc_look_for_player:
            return "Look for player";
        case npc_heal_player:
            return "Heal player or ally";
        case npc_follow_player:
            return "Follow player";
        case npc_follow_embarked:
            return "Follow player (embarked)";
        case npc_talk_to_player:
            return "Talk to player";
        case npc_mug_player:
            return "Mug player";
        case npc_goto_destination:
            return "Go to destination";
        case npc_avoid_friendly_fire:
            return "Avoid friendly fire";
        case npc_escape_explosion:
            return "Escape explosion";
        case npc_player_activity:
            return "Performing activity";
        case npc_noop:
            return "Do nothing";
        case npc_do_attack:
            return "Attack";
        case npc_goto_to_this_pos:
            return "Go to position";
        case num_npc_actions:
            return "Unnamed action";
    }

    return "Unnamed action";
}

void print_action( const char *prepend, npc_action action )
{
    if( action != npc_undecided ) {
        add_msg_debug( debugmode::DF_NPC, prepend, npc_action_name( action ) );
    }
}



std::optional<tripoint_bub_ms> nearest_passable( const map &here, const tripoint_bub_ms &p,
        const tripoint_bub_ms &closest_to )
{
    if( here.passable_through( p ) ) {
        return p;
    }

    // We need to path to adjacent tile, not the exact one
    // Let's pick the closest one to us that is passable
    std::vector<tripoint_bub_ms> candidates = closest_points_first( p, 1 );
    std::sort( candidates.begin(), candidates.end(), [ closest_to ]( const tripoint_bub_ms & l,
    const tripoint_bub_ms & r ) {
        return rl_dist( closest_to, l ) < rl_dist( closest_to, r );
    } );
    auto iter = std::find_if( candidates.begin(), candidates.end(),
    [&here]( const tripoint_bub_ms & pt ) {
        return here.passable_through( pt );
    } );
    if( iter != candidates.end() ) {
        return *iter;
    }

    return std::nullopt;
}



// We want our food to:
// Provide enough nutrition and quench
// Not provide too much of either (don't waste food)
// Not be unhealthy
// Not have side effects
// Be eaten before it rots (favor soon-to-rot perishables)
//
// TODO: Cache the results of this, *especially* if there's nothing we want to eat.
float rate_food( const Character &who, const item &it, int want_nutr,
                 int want_quench )
{
    const auto &food = it.get_comestible();
    if( !food ) {
        return 0.0f;
    }

    const bool can_consume_rot = who.has_trait( trait_SAPROPHAGE ) ||
                                 who.has_trait( trait_SAPROVORE );

    // Don't eat it if it's filled with parasites (saprophages/saprovores are fine with it)
    if( food->parasites && !it.has_flag( flag_NO_PARASITES ) && !can_consume_rot ) {
        return 0.0;
    }

    // TODO: Use the actual nutrition for this food, rather than the default?
    int nutr = food->get_default_nutr();
    int quench = food->quench;

    if( nutr <= 0 && quench <= 0 ) {
        // Not food - may be salt, drugs etc.
        return 0.0f;
    }

    // Don't eat medicine as food (NPC self-medication is handled in use_painkiller)
    if( food->comesttype == "MED" ) {
        return 0.0f;
    }

    // Let the player decide whether to use Marloss or Mycus foods.
    if( it.has_flag( flag_MYCUS_OK ) || it.has_flag( json_flag_MARLOSS ) ) {
        return 0.0f;
    }

    // Reject tainted/poisonous items (saprophages/saprovores can handle it)
    if( it.type->use_methods.count( "POISON" ) && !can_consume_rot ) {
        return 0.0f;
    }

    double relative_rot = ccb::domains::items::get_relative_rot( it );
    float weight = 0.0f;

    if( relative_rot >= 1.0f ) {
        if( !can_consume_rot ) {
            return 0.0f;
        }
        // Saprophages/saprovores prefer rotten food
        weight = 15.0f;
    } else {
        // For non-rotten food, weight in range 1-10.
        // The closer it is to expiring, the more we should aim to eat it.
        weight = std::max( 1.0f, static_cast<float>( 10.0 * relative_rot ) );
    }

    // TODO: I feel like we should exclude *really* un-fun foods (flour, hot sauce, etc)
    //       rather than discount them. Eating cooked liver is fine, eating raw flour... :/
    //       Likewise, *fun* foods should be boosted in attractiveness.
    if( ccb::domains::items::get_comestible_fun( it ) < 0 ) {
        // This helps to avoid eating stuff like flour
        weight /= ( -ccb::domains::items::get_comestible_fun( it ) ) + 1;
    }

    // NPCs will avoid unhealthy foods.
    if( food->healthy < 0 ) {
        weight /= ( -food->healthy ) + 1;
    }

    // Avoid wasting quench values unless it's about to rot away
    if( relative_rot < 0.9f && quench > want_quench ) {
        // TODO: This can remove a food as a candidate entirely, which means
        //       an NPC could avoid eating a slightly hydrating but calorie-dense
        //       food because they're "not thirsty".
        weight -= ( 1.0f - relative_rot ) * ( quench - want_quench );
    }

    if( quench < 0 && want_quench > 0 && want_nutr < want_quench ) {
        // Avoid stuff that makes us thirsty when we're more thirsty than hungry
        weight = weight * want_nutr / want_quench;
    }

    if( nutr > want_nutr ) {

        // Discount fresh foods that are bigger than our hunger.
        if( relative_rot < 0.9f ) {
            weight /= nutr - want_nutr;
        }
    }

    // NPCs won't eat poison food unless it's only a little poisoned
    if( it.poison > 0 ) {
        weight -= it.poison;
    }

    // Quench surplus and other penalties can make weight negative for
    // calorie-positive food. Floor at a small positive value so the NPC
    // still eats it as a last resort instead of starving.
    if( nutr > 0 && weight < 0.01f ) {
        weight = 0.01f;
    }

    return weight;
}



} // namespace ccb::internal::npc_split
