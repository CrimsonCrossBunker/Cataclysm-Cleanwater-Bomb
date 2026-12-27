#include "domains/npc/npc_autonomy_inventory_internal.h"

#include <algorithm>
#include <list>
#include <unordered_set>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character_attire.h"
#include "domains/map/clzones.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "domains/items/visitable.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

namespace
{
// Plan on copies only. Never detach belongings until all capacity checks pass.
item *corresponding_item( const item &original, item &copy, const item *wanted, int depth = 0 )
{
    if( &original == wanted ) {
        return &copy;
    }
    if( depth >= 32 ) {
        return nullptr;
    }
    const auto originals = original.all_items_top();
    const auto copies = copy.all_items_top();
    auto c = copies.begin();
    for( const item *o : originals ) {
        if( c == copies.end() ) {
            break;
        }
        if( item *found = corresponding_item( *o, **c, wanted, depth + 1 ) ) {
            return found;
        }
        ++c;
    }
    return nullptr;
}

bool store_directly( const ccb::sim::WorldRuntime *world, item &container, const item &payload )
{
    auto pockets = ccb::domains::items::get_container_pockets( container );
    std::stable_sort( pockets.begin(), pockets.end(), []( const item_pocket * a,
    const item_pocket * b ) {
        return a->settings.priority() > b->settings.priority();
    } );
    for( item_pocket *p : pockets ) {
        if( !p->sealed() && !p->settings.is_disabled( world ) && p->settings.accepts_item( payload ) &&
            p->can_contain( payload ).success() && p->insert_item( payload ).success() ) {
            container.on_contents_changed();
            return true;
        }
    }
    return false;
}

bool bounded_contents( const item &root )
{
    int count = 0;
    root.visit_items( [&count]( const item *, const item * ) {
        return ++count > 256 ? VisitResponse::ABORT : VisitResponse::NEXT;
    } );
    return count <= 256;
}

bool pack_retired( npc &who, item &prepared, item &retired, const item *avoid,
                   bool &retired_inside, int &cost )
{
    const auto cargo = retired.all_items_top( pocket_type::CONTAINER );
    if( cargo.size() > 128 ) {
        return false;
    }
    for( const item_pocket *pocket : ccb::domains::items::get_container_pockets( retired ) ) {
        if( !pocket->empty() && ( pocket->sealed() || !pocket->settings.is_unloadable() ||
                                  pocket->settings.was_edited() ) ) {
            return false;
        }
    }
    for( const item *it : cargo ) {
        const int insertion_cost = ccb::domains::items::insert_cost( prepared,  *it );
        if( ccb::domains::items::is_dangerous( *( it ) ) || ccb::domains::items::has_link_data( *( it ) ) ||
            !store_directly( who.world(), prepared, *it ) ) {
            return false;
        }
        cost += ccb::domains::character::item_handling_cost( who,  *it, true,
                ccb::domains::items::obtain_cost( retired,  *it ) ) +
                ccb::domains::character::item_handling_cost( who,  *it, true, insertion_cost );
    }
    retired.get_contents().clear_pockets_if( []( const item_pocket & p ) {
        return p.is_type( pocket_type::CONTAINER );
    } );
    retired.on_contents_changed();
    const int storage_cost = ccb::domains::items::insert_cost( prepared,  retired );
    retired_inside = store_directly( who.world(), prepared, retired );
    cost += ccb::domains::character::item_handling_cost( who,  retired, true,
            retired_inside ? storage_cost : 100 );
    return retired_inside || ccb::domains::character::best_pocket( who,  retired, avoid ).second;
}

bool prepare_outfit( npc &who, const item_location &candidate, const item_location &previous,
                     item &prepared, item &retired, bool &retired_inside, int &cost )
{
    if( !ccb::internal::npc_autonomy_inventory_split::accessible_source( who, candidate ) ||
        who.is_worn( *candidate ) ||
        !candidate->is_owned_by( who, true ) || candidate->is_filthy() ||
        ccb::domains::items::is_dangerous( *( candidate ) ) ||
        ( candidate->count_by_charges() && candidate->charges != 1 ) ||
        craft_reservation::contains_reserved( who.world(), *candidate ) ||
        craft_reservation::contains_live_craft( *candidate ) ||
        !who.can_wear( *candidate, true ).success() ) {
        return false;
    }
    if( !bounded_contents( *candidate ) || ( previous && !bounded_contents( *previous ) ) ) {
        return false;
    }
    prepared = *candidate;
    cost = candidate.obtain_cost( who ) + ccb::domains::character::item_wear_cost( who,  prepared );
    retired_inside = false;
    if( !previous ) {
        return true;
    }
    if( !previous.held_by( who ) || !previous->is_owned_by( who, true ) ||
        !who.is_worn( *previous ) || previous->is_favorite ||
        ccb::domains::items::any_pockets_sealed( *( previous ) ) ||
        ccb::domains::items::has_link_data( *( previous ) ) || previous->active ||
        previous->has_flag( flag_id( "SPLINT" ) ) || !who.can_takeoff( *previous ).success() ||
        craft_reservation::contains_reserved( who.world(), *previous ) ||
        craft_reservation::contains_live_craft( *previous ) ) {
        return false;
    }
    retired = *previous;
    if( item *excluded = corresponding_item( *previous, retired, &*candidate ) ) {
        retired.remove_items_with( [excluded]( const item & it ) {
            return &it == excluded;
        } );
    }
    cost += ccb::domains::character::item_wear_cost( who,  *previous );
    if( !pack_retired( who, prepared, retired, &*previous, retired_inside, cost ) ) {
        return false;
    }
    return npc_autonomy::worthwhile_upgrade( who.autonomous_armor_score( *previous ),
            who.autonomous_armor_score( prepared ) - who.autonomous_outfit_penalty( prepared, &*previous ) );
}

void remove_quantity( item_location source, int quantity )
{
    if( source->count_by_charges() && source->charges > quantity ) {
        source->charges -= quantity;
        source.on_contents_changed();
    } else {
        source.remove_item();
    }
}
} // namespace

