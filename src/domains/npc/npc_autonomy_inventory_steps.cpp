#include "domains/npc/npc_autonomy_inventory_internal.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character_attire.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/systems/game_constants.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/npc/npc_autonomy.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"

namespace
{

using ccb::internal::npc_autonomy_inventory_split::accessible_source;
using ccb::internal::npc_autonomy_inventory_split::spare_quantity;
using ccb::internal::npc_autonomy_inventory_split::team_transfer_quantity;

std::map<const item *, item_location> bounded_locations( npc &who )
{
    int count = 0;
    who.visit_items( [&count]( const item *, const item * ) {
        return ++count > 512 ? VisitResponse::ABORT : VisitResponse::NEXT;
    } );
    std::map<const item *, item_location> result;
    if( count <= 512 ) {
        for( item_location loc : who.all_items_loc() ) {
            result.emplace( &*loc, loc );
        }
    }
    return result;
}

} // namespace

item::reload_option npc::autonomous_reload_option( const item_location &base, bool combat )
{
    if( !base ) {
        return {};
    }
    std::vector<item::reload_option> options;
    list_ammo( base, options, false );
    item::reload_option best;
    for( item::reload_option &opt : options ) {
        // Planning and execution use the same carried, accessible ammunition.
        if( !opt || !accessible_source( *this, opt.ammo ) || opt.target->is_favorite ||
            !opt.target->is_owned_by( *this, true ) ||
            ( opt.ammo->is_magazine() &&
              opt.ammo->ammo_remaining() <= opt.target->ammo_remaining() ) ) {
            continue;
        }
        if( combat && opt.ammo->is_ammo() && opt.target->ammo_remaining() == 0 ) {
            opt.qty( std::min( opt.qty(), std::max( 1, ccb::domains::items::ammo_required( *( base ) ) ) ) );
        }
        const bool ready = opt.ammo->is_magazine() && opt.ammo->ammo_remaining() > 0;
        const bool best_ready = best && best.ammo->is_magazine() && best.ammo->ammo_remaining() > 0;
        if( !best || ( ready != best_ready ? ready : opt.moves() < best.moves() ) ) {
            best = opt;
        }
    }
    return best;
}

bool npc::autonomous_gun_readiness( const item_location &gun, item &prepared,
                                    int &move_cost, bool combat )
{
    move_cost = 0;
    if( !gun || !gun->is_gun() || !rules.has_flag( ally_rule::use_guns ) ||
        ( rules.has_flag( ally_rule::use_silent ) && !ccb::domains::items::is_silent( *( gun ) ) ) ) {
        return false;
    }
    prepared = *gun;
    if( ccb::domains::items::ammo_sufficient( prepared,  this ) ) {
        return true;
    }
    const item::reload_option opt = autonomous_reload_option( gun, combat );
    if( !opt || ( opt.target != gun &&
                  &*opt.target != ccb::domains::items::magazine_current( *( gun ) ) ) ||
        opt.ammo->ammo_current().is_null() ) {
        return false;
    }
    const int rounds = opt.ammo->is_magazine() ? opt.ammo->ammo_remaining() : opt.qty();
    // This copy only estimates readiness; native reload consumes the actual ammunition later.
    prepared.ammo_set( opt.ammo->ammo_current(), rounds );
    move_cost = std::max( 1, opt.moves() );
    return ccb::domains::items::ammo_sufficient( prepared,  this );
}

