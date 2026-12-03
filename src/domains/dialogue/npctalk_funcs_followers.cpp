#include "dialogue_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/game/sim_world.h"
#include "game.h"
#include "clzones.h"
#include "messages.h"

namespace
{
overmapbuffer &actor_overmaps( const Character &who )
{
    if( who.world() && who.world()->overmaps() ) {
        return *who.world()->overmaps();
    }
    return *g->runtime().overmaps();
}

map &target_map( const Creature &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    return g->runtime().current_map();
}
} // namespace

static const efftype_id effect_allow_sleep( "allow_sleep" );
static const efftype_id effect_asked_for_item( "asked_for_item" );
static const efftype_id effect_asked_personal_info( "asked_personal_info" );
static const efftype_id effect_asked_to_follow( "asked_to_follow" );
static const efftype_id effect_asked_to_lead( "asked_to_lead" );
static const efftype_id effect_asked_to_train( "asked_to_train" );
static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_sleep( "sleep" );
static const faction_id faction_no_faction( "no_faction" );
static const faction_id faction_your_followers( "your_followers" );
static const zone_type_id zone_type_CAMP_FOOD( "CAMP_FOOD" );
static const zone_type_id zone_type_CAMP_STORAGE( "CAMP_STORAGE" );

using ccb::internal::dialogue_split::pick_follower_npc;

void talk_function::assign_guard( npc &p )
{
    if( !p.is_player_ally() ) {
        p.set_mission( NPC_MISSION_GUARD );
        p.set_omt_destination();
        return;
    }

    if( p.has_player_activity() ) {
        p.revert_after_activity();
    }
    p.set_attitude( NPCATT_NULL );
    p.set_mission( NPC_MISSION_GUARD_ALLY );
    p.chatbin.first_topic = p.assigned_camp
                            ? "TALK_FRIEND_GUARD_CAMP"
                            : p.chatbin.talk_friend_guard;
    p.clear_committed_goal();
    p.set_omt_destination();
}

void talk_function::abandon_camp( npc &p )
{
    std::optional<basecamp *> bcp = actor_overmaps( p ).find_camp( p.pos_abs_omt().xy() );
    if( bcp ) {
        basecamp *temp_camp = *bcp;
        temp_camp->abandon_camp();
    }
}

void talk_function::assign_camp( npc &p )
{
    std::optional<basecamp *> bcp = actor_overmaps( p ).find_camp( p.pos_abs_omt().xy() );
    if( bcp ) {
        basecamp *temp_camp = *bcp;
        if( p.has_player_activity() ) {
            p.revert_after_activity();
        }
        p.set_attitude( NPCATT_NULL );
        p.set_mission( NPC_MISSION_CAMP_RESIDENT );
        p.guard_pos = std::nullopt;
        p.clear_ai_guard_pos();
        temp_camp->add_assignee( p.getID() );
        temp_camp->validate_assignees();
        ccb::sim::messages::push( p.world(),  _( "%1$s is assigned to %2$s" ), p.disp_name(),
                                  temp_camp->camp_name() );
        p.chatbin.first_topic = "TALK_FRIEND_CAMP_RESIDENT";
        p.goal = npc::no_goal_point;
        p.mind().omt_path.clear();
        p.path.clear();
        p.chair_pos = std::nullopt;
        p.wander_pos = std::nullopt;
        ccb::domains::character::clear_destination( p );
        p.clear_committed_goal();
    }
}

