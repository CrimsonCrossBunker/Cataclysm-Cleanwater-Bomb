#include "npc_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/npc/npc_perception_cache.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

static const activity_id ACT_CRAFT( "ACT_CRAFT" );
static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
static const efftype_id effect_asthma( "asthma" );

bool npc::find_corpse_to_pulp()
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr );
    map &here = rt->current_map();

    if( is_hallucination() ) {
        return false;
    }

    Character &player_character = rt->player();
    if( is_player_ally() ) {
        if( !rules.has_flag( ally_rule::allow_pulp ) ||
            player_character.body_state().in_vehicle ) {
            return false;
        }
        if( rl_dist( pos_bub(), player_character.pos_bub() ) >= mem_combat.engagement_distance ) {
            // don't start to pulp corpses if you're already far from the player.
            return false;
        }
    }

    // Pathing with overdraw can get expensive, limit it
    int path_counter = 4;
    const auto check_tile = [this, rt, &path_counter,
          &here]( const tripoint_bub_ms & p ) -> const item * {
        if( !ccb::domains::maps::sees_some_items( here,  p, *this ) || !sees( here, p ) )
        {
            return nullptr;
        }

        const map_stack items = here.i_at( p );
        const item *found = nullptr;
        for( const item &it : items )
        {
            if( ccb::domains::items::can_revive( it ) ) {
                const mtype &corpse = *ccb::domains::items::get_corpse_mon( it );
                // Same limits as pulp_activity_actor: it refuses acid corpses, and a pulp over
                // 600 seconds needs a confirmation that NPCs always decline.
                if( !ccb::domains::game::can_pulp_acid_corpse( *rt, *this, corpse ) ||
                    ccb::domains::game::calculate_pulpability( *rt, *this, corpse ).time_to_pulp > 600 ) {
                    continue;
                }

                found = &it;
                break;
            }
        }

        if( found != nullptr )
        {
            path_counter--;
            // Only return corpses we can path to
            return update_path( p, false, false ) ? found : nullptr;
        }

        return nullptr;
    };

    const int range = mem_combat.engagement_distance;

    const item *corpse = nullptr;
    if( pulp_location && square_dist( pos_abs(), *pulp_location ) <= range ) {
        corpse = check_tile( here.get_bub( *pulp_location ) );
    }

    // Find the old target to avoid spamming
    const item *old_target = corpse;

    const ccb::domains::npcs::NpcTurnPerceptionCache *const perception_cache =
        ccb::domains::npcs::get_active_npc_perception_cache( rt );
    const bool has_corpses = ( perception_cache != nullptr && perception_cache->active_map == &here )
                             ? perception_cache->has_revivable_corpses
                             : ccb::domains::npcs::map_has_active_special(
                                 here, special_item_type::corpse );
    if( corpse == nullptr && has_corpses ) {
        // If we're following the player, don't wander off to pulp corpses
        const tripoint_bub_ms around = is_walking_with() ? player_character.pos_bub( here ) : pos_bub(
                                           here );
        for( const item_location &location : ccb::domains::maps::get_active_items_in_radius( here,  around,
                range,
                special_item_type::corpse ) ) {
            corpse = check_tile( location.pos_bub( here ) );

            if( corpse != nullptr ) {
                pulp_location = location.pos_abs();
                break;
            }

            if( path_counter <= 0 ) {
                break;
            }
        }
    }

    if( corpse != nullptr && corpse != old_target && is_walking_with() ) {
        std::string talktag = chat_snippets().snip_pulp_zombie.translated();
        parse_tags( talktag, player_character, *this );
        say( string_format( talktag, corpse->tname() ) );
    }

    return corpse != nullptr;
}

bool npc::can_do_pulp()
{
    if( !pulp_location ) {
        return false;
    }

    if( rl_dist( *pulp_location, pos_abs() ) > 1 || pulp_location->z() != posz() ) {
        return false;
    }
    return true;
}

