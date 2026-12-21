#include "dialogue_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/missions/mission.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/npc/npc.h"

namespace mission_dialogue
{

namespace
{

std::vector<mission_selection_identity> active_mission_operations;

class scoped_mission_operation_guard
{
    public:
        explicit scoped_mission_operation_guard( const mission_selection_identity &identity )
            : identity_( identity ) {
            if( !identity_.is_set() ) {
                return;
            }
            if( std::find( active_mission_operations.begin(), active_mission_operations.end(),
                           identity_ ) != active_mission_operations.end() ) {
                return;
            }
            active_mission_operations.push_back( identity_ );
            acquired_ = true;
        }

        scoped_mission_operation_guard( const scoped_mission_operation_guard & ) = delete;
        scoped_mission_operation_guard &operator=( const scoped_mission_operation_guard & ) = delete;

        ~scoped_mission_operation_guard() {
            if( !acquired_ ) {
                return;
            }
            const auto it = std::find( active_mission_operations.begin(),
                                       active_mission_operations.end(), identity_ );
            if( it != active_mission_operations.end() ) {
                active_mission_operations.erase( it );
            }
        }

        explicit operator bool() const {
            return acquired_;
        }

    private:
        mission_selection_identity identity_;
        bool acquired_ = false;
};

} // namespace

mission_selection_identity identify_mission( const mission *miss )
{
    if( miss == nullptr || miss->world() == nullptr || miss->world()->missions() == nullptr ) {
        return mission_selection_identity{};
    }
    const mission *live = miss->world()->missions()->find_by_address( miss );
    return live ? mission_selection_identity{ live->get_id(), live->identity_generation() } :
           mission_selection_identity{};
}

mission *resolve_live_mission( const ccb::sim::WorldRuntime *const world,
                               const mission_selection_identity &identity )
{
    return ccb::internal::dialogue_split::resolve_live_mission( world, identity );
}
} // namespace mission_dialogue

namespace ccb::internal::dialogue_split
{
mission *resolve_live_mission( const ccb::sim::WorldRuntime *const world,
                               const mission_dialogue::mission_selection_identity &identity )
{
    if( !identity.is_set() || world == nullptr || world->missions() == nullptr ) {
        return nullptr;
    }
    mission *live = world->missions()->find( identity.uid, true );
    if( live == nullptr || live->identity_generation() != identity.generation ) {
        return nullptr;
    }
    return live;
}
} // namespace ccb::internal::dialogue_split