void talk_function::return_to_camp_duties( npc &p )
{
    p.set_attitude( NPCATT_NULL );
    p.set_mission( NPC_MISSION_CAMP_RESIDENT );
    p.guard_pos = std::nullopt;
    p.clear_ai_guard_pos();
    p.clear_committed_goal();
    p.chatbin.first_topic = "TALK_FRIEND_CAMP_RESIDENT";
    // Check whether the NPC is already within the camp footprint
    // (including expansion tiles), not just the base OMT.
    overmapbuffer &omb = actor_overmaps( p );
    bool at_camp = false;
    if( p.assigned_camp ) {
        std::optional<basecamp *> bcp = omb.find_camp( p.assigned_camp->xy() );
        at_camp = ( bcp && *bcp )
                  ? ( *bcp )->point_within_camp( p.pos_abs_omt() )
                  : p.pos_abs_omt() == *p.assigned_camp;
    }
    if( p.assigned_camp && !at_camp ) {
        p.goal = *p.assigned_camp;
        tripoint_abs_omt surface = p.pos_abs_omt();
        surface.z() = 0;
        p.mind().omt_path = omb.get_travel_path(
                                surface, *p.assigned_camp,
                                overmap_path_params::for_npc() ).points;
    } else {
        p.goal = npc::no_goal_point;
        p.mind().omt_path.clear();
    }
    p.path.clear();
    p.chair_pos = std::nullopt;
    p.wander_pos = std::nullopt;
    ccb::domains::character::clear_destination( p );
    ccb::sim::messages::push( p.world(),  _( "%s returns to camp duties." ), p.get_name() );
}

void talk_function::stop_guard( npc &p )
{
    if( !p.is_player_ally() ) {
        p.set_attitude( NPCATT_NULL );
        p.set_mission( NPC_MISSION_NULL );
        return;
    }
    p.set_attitude( NPCATT_FOLLOW );
    ccb::sim::messages::push( p.world(),  _( "%s begins to follow you." ), p.get_name() );
    p.set_mission( NPC_MISSION_NULL );
    if( p.has_companion_mission() ) {
        p.reset_companion_mission();
    }
    p.chatbin.first_topic = p.chatbin.talk_friend;
    p.goal = npc::no_goal_point;
    p.guard_pos = std::nullopt;
    p.clear_ai_guard_pos();
    p.clear_committed_goal();
    // assigned_camp is preserved: the NPC remembers their camp while following.
    // Player can send them back via "Go back to your camp" in follower dialogue.
}

void talk_function::wake_up( npc &p )
{
    p.rules.enable_override( ally_rule::allow_sleep );
    p.rules.set_override( ally_rule::allow_sleep );
    p.remove_effect( effect_allow_sleep );
    p.remove_effect( effect_lying_down );
    p.remove_effect( effect_npc_suspend );
    p.remove_effect( effect_sleep );
    // TODO: Get mad at player for waking us up unless we're in danger
}

void talk_function::reveal_stats( npc &p )
{
    ccb::sim::messages::push( p.world(),  m_info, _( "%1$s: Str %2$d, Dex %3$d, Int %4$d, Per %5$d" ),
             p.disp_name(), p.get_str(), p.get_dex(), p.get_int(), p.get_per() );
}

void talk_function::end_conversation( npc &p )
{
    ccb::sim::messages::push( p.world(),  _( "%s starts ignoring you." ), p.get_name() );
    p.chatbin.first_topic = "TALK_DONE";
}

void talk_function::insult_combat( npc &p )
{
    ccb::sim::messages::push( p.world(),  _( "You start a fight with %s!" ), p.get_name() );
    p.chatbin.first_topic = "TALK_DONE";
    p.set_attitude( NPCATT_KILL );
}

/*
 * Function to make the npc drop non favorite, worn or wielded items at their current position.
 */
void talk_function::drop_items_in_place( npc &p )
{
    std::vector<drop_or_stash_item_info> to_drop;

    // add all non favorite carried items to the drop off list
    for( const item_location &npcs_item : p.all_items_loc() ) {
        if( !npcs_item->is_favorite && npcs_item.where() == item_location::type::container &&
            npcs_item.parent_item().where() == item_location::type::character ) {
            to_drop.emplace_back( npcs_item, npcs_item->count() );
        }
    }
    if( !to_drop.empty() ) {
        // spawn a activity for the npc to drop the specified items
        p.assign_activity( drop_activity_actor( to_drop, tripoint_rel_ms::zero, false ) );
        p.say( "<acknowledged>" );
    } else {
        p.say( _( "I don't have anything to drop off." ) );
    }
}

