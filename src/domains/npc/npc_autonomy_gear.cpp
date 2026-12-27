#include "domains/map/map.h"
#include "domains/npc/npc.h"

#include <algorithm>
#include <vector>

#include "activities/activity_type.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character_attire.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/field_type.h"
#include "domains/character/stomach.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/map/map_selector.h"
#include "domains/items/pocket_type.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/items/visitable.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"


namespace
{
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );

int units_of( const item &it )
{
    return it.count_by_charges() ? std::max( 0, it.charges ) : 1;
}

bool same_slot( const npc &who, const item &a, const item &b )
{
    if( ccb::domains::items::get_layer( a ) != ccb::domains::items::get_layer( b ) ) {
        return false;
    }
    for( const bodypart_id &bp : who.get_all_body_parts() ) {
        if( ccb::domains::items::covers( a,  bp ) && ccb::domains::items::covers( b,  bp ) ) {
            return true;
        }
    }
    return false;
}
}


void npc::refresh_autonomous_inventory( bool force )
{
    if( !force && autonomy.inventory_checked != calendar::before_time_starts &&
        calendar::now( world() ) >= autonomy.inventory_checked &&
        calendar::now( world() ) - autonomy.inventory_checked <
        npc_autonomy::cadence( 30_seconds, getID().get_value() ) ) {
        return;
    }
    autonomy.inventory_checked = calendar::now( world() );
    autonomy.quantities.clear();
    autonomy.tool_qualities.clear();
    autonomy.ammunition.clear();
    autonomy.ammo_targets.clear();
    autonomy.food_kcal = 0;
    autonomy.water_quench = 0;
    autonomy.healing_units = 0;
    const bool expedition = is_travelling() || ( assigned_camp &&
                            rl_dist( pos_abs_omt(), *assigned_camp ) > 6 );
    const bool tracks_food = ccb::domains::character::needs_food( *this );
    autonomy.food_target = tracks_food
                           ? npc_autonomy::expedition_stock( std::clamp( ccb::domains::character::get_bmr(
                                   *this ), 1200, 6000 ),
                               expedition )
                           : 0;
    autonomy.water_target = tracks_food ? npc_autonomy::expedition_stock( 240, expedition ) : 0;
    autonomy.healing_target = hp_percentage() < 60 ? 8 : expedition ? 8 : 6;
    autonomy.magazine_target = expedition ? 3 : 2;
    autonomy.air_hazard = false;
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    const map &here = wr->current_map();
    for( const tripoint_bub_ms &p : here.points_in_radius( pos_bub(), 4 ) ) {
        if( here.inbounds( p ) && sees( here, p ) &&
            ( here.get_field_intensity( p, fd_smoke.id() ) > 0 ||
              here.get_field_intensity( p, fd_toxic_gas.id() ) > 0 ||
              here.get_field_intensity( p, fd_tear_gas.id() ) > 0 ) ) {
            autonomy.air_hazard = true;
            break;
        }
    }
    visit_items( [this]( item * node, item * ) {
        const int count = units_of( *node );
        autonomy.quantities[node->typeId()] += count;
        for( const auto &quality : node->type->qualities ) {
            autonomy.tool_qualities[quality.first] = std::max( autonomy.tool_qualities[quality.first],
                    ccb::domains::items::get_quality_nonrecursive( *( node ),  quality.first ) );
        }
        for( const auto &quality : node->type->charged_qualities ) {
            autonomy.tool_qualities[quality.first] = std::max( autonomy.tool_qualities[quality.first],
                    ccb::domains::items::get_quality_nonrecursive( *( node ),  quality.first ) );
        }
        if( node->get_use( "heal" ) ) {
            autonomy.healing_units += std::min( count, 100 );
        } else if( node->is_food() && ccb::domains::character::will_eat( *this,  *node ).success() ) {
            autonomy.food_kcal += std::min( count, 10000 ) *
                                  std::max( 0, ccb::domains::character::compute_effective_nutrients( *this,  *node ).kcal() );
            autonomy.water_quench += std::min( count, 10000 ) *
                                     std::max( 0, node->get_comestible()->quench );
        }
        if( node->is_ammo() ) {
            autonomy.ammunition[node->ammo_type()] += count;
        }
        // visit_items only descends into CONTAINER pockets, not loaded ammunition or wells.
        const auto count_loaded = [this]( const item & holder ) {
            for( const item *rounds : holder.all_items_top( pocket_type::MAGAZINE ) ) {
                if( rounds->is_ammo() ) {
                    autonomy.ammunition[rounds->ammo_type()] += units_of( *rounds );
                }
            }
        };
        count_loaded( *node );
        for( const item *mag : node->all_items_top( pocket_type::MAGAZINE_WELL ) ) {
            if( mag->is_magazine() ) {
                ++autonomy.quantities[mag->typeId()];
                count_loaded( *mag );
            }
        }
        if( node->is_gun() ) {
            for( const ammotype &ammo : node->ammo_types() ) {
                const int capacity = ccb::domains::items::ammo_capacity( *node, ammo, false, world() );
                autonomy.ammo_targets[ammo] = std::max( autonomy.ammo_targets[ammo],
                                                        std::clamp( capacity * ( autonomy.magazine_target + 1 ), 30,
                                                                autonomy.magazine_target == 3 ? 360 : 180 ) );
            }
        }
        return VisitResponse::NEXT;
    } );
    ai_cache.searched_tiles.clear();
}