namespace mission_dialogue
{

bool is_live_mission( const mission *miss )
{
    return identify_mission( miss ).is_set();
}

bool is_available_chatbin_mission( const npc &p, const mission *miss )
{
    if( !is_live_mission( miss ) || miss->get_npc_id() != p.getID() ) {
        return false;
    }
    if( miss->is_assigned() || miss->in_progress() ||
        miss->has_succeeded() || miss->has_failed() ) {
        return false;
    }
    if( std::find( p.chatbin.missions.begin(), p.chatbin.missions.end(), miss ) ==
        p.chatbin.missions.end() ) {
        return false;
    }
    if( std::find( p.chatbin.missions_assigned.begin(), p.chatbin.missions_assigned.end(), miss ) !=
        p.chatbin.missions_assigned.end() ) {
        return false;
    }
    return true;
}

bool is_assigned_chatbin_mission_for( const npc &p, const character_id &owner_id,
                                      const mission *miss )
{
    if( !owner_id.is_valid() || !is_live_mission( miss ) || miss->get_npc_id() != p.getID() ) {
        return false;
    }
    if( !miss->is_assigned() || miss->get_assigned_player_id() != owner_id ) {
        return false;
    }
    return std::find( p.chatbin.missions_assigned.begin(), p.chatbin.missions_assigned.end(),
                      miss ) != p.chatbin.missions_assigned.end();
}

bool is_authorized_dialogue_mission( const npc &p, const character_id &owner_id,
                                     const mission *miss )
{
    return is_available_chatbin_mission( p, miss ) ||
           is_assigned_chatbin_mission_for( p, owner_id, miss );
}

mission *resolve_selected_mission( const npc &p, const character_id &owner_id,
                                   mission_selection_identity &selection )
{
    mission *live = resolve_live_mission( p.world(), selection );
    if( live == nullptr || !is_authorized_dialogue_mission( p, owner_id, live ) ) {
        selection.reset();
        return nullptr;
    }
    return live;
}

std::vector<mission *> filter_available_missions( const npc &p )
{
    std::vector<mission *> result;
    for( mission *miss : p.chatbin.missions ) {
        if( is_available_chatbin_mission( p, miss ) ) {
            result.push_back( miss );
        }
    }
    return result;
}

std::vector<mission *> filter_assigned_missions_for( const npc &p,
        const character_id &owner_id )
{
    std::vector<mission *> result;
    if( !owner_id.is_valid() ) {
        return result;
    }
    for( mission *miss : p.chatbin.missions_assigned ) {
        if( is_assigned_chatbin_mission_for( p, owner_id, miss ) ) {
            result.push_back( miss );
        }
    }
    return result;
}

bool participants_live( const const_dialogue &d )
{
    for( const bool beta : {
             false, true
         } ) {
        if( d.has_actor( beta ) ) {
            const const_talker *const actor = d.const_actor( beta );
            if( actor == nullptr || !actor->is_valid() ) {
                return false;
            }
        }
    }
    return true;
}

Character *resolve_dialogue_character( const const_dialogue &d, const bool is_beta )
{
    if( !participants_live( d ) || !d.has_actor( is_beta ) ) {
        return nullptr;
    }
    Character *who = const_cast<Character *>( d.const_actor( is_beta )->get_const_character() );
    if( !who ) {
        return nullptr;
    }
    const character_action_guard guard( *who );
    return guard ? who : nullptr;
}

npc *resolve_dialogue_npc( const dialogue &d, const bool is_beta )
{
    Character *ch = resolve_dialogue_character( d, is_beta );
    return ch != nullptr ? ch->as_npc() : nullptr;
}

} // namespace mission_dialogue