void talk_function::follow( npc &p )
{
    follow( p, ( p.world() != nullptr ? p.world()->player() : g->runtime().player() ) );
}

void talk_function::follow( npc &p, Character &u )
{
    g->add_npc_follower( p.getID() );
    p.set_follower_leader( u.getID() );
    u.register_follower( p.getID() );
    p.set_attitude( NPCATT_FOLLOW );
    p.set_fac( faction_your_followers );
    p.set_mission( NPC_MISSION_NULL );
    p.goal = npc::no_goal_point;
    p.guard_pos = std::nullopt;
    p.clear_ai_guard_pos();
    p.clear_committed_goal();
    u.identity().cash += p.identity().cash;
    p.identity().cash = 0;
    if( !p.identity().custom_profession.empty() ) {
        p.identity().custom_profession.clear();
    }
}

void talk_function::follow_only( npc &p )
{
    p.set_attitude( NPCATT_FOLLOW );
    p.set_mission( NPC_MISSION_NULL );
    p.goal = npc::no_goal_point;
    p.guard_pos = std::nullopt;
    p.clear_ai_guard_pos();
    p.clear_committed_goal();
}

void talk_function::deny_follow( npc &p )
{
    p.add_effect( effect_asked_to_follow, 6_hours );
}

void talk_function::deny_lead( npc &p )
{
    p.add_effect( effect_asked_to_lead, 6_hours );
}

void talk_function::deny_equipment( npc &p )
{
    p.add_effect( effect_asked_for_item, 1_hours );
}

void talk_function::deny_train( npc &p )
{
    p.add_effect( effect_asked_to_train, 6_hours );
}

void talk_function::deny_personal_info( npc &p )
{
    p.add_effect( effect_asked_personal_info, 3_hours );
}

void talk_function::hostile( npc &p )
{
    const map &here = target_map( p );

    if( p.get_attitude() == NPCATT_KILL ) {
        return;
    }

    if( p.sees( here, ( here.world() != nullptr ? here.world()->player() : g->runtime().player() ) ) ) {
        ccb::sim::messages::push( p.world(),  _( "%s turns hostile!" ), p.get_name() );
    }

    ( p.world() != nullptr ? p.world() :
      &g->runtime() )->events()->send<event_type::npc_becomes_hostile>( p.getID(), p.identity().name );
    p.set_attitude( NPCATT_KILL );
}

void talk_function::flee( npc &p )
{
    ccb::sim::messages::push( p.world(),  _( "%s turns to flee!" ), p.get_name() );
    p.set_attitude( NPCATT_FLEE );
}

void talk_function::leave( npc &p )
{
    ccb::sim::messages::push( p.world(),  _( "%s leaves." ), p.get_name() );
    g->remove_npc_follower( p.getID() );
    p.set_follower_leader( character_id() );
    std::string new_fac_id = "solo_";
    new_fac_id += p.identity().name;
    new_fac_id += std::to_string( p.getID().get_value() );
    p.job.clear_all_priorities();
    // create a new "lone wolf" faction for this one NPC
    faction *new_solo_fac = g->sim_world().faction_manager_ptr->add_new_faction( p.identity().name,
        faction_id( new_fac_id ), faction_no_faction );
    p.set_fac( new_solo_fac ? new_solo_fac->id : faction_no_faction );
    if( new_solo_fac ) {
        new_solo_fac->known_by_u = true;
    }
    p.chatbin.first_topic = p.chatbin.talk_stranger_neutral;
    p.set_attitude( NPCATT_NULL );
    p.mission = NPC_MISSION_NULL;
    p.long_term_goal_action();
}

void talk_function::stop_following( npc &p )
{
    // this is to tell non-allied NPCs to stop following.
    // ( usually after a mission where they were temporarily tagging along )
    // so don't tell already allied NPCs to stop following.
    // they use the guard command for that.
    if( p.is_player_ally() ) {
        return;
    }
    ccb::sim::messages::push( p.world(),  _( "%s stops following." ), p.get_name() );
    p.set_attitude( NPCATT_NULL );
}

