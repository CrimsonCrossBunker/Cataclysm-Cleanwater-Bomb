#include "activities/activity_actor.h"
#include "domains/systems/spell_casting_choice.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_set>
#include <vector>
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_mining_daily.h"
#include "activities/actor_defs_sort_mount.h"
#include "activities/actor_defs_zone_multi.h"
#include "activities/activity_helpers.h"
#include "activities/activity_item_handling.h"
#include "activities/activity_liquid_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/map/clzones.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/crafting/crafting_internal.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/gates.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mtype.h"
#include "domains/npc/npctalk.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "activities/repair_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/npc/npc.h"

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

static const activity_id ACT_FETCH_REQUIRED( "ACT_FETCH_REQUIRED" );
static const activity_id ACT_OPERATION( "ACT_OPERATION" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_under_operation( "under_operation" );

namespace io
{
template<>
std::string enum_to_string<zone_activity_stage>( zone_activity_stage stage )
{
    switch( stage ) {
        case UNINIT: {
            return "UNINIT";
        };
        case INIT: {
            return "INIT";
        };
        case THINK: {
            return "THINK";
        };
        case DO: {
            return "DO";
        };
        default:
            return "LAST";
    }
}
} // namespace io

zone_query_context multi_zone_activity_actor::query_for( const Character &who ) const
{
    const bool owned = !progress->owner.is_valid() || progress->owner == who.getID();
    return zone_query_context::for_character( who,
            owned ? progress->personal_origin.value_or( who.pos_abs() ) : who.pos_abs() );
}

void multi_zone_activity_actor::start( player_activity &, Character &who )
{
    if( progress->owner.is_valid() && progress->owner != who.getID() ) {
        progress = std::make_shared<work_progress>();
    }
    progress->owner = who.getID();
    if( !progress->personal_origin ) {
        // Fetching is a child of the same work order, not a new personal-zone origin.
        if( get_type() == ACT_FETCH_REQUIRED && !who.mind().backlog.empty() ) {
            const activity_actor *parent_actor = who.mind().backlog.front().actor.get();
            if( parent_actor != nullptr && parent_actor->is_multi_zone_activity() ) {
                if( const auto ctx = parent_actor->zone_query_for( who ) ) {
                    progress->personal_origin = ctx->origin;
                }
            }
        }
        if( !progress->personal_origin ) {
            progress->personal_origin = who.pos_abs();
        }
    }
}

void multi_zone_activity_actor::read_context( const JsonObject &data )
{
    progress = std::make_shared<work_progress>();
    data.read( "zone_owner", progress->owner );
    data.read( "personal_origin", progress->personal_origin );
}

void multi_zone_activity_actor::write_context( JsonOut &out ) const
{
    out.member( "zone_owner", progress->owner );
    out.member( "personal_origin", progress->personal_origin );
}

std::unordered_set<tripoint_abs_ms> multi_zone_activity_actor::multi_activity_locations(
    Character  &you )
{
    const zone_query_context query = query_for( you );
    return multi_activity_actor::generic_locations( you, get_type(), &query );
}

std::optional<requirement_id> multi_zone_activity_actor::multi_activity_requirements(
    Character &, activity_reason_info &, const tripoint_bub_ms &, const zone_data * )
{
    return std::nullopt;
}

void multi_zone_activity_actor::do_turn( player_activity &act, Character &you )
{
    const character_action_guard lifetime( you );
    activity_id prior_act = get_type();
    bool activity_continues = simulate_turn( act, you, false );
    if( !lifetime || act.actor.get() != this ) {
        return;
    }
    // If this activity still exists and was not successful or resulted in a new travel route, end it
    if( ( you.has_destination() || !activity_continues ) &&
        !act.is_null() && ( prior_act == you.mind().activity.id() ) ) {
        // Nuke the current activity, leaving the backlog alone
        // No multi_zone_activity_actor functions will be called from this point, so `this` can be nullptr
        you.mind().activity = player_activity();
    }
}

namespace
{

enum class multi_zone_tile_step {
    next_tile,
    stop_scan,
    continue_activity,
    end_activity
};

multi_zone_tile_step try_process_multi_zone_tile(
    multi_zone_activity_actor &actor, player_activity &act,
    player_activity &current_act_copy, const activity_id &current_activity,
    Character &you, map &here, const character_action_guard &lifetime,
    const std::unordered_set<tripoint_abs_ms> &src_set,
    std::unordered_set<tripoint_abs_ms> *cached_sources,
    const tripoint_abs_ms &src, bool check_only,
    requirement_failure_reasons &req_fail_reason )
{
    const tripoint_bub_ms &src_bub = here.get_bub( src );
    if( !check_only && !here.inbounds( src_bub ) ) {
        if( zone_sorting::sorter_out_of_bounds( you, current_activity ) ) {
            return multi_zone_tile_step::end_activity;
        }
        zone_activity_stage dummy;
        if( !zone_sorting::route_to_destination( you, act, src_bub, dummy ) ) {
            return multi_zone_tile_step::next_tile;
        }
        return multi_zone_tile_step::end_activity;
    }

    you.invalidate_crafting_inventory();
    activity_reason_info act_info = actor.multi_activity_can_do( you, src_bub );
    if( !lifetime || ( !check_only && act.actor.get() != &actor ) ) {
        return multi_zone_tile_step::end_activity;
    }

    req_fail_reason = requirement_failure_reasons();
    const requirement_check_result req_res = actor.check_requirements(
                you, act_info, src, src_bub, src_set, check_only );
    if( !lifetime || req_res == requirement_check_result::RETURN_EARLY ||
        ( !check_only && act.actor.get() != &actor ) || !you.mind().activity ) {
        if( cached_sources != nullptr ) {
            cached_sources->erase( src );
        }
        return multi_zone_tile_step::end_activity;
    }
    req_fail_reason.convert_requirement_check_result( req_res );
    if( req_fail_reason.check_skip_location() ) {
        if( cached_sources != nullptr ) {
            cached_sources->erase( src );
        }
        if( !check_only && multi_activity_actor::activity_reason_continue( act_info.reason ) ) {
            you.mod_moves( -1 );
            if( you.get_moves() <= 0 ) {
                return multi_zone_tile_step::stop_scan;
            }
        }
        return multi_zone_tile_step::next_tile;
    }

    std::optional<bool> route_result = multi_activity_actor::route(
                                           you, current_act_copy, src_bub, req_fail_reason, check_only );
    if( !lifetime || ( !check_only && act.actor.get() != &actor ) ) {
        return multi_zone_tile_step::end_activity;
    }
    if( !route_result ) {
        if( cached_sources != nullptr ) {
            cached_sources->erase( src );
        }
        return multi_zone_tile_step::next_tile;
    }
    if( *route_result ) {
        return multi_zone_tile_step::continue_activity;
    }

    if( !multi_activity_actor::can_do_in_dark( current_activity ) &&
        you.fine_detail_vision_mod( you.pos_bub() ) > LIGHT_AMBIENT_DIM ) {
        you.add_msg_player_or_npc( m_info, _( "It is too dark to work here." ),
                                   _( "%s aborts the %s activity because it's too dark to continue." ),
                                   you.disp_name(), current_activity.c_str() );
        return multi_zone_tile_step::end_activity;
    }

    if( check_only ) {
        return multi_zone_tile_step::continue_activity;
    }
    const bool failed = actor.multi_activity_do( you, act_info, src, src_bub );
    if( !lifetime ) {
        return multi_zone_tile_step::end_activity;
    }
    if( act.actor.get() != &actor || !failed ) {
        return multi_zone_tile_step::continue_activity;
    }
    return multi_zone_tile_step::next_tile;
}

} // namespace

bool multi_zone_activity_actor::simulate_turn( player_activity &act, Character &you,
        bool check_only )
{
    const character_action_guard lifetime( you );
    if( !check_only ) {
        start( act, you );
    }
    map &here = target_map( you );
    const tripoint_abs_ms abspos = here.get_abs( you.pos_bub() );
    // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
    player_activity current_act_copy = act;
    activity_id current_activity = current_act_copy.id();

    if( !check_only ) {
        you.mod_moves( -1 );
    }

    const auto cache = progress;
    const bool use_cache = !check_only && current_activity != ACT_FETCH_REQUIRED;
    const uint64_t revision =
        ( you.world() != nullptr && you.world()->zones() != nullptr ) ?
        you.world()->zones()->revision() : 0;
    const bool cache_hit = use_cache && cache->act_type == current_activity &&
                           cache->scan_origin == abspos && cache->owner == you.getID() &&
                           cache->zone_revision == revision &&
                           ( !cache->sources.empty() || cache->initial_count == 0 );
    std::unordered_set<tripoint_abs_ms> src_set;
    if( cache_hit ) {
        src_set = cache->sources;
    } else {
        src_set = multi_activity_locations( you );
        if( !lifetime || ( !check_only && act.actor.get() != this ) ) {
            return false;
        }
        if( use_cache ) {
            cache->initial_count = src_set.size();
            cache->sources = src_set;
            cache->act_type = current_activity;
            cache->scan_origin = abspos;
            cache->zone_revision =
                ( you.world() != nullptr && you.world()->zones() != nullptr ) ?
                you.world()->zones()->revision() : 0;
        }
    }

    std::vector<tripoint_abs_ms> src_sorted = get_sorted_tiles_by_distance( abspos, src_set );
    if( current_activity == ACT_FETCH_REQUIRED && src_sorted.empty() ) {
        if( !check_only ) {
            fetch_required_activity_actor *as_fetch = static_cast<fetch_required_activity_actor *>( this );
            as_fetch->set_npc_fetch_history( you );
        }
        act.set_to_null();
        return true;
    }

    requirement_failure_reasons req_fail_reason;
    std::unordered_set<tripoint_abs_ms> *cached_sources = use_cache ? &cache->sources : nullptr;
    for( const tripoint_abs_ms &src : src_sorted ) {
        const multi_zone_tile_step step = try_process_multi_zone_tile(
                                              *this, act, current_act_copy, current_activity, you, here,
                                              lifetime, src_set, cached_sources, src, check_only, req_fail_reason );
        if( step == multi_zone_tile_step::continue_activity ) {
            return true;
        }
        if( step == multi_zone_tile_step::end_activity ) {
            return false;
        }
        if( step == multi_zone_tile_step::stop_scan ) {
            break;
        }
    }

    if( !check_only ) {
        if( multi_activity_actor::out_of_moves( you ) ) {
            return true;
        }
        multi_activity_actor::revert_npc_post_activity( you, current_activity, src_set.empty() );
        if( !( you.has_native_player_control() ||
               ( you.world() != nullptr && you.world()->controls() != nullptr &&
                 you.world()->controls()->controlled( you ) ) ) ) {
            multi_activity_actor::activity_failure_message( you, current_activity, req_fail_reason,
                    src_sorted.empty() );
        }
    }
    return false;
}

/** Check if this activity can not be done immediately because it has some requirements */
requirement_check_result multi_zone_activity_actor::check_requirements( Character &you,
        activity_reason_info &act_info,
        const tripoint_abs_ms &src, const tripoint_bub_ms &src_loc,
        const std::unordered_set<tripoint_abs_ms> &src_set,
        bool check_only )
{
    const zone_query_context query = query_for( you );
    map &here = target_map( you );
    if( you.world() == nullptr || you.world()->zones() == nullptr ) {
        return requirement_check_result::SKIP_LOCATION;
    }
    zone_manager &mgr = *you.world()->zones();
    const activity_id act_id = get_type();

    bool &can_do_it = act_info.can_do;
    const do_activity_reason &reason = act_info.reason;
    const faction_id fac_id = you.get_faction_id();
    const zone_data *zone =
        mgr.get_zone_at( src, ccb::internal::crafting_split::get_zone_for_act(
                             here, src_loc, mgr, act_id, fac_id, &query ),
                         fac_id, &query );

    const bool needs_to_be_in_zone =
        ccb::internal::crafting_split::activity_must_be_in_zone( here, act_id, src_loc );
    // some activities require the target tile to be part of a zone.
    // tidy up activity doesn't - it wants things that may not be in a zone already - things that may have been left lying around.
    if( needs_to_be_in_zone && !zone ) {
        can_do_it = false;
        return requirement_check_result::SKIP_LOCATION_NO_ZONE;
    }
    // requirements were pre-satisfied
    if( can_do_it ) {
        return requirement_check_result::CAN_DO_LOCATION;
    }
    if( reason == do_activity_reason::REFUSES_THIS_WORK ) {
        you.add_msg_if_player( m_info,
                               _( "There's a human corpse there.  You wouldn't want to butcher it by accident." ) );
        if( !( you.has_native_player_control() ||
               ( you.world() != nullptr && you.world()->controls() != nullptr &&
                 you.world()->controls()->controlled( you ) ) ) ) {
            add_msg_if_player_sees( you, m_info, _( "%s refuses to butcher a human corpse." ),
                                    you.disp_name() );
        }
    }

    if( multi_activity_actor::activity_reason_quit( reason ) ) {
        return multi_activity_actor::requirement_fail( you, reason, act_id, zone );
    } else if( multi_activity_actor::activity_reason_continue( reason ) ) {
        // we can do it, but we need to fetch some stuff first
        // before we set the task to fetch components - is it even worth it? are the components anywhere?
        if( !( you.has_native_player_control() ||
               ( you.world() != nullptr && you.world()->controls() != nullptr &&
                 you.world()->controls()->controlled( you ) ) ) ) {
            if( zone ) {
                add_msg_if_player_sees( you, m_info,
                                        _( "%s is trying to find necessary items to do the %s job on zone %s, reason %s" ),
                                        you.disp_name(), act_id.c_str(), zone->get_name(), do_activity_reason_string[int( reason )] );
            } else {
                add_msg_if_player_sees( you, m_info,
                                        _( "%s is trying to find necessary items to do the %s job, reason %s" ),
                                        you.disp_name(), act_id.c_str(), do_activity_reason_string[int( reason )] );
            }
        }

        //set up loot and in-range locations
        std::vector<tripoint_bub_ms> loot_zone_spots;
        std::vector<tripoint_bub_ms> combined_spots;
        for( const tripoint_bub_ms &elem : mgr.get_point_set_loot(
                 you.pos_abs(), MAX_VIEW_DISTANCE, you.uses_zone_npc_rules(), fac_id,
                 &query ) ) {
            loot_zone_spots.emplace_back( elem );
            combined_spots.emplace_back( elem );
        }
        for( const tripoint_bub_ms &elem : here.points_in_radius( src_loc, pickup_range, pickup_range ) ) {
            combined_spots.push_back( elem );
        }
        multi_activity_actor::add_basecamp_storage_to_loot_zone_list( mgr, src_loc, you, loot_zone_spots,
                combined_spots );

        //begin requirements
        std::optional<requirement_id> activity_requirements = multi_activity_requirements( you, act_info,
                src_loc, zone );
        //end requirements

        // requirement check was invalid, skip this location
        if( !activity_requirements || *activity_requirements == requirement_id::NULL_ID() ) {
            return requirement_check_result::SKIP_LOCATION;
        }
        // Remove the requirements already met
        requirement_id what_we_need = multi_activity_actor::remove_met_requirements( *activity_requirements,
                                      you );

        bool tool_pickup = multi_activity_actor::activity_reason_picks_up_tools( reason );
        // is it even worth fetching anything if there isn't enough nearby?
        if( !multi_activity_actor::are_requirements_nearby( tool_pickup ? loot_zone_spots : combined_spots,
                what_we_need, you, act_id, tool_pickup, src_loc ) ) {
            const tripoint_bub_ms you_pos_bub = you.pos_bub();
            if( zone ) {
                add_msg_if_player_sees( you.world(), you_pos_bub, m_info, string_format(
                                            _( "The required items are not available to complete the %s task at zone %s." ),
                                            act_id.c_str(), zone->get_name() ) );
            } else {
                add_msg_if_player_sees( you.world(), you_pos_bub, m_info, string_format(
                                            _( "The required items are not available to complete the %s task." ),
                                            act_id.c_str() ) );
            }
            //TODO: this is hacky, move it
            if( reason == do_activity_reason::NEEDS_VEH_DECONST ||
                reason == do_activity_reason::NEEDS_VEH_REPAIR ) {
                you.mind().activity_vehicle_part_index = -1;
            }
            return requirement_check_result::SKIP_LOCATION;
        } else {
            if( !check_only ) {
                return fetch_requirements( you, what_we_need, act_info, src, src_loc, src_set );
            }
            return requirement_check_result::RETURN_EARLY;
        }
    }
    return requirement_check_result::SKIP_LOCATION_NO_MATCH;
}

bool multi_zone_activity_actor::can_resume_with_internal( const activity_actor &,
        const Character & ) const
{
    return true;
}

requirement_check_result multi_zone_activity_actor::fetch_requirements( Character &you,
        requirement_id what_we_need, activity_reason_info &act_info, const tripoint_abs_ms &src,
        const tripoint_bub_ms &src_loc, const std::unordered_set<tripoint_abs_ms> &src_set )
{

    map &here = target_map( you );

    if( const npc *npc_you = you.as_npc();
        npc_you != nullptr &&
        !( you.has_native_player_control() ||
           ( you.world() != nullptr && you.world()->controls() != nullptr &&
             you.world()->controls()->controlled( you ) ) ) &&
        npc_you->job.fetch_history.count( what_we_need.str() ) != 0 &&
        npc_you->job.fetch_history.at( what_we_need.str() ) == calendar::now( you.world() ) ) {
        // this may be a failed fetch already. Quit task to avoid infinite loop.
        you.mind().activity = player_activity();
        you.mind().backlog.clear();
        multi_activity_actor::check_npc_revert( you );
        return requirement_check_result::SKIP_LOCATION;
    }
    // come back here after successfully fetching your stuff
    std::vector<tripoint_bub_ms> local_src_set;
    local_src_set.reserve( src_set.size() );
    for( const tripoint_abs_ms &elem : src_set ) {
        local_src_set.push_back( here.get_bub( elem ) );
    }
    std::vector<tripoint_bub_ms> candidates;
    for( const tripoint_bub_ms &point_elem :
         here.points_in_radius( src_loc, pickup_range - 1, 0 ) ) {
        // we don't want to place the components where they could interfere with our ( or someone else's ) construction spots
        if( ( std::find( local_src_set.begin(), local_src_set.end(),
                         point_elem ) != local_src_set.end() ) || !here.can_put_items_ter_furn( point_elem ) ) {
            continue;
        }
        candidates.push_back( point_elem );
    }
    if( candidates.empty() ) {
        add_msg_if_player_sees( you,
                                _( "Failed to find a non-zoned suitably empty tile to drop fetched items within range of work activity." ) );
        you.mind().activity = player_activity();
        you.mind().backlog.clear();
        multi_activity_actor::check_npc_revert( you );
        return requirement_check_result::SKIP_LOCATION_NO_LOCATION;
    }

    you.assign_activity( fetch_required_activity_actor( what_we_need, act_info.reason, here.get_abs(
                             candidates[std::max( 0, static_cast<int>( candidates.size() / 2 ) )] ), src ) );
    return requirement_check_result::RETURN_EARLY;
}

void multi_zone_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    write_context( jsout );
    jsout.end_object();
}

