#include "domains/systems/calendar.h"
#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const itype_id itype_lsd( "lsd" );
static const itype_id itype_thorazine( "thorazine" );
static const zone_type_id zone_type_NO_NPC_PICKUP( "NO_NPC_PICKUP" );

static bool good_for_pickup( const item &it, npc &who, const tripoint_bub_ms &there )
{
    return who.can_take_that( it ) &&
           who.wants_take_that( it ) &&
           who.would_take_that( it, there );
}

void npc::see_item_say_smth( const itype_id &object, const std::string &smth )
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    for( const tripoint_bub_ms &p : closest_points_first( pos_bub(), 6 ) ) {
        if( ccb::domains::maps::sees_some_items( here,  p, *this ) && sees( here, p ) ) {
            for( const item &it : here.i_at( p ) ) {
                if( ccb::sim::random::chance( here.world(),  100 ) && ( it.typeId() == object ) ) {
                    say( smth );
                }
            }
        }
    }
}

struct npc_find_item_scan {
    npc &who;
    map &here;
    npc_short_term_cache &ai_cache;
    const Character *leader = nullptr;
    units::volume volume_allowed = 0_ml;
    double best_value = 0.0;
    std::string wanted_name;
    bool declined_dynamically = false;
    std::function<bool( const tripoint_bub_ms & )> sees_danger_fn;
};

static bool consider_npc_pickup_item( npc_find_item_scan &scan, const item &it,
                                      const tripoint_bub_ms &p )
{
    if( craft_reservation::contains_reserved( scan.who.world(), it ) ||
        craft_reservation::contains_live_craft( it ) ) {
        scan.declined_dynamically = true;
        return false;
    }
    const auto failed = scan.who.autonomy.failed_loot.find( scan.here.get_abs( p ) );
    if( scan.who.is_player_ally() && failed != scan.who.autonomy.failed_loot.end() &&
        calendar::now( scan.who.world() ) < failed->second ) {
        scan.declined_dynamically = true;
        return false;
    }
    if( scan.who.is_player_ally() &&
        ( scan.who.autonomous_target_reserved( it ) || scan.sees_danger_fn( p ) ||
          ( scan.who.get_attitude() == NPCATT_FOLLOW &&
            ( !scan.leader || rl_dist( p, scan.leader->pos_bub() ) > 4 ) ) ) ) {
        scan.declined_dynamically = true;
        return false;
    }
    if( !::good_for_pickup( it, scan.who, p ) ) {
        return false;
    }
    const double score = scan.who.has_item_whitelist() ? 1000 :
                         scan.who.is_player_ally()
                         ? scan.who.autonomous_item_score( it ) - rl_dist( scan.who.pos_bub(), p ) * 3.0
                         : scan.who.value( it );
    if( score <= scan.best_value ) {
        return false;
    }
    scan.who.wanted_item_pos = p;
    scan.best_value = score;
    return true;
}

