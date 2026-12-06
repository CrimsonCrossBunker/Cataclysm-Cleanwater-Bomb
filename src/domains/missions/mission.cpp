#include "domains/missions/mission.h"

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstddef>
#include <istream>
#include <iterator>
#include <list>
#include <memory>
#include <numeric>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/systems/cata_assert.h"
#include "domains/character/character_action_guard.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enum_conversions.h"
#include "domains/missions/mission_split_internal.h"
#include "domains/items/item_group.h"
#include "domains/combat/kill_tracker.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc_lifetime.h"
#include "sim/world/world_session_hooks.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/items/visitable.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

mission mission_type::create( ccb::sim::WorldRuntime &rt, const character_id &npc_id ) const
{
    mission ret;
    ret.uid = ccb::domains::game::assign_mission_id( rt );
    ret.type = this;
    ret.dimension = ccb::domains::game::get_dimension_prefix( rt );
    ret.npc_id = npc_id;
    ret.item_id = item_id;
    ret.item_count = item_count;
    ret.value = value;
    ret.follow_up = follow_up;
    ret.monster_species = monster_species;
    ret.monster_type = monster_type;
    ret.monster_kill_goal = monster_kill_goal;

    struct dialogue d( talker::create( rt.player() ),
                       talker::create( rt.creatures() != nullptr ?
                                       rt.creatures()->find_npc( npc_id ) : nullptr ) );
    time_duration deadline_as_var = deadline.evaluate( d );
    if( deadline_as_var != 0_turns ) {
        ret.deadline = calendar::now( rt ) + deadline_as_var;
    } else {
        ret.deadline = calendar::turn_zero;
    }

    return ret;
}

std::string mission_type::tname() const
{
    return name.translated();
}

namespace
{

std::unordered_set<itype_id> present_mission_items( ccb::sim::WorldRuntime &rt,
        const std::unordered_set<itype_id> &targets )
{
    std::unordered_set<itype_id> result;
    std::unordered_set<itype_id> software_targets;
    for( const itype_id &target : targets ) {
        if( ccb::domains::items::is_software( item( target ) ) ) {
            software_targets.insert( target );
        }
    }

    Character &player_character = rt.u();
    player_character.visit_items( [&]( item * it, item * ) {
        if( targets.count( it->typeId() ) != 0 ) {
            result.insert( it->typeId() );
        }
        return VisitResponse::NEXT;
    } );
    for( const itype_id &target : software_targets ) {
        if( ccb::domains::character::count_softwares( player_character,  target ) > 0 ) {
            result.insert( target );
        }
    }

    if( result.size() == targets.size() ) {
        return result;
    }

    ccb::domains::maps::for_each_visible_item( rt.current_map(), player_character.pos_bub(),
            5,
            &player_character,
    [&]( const item & it ) {
        it.visit_items( [&]( item * child, item * ) {
            if( targets.count( child->typeId() ) != 0 ) {
                result.insert( child->typeId() );
            }
            return VisitResponse::NEXT;
        } );
        for( const item *soft : ccb::domains::items::softwares( it ) ) {
            if( software_targets.count( soft->typeId() ) != 0 ) {
                result.insert( soft->typeId() );
            }
        }
    } );
    return result;
}

} // namespace

mission *mission_store::reserve_new( const mission_type_id &type, const character_id &npc_id )
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr );
    const mission tmp = mission_type::get( type )->create( *rt, npc_id );
    // TODO: Warn about overwrite?
    mission &miss = world_missions[tmp.uid] = tmp;
    miss.bind_world( world() );
    miss.identity_generation_ = issue_mission_identity_generation();
    mission_addresses[&miss] = miss.uid;
    return &miss;
}

mission *mission_store::find( int id, bool ok_missing )
{
    const auto iter = world_missions.find( id );
    if( iter != world_missions.end() ) {
        return &iter->second;
    }
    if( !ok_missing ) {
        dbg( D_ERROR ) << "requested mission with uid " << id << " does not exist";
        debugmsg( "requested mission with uid %d does not exist", id );
    }
    return nullptr;
}