bool npc::autonomous_carried_weapon_step()
{
    if( !is_player_ally() || attitude != NPCATT_FOLLOW || mind_.activity || body_state_.in_vehicle ||
        in_sleep_state() || sees_dangerous_field( pos_bub() ) ||
        rules.has_flag( ally_rule::forbid_engage ) ||
        rules.engagement == combat_engagement::NONE ) {
        return false;
    }
    const Creature *target = current_target();
    const ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    for( const auto &weak : ai_cache.hostile_guys ) {
        if( const auto enemy = weak.lock() ) {
            if( !enemy->is_dead_state() && enemy->posz() == posz() && sees( here, *enemy ) &&
                ( !target || rl_dist( pos_bub(), enemy->pos_bub() ) <
                  rl_dist( pos_bub(), target->pos_bub() ) ) ) {
                target = enemy.get();
            }
        }
    }
    if( !target ) {
        return false;
    }
    const item_location held = get_wielded_item();
    if( held && ( held->is_favorite ||
                  !ccb::domains::character::can_unwield( *this,  *held ).success() ||
                  craft_reservation::contains_reserved( world(), *held ) ||
                  craft_reservation::contains_live_craft( *held ) ) ) {
        return false;
    }
    const int distance = rl_dist( pos_bub(), target->pos_bub() );
    const auto range = [this]( const item & weapon ) {
        return weapon.is_gun() && ccb::domains::items::ammo_sufficient( weapon,  this ) ?
               std::max( 1, confident_shoot_range( weapon,
                         ccb::domains::character::most_accurate_aiming_method_limit( *this,  weapon ) ) ) :
               std::max( 1, ccb::domains::items::reach_range( weapon,  *this ).first );
    };
    mind_.cached_info.erase( "weapon_value" );
    const double current = npc_autonomy::combat_weapon_value(
                               ccb::domains::character::evaluate_weapon( *this,  held ? *held : null_item_reference() ), distance,
                               held ? range( *held ) : 1, 0 );
    const auto locations = bounded_locations( *this );
    item_location best;
    double best_score = current * 1.15;
    for( const auto &entry : locations ) {
        const item_location &loc = entry.second;
        if( loc == held || ( calendar::now( world() ) < autonomy.failed_weapon_until &&
                             loc == autonomy.failed_weapon ) ||
            !loc->is_gun() || !ccb::domains::items::ammo_sufficient( *( loc ),  this ) ||
            !accessible_source( *this, loc ) || !can_wield( *loc ).success() ||
            !rules.has_flag( ally_rule::use_guns ) ||
            ( rules.has_flag( ally_rule::use_silent ) && !ccb::domains::items::is_silent( *( loc ) ) ) ) {
            continue;
        }
        const int cost = loc.obtain_cost( *this ) + ( held ? ccb::domains::character::item_handling_cost(
                             *this,  *held ) : 0 );
        if( !autonomous_action_window( cost ) ) {
            continue;
        }
        const double score = npc_autonomy::combat_weapon_value( ccb::domains::character::evaluate_weapon(
                                 *this,  *loc ),
                             distance, range( *loc ), cost );
        if( score > best_score ) {
            best = loc;
            best_score = score;
        }
    }
    if( !best ) {
        return false;
    }
    if( !wield( best ) ) {
        autonomy.failed_weapon = best;
        autonomy.failed_weapon_until = calendar::now( world() ) + 3_seconds;
        return false;
    }
    autonomy.weapon_goal = {};
    autonomy.reason = _( "正在换用随身携带、适合当前距离的枪械。" );
    autonomous_announce( "weapon", _( "我换上枪来掩护你。" ) );
    return true;
}

