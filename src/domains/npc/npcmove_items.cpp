#include "npc_internal.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_world_ops.h"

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
    map &here = get_map();
    for( const tripoint_bub_ms &p : closest_points_first( pos_bub(), 6 ) ) {
        if( ccb::domains::maps::sees_some_items( here,  p, *this ) && sees( here, p ) ) {
            for( const item &it : here.i_at( p ) ) {
                if( one_in( 100 ) && ( it.typeId() == object ) ) {
                    say( smth );
                }
            }
        }
    }
}

void npc::find_item()
{
    if( is_hallucination() ) {
        see_item_say_smth( itype_thorazine, chat_snippets().snip_no_to_thorazine.translated() );
        see_item_say_smth( itype_lsd, chat_snippets().snip_yes_to_lsd.translated() );
        return;
    }

    if( is_player_ally() && !rules.has_flag( ally_rule::allow_pick_up ) ) {
        // Grabbing stuff not allowed by our "owner"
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
    double best_value = is_player_ally() ? 0.0 : minimum_item_value();
    // Not perfect, but has to mirror pickup code
    units::volume volume_allowed = ccb::domains::character::free_space( *this );
    units::mass   weight_allowed = weight_capacity() - weight_carried();
    // For some reason range limiting by vision doesn't work properly
    const int range = 6;
    //int range = sight_range( g->light_level( posz() ) );
    //range = std::max( 1, std::min( 12, range ) );

    if( volume_allowed <= 0_ml || weight_allowed <= 0_gram ) {
        add_msg_debug( debugmode::DF_NPC_ITEMAI, "%s considered picking something up, but no storage left.",
                       identity_.name );
        return;
    }

    bool declined_dynamically = false;
    const Character *leader = attitude == NPCATT_FOLLOW ? follower_leader() : nullptr;
    const auto consider_item =
        [&best_value, this, &declined_dynamically, leader]
    ( const item & it, const tripoint_bub_ms & p ) {
        // Targets whole stack entries, so an exact-uid test would send the NPC after a
        // container holding a reserved provider.
        if( craft_reservation::contains_reserved( it ) ||
            craft_reservation::contains_live_craft( it ) ) {
            declined_dynamically = true;
            return false;
        }
        const auto failed = autonomy.failed_loot.find( get_map().get_abs( p ) );
        if( is_player_ally() && failed != autonomy.failed_loot.end() && calendar::turn < failed->second ) {
            declined_dynamically = true;
            return false;
        }
        if( is_player_ally() && ( autonomous_target_reserved( it ) ||
                                  sees_dangerous_field( p ) || ( attitude == NPCATT_FOLLOW &&
                                          ( !leader || rl_dist( p, leader->pos_bub() ) > 4 ) ) ) ) {
            declined_dynamically = true;
            return false;
        }
        if( ::good_for_pickup( it, *this, p ) ) {
            const double score = has_item_whitelist() ? 1000 :
                                 is_player_ally() ? autonomous_item_score( it ) -
                                 rl_dist( pos_bub(), p ) * 3.0 : value( it );
            if( score <= best_value ) {
                return false;
            }
            wanted_item_pos = p;
            best_value = score;
            return true;
        } else {
            return false;
        }
    };

    map &here = get_map();
    // Harvest item doesn't exist, so we'll be checking by its name
    std::string wanted_name;
    const auto consider_terrain =
    [ this, volume_allowed, &wanted_name, &here ]( const tripoint_bub_ms & p ) {
        // We only want to pick plants when there are no items to pick
        if( !has_item_whitelist() || wanted_item.get_item() != nullptr || !wanted_name.empty() ||
            volume_allowed < 250_ml ) {
            return;
        }

        const auto &harvest = ccb::domains::maps::get_harvest_names( here,  p );
        for( const auto &entry : harvest ) {
            if( item_name_whitelisted( entry ) ) {
                wanted_name = entry;
                wanted_item_pos = p;
                break;
            }
        }
    };

    for( const tripoint_bub_ms &p : closest_points_first( pos_bub(), range ) ) {
        // TODO: Make this sight check not overdraw nearby tiles
        // TODO: Optimize that zone check
        if( is_player_ally() && g->check_zone( zone_type_NO_NPC_PICKUP, p ) ) {
            add_msg_debug( debugmode::DF_NPC_ITEMAI,
                           "%s didn't pick up an item because it's in a no-pickup zone.", identity_.name );
            continue;
        }

        const tripoint_abs_ms abs_p = pos_abs() + ( p - pos_bub() );
        const int prev_num_items = ai_cache.searched_tiles.get( abs_p, -1 );
        // Prefetch the number of items present so we can bail out if we already checked here.
        map_stack m_stack = here.i_at( p );
        int num_items = m_stack.size();
        const optional_vpart_position vp = here.veh_at( p );
        if( vp ) {
            if( const std::optional<vpart_reference> vp_cargo = vp.cargo() ) {
                num_items += vp_cargo->items().size();
            }
        }
        if( !is_player_ally() && prev_num_items == num_items ) {
            continue;
        }
        // Both reservation release and craft completion don't change item count, so a
        // tile declined for either reason shouldn't be remembered as empty.
        declined_dynamically = false;
        auto cache_tile = [this, &abs_p, num_items, &declined_dynamically]() {
            if( wanted_item.get_item() == nullptr && !declined_dynamically ) {
                ai_cache.searched_tiles.insert( 1000, abs_p, num_items );
            }
        };
        bool can_see = false;
        if( ccb::domains::maps::sees_some_items( here,  p, *this ) && sees( here, p ) ) {
            can_see = true;
            for( item &it : m_stack ) {
                if( consider_item( it, p ) ) {
                    wanted_item = item_location{ map_cursor{tripoint_bub_ms( p )}, &it };
                }
            }
        }

        // Not cached because it gets checked once and isn't expected to change.
        if( can_see || sees( here, p ) ) {
            can_see = true;
            consider_terrain( p );
        }

        if( !vp || vp->vehicle().is_moving() || !( can_see || sees( here, p ) ) ) {
            cache_tile();
            continue;
        }
        const std::optional<vpart_reference> cargo = vp.cargo();
        static const std::string locked_string( "LOCKED" );
        // TODO: Let player know what parts are safe from NPC thieves
        if( !cargo || cargo->has_feature( locked_string ) ) {
            cache_tile();
            continue;
        }

        static const std::string cargo_locking_string( "CARGO_LOCKING" );
        if( vp.part_with_feature( cargo_locking_string, true ) ) {
            cache_tile();
            continue;
        }

        for( item &it : cargo->items() ) {
            if( consider_item( it, p ) ) {
                wanted_item = {  vehicle_cursor{ cargo->vehicle(), static_cast<ptrdiff_t>( cargo->part_index() ) }, &it };
            }
        }
        cache_tile();
    }

    if( wanted_item.get_item() != nullptr ) {
        wanted_name = wanted_item->tname();
    }

    if( wanted_name.empty() ) {
        return;
    }

    fetching_item = true;

    // TODO: Move that check above, make it multi-target pathing and use it
    // to limit tiles available for choice of items
    const int dist_to_item = rl_dist( wanted_item_pos, pos_bub() );
    if( const std::optional<tripoint_bub_ms> dest = ccb::internal::npc_split::nearest_passable(
            wanted_item_pos, pos_bub() ) ) {
        if( !update_path( *dest ) && dist_to_item > 1 ) {
            path.clear();
        }
    } else if( dist_to_item > 1 ) {
        path.clear();
    }

    if( path.empty() && dist_to_item > 1 ) {
        // Do not reacquire the same unreachable supply every maintenance cycle.
        if( is_player_ally() ) {
            if( autonomy.failed_loot.size() >= 8 ) {
                autonomy.failed_loot.erase( autonomy.failed_loot.begin() );
            }
            autonomy.failed_loot[here.get_abs( wanted_item_pos )] = calendar::turn + 1_minutes;
        }
        fetching_item = false;
        wanted_item = {};
    }

    if( fetching_item && rl_dist( wanted_item_pos, pos_bub() ) > 1 && is_walking_with() ) {
        say( _( "Hold on, I want to pick up that %s." ), wanted_name );
    }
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

    map &here = get_map();
    const std::optional<vpart_reference> vp = here.veh_at( wanted_item_pos ).part_with_feature(
            VPFLAG_CARGO, false );
    const bool has_cargo = vp && !vp->has_feature( "LOCKED" );

    if( ( !here.has_items( wanted_item_pos ) && !has_cargo &&
          !ccb::domains::maps::is_harvestable( here,  wanted_item_pos ) && sees( here, wanted_item_pos ) ) ||
        ( is_player_ally() && g->check_zone( zone_type_NO_NPC_PICKUP, wanted_item_pos ) ) ) {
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
            wanted_item_pos, pos_bub() ) ) {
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
            return;
        }
    }
    viewer &player_view = get_player_view();
    // Describe the pickup to the player
    bool u_see = player_view.sees( here, *this ) || player_view.sees( here, wanted_item_pos );
    if( u_see ) {
        if( picked_up.size() == 1 ) {
            add_msg( _( "%1$s picks up a %2$s." ), get_name(), picked_up.front().tname() );
        } else if( picked_up.size() == 2 ) {
            add_msg( _( "%1$s picks up a %2$s and a %3$s." ), get_name(), picked_up.front().tname(),
                     picked_up.back().tname() );
        } else if( picked_up.size() > 2 ) {
            add_msg( _( "%s picks up several items." ), get_name() );
        } else {
            add_msg( _( "%s looks around nervously, as if searching for something." ), get_name() );
        }
    }

    for( item &it : picked_up ) {
        int itval = value( it );
        if( itval < worst_item_value ) {
            worst_item_value = itval;
        }
        i_add( it );
        mod_moves( -get_speed() );
    }
    if( is_player_ally() && !picked_up.empty() ) {
        refresh_autonomous_inventory( true );
    }

    fetching_item = false;
    wanted_item = {};
    has_new_items = true;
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
            if( quantity <= 0 || ccb::domains::items::is_dangerous( it ) || who.autonomous_target_reserved( it ) ||
                !it.is_owned_by( who, true ) || craft_reservation::contains_reserved( it ) ||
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
        const bool off_limits = craft_reservation::contains_reserved( it ) ||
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
        if( fitting <= 0 || ( it.made_of_from_type( phase_id::LIQUID ) && !ccb::domains::items::is_frozen_liquid( it ) ) ) {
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
        ccb::domains::character::evaluate_weapon( *this,  it ) > ccb::domains::character::evaluate_weapon( *this,  weap ) ) {
        good = true;
    }

    return good;
}

bool npc::would_take_that( const item &it, const tripoint_bub_ms &p )
{
    const map &here = get_map();

    const bool is_stealing = !it.is_owned_by( *this, true );
    if( is_player_ally() && is_stealing ) {
        return false;
    }
    if( !is_stealing ) {
        return true;
    }
    Character &player = get_player_character();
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
        viewer &player_view = get_player_view();
        if( player_view.sees( here, this->pos_bub( here ) ) || player_view.sees( here,  p ) ) {
            return false;
        }
        std::vector<npc *> followers;
        overmap_buffer.populate_followers_vec( followers );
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
    map_stack stack = get_map().i_at( where );
    return npc_pickup_from_stack( *this, stack );
}

std::list<item> npc::pick_up_item_vehicle( vehicle &veh, int part_index )
{
    vehicle_stack stack = veh.get_items( veh.part( part_index ) );
    return npc_pickup_from_stack( *this, stack );
}