bool npc::do_player_activity()
{
    const character_action_guard lifetime( *this );
    if( !lifetime ) {
        return true;
    }
    const bool mute_activity = mind_.activity.is_null() ? false :
                               mind_.activity.id()->mute_npc_completion_message();
    int old_moves = moves;
    add_msg_debug( debugmode::DF_NPC, "do_player_activity: %s id=%s moves=%d multi=%s",
                   get_name(), mind_.activity ? mind_.activity.id().c_str() : "null", moves,
                   mind_.activity && mind_.activity.is_multi_type() ? "yes" : "no" );
    // the multi-activity types can sometimes cancel the activity, and return without using up any moves.
    // ( when they are setting a destination etc. )
    // normally this isn't a problem, but in the main game loop, if the NPC has a huge backlog of moves;
    // then each of these occurrences will nudge the infinite loop counter up by one.
    // ( even if other move-using things occur inbetween )
    // so here - if no moves are used in a multi-type activity do_turn(), then subtract a nominal amount
    // to satisfy the infinite loop counter.
    const bool multi_type = mind_.activity ? mind_.activity.is_multi_type() : false;
    const int moves_before = moves;
    while( moves > 0 && mind_.activity && !has_destination() ) {
        mind_.activity.do_turn( *this );
        if( !lifetime || !is_active() ) {
            return true;
        }
    }
    if( multi_type && moves == moves_before ) {
        mod_moves( -1 );
    }
    /* if the activity is finished, grab any backlog or change the mission */
    if( !has_destination() && !mind_.activity ) {
        // workaround: auto resuming craft activity may cause infinite loop
        while( !mind_.backlog.empty() && mind_.backlog.front().id() == ACT_CRAFT ) {
            mind_.backlog.pop_front();
        }
        if( !mind_.backlog.empty() ) {
            mind_.activity = mind_.backlog.front();
            mind_.backlog.pop_front();
            current_activity_id = mind_.activity.id();
        } else {
            if( is_player_ally() && attitude == NPCATT_ACTIVITY && !mute_activity ) {
                ccb::sim::messages::push( world(),  m_info, string_format( _( "%s completed the assigned task." ),
                                          disp_name() ) );
            }
            current_activity_id = activity_id::NULL_ID();
            revert_after_activity();
            // if we loaded after being out of the bubble for a while, we might have more
            // moves than we need, so clear them
            set_moves( 0 );
        }
    }
    return moves != old_moves;
}

item *npc::evaluate_best_weapon() const
{
    item_location weapon = get_wielded_item();
    item &weap = weapon ? *weapon : null_item_reference();

    // Check if there's something better to wield
    item *best = &weap;
    double best_value = ccb::domains::character::evaluate_weapon( *this,  weap );

    // To prevent changing to barely better stuff, including quiet inventory maintenance.
    best_value *= std::max<float>( is_player_ally() ? 1.15f : 1.0f,
                                   std::min<float>( 2.0, ai_cache.danger_assessment / 10.0f ) );

    // Fists aren't checked below
    double fist_value = ccb::domains::character::evaluate_weapon( *this,  null_item_reference() );

    if( fist_value > best_value ) {
        best = &null_item_reference();
        best_value = fist_value;
    }

    //Now check through the NPC's inventory for melee weapons, guns, or holstered items
    visit_items( [this, &weap, &best_value, &best]( item * node, item * ) {
        if( craft_reservation::contains_reserved( world(), *node ) ) {
            return VisitResponse::SKIP;
        }
        if( node == &weap ) {
            // Weapon is already evaluated above with danger multiplier.
            // Return NEXT to visit its contents (items inside containers
            // that might be better weapons). CONTAINER pockets only -
            // gun mags/mods are in non-CONTAINER pockets, not visited.
            return VisitResponse::NEXT;
        }
        // only weapons get scored, everything else (including holsters) is descended into.
        // test that before can_wield, which is much more expensive and runs per node
        if( !node->is_melee() && !node->is_gun() ) {
            return VisitResponse::NEXT;
        }
        if( can_wield( *node ).success() ) {
            bool using_same_type_bionic_weapon = ccb::domains::character::is_using_bionic_weapon( *this )
                                                 && node != &weap
                                                 && node->type->get_id() == weap.type->get_id();

            const double weapon_value = ccb::domains::character::evaluate_weapon( *this,  *node );
            if( weapon_value > best_value && !using_same_type_bionic_weapon ) {
                best = const_cast<item *>( node );
                best_value = weapon_value;
            }
            return VisitResponse::SKIP;
        }
        return VisitResponse::NEXT;
    } );

    return best;
}