bool npc::autonomous_reload_step()
{
    if( !autonomous_maintenance_allowed() || !rules.has_flag( ally_rule::use_guns ) ||
        mind_.activity || in_sleep_state() || body_state_.in_vehicle ||
        sees_dangerous_field( pos_bub() ) ) {
        return false;
    }
    const bool combat = !is_safe() || !ai_cache.hostile_guys.empty();
    if( combat && ( attitude != NPCATT_FOLLOW ||
                    rules.has_flag( ally_rule::forbid_engage ) ||
                    rules.engagement == combat_engagement::NONE ) ) {
        return false;
    }
    const auto locations = bounded_locations( *this );
    std::vector<item_location> guns;
    const item_location held = get_wielded_item();
    if( held && held->is_gun() && accessible_source( *this, held ) &&
        ( !rules.has_flag( ally_rule::use_silent ) || ccb::domains::items::is_silent( *( held ) ) ) ) {
        guns.push_back( held );
    }
    for( const auto &entry : locations ) {
        const item_location &loc = entry.second;
        if( loc != held && loc->is_gun() && accessible_source( *this, loc ) &&
            ( !rules.has_flag( ally_rule::use_silent ) || ccb::domains::items::is_silent( *( loc ) ) ) ) {
            guns.push_back( loc );
        }
    }
    std::vector<item_location> targets = guns;
    for( const auto &entry : locations ) {
        const item_location &loc = entry.second;
        if( loc->is_magazine() && accessible_source( *this, loc ) &&
        std::any_of( guns.begin(), guns.end(), [&loc]( const item_location & gun ) {
        return ccb::domains::items::can_reload_with( *( gun ),  *loc, false );
        } ) ) {
            targets.push_back( loc );
        }
    }
    for( const item_location &base : targets ) {
        int required_rounds = std::max( 1, ccb::domains::items::ammo_required( *( base ) ) );
        if( combat && base->is_magazine() ) {
            required_rounds = 0;
            for( const item_location &gun : guns ) {
                if( ccb::domains::items::can_reload_with( *( gun ),  *base, false ) ) {
                    const int required = std::max( 1, ccb::domains::items::ammo_required( *( gun ) ) );
                    required_rounds = required_rounds == 0 ? required : std::min( required_rounds, required );
                }
            }
            if( required_rounds == 0 ) {
                continue;
            }
        }
        if( combat && ( ( base->is_gun() && ccb::domains::items::ammo_sufficient( *( base ),  this ) ) ||
                        ( base->is_magazine() && base->ammo_remaining() >= required_rounds ) ||
                        ( held && held->is_gun() && ccb::domains::items::ammo_sufficient( *( held ),  this ) ) ) ) {
            continue;
        }
        item::reload_option opt = autonomous_reload_option( base, combat );
        if( !opt ) {
            continue;
        }
        if( combat && opt.ammo->is_ammo() ) {
            const int needed = std::max( 1, required_rounds - opt.target->ammo_remaining() );
            opt.qty( needed );
            if( opt.qty() + opt.target->ammo_remaining() < required_rounds ) {
                continue;
            }
        }
        const int cost = std::max( 1, opt.moves() );
        int followup_cost = 100 + ( held ? ccb::domains::character::item_handling_cost( *this,
                                    *held ) : 0 );
        if( base->is_gun() && base != held ) {
            followup_cost += base.obtain_cost( *this );
        }
        if( combat && base->is_magazine() ) {
            // A filled spare is not useful until it is inserted into a compatible gun.
            int insertion = -1;
            for( const item_location &gun : guns ) {
                if( ccb::domains::items::can_reload_with( *( gun ),  *base, false ) ) {
                    const int moves = ccb::domains::character::item_reload_cost( *this,  *gun, *base, 1 ) +
                                      ( gun == held ? 0 : gun.obtain_cost( *this ) );
                    insertion = insertion < 0 ? moves : std::min( insertion, moves );
                }
            }
            if( insertion < 0 ) {
                continue;
            }
            followup_cost += insertion;
        }
        if( combat && !autonomous_action_window( cost + followup_cost ) ) {
            continue;
        }
        autonomous_announce( "reload", _( "我先准备弹药，再掩护你。" ) );
        if( ccb::domains::items::reload( *( opt.target ),  *this, opt.ammo, opt.qty(),
                                         opt.pocket_index ) ) {
            mod_moves( -cost );
            body_state_.recoil = MAX_RECOIL;
            invalidate_range_cache();
            has_new_items = true;
            mind_.cached_info.erase( "weapon_value" );
            mind_.cached_info.erase( "reloadables" );
            refresh_autonomous_inventory( true );
            autonomy.reason = _( "正在利用敌人接近前的空隙准备弹药。" );
            return true;
        }
    }
    return false;
}

