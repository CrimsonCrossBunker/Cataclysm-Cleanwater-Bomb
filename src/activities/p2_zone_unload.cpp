#include "activities/activity_actor.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_sort_mount.h"
#include "activities/actor_defs_wait_service.h"
#include "activities/actor_defs_zone_multi.h"

#include <cstddef>
#include <stdexcept>
#include <unordered_set>

#include "domains/character/character_action_guard.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/messages.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}
} // namespace

static const zone_type_id zone_type_LOOT_IGNORE( "LOOT_IGNORE" );
static const zone_type_id zone_type_LOOT_IGNORE_FAVORITES( "LOOT_IGNORE_FAVORITES" );
static const zone_type_id zone_type_STRIP_CORPSES( "STRIP_CORPSES" );
static const zone_type_id zone_type_UNLOAD_ALL( "UNLOAD_ALL" );

void mop_activity_actor::start( player_activity &act, Character & )
{
    act.moves_total = moves;
    act.moves_left = moves;
}

void mop_activity_actor::finish( player_activity &act, Character &who )
{
    // Blind character have a 1/3 chance of actually mopping.
    const bool will_mop = ccb::sim::random::chance( who.world(),  who.is_blind() ? 1 : 3 );
    if( will_mop ) {
        map &here = target_map( who );
        ccb::domains::maps::mop_spills( here,  here.get_bub( act.placement ) );
    }
    act.set_to_null();
}

void mop_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves", moves );

    jsout.end_object();
}

std::unique_ptr<activity_actor> mop_activity_actor::deserialize( JsonValue &jsin )
{
    mop_activity_actor actor( {} );

    JsonObject data = jsin.get_object();

    data.read( "moves", actor.moves );

    return actor.clone();
}

std::unique_ptr<activity_actor> multi_mop_activity_actor::deserialize( JsonValue &jsin )
{
    multi_mop_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

void zone_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();

    jsout.member( "moves", moves );
    jsout.member( "num_processed", num_processed );
    jsout.member( "stage", stage );
    jsout.member( "scope", static_cast<int>( scope ) );
    jsout.member( "coord_set", coord_set );
    jsout.member( "placement", placement );
    jsout.member( "personal_origin", personal_origin );
    jsout.member( "zone_owner", zone_owner );

    jsout.end_object();
}

std::unique_ptr<activity_actor> unload_loot_activity_actor::deserialize( JsonValue &jsin )
{
    unload_loot_activity_actor actor;

    JsonObject data = jsin.get_object();

    data.read( "moves", actor.moves );
    data.read( "num_processed", actor.num_processed );
    data.read( "stage", actor.stage );
    const int scope = data.get_int( "scope", 0 );
    if( scope < 0 || scope > static_cast<int>( zone_scope::personal_only ) ) {
        data.throw_error_at( "scope", "Invalid sorting scope" );
    }
    actor.scope = static_cast<zone_scope>( scope );
    data.read( "coord_set", actor.coord_set );
    data.read( "placement", actor.placement );
    data.read( "personal_origin", actor.personal_origin );
    data.read( "zone_owner", actor.zone_owner );

    return actor.clone();
}

void zone_activity_actor::ensure_zone_origin( const Character &who )
{
    if( zone_owner.is_valid() && zone_owner != who.getID() ) {
        personal_origin.reset();
        coord_set.clear();
        stage = INIT;
    }
    zone_owner = who.getID();
    if( !personal_origin ) {
        personal_origin = who.pos_abs();
    }
}

void zone_activity_actor::start( player_activity &act, Character &who )
{
    ensure_zone_origin( who );
    act.moves_total = moves;
    act.moves_left = moves;
}