static void scan_npc_pickup_tile( npc_find_item_scan &scan, const tripoint_bub_ms &p )
{
    const ccb::sim::WorldRuntime *const rt =
        scan.who.world() != nullptr ? scan.who.world() : scan.here.world();
    cata_assert( rt != nullptr );
    if( scan.who.is_player_ally() &&
        ccb::domains::game::check_zone( *rt, zone_type_NO_NPC_PICKUP, p ) ) {
        add_msg_debug( debugmode::DF_NPC_ITEMAI,
                       "%s didn't pick up an item because it's in a no-pickup zone.",
                       scan.who.identity().name );
        return;
    }
    const tripoint_abs_ms abs_p = scan.who.pos_abs() + ( p - scan.who.pos_bub() );
    const int prev_num_items = scan.ai_cache.searched_tiles.get( abs_p, -1 );
    map_stack m_stack = scan.here.i_at( p );
    int num_items = m_stack.size();
    const optional_vpart_position vp = scan.here.veh_at( p );
    if( vp ) {
        if( const std::optional<vpart_reference> vp_cargo = vp.cargo() ) {
            num_items += vp_cargo->items().size();
        }
    }
    if( !scan.who.is_player_ally() && prev_num_items == num_items ) {
        return;
    }
    scan.declined_dynamically = false;
    const auto cache_tile = [&]() {
        if( scan.who.wanted_item.get_item() == nullptr && !scan.declined_dynamically ) {
            scan.ai_cache.searched_tiles.insert( 1000, abs_p, num_items );
        }
    };
    bool can_see = false;
    if( ccb::domains::maps::sees_some_items( scan.here, p, scan.who ) &&
        scan.who.sees( scan.here, p ) ) {
        can_see = true;
        for( item &it : m_stack ) {
            if( consider_npc_pickup_item( scan, it, p ) ) {
                scan.who.wanted_item = item_location{ map_cursor{ scan.here, tripoint_bub_ms( p ) }, &it };
            }
        }
    }
    if( can_see || scan.who.sees( scan.here, p ) ) {
        can_see = true;
        if( scan.who.has_item_whitelist() && scan.who.wanted_item.get_item() == nullptr &&
            scan.wanted_name.empty() && scan.volume_allowed >= 250_ml ) {
            for( const auto &entry : ccb::domains::maps::get_harvest_names( scan.here, p ) ) {
                if( scan.who.item_name_whitelisted( entry ) ) {
                    scan.wanted_name = entry;
                    scan.who.wanted_item_pos = p;
                    break;
                }
            }
        }
    }
    if( !vp || vp->vehicle().is_moving() || !( can_see || scan.who.sees( scan.here, p ) ) ) {
        cache_tile();
        return;
    }
    const std::optional<vpart_reference> cargo = vp.cargo();
    static const std::string locked_string( "LOCKED" );
    static const std::string cargo_locking_string( "CARGO_LOCKING" );
    if( !cargo || cargo->has_feature( locked_string ) ||
        vp.part_with_feature( cargo_locking_string, true ) ) {
        cache_tile();
        return;
    }
    for( item &it : cargo->items() ) {
        if( consider_npc_pickup_item( scan, it, p ) ) {
            scan.who.wanted_item = {
                vehicle_cursor{ cargo->vehicle(), static_cast<ptrdiff_t>( cargo->part_index() ) },
                &it
            };
        }
    }
    cache_tile();
}

void npc::find_item()
{
    if( is_hallucination() ) {
        see_item_say_smth( itype_thorazine, chat_snippets().snip_no_to_thorazine.translated() );
        see_item_say_smth( itype_lsd, chat_snippets().snip_yes_to_lsd.translated() );
        return;
    }
    if( is_player_ally() && !rules.has_flag( ally_rule::allow_pick_up ) ) {
        add_msg_debug( debugmode::DF_NPC_ITEMAI,
                       "%s considered picking something up but player said not to.", identity_.name );
        return;
    }

    fetching_item = false;
    wanted_item = {};
    if( is_player_ally() ) {
        if( !is_safe() || body_state_.in_vehicle ) {
            return;
        }
        refresh_autonomous_inventory();
    }
    const units::volume volume_allowed = ccb::domains::character::free_space( *this );
    const units::mass weight_allowed = weight_capacity() - weight_carried();
    if( volume_allowed <= 0_ml || weight_allowed <= 0_gram ) {
        add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s considered picking something up, but no storage left.",
                       identity_.name );
        return;
    }

    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    npc_find_item_scan scan{
        *this, here, ai_cache, attitude == NPCATT_FOLLOW ? follower_leader() : nullptr,
        volume_allowed, is_player_ally() ? 0.0 : minimum_item_value(), {}, false,
        [this]( const tripoint_bub_ms & p )
        {
            return sees_dangerous_field( p );
        }
    };
    for( const tripoint_bub_ms &p : closest_points_first( pos_bub(), 6 ) ) {
        scan_npc_pickup_tile( scan, p );
    }

    if( wanted_item.get_item() != nullptr ) {
        scan.wanted_name = wanted_item->tname();
    }
    if( scan.wanted_name.empty() ) {
        return;
    }

    fetching_item = true;
    const int dist_to_item = rl_dist( wanted_item_pos, pos_bub() );
    if( const std::optional<tripoint_bub_ms> dest =
            ccb::internal::npc_split::nearest_passable( here, wanted_item_pos, pos_bub() ) ) {
        if( !update_path( *dest ) && dist_to_item > 1 ) {
            path.clear();
        }
    } else if( dist_to_item > 1 ) {
        path.clear();
    }
    if( path.empty() && dist_to_item > 1 ) {
        if( is_player_ally() ) {
            if( autonomy.failed_loot.size() >= 8 ) {
                autonomy.failed_loot.erase( autonomy.failed_loot.begin() );
            }
            autonomy.failed_loot[here.get_abs( wanted_item_pos )] = calendar::now( world() ) + 1_minutes;
        }
        fetching_item = false;
        wanted_item = {};
    }
    if( fetching_item && rl_dist( wanted_item_pos, pos_bub() ) > 1 && is_walking_with() ) {
        say( _( "Hold on, I want to pick up that %s." ), scan.wanted_name );
    }
}