namespace ccb::internal::npc_autonomy_inventory_split
{

bool accessible_source( npc &who, item_location loc )
{
    if( !loc || !loc.held_by( who ) || loc->is_favorite ||
        ccb::domains::items::is_dangerous( *( loc ) ) || loc->active ||
        ccb::domains::items::has_link_data( *( loc ) ) || !loc->is_owned_by( who, true ) ||
        craft_reservation::contains_reserved( who.world(), *loc ) ||
        craft_reservation::contains_live_craft( *loc ) ) {
        return false;
    }
    for( int depth = 0; loc.has_parent(); ++depth ) {
        const item_pocket *pocket = loc.parent_pocket();
        if( depth >= 32 || !pocket || !pocket->is_type( pocket_type::CONTAINER ) ||
            pocket->sealed() || !pocket->settings.is_unloadable() ) {
            return false;
        }
        loc = loc.parent_item();
        if( !loc || !loc->is_owned_by( who, true ) || ccb::domains::items::has_link_data( *( loc ) ) ||
            craft_reservation::contains_reserved( who.world(), *loc ) ||
            craft_reservation::contains_live_craft( *loc ) ) {
            return false;
        }
    }
    return true;
}

int spare_quantity( npc &who, const item &it, bool sharing )
{
    who.refresh_autonomous_inventory();
    if( it.is_favorite || ccb::domains::items::is_dangerous( it ) || it.is_filthy() || it.active ||
        !it.is_owned_by( who, true ) || craft_reservation::contains_reserved( who.world(), it ) ||
        craft_reservation::contains_live_craft( it ) ) {
        return 0;
    }
    int spare = 0;
    if( it.get_use( "heal" ) ) {
        spare = who.autonomy.healing_units - ( sharing ?
                                               std::max( 2, who.autonomy.healing_target / 2 ) : who.autonomy.healing_target );
    } else if( it.is_ammo() ) {
        const int target = who.autonomy.ammo_targets[it.ammo_type()];
        spare = who.autonomy.ammunition[it.ammo_type()] - ( sharing ? ( target + 1 ) / 2 : target );
    } else if( ccb::domains::character::needs_food( who ) && it.is_food() &&
               ccb::domains::character::will_eat( who,  it ).success() ) {
        const int kcal = ccb::domains::character::compute_effective_nutrients( who,  it ).kcal();
        const int water = it.get_comestible()->quench;
        spare = it.count_by_charges() ? it.charges : 1;
        if( kcal > 0 ) {
            spare = std::min( spare,
                              std::max( 0, who.autonomy.food_kcal - ( sharing ? who.autonomy.food_target / 2 :
                                        who.autonomy.food_target ) ) / kcal );
        }
        if( water > 0 ) {
            spare = std::min( spare,
                              std::max( 0, who.autonomy.water_quench - ( sharing ? who.autonomy.water_target / 2 :
                                        who.autonomy.water_target ) ) / water );
        }
        if( kcal <= 0 && water <= 0 ) {
            spare = 0;
        }
    }
    return std::clamp( spare, 0, it.count_by_charges() ? it.charges : 1 );
}

int team_transfer_quantity( npc &donor, npc &recipient, const item &it )
{
    int quantity = std::min( spare_quantity( donor, it, true ),
                             recipient.autonomous_pickup_quantity( it ) );
    if( it.get_use( "heal" ) ) {
        quantity = std::min( quantity, npc_autonomy::balanced_units( donor.autonomy.healing_units,
                             recipient.autonomy.healing_units ) );
    } else if( it.is_ammo() ) {
        quantity = std::min( quantity,
                             npc_autonomy::balanced_units( donor.autonomy.ammunition[it.ammo_type()],
                                     recipient.autonomy.ammunition[it.ammo_type()] ) );
    } else if( it.is_food() ) {
        const int kcal = ccb::domains::character::compute_effective_nutrients( donor,  it ).kcal();
        const int water = it.get_comestible()->quench;
        if( kcal > 0 ) {
            quantity = std::min( quantity, npc_autonomy::balanced_units( donor.autonomy.food_kcal,
                                 recipient.autonomy.food_kcal, kcal ) );
        }
        if( water > 0 ) {
            quantity = std::min( quantity, npc_autonomy::balanced_units( donor.autonomy.water_quench,
                                 recipient.autonomy.water_quench, water ) );
        }
    }
    return quantity;
}

} // namespace ccb::internal::npc_autonomy_inventory_split

