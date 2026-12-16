#include "domains/missions/mission.h"

#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cstddef>
#include <functional>
#include <iterator>
#include <list>
#include <memory>
#include <numeric>
#include <set>
#include <utility>

#include "domains/systems/cata_assert.h"
#include "domains/character/character_action_guard.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_chatbin.h"
#include "domains/game/world_ops.h"
#include "item.h"
#include "domains/npc/npc.h"
#include "domains/items/item_group.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/creatures/monster.h"
#include "domains/npc/npc_lifetime.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/items/visitable.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/submap.h"
#include "sim/world/world_runtime.h"


static const efftype_id effect_pet( "pet" );
static const efftype_id effect_run( "run" );

static monster *find_mission_monster( const ccb::sim::WorldRuntime *const wr, const int uid )
{
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return nullptr;
    }
    for( Creature &critter : wr->creatures()->all_creatures() ) {
        if( monster *const mon = critter.as_monster(); mon && mon->mission_ids.count( uid ) ) {
            return mon;
        }
    }
    return nullptr;
}

static bool missing_kill_monster_target_cleared( const mission &miss,
        const Character &player_character )
{
    const ccb::sim::WorldRuntime *const wr =
        miss.world() != nullptr ? miss.world() : player_character.world();
    const tripoint_abs_omt target_omt = miss.get_target();
    if( wr == nullptr || wr->primary_map() == nullptr || wr->creatures() == nullptr ||
        target_omt.is_invalid() ||
        rl_dist( player_character.pos_abs_omt().xy(), target_omt.xy() ) > 5 ) {
        return false;
    }
    const map &primary = *wr->primary_map();
    const tripoint_abs_sm base_sm = project_to<coords::sm>( target_omt );
    const point_rel_sm base_rel = base_sm.xy() - primary.get_abs_sub().xy();
    for( int dy = 0; dy < 2; ++dy ) {
        for( int dx = 0; dx < 2; ++dx ) {
            const tripoint_rel_sm gp( base_rel.x() + dx, base_rel.y() + dy, target_omt.z() );
            if( !primary.grid_view().inbounds_grid( gp.x(), gp.y(), gp.z() ) ) {
                return false;
            }
            const submap *const sm = primary.get_submap_at_grid( gp );
            if( sm == nullptr || sm->last_touched == calendar::turn_zero ) {
                return false;
            }
            for( const spawn_point &sp : sm->spawns ) {
                if( sp.mission_id == miss.get_id() ) {
                    return false;
                }
            }
        }
    }
    for( Creature &critter : wr->creatures()->all_creatures() ) {
        const monster *const mon = critter.as_monster();
        if( mon == nullptr || mon->is_dead() ) {
            continue;
        }
        if( mon->mission_ids.count( miss.get_id() ) ||
            ( mon->friendly == 0 && mon->pos_abs_omt() == target_omt ) ) {
            return false;
        }
    }
    return true;
}

void mission::step_complete( const int _step )
{
    step = _step;
    switch( type->goal ) {
        case MGOAL_FIND_ITEM:
        case MGOAL_FIND_ITEM_GROUP:
        case MGOAL_FIND_MONSTER:
        case MGOAL_ASSASSINATE:
        case MGOAL_KILL_MONSTER:
        case MGOAL_KILL_MONSTERS:
        case MGOAL_COMPUTER_TOGGLE:
        case MGOAL_TALK_TO_NPC:
            // Go back and report.
            set_target_to_mission_giver();
            break;
        default:
            //Suppress warnings
            break;
    }
}

void mission::wrap_up()
{
    if( Character *owner = assigned_character() ) {
        wrap_up( *owner );
    }
}