void mission_store::process_all()
{
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr ||
        ( wr->mp_hooks() != nullptr && wr->mp_hooks()->is_client_mode( *wr ) ) ||
        wr->primary_avatar() == nullptr || wr->active_map_context() == nullptr ) {
        return;
    }
    ccb::sim::WorldRuntime &rt = *wr;
    Character &player_character = rt.u();
    std::unordered_set<itype_id> targets;
    for( const auto &e : world_missions ) {
        const mission &miss = e.second;
        if( miss.in_progress() && miss.get_assigned_player_id() == player_character.getID() &&
            !miss.get_npc_id().is_valid() && miss.get_type().goal == MGOAL_FIND_ITEM ) {
            targets.insert( miss.get_item_id() );
        }
    }

    // Activity blocks MGOAL_FIND_ITEM before it searches any items.
    const bool use_item_filter = !targets.empty() && !player_character.mind().activity;
    const std::unordered_set<itype_id> present = use_item_filter ? present_mission_items( rt,
        targets ) :
        std::unordered_set<itype_id>();
    bool item_filter_valid = use_item_filter;

    // Preserve the current iteration order, but callbacks may insert, replace,
    // or erase missions. Never keep an unordered-map iterator across them.
    for( const auto &entry : snapshot_missions() ) {
        mission *miss = find( entry.first, true );
        if( !miss || miss->identity_generation() != entry.second ) {
            continue;
        }
        const bool was_in_progress = miss->in_progress();
        const bool had_pending_effects = miss->failure_effects_pending;
        const bool can_skip_item_check = item_filter_valid && was_in_progress &&
                                         miss->get_assigned_player_id() == player_character.getID() &&
                                         !miss->get_npc_id().is_valid() &&
                                         miss->get_type().goal == MGOAL_FIND_ITEM &&
                                         ( !miss->has_deadline() || calendar::now( world() ) <= miss->get_deadline() ) &&
                                         present.count( miss->get_item_id() ) == 0;
        if( !can_skip_item_check ) {
            miss->process();
        }
        const mission *after = find( entry.first, true );
        // Completion/failure effects may change inventory relevant to later checks.
        if( !after || after->identity_generation() != entry.second ||
            ( was_in_progress && !after->in_progress() ) ||
            ( had_pending_effects && !after->failure_effects_pending ) ) {
            item_filter_valid = false;
        }
    }
}

void mission_store::on_creature_death( Creature &poor_dead_dude )
{
    if( ( world() != nullptr && world()->mp_hooks() != nullptr &&
          world()->mp_hooks()->is_client_mode( *world() ) ) ||
        poor_dead_dude.is_hallucination() ) {
        return;
    }
    monster *mon = dynamic_cast<monster *>( &poor_dead_dude );
    if( mon != nullptr ) {

        std::set<int> quest_ids = mon->mission_ids;
        if( mon->is_nemesis() && quest_ids.empty() ) {
            const ccb::sim::WorldRuntime *const wr = world();
            // Old unbound nemeses predate quest identities on hordes. Only
            // those retain the original local-avatar association.
            if( wr != nullptr && wr->primary_avatar() != nullptr ) {
                for( const auto &entry : world_missions ) {
                    const mission &task = entry.second;
                    if( task.in_progress() && task.type->goal == MGOAL_KILL_NEMESIS &&
                        task.player_id == wr->u().getID() ) {
                        quest_ids.insert( entry.first );
                        break;
                    }
                }
            }
        }
        std::vector<std::pair<int, std::size_t>> affected;
        for( const int mission_id : quest_ids ) {
            const mission *entry = find( mission_id );
            if( entry ) {
                affected.emplace_back( mission_id, entry->identity_generation() );
            }
        }
        // Failure effects may remove this creature or replace another mission.
        // Do not access the creature or its mission set again after calling out.
        for( const auto &identity : affected ) {
            mission *entry = find( identity.first, true );
            if( !entry || entry->identity_generation() != identity.second || !entry->in_progress() ) {
                continue;
            }
            switch( entry->type->goal ) {
                case MGOAL_KILL_NEMESIS:
                    if( entry->type->monster_kill_goal == 1 ) {
                        entry->step_complete( 1 );
                    } else {
                        entry->nemesis_respawn_pending = true;
                        entry->process();
                    }
                    break;
                case MGOAL_FIND_MONSTER:
                    entry->fail();
                    break;
                case MGOAL_KILL_MONSTER:
                    entry->step_complete( 1 );
                    break;
                case MGOAL_KILL_MONSTERS:
                    if( entry->monster_kill_goal-- == 0 ) {
                        entry->step_complete( 1 );
                    }
                    break;
                default:
                    break;
            }
        }
        return;
    }
    const Character *dead_character = poor_dead_dude.as_character();
    if( !dead_character || !dead_character->getID().is_valid() ) {
        return;
    }
    const character_id dead_id = dead_character->getID();
    const bool was_npc = dead_character->counts_as_npc_for_missions();
    const auto affected = snapshot_missions();
    // NPC-backed remote players own quests too. Release the actual dead
    // character's active tasks, never the local avatar's or another player's.
    // Keep the dead character's ledger for native local takeover/history.
    for( const auto &identity : affected ) {
        mission *entry = find( identity.first, true );
        if( entry && entry->in_progress() && entry->player_id == dead_id ) {
            entry->player_id = character_id();
        }
    }
    if( !was_npc ) {
        return;
    }
    for( const auto &identity : affected ) {
        mission *entry = find( identity.first, true );
        if( !entry || entry->identity_generation() != identity.second || !entry->in_progress() ) {
            continue;
        }
        // A failure phase can erase this entry and any later entry. Capture the
        // decision first and perform at most one terminal transition.
        const bool fail_for_death = entry->npc_id == dead_id ||
                                    ( entry->type->goal == MGOAL_RECRUIT_NPC && entry->target_npc_id == dead_id );
        if( entry->type->goal == MGOAL_ASSASSINATE && entry->target_npc_id == dead_id ) {
            entry->step_complete( 1 );
        }
        if( fail_for_death ) {
            entry->fail();
        }
    }
}