namespace
{
using ccb::internal::npc_autonomy_inventory_split::accessible_source;
using ccb::internal::npc_autonomy_inventory_split::spare_quantity;
using ccb::internal::npc_autonomy_inventory_split::team_transfer_quantity;
} // namespace

double npc::autonomous_outfit_penalty( const item &candidate, const item *previous )
{
    std::list<item> projected;
    for( const item_location &loc : inventory_.worn.top_items_loc( *this ) ) {
        if( &*loc != previous ) {
            projected.push_back( *loc );
        }
    }
    outfit next( projected );
    std::map<bodypart_id, encumbrance_data> before;
    std::map<bodypart_id, encumbrance_data> after;
    inventory_.worn.item_encumb( before, null_item_reference(), *this );
    next.item_encumb( after, candidate, *this );
    double penalty = 0;
    for( const auto &bp : after ) {
        // Per-item encumbrance is already in the armor score; account for additional layering here.
        penalty += std::max( 0, bp.second.layer_penalty - before[bp.first].layer_penalty ) * 0.8;
        if( bp.second.encumbrance >= 60 && bp.second.encumbrance > before[bp.first].encumbrance ) {
            penalty += ( bp.second.encumbrance - before[bp.first].encumbrance ) * 2.0;
        }
    }
    return penalty;
}

bool npc::autonomous_plan_equipment( item_location candidate, item_location previous )
{
    item prepared;
    item retired;
    bool inside = false;
    int cost = 0;
    if( !prepare_outfit( *this, candidate, previous, prepared, retired, inside, cost ) ) {
        return false;
    }
    autonomy.plan = {};
    autonomy.plan.task = npc_autonomy_task::equipment;
    autonomy.plan.source = candidate;
    autonomy.plan.target = previous;
    autonomy.plan.target_required = static_cast<bool>( previous );
    autonomy.plan.work_required = std::max( 1, cost );
    autonomy.plan.expires = calendar::now( world() ) + 5_minutes;
    autonomy.reason = _( "Preparing a safe equipment and pocket change." );
    return autonomous_continue_plan();
}