void talk_function::stranger_neutral( npc &p )
{
    ccb::sim::messages::push( p.world(),  _( "%s feels less threatened by you." ), p.get_name() );
    p.set_attitude( NPCATT_NULL );
    p.chatbin.first_topic = p.chatbin.talk_stranger_neutral;
}

bool talk_function::drop_stolen_item( item &cur_item, npc &p )
{
    return drop_stolen_item( cur_item, p,
                             ( p.world() != nullptr ? p.world()->player() : g->runtime().player() ) );
}

bool talk_function::drop_stolen_item( item &cur_item, npc &p, Character &player_character )
{
    map &here = target_map( p );
    bool dropped = false;
    if( ccb::domains::items::is_old_owner( cur_item,  p ) ) {
        item to_drop = player_character.i_rem( &cur_item );
        ccb::domains::items::remove_old_owner( to_drop );
        to_drop.set_owner( p );
        here.add_item_or_charges( player_character.pos_bub(), to_drop );
        dropped = true;
    } else if( cur_item.is_container() ) {
        bool changed = false;
        for( item *contained : cur_item.all_items_top() ) {
            changed |= drop_stolen_item( *contained, p, player_character );
        }
        if( changed ) {
            dropped = true;
            cur_item.on_contents_changed();
        }
    }
    return dropped;
}

void talk_function::drop_stolen_item( npc &p )
{
    drop_stolen_item( p, ( p.world() != nullptr ? p.world()->player() : g->runtime().player() ) );
}

void talk_function::drop_stolen_item( npc &p, Character &player_character )
{
    bool dropped = false;
    for( item *&elem : player_character.inv_dump() ) {
        dropped |= drop_stolen_item( *elem, p, player_character );
    }
    if( dropped ) {
        player_character.invalidate_weight_carried_cache();
    } else {
        debugmsg( "Failed to drop any stolen items." );
    }
    if( p.known_stolen_item ) {
        p.known_stolen_item = nullptr;
    }
    if( player_character.is_hauling() ) {
        ccb::domains::character::stop_hauling( player_character );
    }
    p.set_attitude( NPCATT_NULL );
}

void talk_function::remove_stolen_status( npc &p )
{
    if( p.known_stolen_item ) {
        p.known_stolen_item = nullptr;
    }
    p.set_attitude( NPCATT_NULL );
}

void talk_function::start_mugging( npc &p )
{
    p.set_attitude( NPCATT_MUG );
    ccb::sim::messages::push( p.world(),
                              _( "Pause to stay still.  Any movement may cause %s to attack." ), p.get_name() );
}

void talk_function::player_leaving( npc &p )
{
    p.set_attitude( NPCATT_WAIT_FOR_LEAVE );
    p.patience = 15 - p.personality.aggression;
}

void talk_function::drop_weapon( npc &p )
{
    if( p.is_hallucination() ) {
        return;
    }
    item weap = p.remove_weapon();
    target_map( p ).add_item_or_charges( p.pos_bub(), weap );
}

void talk_function::player_weapon_away( npc &p )
{
    player_weapon_away( p, ( p.world() != nullptr ? p.world()->player() : g->runtime().player() ) );
}

void talk_function::player_weapon_away( npc &/*p*/, Character &player_character )
{
    std::optional<bionic *> bionic_weapon = player_character.find_bionic_by_uid(
            player_character.get_weapon_bionic_uid() );
    if( bionic_weapon ) {
        player_character.deactivate_bionic( **bionic_weapon );
        return;
    }

    player_character.i_add( player_character.remove_weapon() );
}

void talk_function::drop_player_weapon( Character &player_character )
{
    map &here = target_map( player_character );
    item weap = player_character.remove_weapon();
    drop_on_map( player_character, item_drop_reason::deliberate, {weap}, &here,
                 player_character.pos_bub( here ) );
}

void talk_function::player_weapon_drop( npc &p )
{
    player_weapon_drop( p, ( p.world() != nullptr ? p.world()->player() : g->runtime().player() ) );
}