static void finish_npc_pickup( npc &who, const map &here, viewer &player_view,
                               std::list<item> &picked_up )
{
    const bool u_see = player_view.sees( here, who ) || player_view.sees( here, who.wanted_item_pos );
    if( u_see ) {
        if( picked_up.size() == 1 ) {
            ccb::sim::messages::push( here.world(),  _( "%1$s picks up a %2$s." ), who.get_name(),
                                      picked_up.front().tname() );
        } else if( picked_up.size() == 2 ) {
            ccb::sim::messages::push( here.world(),  _( "%1$s picks up a %2$s and a %3$s." ), who.get_name(),
                                      picked_up.front().tname(),
                                      picked_up.back().tname() );
        } else if( picked_up.size() > 2 ) {
            ccb::sim::messages::push( here.world(),  _( "%s picks up several items." ), who.get_name() );
        } else {
            ccb::sim::messages::push( here.world(),
                                      _( "%s looks around nervously, as if searching for something." ), who.get_name() );
        }
    }

    if( picked_up.empty() ) {
        if( who.is_player_ally() ) {
            if( who.autonomy.failed_loot.size() >= 8 ) {
                who.autonomy.failed_loot.erase( who.autonomy.failed_loot.begin() );
            }
            who.autonomy.failed_loot[here.get_abs( who.wanted_item_pos )] =
                calendar::now( who.world() ) + 1_minutes;
        }
        who.fetching_item = false;
        who.wanted_item = {};
        who.move_pause();
        return;
    }

    for( item &it : picked_up ) {
        int itval = who.value( it );
        if( itval < who.worst_item_value ) {
            who.worst_item_value = itval;
        }
        who.i_add( it );
        who.mod_moves( -who.get_speed() );
    }
    if( who.is_player_ally() ) {
        who.refresh_autonomous_inventory( true );
    }

    who.fetching_item = false;
    who.wanted_item = {};
    who.has_new_items = true;
}