namespace
{

void announce_autonomous_plan_start( npc &self, const npc_autonomy_task task )
{
    switch( task ) {
        case npc_autonomy_task::equipment:
            self.autonomous_announce( "equipment", _( "I'll change into more suitable equipment." ) );
            break;
        case npc_autonomy_task::organize:
            self.autonomous_announce( "organize", _( "I'll put my supplies where I can reach them." ) );
            break;
        case npc_autonomy_task::share:
            self.autonomous_announce( "share", _( "I'll pass some spare supplies to our teammate." ) );
            break;
        case npc_autonomy_task::deposit:
            self.autonomous_announce( "deposit", _( "I'll leave the surplus in our storage area." ) );
            break;
        case npc_autonomy_task::none:
            break;
    }
}

std::optional<bool> commit_autonomous_equipment_plan( npc &self, npc_autonomy_plan &plan,
        const int spent )
{
    item prepared;
    item retired;
    bool inside = false;
    int cost = 0;
    if( !prepare_outfit( self, plan.source, plan.target, prepared, retired, inside, cost ) ) {
        plan = {};
        return spent > 0;
    }
    if( cost > plan.work_done ) {
        plan.work_required = cost;
        return true;
    }
    item candidate( *plan.source );
    plan.source.remove_item();
    std::list<item> removed;
    if( plan.target && ( !self.takeoff( plan.target, &removed ) || removed.empty() ) ) {
        self.i_add( candidate );
        plan = {};
        return true;
    }
    prepared = candidate;
    int updated_cost = 0;
    bool ready = true;
    if( !removed.empty() ) {
        retired = removed.front();
        ready = pack_retired( self, prepared, retired, nullptr, inside, updated_cost );
    }
    const auto equipped = ready ? self.wear_item( prepared, false ) : std::nullopt;
    bool committed = equipped.has_value();
    if( committed && !removed.empty() && !inside &&
        !self.try_add( retired, nullptr, nullptr, false ) ) {
        std::list<item> undo;
        self.takeoff( item_location( self, & **equipped ), &undo );
        committed = false;
    }
    if( committed ) {
        self.autonomy.reason = _( "Equipment improved; belongings retained." );
    } else {
        if( !removed.empty() ) {
            if( !self.wear_item( removed.front(), false ) ) {
                self.i_add( removed.front() );
            }
        }
        self.i_add( candidate );
        self.autonomy.reason = _( "Equipment change canceled; belongings restored." );
    }
    self.has_new_items = true;
    return std::nullopt;
}

template<typename DangerousFieldFn>
void commit_autonomous_transfer_plan( npc &self, map &here, npc_autonomy_plan &plan,
                                      DangerousFieldFn &&is_dangerous_field )
{
    self.refresh_autonomous_inventory( true );
    const int quantity = std::min( plan.quantity, spare_quantity( self, *plan.source,
                                   plan.task == npc_autonomy_task::share ) );
    if( quantity <= 0 ) {
        return;
    }
    item part( *plan.source );
    if( part.count_by_charges() ) {
        part.charges = quantity;
    }
    const ccb::sim::WorldRuntime *const wr = self.world() != nullptr ? self.world() : here.world();
    if( plan.task == npc_autonomy_task::share && plan.recipient ) {
        if( wr != nullptr && wr->creatures() != nullptr ) {
            for( npc &other : wr->creatures()->all_npcs() ) {
                if( other.getID() != *plan.recipient || !self.is_autonomy_teammate( other ) ||
                    other.is_dead() || other.body_state().in_vehicle || !other.is_safe() ||
                    !other.rules.has_flag( ally_rule::share_supplies ) ||
                    rl_dist( self.pos_bub(), other.pos_bub() ) > 1 || !self.sees( here, other ) ) {
                    continue;
                }
                other.refresh_autonomous_inventory( true );
                if( team_transfer_quantity( self, other, part ) >= quantity &&
                    other.try_add( part, nullptr, nullptr, false ) ) {
                    remove_quantity( plan.source, quantity );
                    other.refresh_autonomous_inventory( true );
                    self.autonomy.reason = _( "Sharing surplus supplies with a nearby teammate." );
                }
                break;
            }
        }
    } else if( plan.task == npc_autonomy_task::deposit ) {
        if( wr == nullptr || wr->zones() == nullptr ) {
            return;
        }
        const tripoint_bub_ms p = here.get_bub( plan.destination );
        zone_manager &zones = *wr->zones();
        const faction_id &fac = self.identity().fac_id;
        const zone_type_id type = zones.get_near_zone_type_for_item( part, self.pos_abs(), 1, fac );
        const auto destinations = type.is_null() ? std::unordered_set<tripoint_abs_ms>() :
                                  zones.get_near( type, self.pos_abs(), 1, &part, fac );
        if( destinations.count( plan.destination ) != 0 &&
            !here.veh_at( p ) && rl_dist( self.pos_bub(), p ) <= 1 && here.can_put_items( p ) &&
            !is_dangerous_field( p ) && self.sees( here, p ) &&
            !here.add_item_or_charges( p, part ).is_null() ) {
            remove_quantity( plan.source, quantity );
            self.autonomy.reason = _( "Leaving surplus supplies in an authorized storage zone." );
        }
    }
}

} // namespace