void talk_function::player_weapon_drop( npc &/*p*/, Character &player_character )
{
    drop_player_weapon( player_character );
}

void talk_function::distribute_food_auto( npc &p )
{
    basecamp *npc_camp = nullptr;
    int nearest_distance = 4;
    overmapbuffer &omb = actor_overmaps( p );
    omb.foreach_loaded_camp( [&p, &npc_camp, &nearest_distance]( basecamp & candidate ) {
        const int distance = rl_dist( candidate.camp_omt_pos().xy(), p.pos_abs_omt().xy() );
        if( distance < nearest_distance && candidate.allowed_access_by( p ) ) {
            npc_camp = &candidate;
            nearest_distance = distance;
        }
    } );
    if( !npc_camp ) {
        return;
    }

    zone_manager &mgr = *( p.world() != nullptr ? p.world() : &g->runtime() )->zones();
    const tripoint_abs_ms &npc_abs_loc = p.pos_abs();
    // 3x3 square with NPC in the center, includes NPC's tile and all adjacent ones, for overflow
    const tripoint_abs_ms top_left = npc_abs_loc + point::north_west;
    const tripoint_abs_ms bottom_right = npc_abs_loc + point::south_east;
    std::string zone_name = "ERROR IF YOU SEE THIS (dummy zone talk_function::distribute_food_auto)";
    const faction_id fac_id = npc_camp->get_owner();
    mgr.add( zone_name, zone_type_CAMP_FOOD, fac_id, false, true, top_left, bottom_right );
    mgr.add( zone_name, zone_type_CAMP_STORAGE, fac_id, false, true, top_left,
             bottom_right );
    npc_camp->distribute_food( false );
    auto lambda_remove_zones = [&mgr, &fac_id, &zone_name]( zone_type_id type_to_remove ) {
        std::vector<zone_manager::ref_zone_data> p_zones = mgr.get_zones( fac_id );
        for( zone_data &a_zone : p_zones ) {
            if( a_zone.get_type() == type_to_remove && a_zone.get_name() == zone_name ) {
                mgr.remove( a_zone );
            }
        }
    };
    lambda_remove_zones( zone_type_CAMP_FOOD );
    lambda_remove_zones( zone_type_CAMP_STORAGE );
}

void talk_function::copy_npc_rules( npc &p )
{
    const npc *other = pick_follower_npc();
    if( other != nullptr && other != &p ) {
        p.rules = other->rules;
    }
}

void talk_function::set_npc_pickup( npc &p )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
            p.world() != nullptr ? p.world() : ( g != nullptr ? &g->runtime() : nullptr ) ),
        ccb::protocol::ChoiceSpec::text_input(
            "dialogue::npc_pickup_rule",
            string_format( _( "Add auto-pickup rule for %s:" ), p.identity().name ) ) );
    if( ans && !ans->cancelled && !ans->text_value.empty() ) {
        p.rules.pickup_whitelist->create_rule( ans->text_value );
    }
}

void talk_function::npc_thankful( npc &p )
{
    if( p.get_attitude() == NPCATT_MUG || p.get_attitude() == NPCATT_WAIT_FOR_LEAVE ||
        p.get_attitude() == NPCATT_FLEE || p.get_attitude() == NPCATT_KILL ||
        p.get_attitude() == NPCATT_FLEE_TEMP ) {
        p.set_attitude( NPCATT_NULL );
    }
    if( p.chatbin.first_topic != p.chatbin.talk_friend ) {
        p.chatbin.first_topic = p.chatbin.talk_stranger_friendly;
    }
    int8_t &aggro = p.personality.aggression;
    aggro = std::clamp<int8_t>( aggro - 1, NPC_PERSONALITY_MIN, NPC_PERSONALITY_MAX );

}

void talk_function::clear_overrides( npc &p )
{
    p.rules.clear_overrides();
}

void talk_function::pick_style( npc &p )
{
    p.progression().martial_arts_data->pick_style( p );
}