void npc::pick_up_item()
{
    if( is_hallucination() ) {
        return;
    }

    if( is_player_ally() && ( !rules.has_flag( ally_rule::allow_pick_up ) ||
                              !is_safe() || body_state_.in_vehicle ) ) {
        add_msg_debug( debugmode::DF_NPC, "%s::pick_up_item(); Canceling unsafe or forbidden pickup",
                       get_name() );
        fetching_item = false;
        wanted_item = {};
        mod_moves( -1 );
        return;
    }

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->player_view() != nullptr );
    map &here = rt->current_map();
    const std::optional<vpart_reference> vp = here.veh_at( wanted_item_pos ).part_with_feature(
                VPFLAG_CARGO, false );
    const bool has_cargo = vp && !vp->has_feature( "LOCKED" );

    if( ( !here.has_items( wanted_item_pos ) && !has_cargo &&
          !ccb::domains::maps::is_harvestable( here,  wanted_item_pos ) && sees( here, wanted_item_pos ) ) ||
        ( is_player_ally() &&
          ccb::domains::game::check_zone( *rt, zone_type_NO_NPC_PICKUP, wanted_item_pos ) ) ) {
        // Items we wanted no longer exist and we can see it
        // Or player who is leading us doesn't want us to pick it up
        fetching_item = false;
        wanted_item = {};
        move_pause();
        add_msg_debug( debugmode::DF_NPC, "Canceling pickup - no items or new zone" );
        return;
    }

    // Check: Is the item owned? Has the situation changed since we last moved? Am 'I' now
    // standing in front of the shopkeeper/player that I am about to steal from?
    if( wanted_item ) {
        if( !::good_for_pickup( *wanted_item, *this, wanted_item_pos ) ) {
            add_msg_debug( debugmode::DF_NPC_ITEMAI,
                           "%s canceling pickup - situation changed since they decided to take item", get_name() );
            fetching_item = false;
            wanted_item = {};
            move_pause();
            return;
        }
    }

    add_msg_debug( debugmode::DF_NPC, "%s::pick_up_item(); [%s] => [%s]",
                   get_name(),
                   pos_bub().to_string_writable(), wanted_item_pos.to_string_writable() );
    if( const std::optional<tripoint_bub_ms> dest = ccb::internal::npc_split::nearest_passable(
                here, wanted_item_pos, pos_bub() ) ) {
        update_path( *dest );
    }

    const int dist_to_pickup = rl_dist( pos_bub(), wanted_item_pos );
    if( dist_to_pickup > 1 && !path.empty() ) {
        autonomous_announce( "pickup", _( "I'll collect the supplies we need." ) );
        add_msg_debug( debugmode::DF_NPC, "Moving; [%s] => [%s]",
                       pos_bub().to_string_writable(), path[0].to_string_writable() );

        move_to_next();
        return;
    } else if( dist_to_pickup > 1 && path.empty() ) {
        add_msg_debug( debugmode::DF_NPC, "Can't find path" );
        // This can happen, always do something
        fetching_item = false;
        wanted_item = {};
        move_pause();
        return;
    }

    // We're adjacent to the item; grab it!

    const int moves_before_pickup = moves;
    auto picked_up = pick_up_item_map( wanted_item_pos );
    if( picked_up.empty() && has_cargo ) {
        picked_up = pick_up_item_vehicle( vp->vehicle(), vp->part_index() );
    }

    if( picked_up.empty() ) {
        // Last chance: plant harvest
        if( ccb::domains::maps::is_harvestable( here,  wanted_item_pos ) ) {
            ccb::domains::maps::examine( here,  *this, wanted_item_pos );
            // Note: we didn't actually pick up anything, just spawned items
            // but we want the item picker to find new items
            fetching_item = false;
            wanted_item = {};
            if( moves == moves_before_pickup && !mind_.activity ) {
                move_pause();
            }
            return;
        }
    }
    finish_npc_pickup( *this, here, *rt->player_view(), picked_up );
}

template <typename T>
static std::list<item> npc_pickup_from_stack( npc &who, T &items )
{
    std::list<item> picked_up;

    for( auto iter = items.begin(); iter != items.end(); ) {
        const item &it = *iter;
        if( who.is_player_ally() ) {
            // Keep remainders on the ground and recheck ownership at execution time.
            int quantity = who.has_item_whitelist() && who.item_whitelisted( it ) ?
                           ( it.count_by_charges() ? it.charges : 1 ) : who.autonomous_pickup_quantity( it );
            if( quantity <= 0 || ccb::domains::items::is_dangerous( it ) ||
                who.autonomous_target_reserved( it ) ||
                !it.is_owned_by( who, true ) || craft_reservation::contains_reserved( who.world(), it ) ||
                craft_reservation::contains_live_craft( it ) ||
                ( !it.made_of_from_type( phase_id::SOLID ) && !ccb::domains::items::is_frozen_liquid( it ) ) ) {
                ++iter;
                continue;
            }
            item part( it );
            if( part.count_by_charges() ) {
                quantity = std::min( { quantity,
                                       ccb::domains::items::charges_per_volume( part,  ccb::domains::character::free_space( who ) ),
                                       ccb::domains::items::charges_per_weight( part,  who.weight_capacity() - who.weight_carried() ) } );
                if( quantity <= 0 ) {
                    ++iter;
                    continue;
                }
                part.charges = quantity;
            }
            if( !ccb::domains::character::can_stash( who, part ) ||
                part.weight() > who.weight_capacity() - who.weight_carried() ) {
                ++iter;
                continue;
            }
            if( part.count_by_charges() && quantity < it.charges ) {
                iter->charges -= quantity;
            } else {
                iter = items.erase( iter );
            }
            picked_up.push_back( part );
            // One stack per action keeps quotas and pocket capacity valid until i_add commits it.
            break;
        }
        // This erases all wanted items on the tile, otherwise one free item would
        // sweep up the reserved ones next to it
        const bool off_limits = craft_reservation::contains_reserved( who.world(), it ) ||
                                craft_reservation::contains_live_craft( it );
        if( !off_limits && who.can_take_that( it ) && who.wants_take_that( it ) ) {
            picked_up.push_back( it );
            iter = items.erase( iter );
        } else {
            ++iter;
        }
    }

    return picked_up;
}