void fetch_required_activity_actor::set_npc_fetch_history( Character &you )
{
    if( !fetch_requirements.is_empty() &&
        !( you.has_native_player_control() ||
           ( you.world() != nullptr && you.world()->controls() != nullptr &&
             you.world()->controls()->controlled( you ) ) ) ) {
        if( npc *npc_you = you.as_npc() ) {
            npc_you->job.fetch_history[fetch_requirements.str()] = calendar::now( you.world() );
        }
    }
}

bool fetch_required_activity_actor::fetch_activity_valid( const Character &you ) const
{
    if( you.mind().backlog.empty() || !you.mind().backlog.front().is_multi_type() ) {
        debugmsg( "fetch activity assigned without a corresponding multi-activity" );
        return false;
    }
    // Older saves omitted the fetch payload. End this child and let the parent
    // recompute its requirements instead of dereferencing an empty requirement id.
    return fetch_requirements.is_valid() && !fetch_requirements.is_null();
}

std::unordered_set<tripoint_abs_ms> fetch_required_activity_actor::multi_activity_locations(
    Character &you )
{
    map &here = target_map( you );
    std::unordered_set<tripoint_abs_ms> src_set;

    // get the right zones for the items in the requirements.
    // we previously checked if the items are nearby before we set the fetch task
    // but we will check again later, to be sure nothings changed.
    std::vector<std::tuple<tripoint_bub_ms, itype_id, int>> mental_map =
                requirements_map( you, MAX_VIEW_DISTANCE );
    for( const auto &elem : mental_map ) {
        const tripoint_bub_ms &elem_point = std::get<0>( elem );
        src_set.insert( here.get_abs( elem_point ) );
    }
    ccb::internal::crafting_split::prune_dangerous_field_locations( here, src_set );

    return src_set;
}