void zone_activity_actor::do_turn( player_activity &act, Character &you )
{
    const character_action_guard lifetime( you );
    const uint64_t activity_generation = you.mind().activity.identity_generation();
    ensure_zone_origin( you );
    update_vehicle_zone_cache( target_map( you ) );

    //Prepare activity stage
    if( stage == UNINIT ) {
        stage = INIT;
    }
    if( stage == INIT ) {
        stage_init( act, you );
        if( !lifetime || you.mind().activity.identity_generation() != activity_generation ||
            act.actor.get() != this ) {
            return;
        }
    }
    if( stage == THINK ) {
        add_msg_debug( debugmode::DF_ACTIVITY,
                       "zone_sort do_turn: THINK pos=(%d,%d) has_dest=%d coords=%zu",
                       you.pos_bub().x(), you.pos_bub().y(),
                       you.has_destination() ? 1 : 0,
                       coord_set.size() );
        if( !stage_think( act, you ) || !lifetime ||
            you.mind().activity.identity_generation() != activity_generation || act.actor.get() != this ) {
            return;
        }
    }
    if( stage == DO ) {
        //to end this activity, THINK stage must resolve all zone tiles
        if( zero_move_turn != calendar::now( you.world() ) ) {
            zero_move_turn = calendar::now( you.world() );
            zero_move_dispatches = 0;
        }
        const int moves_before = you.get_moves();
        const activity_actor *const dispatched = act.actor.get();
        stage_do( act, you );
        // stage_do can null this activity (routing) or swap in another one
        // (gunmod removal); either destroys this actor, so read no member
        // unless the activity still holds the dispatched actor
        if( !lifetime || you.mind().activity.identity_generation() != activity_generation ||
            act.is_null() ||
            act.actor.get() != dispatched ) {
            return;
        }
        if( you.get_moves() != moves_before ) {
            zero_move_dispatches = 0;
            return;
        }
        if( stage == DO && ++zero_move_dispatches > zero_move_budget() ) {
            // passes that spend nothing are normal; an unbroken run of them in one
            // turn is not, and the caller re-enters while moves remain
            add_msg_debug( debugmode::DF_ACTIVITY,
                           "zone activity: %d zero-move DO dispatches in one turn, forcing THINK",
                           zero_move_dispatches );
            zero_move_dispatches = 0;
            on_no_progress( you );
            if( !lifetime || you.mind().activity.identity_generation() != activity_generation ||
                act.is_null() ||
                act.actor.get() != dispatched ) {
                return;
            }
            stage = THINK;
            you.mod_moves( -1 );
        }
        return;
    }
    // If we got here without restarting the activity, it means we're done
    ccb::sim::messages::push( you.world(),  m_info, _( "%s sorted out every item possible." ),
                              you.disp_name( false, true ) );
    if( !( you.world() != nullptr && you.world()->controls() != nullptr ?
           you.world()->controls()->controlled( you ) : you.has_native_player_control() ) ) {
        you.revert_after_activity();
    }
    act.set_to_null();
}

void zone_activity_actor::finish( player_activity &, Character & )
{
    //unused, zone activities do not have precalculated moves
}

void zone_activity_actor::update_vehicle_zone_cache( map &here )
{
    if( here.world() == nullptr || here.world()->zones() == nullptr ) {
        return;
    }
    zone_manager &mgr = *here.world()->zones();

    if( ccb::domains::maps::check_vehicle_zones( here,  here.get_abs_sub().z() ) ) {
        mgr.cache_vzones();
    }
}

// Subsequent same-type items in a sort batch cost 1/divisor of full handling.
zone_query_context zone_activity_actor::query_for( const Character &who ) const
{
    return zone_query_context::for_character( who,
            !zone_owner.is_valid() || zone_owner == who.getID() ? personal_origin.value_or( who.pos_abs() ) :
            who.pos_abs(), scope );
}

void unload_loot_activity_actor::stage_init( player_activity &, Character &you )
{

    ensure_zone_origin( you );
    const zone_query_context query = query_for( you );
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return;
    }
    const zone_manager &mgr = *you.world()->zones();
    const faction_id fac_id = you.get_faction_id();
    const tripoint_abs_ms abspos = you.pos_abs();

    coord_set.clear();
    for( const tripoint_abs_ms &p :
         mgr.get_near( zone_type_UNLOAD_ALL, abspos, MAX_VIEW_DISTANCE, nullptr,
                       fac_id, &query ) ) {
        coord_set.insert( p );
    }

    for( const tripoint_abs_ms &p :
         mgr.get_near( zone_type_STRIP_CORPSES, abspos, MAX_VIEW_DISTANCE, nullptr,
                       fac_id, &query ) ) {
        coord_set.insert( p );
    }
    stage = THINK;
}