bool npc::autonomous_continue_plan()
{
    npc_autonomy_plan &plan = autonomy.plan;
    if( plan.task == npc_autonomy_task::none ) {
        return false;
    }
    if( calendar::now( world() ) > plan.expires || !accessible_source( *this, plan.source ) ||
        ( plan.target_required && ( !plan.target || !plan.target.held_by( *this ) ) ) ||
        is_dead_state() || !autonomous_maintenance_allowed() ) {
        plan = {};
        return false;
    }
    const Character *leader = follower_leader();
    if( !is_safe() || mind_.activity || body_state_.in_vehicle || in_sleep_state() ||
        sees_dangerous_field( pos_bub() ) ) {
        return false;
    }
    const bool external = plan.task == npc_autonomy_task::share ||
                          plan.task == npc_autonomy_task::deposit;
    if( external && attitude != NPCATT_FOLLOW ) {
        plan = {};
        return false;
    }
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( external && ( !leader || leader->body_state().in_vehicle || !sees( here, *leader ) ||
                      rl_dist( pos_bub(), leader->pos_bub() ) > 4 ) ) {
        return false;
    }
    if( plan.task == npc_autonomy_task::share && !rules.has_flag( ally_rule::share_supplies ) ) {
        plan = {};
        return false;
    }
    if( plan.task == npc_autonomy_task::share && plan.recipient ) {
        npc *recipient = nullptr;
        if( wr->creatures() != nullptr ) {
            for( npc &other : wr->creatures()->all_npcs() ) {
                if( other.getID() == *plan.recipient && is_autonomy_teammate( other ) && !other.is_dead_state() &&
                    !other.body_state().in_vehicle && other.is_safe() && sees( here, other ) &&
                    other.rules.has_flag( ally_rule::share_supplies ) &&
                    rl_dist( pos_bub(), other.pos_bub() ) <= 3 ) {
                    recipient = &other;
                    break;
                }
            }
        }
        if( !recipient ) {
            plan = {};
            autonomous_decision_result( "supplies", false );
            return false;
        }
        if( rl_dist( pos_bub(), recipient->pos_bub() ) > 1 ) {
            for( const tripoint_bub_ms &p : here.points_in_radius( recipient->pos_bub(), 1 ) ) {
                if( p == recipient->pos_bub() || p.z() != leader->posz() ||
                    rl_dist( p, leader->pos_bub() ) > 4 ||
                    !here.inbounds( p ) || !ccb::domains::game::is_empty( *wr, p ) ||
                    !could_move_onto( p ) || sees_dangerous_field( p ) ||
                    is_no_go_position( here.get_abs( p ) ) ||
                    !update_path( p, true ) || path.empty() ) {
                    continue;
                }
                if( std::any_of( path.begin(), path.end(), [this, &here]( const auto & step ) {
                return sees_dangerous_field( step ) || is_no_go_position( here.get_abs( step ) );
                } ) ) {
                    continue;
                }
                autonomous_announce( "share", _( "I'll bring you some spare supplies." ) );
                move_to_next();
                return true;
            }
            plan = {};
            autonomous_decision_result( "supplies", false );
            return false;
        }
    }
    const int spent = npc_autonomy::work_slice( moves, plan.work_required, plan.work_done );
    if( spent > 0 && plan.work_done == 0 ) {
        announce_autonomous_plan_start( *this, plan.task );
    }
    mod_moves( -spent );
    plan.work_done += spent;
    if( plan.work_done < plan.work_required ) {
        return spent > 0;
    }
    if( plan.task == npc_autonomy_task::equipment ) {
        if( const std::optional<bool> early = commit_autonomous_equipment_plan( *this, plan, spent ) ) {
            return *early;
        }
    } else if( plan.task == npc_autonomy_task::organize ) {
        if( plan.target && plan.target.held_by( *this ) && is_worn( *plan.target ) &&
            plan.source != plan.target &&
            plan.source.has_parent() && !plan.source.parent_pocket()->settings.was_edited() &&
            !plan.source.eventually_contains( plan.target ) &&
            !craft_reservation::contains_reserved( world(), *plan.source ) &&
            !craft_reservation::contains_live_craft( *plan.source ) ) {
            item_location target = plan.target;
            auto pocket = ccb::domains::items::best_pocket( *target, *plan.source, target, &*plan.source,
                          false, false, false, false, false );
            if( pocket.second && pocket.second != plan.source.parent_pocket() &&
                pocket.second->insert_item( *plan.source ).success() ) {
                target.on_contents_changed();
                plan.source.remove_item();
                autonomy.reason = _( "Moving essential supplies to an accessible pocket." );
            }
        }
    } else {
        commit_autonomous_transfer_plan( *this, here, plan, [this]( const tripoint_bub_ms & p ) {
            return sees_dangerous_field( p );
        } );
    }
    plan = {};
    refresh_autonomous_inventory( true );
    return true;
}