bool npc::wield_better_weapon()
{
    item_location weapon = get_wielded_item();
    item &weap = weapon ? *weapon : null_item_reference();
    item *best = &weap;

    item *better_weapon = evaluate_best_weapon();

    if( best == better_weapon ) {
        add_msg_debug( debugmode::DF_NPC, "Wielded %s is best at %.1f, not switching",
                       best->type->get_id().str(),
                       ccb::domains::character::evaluate_weapon( *this,  *better_weapon ) );
        return false;
    }

    add_msg_debug( debugmode::DF_NPC, "Wielding %s at value %.1f", better_weapon->type->get_id().str(),
                   ccb::domains::character::evaluate_weapon( *this,  *better_weapon ) );

    // Always returns true, but future proof
    bool wield_success = wield( *better_weapon );
    if( !wield_success ) {
        debugmsg( "NPC failed to wield better weapon %s", better_weapon->tname() );
        return false;
    }
    return true;
}

bool npc::scan_new_items()
{
    add_msg_debug( debugmode::DF_NPC, "%s scanning new items", get_name() );
    if( autonomous_equipment_step() || wield_better_weapon() ) {
        return true;
    } else {
        // Stop "having new items" when you no longer do anything with them
        has_new_items = false;
    }

    return false;
}

static void npc_throw( npc &np, item &it, const tripoint_bub_ms &pos )
{
    add_msg_if_player_sees( np, _( "%1$s throws a %2$s." ), np.get_name(), it.tname() );

    int stack_size = -1;
    if( it.count_by_charges() ) {
        stack_size = it.charges;
        it.charges = 1;
    }
    if( !np.is_hallucination() ) { // hallucinations only pretend to throw
        np.throw_item( pos, it );
    }
    // Throw a single charge of a stacking object.
    if( stack_size == -1 || stack_size == 1 ) {
        np.i_rem( &it );
    } else {
        it.charges = stack_size - 1;
    }
}

namespace
{
item *select_alt_attack_item( npc &actor, const int dist, bool &used_dangerous )
{
    item *used = nullptr;
    const auto check_alt_item = [&used, &used_dangerous, dist, &actor]( item * it ) {
        if( !it ) {
            return;
        }
        const bool dangerous = it->has_flag( flag_NPC_THROW_NOW );
        if( ( !dangerous && used_dangerous ) ||
            ( !dangerous && !it->has_flag( flag_NPC_ALT_ATTACK ) ) ||
            ( !dangerous && ccb::domains::character::throw_range( actor, *it ) < dist ) ||
            ( !dangerous && used != nullptr ) ) {
            return;
        }
        used = it;
        used_dangerous = used_dangerous || dangerous;
    };
    check_alt_item( &*actor.get_wielded_item() );
    const auto inv_all = actor.items_with( [&actor]( const item & itm ) {
        return !craft_reservation::contains_reserved( actor.world(), itm );
    } );
    for( item *it : inv_all ) {
        check_alt_item( it );
    }
    return used;
}
} // namespace