int npc::autonomous_pickup_quantity( const item &it )
{
    refresh_autonomous_inventory();
    if( ccb::domains::items::is_dangerous( it ) || it.is_corpse() || it.is_filthy() ||
        it.is_medication() ||
        craft_reservation::contains_reserved( world(), it ) ||
        craft_reservation::contains_live_craft( it ) ) {
        // Healing consumables below are explicitly recognized, not arbitrary drugs.
        if( !it.get_use( "heal" ) || ccb::domains::items::is_dangerous( it ) || it.is_filthy() ||
            craft_reservation::contains_reserved( world(), it ) ||
            craft_reservation::contains_live_craft( it ) ) {
            return 0;
        }
    }
    if( it.get_use( "heal" ) ) {
        return std::min( units_of( it ), npc_autonomy::missing_units( autonomy.healing_units,
                         autonomy.healing_target ) );
    }
    if( it.is_food() ) {
        if( !ccb::domains::character::needs_food( *this ) ||
            !ccb::domains::character::will_eat( *this,  it ).success() ) {
            return 0;
        }
        const int food = npc_autonomy::missing_units( autonomy.food_kcal, autonomy.food_target,
                         ccb::domains::character::compute_effective_nutrients( *this,  it ).kcal() );
        const int water = npc_autonomy::missing_units( autonomy.water_quench, autonomy.water_target,
                          it.get_comestible()->quench );
        return std::min( units_of( it ), std::max( food, water ) );
    }
    if( it.is_ammo() ) {
        const auto target = autonomy.ammo_targets.find( it.ammo_type() );
        if( target == autonomy.ammo_targets.end() ) {
            return 0;
        }
        return std::min( units_of( it ), npc_autonomy::missing_units(
                             autonomy.ammunition[it.ammo_type()], target->second ) );
    }
    if( it.is_magazine() ) {
        bool needed = false;
        visit_items( [this, &it, &needed]( item * node, item * ) {
            if( !node->is_gun() || !ccb::domains::items::can_reload_with( *( node ),  it, false ) ) {
                return VisitResponse::NEXT;
            }
            int compatible = 0;
            for( const itype_id &type : ccb::domains::items::magazine_compatible( *( node ) ) ) {
                compatible += autonomy.quantities[type];
            }
            needed = compatible < autonomy.magazine_target;
            return needed ? VisitResponse::ABORT : VisitResponse::NEXT;
        } );
        return needed ? 1 : 0;
    }
    // A second bottle can be useful even if an empty bottle of its type is already carried.
    if( !it.is_armor() ) {
        for( const item *content : it.all_items_top() ) {
            if( ( content->is_food() || content->is_ammo() || content->get_use( "heal" ) ) &&
                autonomous_pickup_quantity( *content ) > 0 ) {
                return 1;
            }
        }
    }
    if( it.is_armor() && !ccb::domains::items::is_pet_armor( it ) &&
        !ccb::domains::items::is_power_armor( it ) ) {
        const double score = autonomous_armor_score( it );
        double existing = 0;
        int worn_copies = 0;
        for( const item_location &old_loc : inventory_.worn.top_items_loc( *this ) ) {
            const item &old = *old_loc;
            worn_copies += old.typeId() == it.typeId() ? 1 : 0;
            if( same_slot( *this, old, it ) ) {
                existing += std::max( 0.0, autonomous_armor_score( old ) );
            }
        }
        return autonomy.quantities[it.typeId()] <= worn_copies &&
               npc_autonomy::worthwhile_upgrade( existing, score ) &&
               can_wear( it, true ).success() ? 1 : 0;
    }
    if( autonomy.quantities[it.typeId()] > 0 ) {
        return 0;
    }
    if( it.is_melee() || it.is_gun() ) {
        const item_location weapon = get_wielded_item();
        const double current = weapon ? ccb::domains::character::evaluate_weapon( *this,  *weapon ) :
                               ccb::domains::character::evaluate_weapon( *this,  null_item_reference() );
        return npc_autonomy::worthwhile_upgrade( current, ccb::domains::character::evaluate_weapon( *this,
                it ) ) &&
               can_wield( it ).success() ? 1 : 0;
    }
    if( it.is_tool() && !it.type->qualities.empty() ) {
        for( const auto &quality : it.type->qualities ) {
            if( autonomy.tool_qualities[quality.first] < ccb::domains::items::get_quality_nonrecursive( it,
                    quality.first ) ) {
                return 1;
            }
        }
    }
    return 0;
}