static void collect_item_group_matches( std::vector<item *> &items,
                                        const item_group_id &grp_type, std::map<itype_id, int> &matches,
                                        const itype_id &required_container, const itype_id &actual_container,
                                        const bool specific_container_required )
{
    for( item *itm : items ) {
        const bool correct_container = ( required_container == actual_container ) ||
                                       !specific_container_required;
        const bool item_in_group = item_group::group_contains_item( grp_type, itm->typeId() );

        if( item_in_group && correct_container ) {
            std::map<itype_id, int>::iterator it = matches.find( itm->typeId() );
            if( it != matches.end() ) {
                it->second = ( it->second ) + 1;
            } else {
                matches.insert( std::make_pair( itm->typeId(), 1 ) );
            }
        }

        if( itm->is_container() && !ccb::domains::items::is_container_empty( *(itm) ) ) {
            std::list<item *> content_list = itm->all_items_top();
            std::vector<item *> content;
            std::transform(
                content_list.begin(), content_list.end(),
                std::back_inserter( content ),
            []( item * p ) {
                return p;
            } );

            collect_item_group_matches(
                content, grp_type, matches,
                required_container, itm->typeId(), specific_container_required );
        }
    }
}

static bool consume_mission_find_item_group( Character &player_character,
        const mission_type &mtype, const std::function<bool()> &live )
{
    temp_crafting_inventory tmp_inv = player_character.crafting_inventory();
    std::vector<item *> items;
    tmp_inv.dump( items );
    const item_group_id grp_type = mtype.group_id;
    const itype_id container = mtype.container_id;
    const bool specific_container_required = !container.is_null();

    std::map<itype_id, int> matches;
    collect_item_group_matches(
        items, grp_type, matches,
        container, itype_id::NULL_ID(), specific_container_required );

    std::vector<item_comp> comps;
    comps.reserve( matches.size() );
    for( const std::pair<const itype_id, int> &cnt : matches ) {
        comps.emplace_back( cnt.first, cnt.second );
    }

    player_character.consume_items( comps );
    if( !live() ) {
        return false;
    }

    if( mtype.remove_container ) {
        std::vector<item_comp> container_comp;
        const itype_id target_container =
            !mtype.empty_container.is_null() ? mtype.empty_container : container;
        container_comp.emplace_back( target_container, mtype.item_count );
        player_character.consume_items( container_comp );
        if( !live() ) {
            return false;
        }
    }
    return true;
}

void mission::wrap_up( Character &player_character )
{
    if( player_character.getID() != player_id || has_failed() || has_succeeded() ) {
        return;
    }
    const character_action_guard owner( player_character );
    if( !owner ) {
        return;
    }
    const int mission_id = uid;
    const std::size_t generation = identity_generation_;
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() : player_character.world();
    const auto live = [&]() {
        auto *const store = rt != nullptr ? rt->missions() : nullptr;
        const mission *current = store != nullptr ? store->find( mission_id, true ) : nullptr;
        return owner && current == this && current->identity_generation() == generation;
    };

    status = mission_status::success;
    nemesis_respawn_pending = false;
    ccb::domains::character::on_mission_finished( player_character, *this );
    std::vector<item_comp> comps;
    switch( type->goal ) {
        case MGOAL_FIND_ITEM_GROUP:
            if( !consume_mission_find_item_group( player_character, *type, live ) ) {
                return;
            }
            break;

        case MGOAL_FIND_ITEM: {
            const item item_sought( type->item_id );
            if( ccb::domains::items::is_software( item_sought ) ) {
                int consumed = 0;
                while( consumed < item_count ) {
                    const bool consumed_item =
                        ccb::domains::character::consume_software_container( player_character, type->item_id );
                    if( !live() ) {
                        return;
                    }
                    if( consumed_item ) {
                        consumed++;
                    } else {
                        debugmsg( "Tried to consume more software %s than available", type->item_id.c_str() );
                        break;
                    }
                }
            } else {
                comps.emplace_back( type->item_id, item_count );
                player_character.consume_items( comps );
                if( !live() ) {
                    return;
                }
            }
        }
        break;
        case MGOAL_FIND_ANY_ITEM:
            ccb::domains::character::remove_mission_items( player_character, uid );
            break;
        case MGOAL_FIND_MONSTER: {
            if( monster *found_monster = find_mission_monster( rt, uid ) ) {
                found_monster->mission_ids.erase( uid );
                found_monster->remove_effect( effect_pet );
                found_monster->remove_effect( effect_run );
                found_monster->friendly = 0;
                found_monster->morale = 100;
            }
        }
        break;
        default:
            //Suppress warnings
            break;
    }

    if( !live() ) {
        return;
    }
    // Tracks completion/failure
    deadline = calendar::now( world() );
    const auto end_phase = type->end;
    if( end_phase ) {
        end_phase( this, player_character );
    }
    if( !live() ) {
        return;
    }
    ccb::sim::scripting::active_domain_script_port( world() ).dispatch_native_hook(
    "on_mission_end", {
        {
            "mission",
            ccb::sim::scripting::DomainCallbackMission {
                uid, identity_generation_
            }
        },
        { "success", true }
    } );
}