bool unload_loot_activity_actor::stage_think( player_activity &act, Character &you )
{

    ensure_zone_origin( you );
    const zone_query_context query = query_for( you );
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return false;
    }
    const zone_manager &mgr = *you.world()->zones();
    map &here = target_map( you );
    const faction_id fac_id = you.get_faction_id();
    const tripoint_abs_ms abspos = you.pos_abs();

    // initialize num_processed
    num_processed = 0;
    std::vector<tripoint_abs_ms> src_set;
    src_set.reserve( coord_set.size() );
    for( const tripoint_abs_ms &p : coord_set ) {
        src_set.emplace_back( p );
    }
    // sort source tiles by distance
    const auto &src_sorted = get_sorted_tiles_by_distance( abspos, src_set );

    for( const tripoint_abs_ms &src : src_sorted ) {
        placement = src;
        coord_set.erase( src );

        const tripoint_bub_ms &src_bub = here.get_bub( src );
        if( !here.inbounds( src_bub ) ) {
            if( zone_sorting::sorter_out_of_bounds( you, *this ) ) {
                return false;
            }
            if( !zone_sorting::route_to_destination( you, act, src_bub, stage ) ) {
                continue;
            }
            return false;
        }

        if( zone_sorting::ignore_zone_position( you, src, mgr.has( zone_type_LOOT_IGNORE, src,
                                                fac_id, &query ), &query ) ) {
            continue;
        }

        //nothing to sort?
        bool cargo_empty = true;
        for( const vpart_reference &vpr :
             ccb::internal::crafting_split::zone_cargo_parts_at( here, src_bub ) ) {
            if( !vpr.items().empty() ) {
                cargo_empty = false;
                break;
            }
        }
        if( cargo_empty && here.i_at( src_bub ).empty() ) {
            continue;
        }

        bool is_adjacent_or_closer = square_dist( you.pos_bub(), src_bub ) <= 1;
        // before we unload any item, check if player is at or
        // adjacent to the loot source tile
        if( !is_adjacent_or_closer ) {
            if( !zone_sorting::route_to_destination( you, act, src_bub, stage ) ) {
                continue;
            }
            return false;
        }
        stage = DO;
        break;
    }
    return true;
}

void unload_loot_activity_actor::stage_do( player_activity &, Character &you )
{

    ensure_zone_origin( you );
    const zone_query_context query = query_for( you );
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return;
    }
    const zone_manager &mgr = *you.world()->zones();
    const map &here = target_map( you );
    const tripoint_abs_ms src( placement );
    const tripoint_bub_ms src_bub = here.get_bub( src );
    const faction_id fac_id = you.get_faction_id();

    if( !mgr.has( zone_type_UNLOAD_ALL, src, fac_id, &query ) &&
        !mgr.has( zone_type_STRIP_CORPSES, src, fac_id, &query ) ) {
        stage = THINK;
        return;
    }
    num_processed = std::max( 0, num_processed );
    bool is_adjacent_or_closer = square_dist( you.pos_bub(), src_bub ) <= 1;
    // before we move any item, check if player is at or
    // adjacent to the loot source tile
    if( !is_adjacent_or_closer ) {
        stage = THINK;
        return;
    }

    zone_sorting::zone_items items = ccb::internal::crafting_split::zone_populate_items( here,
                                     src_bub );

    zone_sorting::unload_sort_options zone_unload_options = zone_sorting::set_unload_options( you, src,
            false, &query );

    //Skip items that have already been processed
    for( auto it = items.begin() + std::min<size_t>( num_processed, items.size() ); it < items.end();
         ++it ) {

        item &thisitem = *it->first;

        // skip unpickable liquid
        if( thisitem.made_of_from_type( phase_id::LIQUID ) ) {
            ++num_processed;
            continue;
        }

        // skip favorite items in ignore favorite zones
        if( thisitem.is_favorite && mgr.has( zone_type_LOOT_IGNORE_FAVORITES, src, fac_id, &query ) ) {
            ++num_processed;
            continue;
        }

        const std::unordered_set<tripoint_abs_ms> dest_set;

        if( !zone_sorting::unload_item( you, src,
                                        zone_unload_options,
                                        it->second ? ccb::internal::crafting_split::zone_cargo_part_from_index(
                                            here, src_bub, *it->second ) : std::nullopt,
                                        it->first, dest_set, num_processed, &query ) ) {
            // Starting gunmod removal replaces this actor.  Resume from the
            // saved zone activity instead of continuing through destroyed state.
            return;
        }

        if( you.get_moves() <= 0 ) {
            return;
        }
    }

    //this location is sorted
    stage = THINK;
}