namespace mission_dialogue
{

namespace
{

bool assign_mission_for_character( npc &p, Character &u, mission *miss, dialogue *d )
{
    const character_action_guard u_guard( u );
    const character_action_guard p_guard( p );
    if( !u_guard || !p_guard || !is_available_chatbin_mission( p, miss ) ) {
        return false;
    }
    const mission_selection_identity identity = identify_mission( miss );
    const scoped_mission_operation_guard op_guard( identity );
    if( !op_guard ) {
        return false;
    }
    miss->assign( u );
    if( !u_guard || !p_guard ) {
        return false;
    }
    mission *live = resolve_live_mission( p.world() != nullptr ? p.world() : u.world(), identity );
    if( !live || !live->is_assigned() || live->get_assigned_player_id() != u.getID() ||
        live->get_npc_id() != p.getID() ) {
        return false;
    }
    p.chatbin.missions.erase(
        std::remove( p.chatbin.missions.begin(), p.chatbin.missions.end(), live ),
        p.chatbin.missions.end() );
    if( live != nullptr && live->get_npc_id() == p.getID() &&
        live->is_assigned() && live->get_assigned_player_id() == u.getID() ) {
        if( std::find( p.chatbin.missions_assigned.begin(), p.chatbin.missions_assigned.end(),
                       live ) == p.chatbin.missions_assigned.end() ) {
            p.chatbin.missions_assigned.push_back( live );
        }
    }
    if( d != nullptr ) {
        if( live != nullptr && is_assigned_chatbin_mission_for( p, u.getID(), live ) ) {
            d->actor( true )->select_mission( live );
        } else {
            d->actor( true )->select_mission( nullptr );
        }
        talk_effect_t::update_missions( *d );
    }
    return live != nullptr;
}

bool succeed_mission_for_character( npc &p, Character &u, mission *miss, dialogue *d )
{
    const character_action_guard u_guard( u );
    const character_action_guard p_guard( p );
    if( !u_guard || !p_guard ||
        !is_assigned_chatbin_mission_for( p, u.getID(), miss ) ||
        miss->has_succeeded() || miss->has_failed() ) {
        return false;
    }
    const mission_selection_identity identity = identify_mission( miss );
    const scoped_mission_operation_guard op_guard( identity );
    if( !op_guard ) {
        return false;
    }
    const int miss_val = npc_trading::cash_to_favor( p, miss->get_value() );
    npc_opinion op;
    op.value = 1 + miss_val / 5;
    op.anger = -1;
    p.opinion_of( u.getID() ) += op;
    faction *p_fac = p.get_faction();
    if( p_fac != nullptr ) {
        const int fac_val = std::min( 1 + miss_val / 10, 10 );
        p_fac->likes_u += fac_val;
        p_fac->respects_u += fac_val;
        p_fac->trusts_u += fac_val;
        p_fac->power += fac_val;
    }
    miss->wrap_up( u );
    if( d != nullptr && u_guard && p_guard ) {
        talk_effect_t::update_missions( *d );
    }
    return true;
}

bool fail_mission_for_character( npc &p, Character &u, mission *miss, dialogue *d )
{
    const character_action_guard u_guard( u );
    const character_action_guard p_guard( p );
    if( !u_guard || !p_guard ||
        !is_assigned_chatbin_mission_for( p, u.getID(), miss ) ||
        miss->has_succeeded() || miss->has_failed() ) {
        return false;
    }
    const mission_selection_identity identity = identify_mission( miss );
    const scoped_mission_operation_guard op_guard( identity );
    if( !op_guard ) {
        return false;
    }
    npc_opinion op;
    op.trust = -1;
    op.value = -1;
    op.anger = 1;
    p.opinion_of( u.getID() ) += op;
    miss->fail( u );
    if( d != nullptr && u_guard && p_guard ) {
        talk_effect_t::update_missions( *d );
    }
    return true;
}

bool reward_mission_for_character( npc &p, Character &u, mission *miss,
                                   dialogue *conversation = nullptr, bool require_trade = false )
{
    const character_action_guard u_guard( u );
    const character_action_guard p_guard( p );
    if( !u_guard || !p_guard ||
        !is_assigned_chatbin_mission_for( p, u.getID(), miss ) ||
        miss->has_failed() || ( miss->generic_reward_claimed() && !require_trade ) ) {
        return false;
    }
    const mission_selection_identity identity = identify_mission( miss );
    const scoped_mission_operation_guard op_guard( identity );
    if( !op_guard ) {
        return false;
    }
    const bool claimed = miss->generic_reward_claimed();
    const int64_t balance = static_cast<int64_t>( std::as_const( p ).opinion_of( u.getID() ).owed ) +
                            ( claimed ? 0 : miss->get_value() );
    if( balance < std::numeric_limits<int>::min() || balance > std::numeric_limits<int>::max() ) {
        return false;
    }
    if( u.world() == nullptr || u.world()->primary_avatar() == nullptr || &u != &u.world()->u() ) {
        const bool opening = conversation && u.has_native_player_control() &&
                             conversation->request_remote_trade( { _( "Reward" ), false } );
        if( require_trade && !opening ) {
            return false;
        }
    }
    if( !claimed ) {
        miss->commit_generic_reward_claim();
        p.opinion_of( u.getID() ).owed = static_cast<int>( balance );
    }
    if( u.world() != nullptr && u.world()->primary_avatar() != nullptr && &u == &u.world()->u() ) {
        npc_trading::trade( p, 0, _( "Reward" ) );
    }
    return true;
}

} // namespace

bool clear_mission_for_character( npc &p, Character &u, mission *miss, dialogue *d,
                                  bool update_legacy_selection )
{
    const character_action_guard u_guard( u );
    const character_action_guard p_guard( p );
    if( !u_guard || !p_guard ||
        !is_assigned_chatbin_mission_for( p, u.getID(), miss ) ) {
        return false;
    }
    if( miss->in_progress() && !miss->is_complete( p.getID(), u ) ) {
        return false;
    }
    const mission_selection_identity identity = identify_mission( miss );
    const scoped_mission_operation_guard op_guard( identity );
    if( !op_guard ) {
        return false;
    }
    const auto it = std::find( p.chatbin.missions_assigned.begin(),
                               p.chatbin.missions_assigned.end(), miss );
    if( it == p.chatbin.missions_assigned.end() ) {
        return false;
    }
    p.chatbin.missions_assigned.erase( it );
    if( !miss->has_failed() && miss->has_follow_up() ) {
        const mission_type_id follow_up_type = miss->get_follow_up();
        if( follow_up_type.is_valid() ) {
            mission *follow_up = p.world()->missions()->reserve_new(
                                     follow_up_type, p.getID() );
            if( !u_guard || !p_guard ) {
                return false;
            }
            if( follow_up != nullptr ) {
                p.add_new_mission( follow_up );
            }
        }
    }
    mission *next_selected = nullptr;
    for( mission *candidate : p.chatbin.missions_assigned ) {
        if( is_assigned_chatbin_mission_for( p, u.getID(), candidate ) ) {
            next_selected = candidate;
            break;
        }
    }
    if( next_selected == nullptr ) {
        for( mission *candidate : p.chatbin.missions ) {
            if( is_available_chatbin_mission( p, candidate ) ) {
                next_selected = candidate;
                break;
            }
        }
    }
    if( d != nullptr ) {
        if( p.chatbin.mission_selected == miss ) {
            p.chatbin.mission_selected = nullptr;
        }
        d->actor( true )->select_mission( next_selected );
        talk_effect_t::update_missions( *d );
    } else if( update_legacy_selection ) {
        p.chatbin.mission_selected = next_selected;
    }
    return true;
}

talk_function::teach_domain selected_training_domain( const dialogue &conversation, const npc &p )
{
    talk_function::teach_domain domain;
    if( conversation.has_beta && conversation.const_actor( true )->has_chosen_training() ) {
        const const_talker *actor = conversation.const_actor( true );
        domain.skill = actor->chosen_training_skill();
        domain.style = actor->chosen_training_style();
        domain.spell = actor->chosen_training_spell();
        domain.prof = actor->chosen_training_proficiency();
    } else {
        domain.skill = p.chatbin.skill;
        domain.style = p.chatbin.style;
        domain.spell = p.chatbin.dialogue_spell;
        domain.prof = p.chatbin.proficiency;
    }
    return domain;
}

void assign_selected_mission( dialogue &d )
{
    Character *u = resolve_dialogue_character( d, false );
    npc *p = resolve_dialogue_npc( d, true );
    if( u == nullptr || p == nullptr || !d.has_beta ) {
        return;
    }
    assign_mission_for_character( *p, *u, d.actor( true )->selected_mission(), &d );
}

void succeed_selected_mission( dialogue &d )
{
    Character *u = resolve_dialogue_character( d, false );
    npc *p = resolve_dialogue_npc( d, true );
    if( u == nullptr || p == nullptr || !d.has_beta ) {
        return;
    }
    succeed_mission_for_character( *p, *u, d.actor( true )->selected_mission(), &d );
}

void fail_selected_mission( dialogue &d )
{
    Character *u = resolve_dialogue_character( d, false );
    npc *p = resolve_dialogue_npc( d, true );
    if( u == nullptr || p == nullptr || !d.has_beta ) {
        return;
    }
    fail_mission_for_character( *p, *u, d.actor( true )->selected_mission(), &d );
}

void clear_selected_mission( dialogue &d )
{
    Character *u = resolve_dialogue_character( d, false );
    npc *p = resolve_dialogue_npc( d, true );
    if( u == nullptr || p == nullptr || !d.has_beta ) {
        return;
    }
    clear_mission_for_character( *p, *u, d.actor( true )->selected_mission(), &d );
}

bool reward_selected_mission( dialogue &d, bool require_trade )
{
    Character *u = resolve_dialogue_character( d, false );
    npc *p = resolve_dialogue_npc( d, true );
    if( u == nullptr || p == nullptr || !d.has_beta ) {
        return false;
    }
    return reward_mission_for_character( *p, *u, d.actor( true )->selected_mission(), &d,
                                         require_trade );
}

void add_mission_for_dialogue( dialogue &d, const mission_type_id &mission_id )
{
    if( !participants_live( d ) || !d.has_beta || !mission_id.is_valid() ) {
        return;
    }
    d.actor( true )->add_mission( mission_id );
    if( participants_live( d ) ) {
        talk_effect_t::update_missions( d );
    }
}

void finish_mission_by_type_for_dialogue( dialogue &d, const mission_type_id &mission_id,
        const bool success, const int step )
{
    Character *u = resolve_dialogue_character( d, false );
    if( u == nullptr || !mission_id.is_valid() ) {
        return;
    }
    const character_action_guard u_guard( *u );
    if( !u_guard ) {
        return;
    }
    const std::vector<mission *> missions = u->get_active_missions();
    for( mission *miss : missions ) {
        if( !is_live_mission( miss ) ||
            miss->get_assigned_player_id() != u->getID() ||
            miss->has_succeeded() || miss->has_failed() ||
            miss->mission_id() != mission_id ) {
            continue;
        }
        const mission_selection_identity identity = identify_mission( miss );
        const scoped_mission_operation_guard op_guard( identity );
        if( !op_guard ) {
            return;
        }
        if( step >= 0 ) {
            miss->step_complete( step );
        } else if( success ) {
            miss->wrap_up( *u );
        } else {
            miss->fail( *u );
        }
        break;
    }
    if( u_guard && participants_live( d ) ) {
        talk_effect_t::update_missions( d );
    }
}

void remove_active_mission_by_type_for_dialogue( dialogue &d, const mission_type_id &mission_id )
{
    Character *u = resolve_dialogue_character( d, false );
    if( u == nullptr || !mission_id.is_valid() ) {
        return;
    }
    const character_action_guard u_guard( *u );
    if( !u_guard ) {
        return;
    }
    const std::vector<mission *> missions = u->get_active_missions();
    for( mission *miss : missions ) {
        if( !is_live_mission( miss ) ||
            miss->get_assigned_player_id() != u->getID() ||
            miss->mission_id() != mission_id ) {
            continue;
        }
        ccb::domains::character::remove_active_mission( *u,  *miss );
        break;
    }
    if( u_guard && participants_live( d ) ) {
        talk_effect_t::update_missions( d );
    }
}


} // namespace mission_dialogue