bool npc::alt_attack()
{
    if( ( is_player_ally() && !rules.has_flag( ally_rule::use_grenades ) ) || is_hallucination() ) {
        return false;
    }

    Creature *critter = current_target();
    if( critter == nullptr ) {
        // This function shouldn't be called...
        debugmsg( "npc::alt_attack() called with no target" );
        move_pause();
        return false;
    }

    tripoint_bub_ms tar = critter->pos_bub();

    const int dist = rl_dist( pos_bub(), tar );
    bool used_dangerous = false;
    item *used = select_alt_attack_item( *this, dist, used_dangerous );

    if( used == nullptr ) {
        return false;
    }

    // Are we going to throw this item?
    if( !used->active && used->has_flag( flag_NPC_ACTIVATE ) ) {
        activate_item( *used );
        // Note: intentional lack of return here
        // We want to ignore player-centric rules to avoid carrying live explosives
        // TODO: Non-grenades
    }

    // We are throwing it!
    int conf = confident_throw_range( *used, critter );
    const bool wont_hit = wont_hit_friend( tar, *used, true );
    if( dist <= conf && wont_hit ) {
        npc_throw( *this, *used, tar );
        return true;
    }

    if( wont_hit ) {
        // Within this block, our chosen target is outside of our range
        update_path( tar );
        move_to_next(); // Move towards the target
    }

    // Danger of friendly fire
    if( !wont_hit && !used_dangerous ) {
        // Safe to hold on to, for now
        // Maneuver around player
        avoid_friendly_fire();
        return true;
    }

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    map &here = rt->current_map();
    creature_tracker &creatures = *rt->creatures();
    // We need to throw this live (grenade, etc) NOW! Pick another target?
    for( int dist = 2; dist <= conf; dist++ ) {
        for( const tripoint_bub_ms &pt : here.points_in_radius( pos_bub(), dist ) ) {
            const monster *const target_ptr = creatures.creature_at<monster>( pt );
            int newdist = rl_dist( pos_bub(), pt );
            // TODO: Change "newdist >= 2" to "newdist >= safe_distance(used)"
            if( newdist <= conf && newdist >= 2 && target_ptr &&
                wont_hit_friend( pt, *used, true ) ) {
                // Friendlyfire-safe!
                ai_cache.target = creatures.shared_from( *target_ptr );
                if( !ccb::sim::random::chance( here.world(),  100 ) ) {
                    // Just to prevent infinite loops...
                    if( alt_attack() ) {
                        return true;
                    }
                }
                return false;
            }
        }
    }
    /* If we have reached THIS point, there's no acceptable monster to throw our
     * grenade or whatever at.  Since it's about to go off in our hands, better to
     * just chuck it as far away as possible--while being friendly-safe.
     */
    int best_dist = 0;
    for( int dist = 2; dist <= conf; dist++ ) {
        for( const tripoint_bub_ms &pt : here.points_in_radius( pos_bub(), dist ) ) {
            int new_dist = rl_dist( pos_bub(), pt );
            if( new_dist > best_dist && wont_hit_friend( pt, *used, true ) ) {
                best_dist = new_dist;
                tar = pt;
            }
        }
    }
    /* Even if tar.x/tar.y didn't get set by the above loop, throw it anyway.  They
     * should be equal to the original location of our target, and risking friendly
     * fire is better than holding on to a live grenade / whatever.
     */
    npc_throw( *this, *used, tar );
    return true;
}

void npc::activate_item( item &it )
{
    const int oldmoves = moves;
    if( it.is_tool() || it.is_food() ) {
        it.type->invoke( this, it, pos_bub() );
    }

    if( moves == oldmoves ) {
        // HACK: A hack to prevent debugmsgs when NPCs activate 0 move items
        // while not removing the debugmsgs for other 0 move actions
        moves--;
    }
}

void npc::heal_player( Character &patient )
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->player_view() != nullptr );
    const map &here = rt->current_map();

    // Avoid more than one first aid activity at a time; advance the active one.
    if( Character::has_activity( ACT_FIRSTAID ) ) {
        if( !do_player_activity() ) {
            move_pause();
        }
        return;
    }

    int dist = rl_dist( pos_abs(), patient.pos_abs() );

    if( dist > 1 ) {
        // We need to move to the player
        update_path( patient.pos_bub() );
        move_to_next();
        return;
    }

    viewer &player_view = *rt->player_view();
    // Close enough to heal!
    bool u_see = player_view.sees( here, *this ) || player_view.sees( here, patient );
    if( u_see ) {
        ccb::sim::messages::push( patient.world(),  _( "%1$s starts healing %2$s." ), disp_name(),
                                  patient.disp_name() );
    }

    item &used = get_healing_item( ai_cache.can_heal );
    if( used.is_null() ) {
        debugmsg( "%s tried to heal you but has no healing item", disp_name() );
        move_pause();
        return;
    }
    if( !is_hallucination() ) {
        const int old_moves = moves;
        int charges_used = used.type->invoke( this, used, patient.pos_bub(), "heal" ).value_or( 0 );
        ccb::domains::character::consume_charges( *this,  used, charges_used );
        if( moves == old_moves ) {
            move_pause();
        }
    } else {
        pretend_heal( patient, used );
    }

}