bool mission_store::on_creature_fusion( Creature &fuser, Creature &fused )
{
    if( fuser.is_hallucination() || fused.is_hallucination() ) {
        return false;
    }
    monster *mon_fuser = dynamic_cast<monster *>( &fuser );
    if( mon_fuser == nullptr ) {
        debugmsg( "Unimplemented: fuser is not a monster" );
        return false;
    }
    monster *mon_fused = dynamic_cast<monster *>( &fused );
    if( mon_fused == nullptr ) {
        debugmsg( "Unimplemented: fused is not a monster" );
        return false;
    }
    bool mission_transfered = false;
    std::vector<int> mission_ids_to_remove;
    for( const int mission_id : mon_fused->mission_ids ) {
        const mission *const found_mission = find( mission_id );
        if( !found_mission ) {
            debugmsg( "invalid mission id %d", mission_id );
            continue;
        }
        const mission_type *const type = found_mission->type;
        if( type->goal == MGOAL_KILL_MONSTER || type->goal == MGOAL_KILL_MONSTERS ) {
            // the fuser has to be killed now!
            mon_fuser->mission_ids.emplace( mission_id );
            mission_ids_to_remove.push_back( mission_id );
            mission_transfered = true;
        }
    }
    for( const int mission_id : mission_ids_to_remove ) {
        mon_fused->mission_ids.erase( mission_id );
    }
    return mission_transfered;
}

void mission::on_talk_with_npc( const character_id &npc_id )
{
    switch( type->goal ) {
        case MGOAL_TALK_TO_NPC:
            // If our goal is to talk to this npc, and we haven't yet completed a step for this
            // mission, then complete a step.
            if( npc_id == target_npc_id && step == 0 ) {
                step_complete( 1 );
            }
            break;
        default:
            break;
    }
}

mission *mission_store::reserve_random( const mission_origin origin, const tripoint_abs_omt &p,
                                        const character_id &npc_id )
{
    const mission_type_id type = mission_type::get_random_id( origin, p, world() );
    if( type.is_null() ) {
        return nullptr;
    }
    return reserve_new( type, npc_id );
}

Character *mission::assigned_character() const
{
    if( !player_id.is_valid() ) {
        return nullptr;
    }
    ccb::sim::WorldRuntime *const wr = world();
    if( wr == nullptr || wr->primary_avatar() == nullptr ) {
        return nullptr;
    }
    Character &local = wr->u();
    if( local.getID() == player_id ) {
        return local.is_dead_state() ? nullptr : &local;
    }
    npc *owner = wr->creatures() != nullptr ? wr->creatures()->find_npc( player_id ) : nullptr;
    if( !owner || owner->is_dead() || !wr->creatures()->shared_from( *owner ) ) {
        return nullptr;
    }
    if( wr->npc_lifetimes() == nullptr ) {
        return nullptr;
    }
    // Registry entries are weak: an active NPC need not already have a held
    // reference. Confirm native loading before tracking, and never reactivate
    // an explicitly retired incarnation.
    const npc_lifetime active = wr->npc_lifetimes()->track_active( *owner );
    return active.resolve( *wr->npc_lifetimes() ) == owner ? owner : nullptr;
}