double npc::autonomous_item_score( const item &it )
{
    if( autonomous_pickup_quantity( it ) <= 0 ) {
        return 0;
    }
    double priority = 40;
    if( it.get_use( "heal" ) ) {
        priority = autonomy.healing_units == 0 ? 100 : 60;
    } else if( it.is_food() ) {
        priority = it.get_comestible()->quench > 0 && autonomy.water_quench == 0 ? 110 : 70;
    } else if( it.is_ammo() || it.is_magazine() ) {
        priority = 80;
    } else if( it.is_armor() ) {
        priority = 50 + std::min( 30.0, autonomous_armor_score( it ) );
    }
    return priority;
}

double npc::autonomous_armor_score( const item &it ) const
{
    if( !it.is_armor() || ccb::domains::items::is_pet_armor( it ) ||
        ccb::domains::items::is_power_armor( it ) || ccb::domains::items::is_dangerous( it ) ) {
        return -1000;
    }
    static const damage_type_id bash( "bash" );
    static const damage_type_id cut( "cut" );
    static const damage_type_id bullet( "bullet" );
    bool ranged_threat = false;
    if( const Creature *enemy = current_target() ) {
        ranged_threat = enemy->wields_gun_item() || enemy->has_flag( mon_flag_RANGED_ATTACKER );
    }
    double protection = 0;
    double warmth = 0;
    double coverage_value = 0;
    for( const bodypart_id &bp : get_all_body_parts( get_body_part_flags::only_main ) ) {
        if( !ccb::domains::items::covers( it,  bp ) ) {
            continue;
        }
        const double coverage = ccb::domains::items::get_coverage( it,  bp ) / 100.0;
        coverage_value += coverage * 2;
        protection += coverage * ( ccb::domains::items::resist( it,  bash, false, bp ) +
                                   ccb::domains::items::resist( it,  cut, false, bp ) +
                                   ccb::domains::items::resist( it,  bullet, false, bp ) * ( ranged_threat ? 2.0 : 1.0 ) );
        const auto temperature = get_part_temp_conv( bp );
        if( temperature < BODYTEMP_COLD ) {
            warmth += coverage * ccb::domains::items::get_warmth( it,  bp ) * 0.4;
        } else if( temperature > BODYTEMP_HOT ) {
            warmth -= coverage * ccb::domains::items::get_warmth( it,  bp ) * 0.5;
        }
    }
    const double storage = std::min( 12.0,
                                     units::to_milliliter( ccb::domains::items::get_volume_capacity( it ) ) / 1000.0 );
    const double environmental = autonomy.air_hazard ? ccb::domains::items::get_env_resist(
                                     it ) * 3.0 : 0.0;
    const double mobility = get_stamina() < get_stamina_max() / 3 ? 1.2 : 0.8;
    return coverage_value + protection * 0.6 + warmth + storage + environmental -
           ccb::domains::items::get_avg_encumber( it,  *this ) * mobility -
           units::to_gram( it.weight() ) / 1500.0 - it.damage_level() * 2.0;
}

