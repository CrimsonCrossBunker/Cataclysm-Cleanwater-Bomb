#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/character/char_health_ops.h"
#include "domains/game/world_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const item_category_id item_category_food( "food" );
static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );
static const zone_type_id zone_type_NO_NPC_PICKUP( "NO_NPC_PICKUP" );

static bool is_allowed_water_source( const ter_t &t )
{
    static const std::set<itype_id> allowed = {
        itype_water, itype_water_clean
    };
    return !t.liquid_source_item_id.is_null() &&
           allowed.count( t.liquid_source_item_id ) > 0;
}

std::vector<npc::scored_water_source> npc::find_nearby_water_sources() const
{
    std::vector<scored_water_source> results;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    for( const tripoint_bub_ms &p : closest_points_first( pos_bub(), 6 ) ) {
        if( is_no_go_position( here.get_abs( p ) ) ) {
            continue;
        }
        if( !sees( here, p ) ) {
            continue;
        }
        if( !is_allowed_water_source( here.ter( p ).obj() ) ) {
            continue;
        }
        results.push_back( { p, rl_dist( pos_bub(), p ) } );
    }
    std::sort( results.begin(), results.end(),
    []( const scored_water_source & a, const scored_water_source & b ) {
        return a.dist < b.dist;
    } );
    return results;
}

std::vector<npc::scored_item> npc::find_nearby_food( consume_filter filter )
{
    std::vector<scored_item> results;
    // Note: allow_pick_up is not checked here. All callers of this function
    // consume food in place (via consume_food_at), not pick up for storage.
    // The NO_NPC_PICKUP zone check and ownership filters below still apply.
    int want_hunger = std::max( 0, get_hunger() );
    if( want_hunger == 0 && ccb::domains::character::has_calorie_deficit( *this ) ) {
        want_hunger = 100;
    }
    // food_only: ignore thirst. drink_only: ignore hunger.
    if( filter == consume_filter::food_only ) {
        want_hunger = std::max( want_hunger, 100 );
    } else if( filter == consume_filter::drink_only ) {
        want_hunger = 0;
    }
    const int want_quench = ( filter == consume_filter::food_only ) ?
                            0 : std::max( 0, get_thirst() );
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();

    static const std::string locked_string( "LOCKED" );
    static const std::string cargo_locking_string( "CARGO_LOCKING" );

    // No thirst-dominant filter: rate_food() already penalizes dry food when
    // thirsty via the quench-vs-hunger ratio, so hydrating items rank higher.
    const auto score_item = [&]( item & it, const tripoint_bub_ms & p ) -> bool {
        if( !it.is_food() )
        {
            return false;
        }
        // food_only: skip items with no nutritional value (pure drinks).
        // drink_only: skip items with no hydration value (pure food).
        if( filter == consume_filter::food_only )
        {
            const auto &com = it.get_comestible();
            if( !com || com->get_default_nutr() <= 0 ) {
                return false;
            }
        } else if( filter == consume_filter::drink_only )
        {
            const auto &com = it.get_comestible();
            if( !com || com->quench <= 0 ) {
                return false;
            }
        }
        if( !would_take_that( it, p ) )
        {
            return false;
        }
        float w = ccb::internal::npc_split::rate_food( *this, it, want_hunger, want_quench );
        return w > 0.0f && ccb::domains::character::will_eat( *this,  it ).success();
    };

    for( const tripoint_bub_ms &p : closest_points_first( pos_bub(), 6 ) ) {
        if( is_no_go_position( here.get_abs( p ) ) ) {
            continue;
        }
        if( is_player_ally() && ccb::domains::game::check_zone( *rt, zone_type_NO_NPC_PICKUP, p ) ) {
            continue;
        }
        const bool can_see_tile = sees( here, p );
        if( !can_see_tile ) {
            continue;
        }
        // Ground items (need sees_some_items for visibility gate).
        if( ccb::domains::maps::sees_some_items( here,  p, *this ) ) {
            for( item &it : here.i_at( p ) ) {
                if( score_item( it, p ) ) {
                    float w = ccb::internal::npc_split::rate_food( *this, it, want_hunger, want_quench );
                    results.push_back( {
                        item_location( map_cursor( here, p ), &it ), w
                    } );
                }
            }
        }
        // Vehicle cargo (tile visible is enough, ground items not required).
        const optional_vpart_position vp = here.veh_at( p );
        if( !vp || vp->vehicle().is_moving() ) {
            continue;
        }
        const std::optional<vpart_reference> cargo = vp.cargo();
        if( !cargo || cargo->has_feature( locked_string ) ) {
            continue;
        }
        if( vp.part_with_feature( cargo_locking_string, true ) ) {
            continue;
        }
        for( item &it : cargo->items() ) {
            if( score_item( it, p ) ) {
                float w = ccb::internal::npc_split::rate_food( *this, it, want_hunger, want_quench );
                results.push_back( {
                    item_location{
                        vehicle_cursor{
                            cargo->vehicle(),
                            static_cast<ptrdiff_t>( cargo->part_index() ) }, &it
                    }, w
                } );
            }
        }
    }

    std::sort( results.begin(), results.end(),
    []( const scored_item & a, const scored_item & b ) {
        return a.score > b.score;
    } );
    return results;
}