bool fetch_required_activity_actor::multi_activity_do( Character &you,
        const activity_reason_info &act_info,
        const tripoint_abs_ms &, const tripoint_bub_ms &src_loc )
{
    const do_activity_reason &reason = act_info.reason;

    if( reason == do_activity_reason::CAN_DO_FETCH ) {
        if( fetch_activity( you, src_loc, ACT_FETCH_REQUIRED, MAX_VIEW_DISTANCE ) ) {
            return false;
        }
    }
    return true;
}

void fetch_required_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    write_context( jsout );
    if( fetch_requirements.is_valid() && !fetch_requirements.is_null() ) {
        // Reduced requirements are created at runtime; their ids alone do not
        // survive a process restart.
        jsout.member( "requirements", fetch_requirements.obj() );
    }
    jsout.member( "act_reason", do_activity_reason_string.at( static_cast<size_t>( act_reason ) ) );
    jsout.member( "fetched_item_destination", fetched_item_destination );
    jsout.member( "fetch_for_activity_position", fetch_for_activity_position );
    jsout.end_object();
}

std::unique_ptr<activity_actor> fetch_required_activity_actor::deserialize( JsonValue &jsin )
{
    fetch_required_activity_actor actor;
    const JsonObject data = jsin.get_object();
    actor.read_context( data );
    if( data.has_object( "requirements" ) ) {
        requirement_data requirements;
        requirements.deserialize( data.get_object( "requirements" ) );
        actor.fetch_requirements = multi_activity_actor::hash_and_cache_requirement_data( requirements );
    }
    const std::string reason = data.get_string( "act_reason", "UNKNOWN_ACTIVITY" );
    const auto found = std::find( do_activity_reason_string.begin(), do_activity_reason_string.end(),
                                  reason );
    if( found != do_activity_reason_string.end() ) {
        actor.act_reason = static_cast<do_activity_reason>( std::distance(
                               do_activity_reason_string.begin(),
                               found ) );
    }
    data.read( "fetched_item_destination", actor.fetched_item_destination );
    data.read( "fetch_for_activity_position", actor.fetch_for_activity_position );
    return actor.clone();
}

std::unique_ptr<activity_actor> multi_mine_activity_actor::deserialize( JsonValue &jsin )
{
    multi_mine_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

void migration_cancel_activity_actor::do_turn( player_activity &act, Character &who )
{
    // Stop the activity
    act.set_to_null();

    // Do activity-specific reversion
    revert( act, who );

    // Ensure that neither avatars nor npcs end up in an invalid state
    who.revert_after_activity();
    ccb::domains::character::clear_destination( who );
    who.mind().backlog.clear();
}

void migration_cancel_activity_actor::revert( player_activity &, Character &who )
{
    if( migrated_id == ACT_OPERATION ) {
        who.remove_effect( effect_under_operation );
        who.remove_effect( effect_narcosis );
        who.remove_effect( effect_sleep );
    }
}

void migration_cancel_activity_actor::serialize( JsonOut &jsout ) const
{
    // This will probably never be called, but write null to avoid invalid json in
    // the case that it is
    jsout.write_null();
}

std::unique_ptr<activity_actor> migration_cancel_activity_actor::deserialize( JsonValue & )
{
    return migration_cancel_activity_actor().clone();
}