bool npc::autonomous_equipment_step()
{
    if( !is_player_ally() || !is_safe() || body_state_.in_vehicle || mind_.activity ||
        in_sleep_state() ) {
        return false;
    }
    int inventory_size = 0;
    visit_items( [&inventory_size]( const item *, const item * ) {
        return ++inventory_size > 512 ? VisitResponse::ABORT : VisitResponse::NEXT;
    } );
    if( inventory_size > 512 ) {
        return false;
    }
    std::map<const item *, item_location> locations;
    for( item_location loc : all_items_loc() ) {
        locations.emplace( &*loc, loc );
    }
    item_location best;
    item_location replace;
    double best_gain = 3;
    int evaluated = 0;
    int skipped = 0;
    visit_items( [this, &best, &replace, &best_gain, &evaluated, &skipped, &locations]( item * node,
    item * ) {
        if( is_worn( *node ) || node->is_favorite || node->is_filthy() || !node->is_armor() ||
            craft_reservation::contains_reserved( world(), *node ) || !node->is_owned_by( *this, true ) ) {
            return VisitResponse::NEXT;
        }
        if( skipped++ < autonomy.equipment_cursor ) {
            return VisitResponse::NEXT;
        }
        if( ++evaluated > 24 ) {
            return VisitResponse::ABORT;
        }
        if( !can_wear( *node, true ).success() ) {
            return VisitResponse::NEXT;
        }
        double old_score = 0;
        item_location old_location;
        int conflicts = 0;
        for( const item_location &old_loc : inventory_.worn.top_items_loc( *this ) ) {
            const item &old = *old_loc;
            if( same_slot( *this, old, *node ) ) {
                ++conflicts;
                old_score += std::max( 0.0, autonomous_armor_score( old ) );
                old_location = item_location( *this, const_cast<item *>( &old ) );
            }
        }
        const double score = autonomous_armor_score( *node ) -
                             autonomous_outfit_penalty( *node, old_location ? &*old_location : nullptr );
        if( !npc_autonomy::worthwhile_upgrade( old_score, score ) || score - old_score <= best_gain ) {
            return VisitResponse::NEXT;
        }
        // The equipment plan dry-runs content migration before detaching anything.
        if( conflicts > 1 || ( old_location && ( old_location->is_favorite ||
                               old_location->has_flag( flag_id( "SPLINT" ) ) ||
                               craft_reservation::contains_reserved( world(), *old_location ) ||
                               !can_takeoff( *old_location ).success() ) ) ) {
            return VisitResponse::NEXT;
        }
        if( old_location ) {
            for( const bodypart_id &bp : get_all_body_parts( get_body_part_flags::only_main ) ) {
                if( ccb::domains::items::get_coverage( *( old_location ),
                                                       bp ) > ccb::domains::items::get_coverage( *( node ),  bp ) + 10 ) {
                    return VisitResponse::NEXT;
                }
            }
            if( ccb::domains::items::get_env_resist( *( old_location ) ) >= 10 &&
                ccb::domains::items::get_env_resist( *( node ) ) < ccb::domains::items::get_env_resist( *
                        ( old_location ) ) ) {
                return VisitResponse::NEXT;
            }
        }
        const auto location = locations.find( node );
        if( location == locations.end() ) {
            return VisitResponse::NEXT;
        }
        best = location->second;
        replace = old_location;
        best_gain = score - old_score;
        return VisitResponse::NEXT;
    } );
    autonomy.equipment_cursor = evaluated > 24 ? autonomy.equipment_cursor + 24 : 0;
    if( !best ) {
        return false;
    }
    autonomy.equipment_cursor = 0;
    return autonomous_plan_equipment( best, replace );
}