bool mission::is_complete( const character_id &_npc_id ) const
{
    if( Character *owner = assigned_character() ) {
        return is_complete( _npc_id, *owner );
    }
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->primary_avatar() != nullptr );
    return !is_assigned() && is_complete( _npc_id, wr->u() );
}

namespace
{

bool check_mission_find_item_goal( const itype_id &item_id, const int item_count,
                                   const character_id &mission_npc_id,
                                   const character_id &_npc_id, Character &player_character )
{
    if( mission_npc_id.is_valid() && mission_npc_id != _npc_id ) {
        return false;
    }
    if( player_character.mind().activity ) {
        return false;
    }
    item item_sought( item_id );
    ccb::sim::WorldRuntime *const wr = player_character.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    int found_quantity = 0;
    const bool charges = item_sought.count_by_charges();
    const bool software = ccb::domains::items::is_software( item_sought );
    auto count_items = [&item_id, item_count, &found_quantity, charges, software]( const item & i ) {
        if( software ) {
            for( const item *soft : ccb::domains::items::softwares( i ) ) {
                if( soft->typeId() == item_id ) {
                    found_quantity++;
                }
            }
        }
        if( charges ) {
            found_quantity += i.charges_of( item_id, item_count - found_quantity );
        } else {
            found_quantity += i.amount_of( item_id, false, item_count - found_quantity );
        }
    };
    ccb::domains::maps::for_each_visible_item( here, player_character.pos_bub(), 5, &player_character,
    [&]( const item & it ) {
        if( found_quantity < item_count ) {
            count_items( it );
        }
    } );
    if( software ) {
        found_quantity += ccb::domains::character::count_softwares( player_character, item_id );
    }
    if( charges ) {
        return player_character.charges_of( item_id ) + found_quantity >= item_count;
    }
    return player_character.amount_of( item_id ) + found_quantity >= item_count;
}

bool check_mission_condition_goal( const mission_type &type, const character_id &mission_npc_id,
                                   const character_id &_npc_id, Character &player_character )
{
    std::unique_ptr<talker> beta;
    std::vector<mission *> miss;
    if( mission_npc_id.is_valid() || type.origins.empty() || type.origins.size() != 1 ||
        type.origins.front() != mission_origin::ORIGIN_GAME_START ) {
        if( mission_npc_id != _npc_id ) {
            return false;
        }
        const ccb::sim::WorldRuntime *const wr = player_character.world();
        npc *n = ( wr != nullptr && wr->creatures() != nullptr ) ?
                 wr->creatures()->find_npc( _npc_id ) : nullptr;
        if( n == nullptr ) {
            return false;
        }
        beta = talker::create( *n );
        for( mission *m : n->chatbin.missions_assigned ) {
            if( m->get_assigned_player_id() == player_character.getID() ) {
                miss.emplace_back( m );
            }
        }
    } else {
        for( mission *m : player_character.get_active_missions() ) {
            if( m->mission_id() == type.id ) {
                miss.emplace_back( m );
            }
        }
    }
    dialogue cc( talker::create( player_character ), std::move( beta ) );
    cc.missions_assigned = std::move( miss );

    return type.test_goal_condition( cc );
}

} // namespace