void talk_function::nothing( npc & )
{
}

void talk_function::assign_mission( npc &p )
{
    mission_dialogue::assign_mission_for_character(
        p, p.world()->player(),
        p.chatbin.mission_selected, nullptr );
}

void talk_function::mission_success( npc &p )
{
    mission_dialogue::succeed_mission_for_character(
        p, p.world()->player(),
        p.chatbin.mission_selected, nullptr );
}

void talk_function::mission_failure( npc &p )
{
    mission_dialogue::fail_mission_for_character(
        p, p.world()->player(),
        p.chatbin.mission_selected, nullptr );
}

void talk_function::clear_mission( npc &p )
{
    mission_dialogue::clear_mission_for_character(
        p, p.world()->player(),
        p.chatbin.mission_selected, nullptr );
}

void talk_function::mission_reward( npc &p )
{
    mission *miss = p.chatbin.mission_selected;
    if( miss == nullptr ) {
        debugmsg( "Called mission_reward with null mission" );
        return;
    }
    mission_dialogue::reward_mission_for_character(
        p, p.world()->player(), miss );
}

void talk_function::lead_to_safety( npc &p )
{
    lead_to_safety( p, p.world()->player() );
}

void talk_function::lead_to_safety( npc &p, Character &u )
{
    cata_assert( u.world() != nullptr && u.world()->missions() != nullptr );
    mission *reach_safety_mission = u.world()->missions()->reserve_new(
                                        mission_type_id( "MISSION_REACH_SAFETY" ),
                                        character_id() );
    reach_safety_mission->assign( u );
    p.goal = reach_safety_mission->get_target();
    p.set_attitude( NPCATT_LEAD );
}