std::vector<npc::scored_item> npc::find_nearby_warm_clothing()
{
    std::vector<scored_item> results;
    // Note: allow_pick_up is not checked here. All callers wear clothing
    // in place (via wear_item_at), not pick up for storage.
    // NO_NPC_PICKUP zone and ownership filters below still apply.
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();

    static const std::string locked_string( "LOCKED" );
    static const std::string cargo_locking_string( "CARGO_LOCKING" );

    const auto score_clothing = [&]( item & it, const tripoint_bub_ms & p ) -> bool {
        return ccb::domains::items::get_warmth( it ) > 0 && can_wear( it ).success() && would_take_that( it, p );
    };

    for( const tripoint_bub_ms &p : closest_points_first( pos_bub(), 6 ) ) {
        if( is_no_go_position( here.get_abs( p ) ) ) {
            continue;
        }
        if( is_player_ally() && ccb::domains::game::check_zone( *rt, zone_type_NO_NPC_PICKUP, p ) ) {
            continue;
        }
        const bool can_see_tile = sees( here, p );
        if( !can_see_tile ) {
            continue;
        }
        // Ground items.
        if( ccb::domains::maps::sees_some_items( here,  p, *this ) ) {
            for( item &it : here.i_at( p ) ) {
                if( score_clothing( it, p ) ) {
                    results.push_back( {
                        item_location( map_cursor( here, p ), &it ),
                        static_cast<float>( ccb::domains::items::get_warmth( it ) )
                    } );
                }
            }
        }
        // Vehicle cargo.
        const optional_vpart_position vp = here.veh_at( p );
        if( !vp || vp->vehicle().is_moving() ) {
            continue;
        }
        const std::optional<vpart_reference> cargo = vp.cargo();
        if( !cargo || cargo->has_feature( locked_string ) ) {
            continue;
        }
        if( vp.part_with_feature( cargo_locking_string, true ) ) {
            continue;
        }
        for( item &it : cargo->items() ) {
            if( score_clothing( it, p ) ) {
                results.push_back( {
                    item_location{
                        vehicle_cursor{
                            cargo->vehicle(),
                            static_cast<ptrdiff_t>( cargo->part_index() ) }, &it
                    },
                    static_cast<float>( ccb::domains::items::get_warmth( it ) )
                } );
            }
        }
    }
    std::sort( results.begin(), results.end(),
    []( const scored_item & a, const scored_item & b ) {
        return a.score > b.score;
    } );
    return results;
}