bool mission::is_complete( const character_id &_npc_id,
                           Character &player_character ) const
{
    if( ( is_assigned() && player_id != player_character.getID() ) || has_failed() ) {
        return false;
    }
    if( status == mission_status::success ) {
        return true;
    }

    switch( type->goal ) {
        case MGOAL_GO_TO: {
            const tripoint_abs_omt cur_pos = player_character.pos_abs_omt();
            return rl_dist( cur_pos, target ) <= 1;
        }

        case MGOAL_GO_TO_TYPE: {
            const ccb::sim::WorldRuntime *const wr =
                world() != nullptr ? world() : player_character.world();
            cata_assert( wr != nullptr && wr->overmaps() != nullptr );
            overmapbuffer &omb = *wr->overmaps();
            const oter_id cur_ter = omb.ter( player_character.pos_abs_omt() );
            return ( cur_ter->get_type_id() == oter_type_str_id( type->target_id.str() ) );
        }

        case MGOAL_FIND_ITEM_GROUP: {
            temp_crafting_inventory tmp_inv = player_character.crafting_inventory();
            std::vector<item *> items = std::vector<item *>();
            tmp_inv.dump( items );
            item_group_id grp_type = type->group_id;
            itype_id container = type->container_id;
            bool specific_container_required = !container.is_null();

            std::map<itype_id, int> matches = std::map<itype_id, int>();
            get_all_item_group_matches(
                items, grp_type, matches,
                container, itype_id::NULL_ID(), specific_container_required );

            int total_match = std::accumulate( matches.begin(), matches.end(), 0,
            []( const std::size_t previous, const std::pair<const itype_id, std::size_t> &p ) {
                return static_cast<int>( previous + p.second );
            } );

            if( total_match >= ( type->item_count ) ) {
                return true;
            }
        }
        return false;

        case MGOAL_FIND_ITEM:
            return check_mission_find_item_goal( type->item_id, item_count, npc_id, _npc_id,
                                                 player_character );

        case MGOAL_FIND_ANY_ITEM:
            return ccb::domains::character::has_mission_item( player_character, uid ) &&
                   ( !npc_id.is_valid() || npc_id == _npc_id );

        case MGOAL_FIND_MONSTER:
            if( npc_id.is_valid() && npc_id != _npc_id ) {
                return false;
            }
            return find_mission_monster( world() != nullptr ? world() : player_character.world(),
                                         uid ) != nullptr;

        case MGOAL_RECRUIT_NPC: {
            const ccb::sim::WorldRuntime *const wr =
                world() != nullptr ? world() : player_character.world();
            npc *p = ( wr != nullptr && wr->creatures() != nullptr ) ?
                     wr->creatures()->find_npc( target_npc_id ) : nullptr;
            return p != nullptr && p->get_attitude() == NPCATT_FOLLOW;
        }

        case MGOAL_RECRUIT_NPC_CLASS: {
            const ccb::sim::WorldRuntime *const wr =
                world() != nullptr ? world() : player_character.world();
            cata_assert( wr != nullptr && wr->overmaps() != nullptr );
            overmapbuffer &omb = *wr->overmaps();
            const auto npcs = omb.get_npcs_near( player_character.pos_abs_sm(), 100 );
            for( const auto &npc : npcs ) {
                if( npc->myclass == recruit_class && npc->get_attitude() == NPCATT_FOLLOW ) {
                    return true;
                }
            }
            return false;
        }

        case MGOAL_FIND_NPC:
            return npc_id == _npc_id;

        case MGOAL_TALK_TO_NPC:
        case MGOAL_ASSASSINATE:
        case MGOAL_KILL_MONSTERS:
        case MGOAL_KILL_NEMESIS:
        case MGOAL_COMPUTER_TOGGLE:
            return step >= 1;

        case MGOAL_KILL_MONSTER:
            return step >= 1 ||
                   missing_kill_monster_target_cleared( *this, player_character );

        case MGOAL_KILL_MONSTER_TYPE:
            return ccb::domains::character::get_kill_statistics( player_character ).kill_count( monster_type ) >=
                   kill_count_to_reach;

        case MGOAL_KILL_MONSTER_SPEC:
            return ccb::domains::character::get_kill_statistics( player_character ).kill_count( monster_species ) >=
                   kill_count_to_reach;

        case MGOAL_CONDITION:
            return check_mission_condition_goal( *type, npc_id, _npc_id, player_character );

        default:
            return false;
    }
}

void mission::get_all_item_group_matches( std::vector<item *> &items,
        item_group_id &grp_type, std::map<itype_id, int> &matches,
        const itype_id &required_container, const itype_id &actual_container,
        bool &specific_container_required )
{
    collect_item_group_matches(
        items, grp_type, matches,
        required_container, actual_container, specific_container_required );
}