void mission::assign( Character &u )
{
    if( !u.getID().is_valid() || player_id == u.getID() ) {
        return;
    }
    if( player_id.is_valid() ) {
        debugmsg( "tried to assign mission %d to player, but mission is already assigned to %d",
                  uid, player_id.get_value() );
        return;
    }
    const character_action_guard owner( u );
    if( !owner ) {
        return;
    }
    if( world() == nullptr && u.world() != nullptr ) {
        bind_world( u.world() );
    }
    player_id = u.getID();
    ccb::domains::character::on_mission_assignment( u,  *this );
    if( status != mission_status::yet_to_start ) {
        return;
    }
    const int mission_id = uid;
    const std::size_t generation = identity_generation_;
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : u.world();
    const auto live = [&]() {
        auto *const store = rt != nullptr ? rt->missions() : nullptr;
        const mission *current = store != nullptr ? store->find( mission_id, true ) : nullptr;
        return owner && current == this && current->identity_generation() == generation;
    };
    const kill_statistics &kills = ccb::domains::character::get_kill_statistics( u );
    if( type->goal == MGOAL_KILL_MONSTER_TYPE && monster_type != mtype_id::NULL_ID() ) {
        kill_count_to_reach = kills.kill_count( monster_type ) + monster_kill_goal;
    } else if( type->goal == MGOAL_KILL_MONSTER_SPEC ) {
        kill_count_to_reach = kills.kill_count( monster_species ) + monster_kill_goal;
    }
    dialogue d( talker::create( u ),
                talker::create( ( rt != nullptr && rt->creatures() != nullptr ) ?
                                rt->creatures()->find_npc( npc_id ) : nullptr ) );
    const time_duration deadline_as_var = type->deadline.evaluate( d );
    if( !live() ) {
        return;
    }
    deadline = deadline_as_var != 0_turns ? calendar::now( world() ) + deadline_as_var :
               calendar::turn_zero;
    // Publish the transition before arbitrary phase callbacks: reentrant
    // completion must not be overwritten by a late in_progress assignment.
    status = mission_status::in_progress;
    const auto start_phase = type->start;
    if( start_phase ) {
        start_phase( this, u );
    }
    if( !live() ) {
        return;
    }
    ccb::sim::scripting::domain_script_port( rt ).dispatch_native_hook(
    "on_mission_start", {
        { "mission", ccb::sim::scripting::DomainCallbackMission { mission_id, generation } }
    } );
}

void mission::fail()
{
    if( has_failed() || has_succeeded() ) {
        return;
    }
    if( Character *owner = assigned_character() ) {
        fail( *owner );
    } else {
        status = mission_status::failure;
        nemesis_respawn_pending = false;
        deadline = calendar::now( world() );
        // The owner may be disconnected/unloaded. Persist the phase instead of
        // applying that character's penalties or scripts to the local avatar.
        failure_effects_pending = true;
    }
}

void mission::fail( Character &player_character )
{
    if( player_character.getID() != player_id || has_failed() || has_succeeded() ) {
        return;
    }
    status = mission_status::failure;
    nemesis_respawn_pending = false;
    deadline = calendar::now( world() );
    failure_effects_pending = true;
    finish_failure( player_character );
}

void mission::finish_failure( Character &who )
{
    const character_action_guard owner( who );
    if( !failure_effects_pending || who.getID() != player_id || !owner ) {
        return;
    }
    const int mission_id = uid;
    const std::size_t generation = identity_generation_;
    const auto fail_phase = type->fail;
    // Consume before calling out: a repeated process() or saved result cannot
    // replay a partially executed phase.
    failure_effects_pending = false;
    ccb::domains::character::on_mission_finished( who,  *this );
    if( fail_phase ) {
        fail_phase( this, who );
    }
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : who.world();
    auto *const store = rt != nullptr ? rt->missions() : nullptr;
    const mission *current = store != nullptr ? store->find( mission_id, true ) : nullptr;
    if( !owner || current != this || current->identity_generation() != generation ) {
        return;
    }
    ccb::sim::scripting::domain_script_port( rt ).dispatch_native_hook(
    "on_mission_end", {
        { "mission", ccb::sim::scripting::DomainCallbackMission { mission_id, generation } },
        { "success", false }
    } );
}

void mission::set_target_to_mission_giver()
{
    const ccb::sim::WorldRuntime *const wr = world();
    const npc *giver = ( wr != nullptr && wr->creatures() != nullptr ) ?
                       wr->creatures()->find_npc( npc_id ) : nullptr;
    if( giver != nullptr ) {
        target = giver->pos_abs_omt();
    } else {
        target = tripoint_abs_omt::invalid;
    }
}