bool npc::autonomous_organize_step()
{
    if( calendar::now( world() ) - autonomy.pockets_checked <
        npc_autonomy::cadence( 1_minutes, getID().get_value() ) ) {
        return false;
    }
    autonomy.pockets_checked = calendar::now( world() );
    const auto locations = bounded_locations( *this );
    int examined = 0;
    visit_items( [this, &examined, &locations]( item * node, item * ) {
        if( ++examined > 128 ) {
            return VisitResponse::ABORT;
        }
        if( ( !node->is_ammo() && !node->get_use( "heal" ) ) || node->is_favorite || node->active ||
            ccb::domains::items::is_dangerous( *( node ) ) ||
            craft_reservation::contains_reserved( world(), *node ) ||
            craft_reservation::contains_live_craft( *node ) || !node->is_owned_by( *this, true ) ) {
            return VisitResponse::NEXT;
        }
        const auto location = locations.find( node );
        if( location == locations.end() ) {
            return VisitResponse::NEXT;
        }
        item_location source = location->second;
        if( !accessible_source( *this, source ) || !source.has_parent() ||
            !source.parent_pocket() || source.parent_pocket()->sealed() ||
            source.parent_pocket()->settings.was_edited() ) {
            return VisitResponse::NEXT;
        }
        const auto target = ccb::domains::character::best_pocket( *this,  *node, node );
        if( !target.second || !is_worn( *target.first ) || target.second == source.parent_pocket() ||
            source.eventually_contains( target.first ) ) {
            return VisitResponse::NEXT;
        }
        const int old_cost = source.obtain_cost( *this );
        const int new_cost = ccb::domains::character::item_handling_cost( *this,  *node, true,
                             target.second->moves() );
        if( old_cost < new_cost + 50 ) {
            return VisitResponse::NEXT;
        }
        autonomy.plan = {};
        autonomy.plan.task = npc_autonomy_task::organize;
        autonomy.plan.source = source;
        autonomy.plan.target = target.first;
        autonomy.plan.target_required = true;
        autonomy.plan.work_required = std::max( 1,
                                                old_cost + ccb::domains::items::insert_cost( *( target.first ),  *node ) );
        autonomy.plan.expires = calendar::now( world() ) + 5_minutes;
        return VisitResponse::ABORT;
    } );
    return autonomous_continue_plan();
}

namespace
{
bool try_plan_supply_share( npc &who, const item &part, const item_location &source,
                            std::vector<npc *> &recipients )
{
    const auto urgency = [&part]( npc & other ) {
        if( part.get_use( "heal" ) ) {
            return other.autonomous_care_priority( other ) +
                   ( other.autonomy.healing_units == 0 ? 100 : 0 );
        }
        if( part.is_food() ) {
            const int thirst = part.get_comestible()->quench > 0 ? other.get_thirst() : 0;
            const int hunger = ccb::domains::character::compute_effective_nutrients( other, part ).kcal() > 0 ?
                               other.get_hunger() : 0;
            return std::max( thirst, hunger );
        }
        return part.is_ammo() && other.autonomy.ammunition[part.ammo_type()] == 0 ? 100 : 0;
    };
    std::stable_sort( recipients.begin(), recipients.end(), [&urgency]( npc * a, npc * b ) {
        return urgency( *a ) > urgency( *b );
    } );
    for( npc *other : recipients ) {
        const int need = team_transfer_quantity( who, *other, part );
        if( need <= 0 ) {
            continue;
        }
        item transfer( part );
        if( transfer.count_by_charges() ) {
            transfer.charges = need;
        }
        if( !other->can_add( transfer, nullptr, false ) ) {
            continue;
        }
        who.autonomy.plan = {};
        who.autonomy.plan.task = npc_autonomy_task::share;
        who.autonomy.plan.source = source;
        who.autonomy.plan.recipient = other->getID();
        who.autonomy.plan.quantity = need;
        who.autonomy.plan.work_required = std::max( 1, source.obtain_cost( who, need ) +
                                          ccb::domains::character::item_handling_cost( *other, transfer ) );
        who.autonomy.plan.expires = calendar::now( who.world() ) + 1_minutes;
        return true;
    }
    return false;
}

template<typename DangerFn>
bool try_plan_supply_deposit( npc &who, map &here, ccb::sim::WorldRuntime *wr, const item &node,
                              item &part, const item_location &source,
                              const DangerFn &sees_danger )
{
    const int deposit_quantity = spare_quantity( who, node );
    if( deposit_quantity <= 0 ) {
        return false;
    }
    if( part.count_by_charges() ) {
        part.charges = deposit_quantity;
    }
    if( wr->zones() == nullptr ) {
        return false;
    }
    zone_manager &zones = *wr->zones();
    const faction_id &fac_id = who.identity().fac_id;
    const zone_type_id type = zones.get_near_zone_type_for_item( part, who.pos_abs(), 1, fac_id );
    if( type.is_null() ) {
        return false;
    }
    const auto destinations = zones.get_near( type, who.pos_abs(), 1, &part, fac_id );
    for( const tripoint_bub_ms &p : here.points_in_radius( who.pos_bub(), 1 ) ) {
        if( destinations.count( here.get_abs( p ) ) == 0 || here.veh_at( p ) ||
            !here.can_put_items( p ) || sees_danger( p ) || !who.sees( here, p ) ) {
            continue;
        }
        who.autonomy.plan = {};
        who.autonomy.plan.task = npc_autonomy_task::deposit;
        who.autonomy.plan.source = source;
        who.autonomy.plan.destination = here.get_abs( p );
        who.autonomy.plan.quantity = deposit_quantity;
        who.autonomy.plan.work_required = std::max( 1, source.obtain_cost( who, deposit_quantity ) +
                                          ccb::domains::character::item_handling_cost( who, part ) );
        who.autonomy.plan.expires = calendar::now( who.world() ) + 1_minutes;
        return true;
    }
    return false;
}
} // namespace