namespace
{

int autonomous_weapon_usable_range( const npc &guy, const item &weapon )
{
    if( weapon.is_gun() && ccb::domains::items::ammo_sufficient( weapon, &guy ) &&
        guy.rules.has_flag( ally_rule::use_guns ) &&
        ( !guy.rules.has_flag( ally_rule::use_silent ) || ccb::domains::items::is_silent( weapon ) ) ) {
        return std::max( 1, std::min( ccb::domains::items::gun_range( weapon, &guy ),
                                      guy.confident_shoot_range( weapon,
                                              ccb::domains::character::most_accurate_aiming_method_limit( guy, weapon ) ) ) );
    }
    return std::max( 1, ccb::domains::items::reach_range( weapon, guy ).first );
}

bool score_autonomous_weapon_candidate( npc &guy, const map &here, const tripoint_bub_ms &p,
                                        item &candidate, const item_location &held,
                                        const Creature *target, double current,
                                        double current_combat, int &scored_weapons,
                                        int max_scored_weapons, item_location &best,
                                        double &best_score )
{
    if( ( !candidate.is_gun() && !candidate.is_melee() ) || candidate.active ||
        ccb::domains::items::is_dangerous( candidate ) || candidate.is_favorite ||
        craft_reservation::contains_reserved( here.world(), candidate ) ||
        craft_reservation::contains_live_craft( candidate ) ||
        guy.autonomous_target_reserved( candidate ) || !guy.would_take_that( candidate, p ) ||
        !guy.can_wield( candidate ).success() ) {
        return true;
    }
    item_location location( map_cursor( here, here.get_abs( p ) ), &candidate );
    if( calendar::now( here.world() ) < guy.autonomy.failed_weapon_until &&
        location == guy.autonomy.failed_weapon ) {
        return true;
    }
    if( ++scored_weapons > max_scored_weapons ) {
        return false;
    }
    item prepared;
    int reload_cost = 0;
    const bool ready_gun = candidate.is_gun() &&
                           guy.autonomous_gun_readiness( location, prepared, reload_cost, target != nullptr );
    const item &evaluated = ready_gun ? prepared : candidate;
    const double value = ccb::domains::character::evaluate_weapon( guy, evaluated );
    const int approach = std::max( 0, rl_dist( guy.pos_bub(), p ) - 1 );
    const int cost = location.obtain_cost( guy ) + approach * 200 + reload_cost +
                     ( held ? ccb::domains::character::item_handling_cost( guy, *held ) : 0 );
    if( target && !guy.autonomous_action_window( cost, approach ) ) {
        return true;
    }
    double score = value - current - rl_dist( guy.pos_bub(), p ) * 2.0;
    if( target ) {
        const int range = autonomous_weapon_usable_range( guy, evaluated );
        // Do not value shooting through a wall as an immediate ranged opportunity.
        if( range > 1 && candidate.is_gun() &&
            !here.sees( p, target->pos_bub(), -1 ) ) {
            return true;
        }
        const double opportunity = npc_autonomy::combat_weapon_value( value,
                                   rl_dist( p, target->pos_bub() ), range, cost );
        if( opportunity <= current_combat * 1.15 || opportunity <= 0.0 ) {
            return true;
        }
        score = opportunity - current_combat;
    } else if( !npc_autonomy::worthwhile_upgrade( current, value ) ) {
        return true;
    }
    if( calendar::now( here.world() ) < guy.autonomy.weapon_goal_until &&
        location == guy.autonomy.weapon_goal ) {
        score *= 1.05;
    }
    if( score > best_score ) {
        best = location;
        best_score = score;
    }
    return true;
}

template<typename StepBlockedFn>
bool execute_autonomous_weapon_pickup( npc &guy, const map &here, item_location &best,
                                       const item_location &held, const Creature *target,
                                       bool may_move, const StepBlockedFn &step_blocked )
{
    const auto failed = [&]() {
        guy.autonomy.failed_weapon = best;
        guy.autonomy.failed_weapon_until = calendar::now( here.world() ) + 3_seconds;
        guy.autonomy.weapon_goal = {};
        return false;
    };
    const tripoint_bub_ms destination = best.pos_bub( here );
    if( rl_dist( guy.pos_bub(), destination ) > 1 ) {
        const auto previous_path = guy.path;
        if( !may_move || !guy.update_path( destination, true ) || guy.path.empty() ||
            guy.path.size() > 6 ||
            std::any_of( guy.path.begin(), guy.path.end(), step_blocked ) ) {
            guy.path = previous_path;
            return failed();
        }
        item prepared;
        int reload_cost = 0;
        guy.autonomous_gun_readiness( best, prepared, reload_cost, target != nullptr );
        if( target && !guy.autonomous_action_window( best.obtain_cost( guy ) + reload_cost +
                static_cast<int>( guy.path.size() ) * 200 +
                ( held ? ccb::domains::character::item_handling_cost( guy, *held ) : 0 ),
                static_cast<int>( guy.path.size() ) ) ) {
            guy.path = previous_path;
            return failed();
        }
        guy.autonomy.weapon_goal = best;
        guy.autonomy.weapon_goal_until = calendar::now( here.world() ) + 3_seconds;
        guy.autonomy.reason = _( "正在靠近能应对当前敌人的武器。" );
        guy.autonomous_announce( "weapon", _( "我去拿那把武器，掩护我一下。" ) );
        guy.move_to_next();
        return true;
    }
    // Use the native ground-to-hand transfer: no backpack slot or copied loot stack is needed.
    guy.autonomous_announce( "weapon", _( "我去拿那把武器，掩护我一下。" ) );
    if( !guy.wield( best ) ) {
        return failed();
    }
    guy.autonomy.weapon_goal = {};
    guy.autonomy.reason = _( "正在装备附近更适合当前战斗的武器。" );
    guy.has_new_items = true;
    guy.fetching_item = false;
    guy.wanted_item = {};
    guy.refresh_autonomous_inventory( true );
    return true;
}

} // namespace