bool npc::can_take_that( const item &it )
{
    if( is_player_ally() && it.count_by_charges() ) {
        const int quantity = has_item_whitelist() && item_whitelisted( it ) ? it.charges :
                             autonomous_pickup_quantity( it );
        const int fitting = std::min( { quantity, ccb::domains::items::charges_per_volume( it,  ccb::domains::character::free_space( *this ) ),
                                        ccb::domains::items::charges_per_weight( it,  weight_capacity() - weight_carried() ) } );
        if( fitting <= 0 || ( it.made_of_from_type( phase_id::LIQUID ) &&
                              !ccb::domains::items::is_frozen_liquid( it ) ) ) {
            return false;
        }
        item part( it );
        part.charges = fitting;
        return ccb::domains::character::can_stash( *this,  part );
    }
    bool good = false;

    auto weight_allowed = weight_capacity() - weight_carried();

    if( !it.made_of_from_type( phase_id::LIQUID ) && ( it.weight() <= weight_allowed ) &&
        ccb::domains::character::can_stash( *this,  it ) ) {
        good = true;
    }

    return good;
}

bool npc::wants_take_that( const item &it )
{
    if( is_player_ally() ) {
        return has_item_whitelist() ? item_whitelisted( it ) : autonomous_item_score( it ) > 0;
    }
    bool good = false;
    int min_value = minimum_item_value();
    const bool whitelisting = has_item_whitelist();

    item &weap = get_wielded_item() ? *get_wielded_item() : null_item_reference();
    if( ( ( !whitelisting && value( it ) > min_value ) || item_whitelisted( it ) ) ||
        ccb::domains::character::evaluate_weapon( *this,
                it ) > ccb::domains::character::evaluate_weapon( *this,  weap ) ) {
        good = true;
    }

    return good;
}

bool npc::would_take_that( const item &it, const tripoint_bub_ms &p )
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr && rt->player_view() != nullptr &&
                 rt->overmaps() != nullptr );
    const map &here = rt->current_map();

    const bool is_stealing = !it.is_owned_by( *this, true );
    if( is_player_ally() && is_stealing ) {
        return false;
    }
    if( !is_stealing ) {
        return true;
    }
    Character &player = rt->player();
    // Actual numeric relations are only relative to player faction
    if( it.is_owned_by( player ) ) {
        bool would_always_steal = false;
        int stealing_threshold = 10;
        // Trust = less likely to steal. Distrust? more likely!
        stealing_threshold += ( get_faction()->trusts_u / 5 );
        // We've already decided we want the item. So the primary motivator for stealing is aggression, not hoarding.
        stealing_threshold -= personality.aggression;
        stealing_threshold -= static_cast<int>( personality.collector / 3 );
        if( stealing_threshold < 0 ) {
            would_always_steal = true;
        }
        // Anyone willing to kill you no longer cares for your property rights
        if( has_faction_relationship( player, npc_factions::relationship::kill_on_sight ) ) {
            would_always_steal = true;
        }
        if( would_always_steal ) {
            add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s attempting to steal %s (owned by player).", get_name(),
                           it.tname() );
            return true;
        }

        /*Handle player and follower vision*/
        viewer &player_view = *rt->player_view();
        if( player_view.sees( here, this->pos_bub( here ) ) || player_view.sees( here,  p ) ) {
            return false;
        }
        std::vector<npc *> followers;
        overmapbuffer &omb = *rt->overmaps();
        omb.populate_followers_vec( followers );
        for( npc *&elem : followers ) {
            if( elem->sees( here, this->pos_bub( here ) ) || elem->sees( here,  p ) ) {
                return false;
            }
        }
        //Fallthrough, no consequences if you won't be caught!
        add_msg_debug( debugmode::DF_NPC_ITEMAI,
                       "%s attempting to steal %s (owned by player) because it isn't guarded.",
                       get_name(), it.tname() );
        return true;
    }


    // Currently always willing to steal from other NPCs
    return true;
}

std::list<item> npc::pick_up_item_map( const tripoint_bub_ms &where )
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    map_stack stack = here.i_at( where );
    return npc_pickup_from_stack( *this, stack );
}

std::list<item> npc::pick_up_item_vehicle( vehicle &veh, int part_index )
{
    vehicle_stack stack = veh.get_items( veh.part( part_index ) );
    return npc_pickup_from_stack( *this, stack );
}