bool npc::drink_from_water_source( const tripoint_bub_ms &water_pos )
{
    if( get_thirst() <= 0 ) {
        return false;
    }
    const units::volume want = std::max( 0_ml,
                                         units::from_milliliter( get_thirst() * 5 ) );
    const units::volume room = metabolism_.stomach.stomach_remaining( *this );
    const units::volume intake = std::min( want, room );
    if( intake <= 0_ml ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    const ter_t &t = here.ter( water_pos ).obj();
    // Never drink salt water, sewage or any other non-drinkable liquid, even
    // if the NPC was scripted to try this tile.
    if( t.liquid_source_item_id != itype_water && t.liquid_source_item_id != itype_water_clean ) {
        return false;
    }
    const item endless = ccb::domains::maps::liquid_from( here,  water_pos );
    if( !endless.is_null() ) {
        metabolism_.stomach.ingest( { intake, 0_ml, {} }, calendar::now( world() ) );
    } else {
        const int wanted_charges = std::max( 1, ( to_milliliter( intake ) + 249 ) / 250 );
        int withdrawn = 0;
        const item shared = finite_water::finite_liquid_from( here, here.get_abs( water_pos ) );
        if( !shared.is_null() ) {
            withdrawn = finite_water::withdraw_finite_liquid( here, here.get_abs( water_pos ),
                        wanted_charges );
        } else if( t.liquid_source_count != std::make_pair( 0, 0 ) ) {
            int remaining = wanted_charges;
            here.use_charges( { water_pos }, t.liquid_source_item_id, remaining,
            []( const item & ) {
                return true;
            } );
            withdrawn = wanted_charges - remaining;
        }
        if( withdrawn <= 0 ) {
            return false;
        }
        const units::volume actual = std::min( units::from_milliliter( withdrawn * 250 ), intake );
        metabolism_.stomach.ingest( { actual, 0_ml, {} }, calendar::now( world() ) );
    }
    add_msg_debug( debugmode::DF_NPC_NEEDS,
                   "NPC %s: drank from terrain at %s", get_name(),
                   water_pos.to_string_writable() );
    return true;
}

bool npc::consume_food_at( item_location loc )
{
    if( !loc.get_item() ) {
        return false;
    }
    const time_duration &t = ccb::domains::character::get_consume_time( *this,  *loc );
    const bool drink = loc->get_comestible() && loc->get_comestible()->quench > 0;
    autonomous_announce( drink ? "drink" : "eat", drink ?
                         _( "I need a drink before we continue." ) :
                         _( "I'll eat something before we continue." ) );
    if( ccb::domains::character::consume( *this,  loc ) != trinary::NONE ) {
        mod_moves( -to_moves<int>( t ) );
        return true;
    }
    return false;
}

bool npc::wear_item_at( item_location loc )
{
    if( !loc.get_item() ) {
        return false;
    }
    return wear( loc, false ).has_value();
}

bool ccb::internal::npc_split::leaves_moving_vehicle( const map &here,
        const tripoint_bub_ms &from, const tripoint_bub_ms &to )
{
    const optional_vpart_position vp = here.veh_at( from );
    if( !vp || !vp->vehicle().is_moving() ) {
        return false;
    }
    const optional_vpart_position dest_vp = here.veh_at( to );
    return veh_pointer_or_null( dest_vp ) != veh_pointer_or_null( vp ) ||
           !dest_vp.part_with_feature( VPFLAG_BOARDABLE, true );
}

bool npc::move_to_and_verify( const tripoint_bub_ms &target, bool no_bashing )
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    const std::optional<tripoint_bub_ms> dest = ccb::internal::npc_split::nearest_passable(
                here, target, pos_bub() );
    if( !dest || ccb::internal::npc_split::leaves_moving_vehicle( here, pos_bub(), *dest ) ) {
        return false;
    }
    update_path( *dest, no_bashing );
    if( path.empty() && rl_dist( pos_bub(), *dest ) > 1 ) {
        return false;
    }
    const tripoint_abs_ms destination = here.get_abs( target );
    if( !path.empty() ) {
        if( ai_cache.water_plan.active() && ai_cache.water_plan.target == destination ) {
            autonomous_announce( "drink", _( "I'll get some drinking water nearby." ) );
        } else if( ai_cache.food_plan.active() && ai_cache.food_plan.target == destination ) {
            autonomous_announce( "eat", _( "I'll get something to eat nearby." ) );
        } else if( ai_cache.warmth_plan.active() && ai_cache.warmth_plan.target == destination ) {
            autonomous_announce( "warmth", _( "I'll find somewhere warmer nearby." ) );
        } else if( ai_cache.sleep_plan.active() && ai_cache.sleep_plan.target == destination ) {
            autonomous_announce( "sleep", _( "I'll find a nearby place to rest." ) );
        }
    }
    const tripoint_bub_ms before = pos_bub();
    move_to_next();
    return pos_bub() != before;
}