bool npc::autonomous_weapon_step()
{
    const Character *leader = follower_leader();
    ccb::sim::WorldRuntime *const wr = world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    if( !leader || !is_player_ally() || attitude != NPCATT_FOLLOW || body_state_.in_vehicle ||
        leader->body_state().in_vehicle ||
        mind_.activity || in_sleep_state() || !rules.has_flag( ally_rule::allow_pick_up ) ||
        !sees( here, *leader ) || rl_dist( pos_bub(), leader->pos_bub() ) > 4 ) {
        return false;
    }
    if( sees_dangerous_field( pos_bub() ) ) {
        return false;
    }
    if( rules.has_flag( ally_rule::forbid_engage ) ||
        rules.engagement == combat_engagement::NONE ) {
        return false;
    }
    const bool may_move = !has_flag( json_flag_CANNOT_MOVE ) &&
                          !rules.has_flag( ally_rule::hold_the_line ) &&
                          rules.engagement != combat_engagement::NO_MOVE &&
                          rules.engagement != combat_engagement::FREE_FIRE;
    const int radius = may_move ? 3 : 1;
    const item_location held = get_wielded_item();
    if( held && ( held->is_favorite ||
                  !ccb::domains::character::can_unwield( *this,  *held ).success() ||
                  craft_reservation::contains_reserved( world(), *held ) ||
                  craft_reservation::contains_live_craft( *held ) ) ) {
        autonomy.weapon_goal = {};
        return false;
    }
    // Rule changes must not reuse an evaluation made with different weapon permissions.
    mind_.cached_info.erase( "weapon_value" );
    const double current = ccb::domains::character::evaluate_weapon( *this,
                           held ? *held : null_item_reference() );
    const Creature *target = current_target();
    if( !target ) {
        for( const auto &weak : ai_cache.hostile_guys ) {
            if( const auto enemy = weak.lock() ) {
                if( enemy->posz() == posz() && !enemy->is_dead_state() && sees( here, *enemy ) &&
                    ( !target || rl_dist( pos_bub(), enemy->pos_bub() ) <
                      rl_dist( pos_bub(), target->pos_bub() ) ) ) {
                    target = enemy.get();
                }
            }
        }
    }
    const int target_distance = target ? rl_dist( pos_bub(), target->pos_bub() ) : 0;
    const double current_combat = npc_autonomy::combat_weapon_value( current, target_distance,
                                  held ? autonomous_weapon_usable_range( *this, *held ) : 1, 0 );
    item_location best;
    double best_score = 0;
    constexpr int max_items_per_tile = 64;
    constexpr int max_scored_weapons = 64;
    int scored_weapons = 0;
    static const zone_type_id no_pickup( "NO_NPC_PICKUP" );
    for( const tripoint_bub_ms &p : closest_points_first( pos_bub(), radius ) ) {
        if( rl_dist( p, leader->pos_bub() ) > 4 || !ccb::domains::maps::accessible_items( here, p ) ||
            !ccb::domains::maps::sees_some_items( here, p, *this ) || !sees( here, p ) ||
            sees_dangerous_field( p ) || is_no_go_position( here.get_abs( p ) ) ||
            ccb::domains::game::check_zone( *wr, no_pickup, p ) ||
            ( p != pos_bub() && !here.clear_path( pos_bub(), p, radius, 1, 100 ) ) ) {
            continue;
        }
        int inspected = 0;
        for( item &candidate : here.i_at( p ) ) {
            if( ++inspected > max_items_per_tile ) {
                break;
            }
            if( !score_autonomous_weapon_candidate( *this, here, p, candidate, held, target, current,
                                                    current_combat, scored_weapons,
                                                    max_scored_weapons, best, best_score ) ) {
                break;
            }
        }
        // A single cluttered tile cannot prevent consideration of other nearby tiles.
        if( scored_weapons >= max_scored_weapons ) {
            break;
        }
    }
    if( !best ) {
        autonomy.weapon_goal = {};
        return false;
    }
    return execute_autonomous_weapon_pickup( *this, here, best, held, target, may_move,
    [this, &here]( const tripoint_bub_ms & p ) {
        return sees_dangerous_field( p ) || is_no_go_position( here.get_abs( p ) );
    } );
}