void npc::pretend_heal( Character &patient, item &used )
{
    // you can tell that it's not real by looking at your HP though
    add_msg_if_player_sees( *this, _( "%1$s heals %2$s." ), disp_name(),
                            patient.disp_name() );
    ccb::domains::character::consume_charges( *this,  used,
            1 ); // empty hallucination's inventory to avoid spammming
    mod_moves( -get_speed() ); // consumes moves to avoid infinite loop
}

void npc::heal_self()
{
    if( has_effect( effect_asthma ) ) {
        item *treatment = nullptr;
        std::string iusage = "INHALER";

        const auto filter_use = [this]( const std::string & filter ) -> std::vector<item *> {
            std::vector<item *> inv_filtered = items_with( [this, &filter]( const item & itm )
            {
                return craft_reservation::usable_by_automation( world(), itm ) &&
                ( itm.type->get_use( filter ) != nullptr ) && ccb::domains::items::ammo_sufficient( itm,  nullptr );
            } );
            return inv_filtered;
        };

        const std::vector<item *> inv_inhalers = filter_use( iusage );

        for( item *inhaler : inv_inhalers ) {
            if( treatment == nullptr || treatment->ammo_remaining( ) > inhaler->ammo_remaining( ) ) {
                treatment = inhaler;
            }
        }

        if( treatment == nullptr ) {
            iusage = "OXYGEN_BOTTLE";
            const std::vector<item *> inv_oxybottles = filter_use( iusage );

            for( item *oxy_bottle : inv_oxybottles ) {
                if( treatment == nullptr ||
                    treatment->ammo_remaining( ) > oxy_bottle->ammo_remaining( ) ) {
                    treatment = oxy_bottle;
                }
            }
        }

        if( treatment != nullptr ) {
            treatment->get_use( iusage )->call( this, *treatment, pos_bub() );
            map *const here = ( world() != nullptr && world()->active_map_context() != nullptr )
                              ? &world()->current_map()
                              : nullptr;
            ccb::domains::items::ammo_consume( *treatment, ccb::domains::items::ammo_required( *treatment ),
                                               here, here != nullptr ? pos_bub( *here ) : pos_bub(), this );
            return;
        }
    }

    // Avoid more than one first aid activity at a time; advance the active one.
    if( Character::has_activity( ACT_FIRSTAID ) ) {
        if( !do_player_activity() ) {
            move_pause();
        }
        return;
    }

    item &used = get_healing_item( ai_cache.can_heal );
    if( used.is_null() ) {
        debugmsg( "%s tried to heal self but has no healing item", disp_name() );
        move_pause();
        return;
    }

    autonomous_announce( "heal_self", _( "I need to treat my injuries." ), true );
    add_msg_if_player_sees( *this, _( "%1$s starts applying a %2$s." ), disp_name(), used.tname() );
    warn_about( "heal_self", 1_turns );

    const int old_moves = moves;
    int charges_used = used.type->invoke( this, used, pos_bub(), "heal" ).value_or( 0 );
    if( used.is_medication() && charges_used > 0 ) {
        ccb::domains::character::consume_charges( *this,  used, charges_used );
    }
    if( moves == old_moves ) {
        move_pause();
    }
}

void npc::use_painkiller()
{
    // First, find the best painkiller for our pain level
    item *it = inventory_.inv->most_appropriate_painkiller( get_pain() );

    if( it->is_null() ) {
        debugmsg( "NPC tried to use painkillers, but has none!" );
        move_pause();
    } else {
        add_msg_if_player_sees( *this, _( "%1$s takes some %2$s." ), disp_name(), it->tname() );
        item_location loc = item_location( *this, it );
        const time_duration &consume_time = ccb::domains::character::get_consume_time( *this,  *loc );
        mod_moves( -to_moves<int>( consume_time ) );
        ccb::domains::character::consume( *this,  loc );
    }
}