std::vector<npc::scored_shelter> npc::find_nearby_shelters() const
{
    std::vector<scored_shelter> results;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    const map &here = rt->current_map();
    const tripoint_bub_ms &cur = pos_bub();
    if( here.has_flag( ter_furn_flag::TFLAG_INDOORS, cur ) ) {
        return results;
    }
    const creature_tracker &creatures = *rt->creatures();
    for( const tripoint_bub_ms &p : closest_points_first( cur, 6 ) ) {
        if( p == cur ) {
            continue;
        }
        if( is_no_go_position( here.get_abs( p ) ) ) {
            continue;
        }
        if( !here.has_flag( ter_furn_flag::TFLAG_INDOORS, p ) ) {
            continue;
        }
        if( !here.passable( p ) ) {
            continue;
        }
        if( creatures.creature_at( p ) ) {
            continue;
        }
        if( !sees( here, p ) ) {
            continue;
        }
        results.push_back( { p, rl_dist( cur, p ) } );
    }
    std::sort( results.begin(), results.end(),
    []( const scored_shelter & a, const scored_shelter & b ) {
        return a.dist < b.dist;
    } );
    return results;
}

// Check whether a harvest at a position yields items with positive quench.
static bool harvest_yields_water( const map &here, const tripoint_bub_ms &p )
{
    // Wildveggies forage can yield various items; some have quench.
    if( here.ter( p ).obj().has_examine( iexamine::shrub_wildveggies ) ) {
        return true;
    }
    const harvest_id &harvest = ccb::domains::maps::get_harvest( here,  p );
    if( harvest.is_null() || harvest->empty() ) {
        return false;
    }
    for( const harvest_entry &entry : harvest->entries() ) {
        const itype *drop_type = item::find_type( itype_id( entry.drop ) );
        if( drop_type && drop_type->comestible && drop_type->comestible->quench > 0 ) {
            return true;
        }
    }
    return false;
}

// Check whether a harvest at a position yields food (has caloric or food-category drops).
static bool harvest_yields_food( const map &here, const tripoint_bub_ms &p )
{
    if( here.ter( p ).obj().has_examine( iexamine::shrub_wildveggies ) ) {
        return true;
    }
    const harvest_id &harvest = ccb::domains::maps::get_harvest( here,  p );
    if( harvest.is_null() || harvest->empty() ) {
        return false;
    }
    for( const harvest_entry &entry : harvest->entries() ) {
        const itype *drop_type = item::find_type( itype_id( entry.drop ) );
        if( drop_type && ( ( drop_type->comestible && drop_type->comestible->has_calories() ) ||
                           drop_type->category_force == item_category_food ) ) {
            return true;
        }
    }
    return false;
}

std::vector<npc::scored_water_source> npc::find_nearby_harvestable( bool food_only ) const
{
    std::vector<scored_water_source> results;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    for( const tripoint_bub_ms &p : closest_points_first( pos_bub(), 6 ) ) {
        if( is_no_go_position( here.get_abs( p ) ) ) {
            continue;
        }
        // Detect both harvest-system terrain (fruit trees, berry bushes)
        // and examine-action foraging (underbrush -> shrub_wildveggies).
        const bool harvestable = ccb::domains::maps::is_harvestable( here,  p ) ||
                                 here.ter( p ).obj().has_examine( iexamine::shrub_wildveggies );
        if( !harvestable ) {
            continue;
        }
        if( food_only && !harvest_yields_food( here, p ) ) {
            continue;
        }
        if( !sees( here, p ) ) {
            continue;
        }
        results.push_back( { p, rl_dist( pos_bub(), p ) } );
    }
    std::sort( results.begin(), results.end(),
    []( const scored_water_source & a, const scored_water_source & b ) {
        return a.dist < b.dist;
    } );
    return results;
}

std::vector<npc::need_candidate> npc::find_food_candidates()
{
    std::vector<need_candidate> candidates;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr && rt->overmaps() != nullptr );
    map &here = rt->current_map();

    // Ground food items: same filter chain as the executor's consumption
    // path (would_take_that, rate_food, will_eat). Already sorted by
    // descending score from find_nearby_food().
    for( const scored_item &si : find_nearby_food( consume_filter::food_only ) ) {
        candidates.push_back( {
            need_source::ground_item,
            here.get_abs( si.loc.pos_bub( here ) ),
            si.score
        } );
    }

    // Harvestable terrain (food-yielding only). Score by negative distance
    // so closer sources rank higher, but all rank below scored ground items.
    for( const scored_water_source &h : find_nearby_harvestable( true ) ) {
        candidates.push_back( {
            need_source::harvestable,
            here.get_abs( h.pos ),
            -static_cast<float>( h.dist )
        } );
    }

    // Camp food: optimistic availability check (supply > 0 + access).
    // Real consumption in consume_food_from_camp has stricter thresholds
    // (hunger, stomach room, calorie balance). This is intentional: the
    // candidate exists for predicate reporting, not for sticky planning.
    const Character &pc = rt->player();
    overmapbuffer &omb = *rt->overmaps();
    for( const tripoint_abs_omt &camp_pos : pc.identity().camps ) {
        if( rl_dist( camp_pos.xy(), pos_abs_omt().xy() ) < 3 ) {
            std::optional<basecamp *> bcp = omb.find_camp( camp_pos.xy() );
            if( bcp && ( *bcp )->fac() != nullptr && ( *bcp )->fac()->food_supply().kcal() > 0 &&
                ( *bcp )->allowed_access_by( *this ) ) {
                candidates.push_back( { need_source::camp_food, tripoint_abs_ms{}, 0.0f } );
                break;
            }
        }
    }

    return candidates;
}