bool npc::autonomous_supply_step()
{
    if( !is_player_ally() || attitude != NPCATT_FOLLOW || !is_safe() || body_state_.in_vehicle ||
        mind_.activity || in_sleep_state() || sees_dangerous_field( pos_bub() ) ||
        calendar::now( world() ) - autonomy.supplies_checked <
        npc_autonomy::cadence( 10_seconds, getID().get_value() ) ) {
        return false;
    }
    autonomy.supplies_checked = calendar::now( world() );
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    std::vector<npc *> recipients;
    if( wr->creatures() != nullptr ) {
        for( npc &other : wr->creatures()->all_npcs() ) {
            if( rules.has_flag( ally_rule::share_supplies ) &&
                &other != this && is_autonomy_teammate( other ) && !other.is_dead() &&
                !other.body_state().in_vehicle &&
                other.is_safe() && other.rules.has_flag( ally_rule::share_supplies ) &&
                rl_dist( pos_bub(), other.pos_bub() ) <= 3 && sees( here, other ) ) {
                other.refresh_autonomous_inventory();
                recipients.push_back( &other );
            }
        }
    }
    const auto locations = bounded_locations( *this );
    int examined = 0;
    visit_items( [this, wr, &here, &recipients, &examined, &locations]( item * node, item * ) {
        if( ++examined > 128 ) {
            return VisitResponse::ABORT;
        }
        if( is_worn( *node ) || ( get_wielded_item() && &*get_wielded_item() == node ) ||
            !node->made_of_from_type( phase_id::SOLID ) ||
            !ccb::domains::items::empty_container( *( node ) ) ) {
            return VisitResponse::NEXT;
        }
        const int spare = spare_quantity( *this, *node, true );
        if( spare <= 0 ) {
            return VisitResponse::NEXT;
        }
        item part( *node );
        if( part.count_by_charges() ) {
            part.charges = spare;
        }
        const auto location = locations.find( node );
        if( location == locations.end() ) {
            return VisitResponse::NEXT;
        }
        item_location source = location->second;
        if( !accessible_source( *this, source ) ) {
            return VisitResponse::NEXT;
        }
        if( try_plan_supply_share( *this, part, source, recipients ) ) {
            return VisitResponse::ABORT;
        }
        if( try_plan_supply_deposit( *this, here, wr, *node, part, source,
        [this]( const tripoint_bub_ms & p ) {
        return sees_dangerous_field( p );
        } ) ) {
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    return autonomous_continue_plan();
}