std::vector<npc::need_candidate> npc::find_water_candidates()
{
    std::vector<need_candidate> candidates;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr && rt->overmaps() != nullptr );
    map &here = rt->current_map();

    // Ground drink items: same filter chain as find_nearby_food.
    for( const scored_item &si : find_nearby_food( consume_filter::drink_only ) ) {
        candidates.push_back( {
            need_source::ground_item,
            here.get_abs( si.loc.pos_bub( here ) ),
            si.score
        } );
    }

    // Water terrain sources (wells, rivers). Score by negative distance.
    for( const scored_water_source &ws : find_nearby_water_sources() ) {
        candidates.push_back( {
            need_source::water_terrain,
            here.get_abs( ws.pos ),
            -static_cast<float>( ws.dist )
        } );
    }

    // Harvestable terrain with quench-positive drops (fruits, berries).
    // Last-resort fallback, scored below direct water sources.
    for( const scored_water_source &h : find_nearby_harvestable( false ) ) {
        if( harvest_yields_water( here, h.pos ) ) {
            candidates.push_back( {
                need_source::harvestable,
                here.get_abs( h.pos ),
                -static_cast<float>( h.dist ) - 100.0f
            } );
        }
    }

    // Camp water: same optimistic-availability pattern as camp food above.
    const Character &pc = rt->player();
    overmapbuffer &omb = *rt->overmaps();
    for( const tripoint_abs_omt &camp_pos : pc.identity().camps ) {
        if( rl_dist( camp_pos.xy(), pos_abs_omt().xy() ) < 3 ) {
            std::optional<basecamp *> bcp = omb.find_camp( camp_pos.xy() );
            if( bcp && ( *bcp )->has_water() &&
                ( *bcp )->allowed_access_by( *this, true ) ) {
                candidates.push_back( { need_source::camp_water, tripoint_abs_ms{}, 0.0f } );
                break;
            }
        }
    }

    return candidates;
}

std::vector<npc::need_candidate> npc::find_warmth_candidates()
{
    std::vector<need_candidate> candidates;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();

    // Ground clothing items: scored by warmth value.
    for( const scored_item &si : find_nearby_warm_clothing() ) {
        candidates.push_back( {
            need_source::ground_clothing,
            here.get_abs( si.loc.pos_bub( here ) ),
            si.score
        } );
    }

    // Shelter: scored by negative distance (always below clothing).
    for( const scored_shelter &s : find_nearby_shelters() ) {
        candidates.push_back( {
            need_source::shelter,
            here.get_abs( s.pos ),
            -static_cast<float>( s.dist )
        } );
    }

    // Fire: last-resort warmth strategy. Scored below all shelter
    // (preserves current BT ordering: clothes > shelter > fire).
    if( auto spot = find_fire_spot(); spot ) {
        candidates.push_back( {
            need_source::fire_spot,
            here.get_abs( *spot ),
            -1000.0f
        } );
    }

    // Sort descending by score so step 3 picks the best candidate.
    std::sort( candidates.begin(), candidates.end(),
    []( const need_candidate & a, const need_candidate & b ) {
        return a.score > b.score;
    } );

    return candidates;
}

bool npc::has_adjacent_fire() const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    for( const tripoint_bub_ms &adj : here.points_in_radius( pos_bub(), 1 ) ) {
        if( adj != pos_bub() && here.get_field( adj, fd_fire ) ) {
            return true;
        }
    }
    return false;
}
