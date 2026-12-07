#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <climits>
#include <numeric>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/map/clzones.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/inventory.h"
#include "domains/items/item_group.h"
#include "domains/items/item_location.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/rng.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/map/current_map.h"
#include "domains/worldgen/omdata.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/systems/messages.h"
#include "protocol/command.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_duffelbag( "duffelbag" );
static const itype_id itype_log( "log" );
static const oter_str_id oter_faction_hide_site_0( "faction_hide_site_0" );
static const oter_type_str_id oter_type_faction_hide_site_0( "faction_hide_site_0" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_improvised_shelter( "t_improvised_shelter" );
static const ter_str_id ter_t_stump( "t_stump" );
static const ter_str_id ter_t_trunk( "t_trunk" );
static const zone_type_id zone_type_CAMP_FOOD( "CAMP_FOOD" );
static const zone_type_id zone_type_CAMP_STORAGE( "CAMP_STORAGE" );

static const tripoint_omt_ms relay_site_stash{ 11, 10, 0 };

using namespace ccb::internal::camp_split;

namespace ccb::internal::camp_split
{
int om_harvest_ter_est( npc &comp, const tripoint_abs_omt &omt_tgt, const ter_id &t, int chance )
{
    return om_harvest_ter( comp, omt_tgt, t, chance, true, false );
}
int om_harvest_ter_break( npc &comp, const tripoint_abs_omt &omt_tgt, const ter_id &t, int chance )
{
    return om_harvest_ter( comp, omt_tgt, t, chance, false, false );
}
int om_harvest_ter( npc &comp, const tripoint_abs_omt &omt_tgt, const ter_id &t, int chance,
                    bool estimate, bool bring_back )
{
    const ter_t &ter_tgt = t.obj();
    cata_assert( comp.world() != nullptr );
    tinymap target_bay( comp.world() );
    target_bay.load( omt_tgt, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *target_bay.cast_to_map() );
    int harvested = 0;
    int total = 0;
    const tripoint_omt_ms mapmin{ 0, 0, omt_tgt.z() };
    const tripoint_omt_ms mapmax{ 2 * SEEX - 1, 2 * SEEY - 1, omt_tgt.z() };
    for( const tripoint_omt_ms &p : target_bay.points_in_rectangle( mapmin, mapmax ) ) {
        if( target_bay.ter( p ) == t && ccb::sim::random::ratio( comp.world(),  chance, 100 ) ) {
            total++;
            if( estimate ) {
                continue;
            }
            if( bring_back ) {
                const std::optional<map_ter_bash_info> &bash = ter_tgt.bash;
                if( bash ) {
                    for( const item &itm : item_group::items_from( ter_tgt.bash->drop_group,
                            calendar::now( comp.world() ) ) ) {
                        comp.companion_mission_inv.push_back( itm );
                    }
                    harvested++;
                    target_bay.ter_set( p, ter_tgt.bash->ter_set );
                }
            }
        }
    }
    target_bay.save();
    if( bring_back ) {
        return harvested;
    }
    return total;
}

int om_cutdown_trees_est( const tripoint_abs_omt &omt_tgt, int chance,
                          const ccb::sim::WorldRuntime *world )
{
    return om_cutdown_trees( omt_tgt, chance, true, false, world );
}
int om_cutdown_trees_logs( const tripoint_abs_omt &omt_tgt, int chance,
                           const ccb::sim::WorldRuntime *world )
{
    return om_cutdown_trees( omt_tgt, chance, false, true, world );
}
int om_cutdown_trees_trunks( const tripoint_abs_omt &omt_tgt, int chance,
                             const ccb::sim::WorldRuntime *world )
{
    return om_cutdown_trees( omt_tgt, chance, false, false, world );
}
int om_cutdown_trees( const tripoint_abs_omt &omt_tgt, int chance, bool estimate,
                      bool force_cut_trunk, const ccb::sim::WorldRuntime *world )
{
    cata_assert( world != nullptr );
    smallmap target_bay( const_cast<ccb::sim::WorldRuntime *>( world ) );
    // Redundant as long as map operations used aren't using get_map() transitively, but this makes it safe to do so later.
    swap_map swap( *target_bay.cast_to_map() );
    target_bay.load( omt_tgt, false );
    int harvested = 0;
    int total = 0;
    tripoint_omt_ms mapmin{ 0, 0, omt_tgt.z() };
    tripoint_omt_ms mapmax{ 2 * SEEX - 1, 2 * SEEY - 1, omt_tgt.z() + 1 };
    for( const tripoint_omt_ms &p : target_bay.points_in_rectangle( mapmin, mapmax ) ) {
        if( target_bay.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) &&
            ccb::sim::random::range( world,  0, 100 ) < chance ) {
            total++;
            if( estimate ) {
                continue;
            }
            // get a random number that is either 1 or -1
            point_rel_ms dir( 3 * ( 2 * ccb::sim::random::range( world,  0,
                                    1 ) - 1 ) + ccb::sim::random::range( world,  -1, 1 ), 3 * ccb::sim::random::range( world,  -1,
                                            1 ) + ccb::sim::random::range( world,  -1, 1 ) );

            target_bay.cut_down_tree( p, dir );
            target_bay.collapse_at( p, true, true, false );
            harvested++;
        }
    }
    if( estimate ) {
        return total;
    }
    if( !force_cut_trunk ) {
        target_bay.save();
        return harvested;
    }
    // having cut down the trees, cut the trunks into logs
    for( const tripoint_omt_ms &p : target_bay.points_in_rectangle( mapmin, mapmax ) ) {
        const ter_id &t = target_bay.ter( p );
        if( t == ter_t_trunk || t == ter_t_stump ) {
            target_bay.ter_set( p, ter_t_dirt );
            target_bay.spawn_item( p, itype_log, ccb::sim::random::range( world,  2, 3 ), 0,
                                   calendar::now( target_bay.world() ) );
            harvested++;
        }
    }
    target_bay.save();
    return harvested;
}

mass_volume om_harvest_itm( const npc_ptr &comp, const tripoint_abs_omt &omt_tgt, int chance,
                            bool take )
{
    cata_assert( comp != nullptr && comp->world() != nullptr );
    tinymap target_bay( comp->world() );
    target_bay.load( omt_tgt, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *target_bay.cast_to_map() );
    units::mass harvested_m = 0_gram;
    units::volume harvested_v = 0_ml;
    units::mass total_m = 0_gram;
    units::volume total_v = 0_ml;
    int total_num = 0;
    int harvested_num = 0;
    tripoint_omt_ms mapmin{ 0, 0, omt_tgt.z() };
    tripoint_omt_ms mapmax{ 2 * SEEX - 1, 2 * SEEY - 1, omt_tgt.z() };
    tripoint_range<tripoint_omt_ms> xxx = target_bay.points_in_rectangle( mapmin, mapmax );
    for( const tripoint_omt_ms &p : target_bay.points_in_rectangle( mapmin, mapmax ) ) {
        for( const item &i : target_bay.i_at( p ) ) {
            if( !i.made_of_from_type( phase_id::LIQUID ) ) {
                total_m += i.weight( true );
                total_v += i.volume( true );
                total_num += 1;
                if( take &&
                    ccb::sim::random::ratio( ( comp != nullptr ? comp->world() : nullptr ),  chance, 100 ) ) {
                    if( comp ) {
                        comp->companion_mission_inv.push_back( i );
                    }
                    harvested_m += i.weight( true );
                    harvested_v += i.volume( true );
                    harvested_num += 1;
                }
            }
        }
        if( take ) {
            target_bay.i_clear( p );
        }
    }
    target_bay.save();
    mass_volume results;
    if( take ) {
        results.wgt = harvested_m;
        results.vol = harvested_v;
        results.count = harvested_num;
    } else {
        results.wgt = total_m;
        results.vol = total_v;
        results.count = total_num;
    }
    return results;
}

tripoint_abs_omt om_target_tile( const tripoint_abs_omt &omt_pos, int min_range, int range,
                                 const std::unordered_set<oter_type_str_id> &possible_om_types, bool must_see,
                                 const tripoint_abs_omt &source, bool bounce, const std::optional<std::string> &message,
                                 const ccb::sim::WorldRuntime *world )
{
    bool errors = false;
    const std::unordered_set<oter_type_str_id> bounce_locations = { oter_type_faction_hide_site_0 };

    const ccb::protocol::world_coord omt_wc{ omt_pos.x(), omt_pos.y(), omt_pos.z() };
    ccb::sim::prompts::omap_range_mark( omt_wc, range, true, "Y;X: MAX RANGE" );
    ccb::sim::prompts::omap_range_mark( omt_wc, min_range, true, "Y;X: MIN RANGE" );
    const std::string &real_message = string_format(
                                          message ? *message : _( "Select a location from %d to %d tiles away." ), min_range, range );
    const std::optional<ccb::protocol::world_coord> where_wc = source.is_invalid()
        ? ccb::sim::prompts::omap_choose_point( real_message, false, INT_MAX )
        : ccb::sim::prompts::omap_choose_point_from( real_message, { source.x(), source.y(), source.z() }, false, INT_MAX );
    const tripoint_abs_omt where = where_wc
        ? tripoint_abs_omt( where_wc->x, where_wc->y, where_wc->z )
        : tripoint_abs_omt::invalid;
    ccb::sim::prompts::omap_range_mark( omt_wc, range, false, "Y;X: MAX RANGE" );
    ccb::sim::prompts::omap_range_mark( omt_wc, min_range, false, "Y;X: MIN RANGE" );

    if( where.is_invalid() ) {
        return where;
    }
    int dist = rl_dist( where.xy(), omt_pos.xy() );
    if( dist > range || dist < min_range ) {
        ccb::sim::messages::push(
            world, m_info, "%s",
            string_format(
                _( "You must select a target from %d to %d range.  Your selection was range %d." ),
                min_range, range, dist ) );
        errors = true;
    }

    tripoint_abs_omt omt_tgt = where;

    cata_assert( world != nullptr && world->overmaps() != nullptr );
    overmapbuffer &omb = *world->overmaps();
    const oter_type_str_id &omt_ref = omb.ter( omt_tgt )->get_type_id();

    if( must_see && omb.seen( omt_tgt ) == om_vision_level::unseen ) {
        errors = true;
        ccb::sim::messages::push( world, m_info, "%s",
                                  _( "You must be able to see the target that you select." ) );
    }

    if( !errors ) {
        for( const oter_type_str_id &pos_om : bounce_locations ) {
            if( bounce && pos_om == omt_ref && range > 5 ) {
                const ccb::protocol::ChoiceAnswer *const bounce_ans =
                    ccb::sim::ChoiceSession::query_active(
                        const_cast<ccb::sim::WorldRuntime *>( world ),
                        ccb::protocol::ChoiceSpec::confirm(
                            "om_target_tile::bounce_" + std::to_string( omt_tgt.x() ) + "_" +
                            std::to_string( omt_tgt.y() ),
                            _( "Do you want to bounce off this location to extend range?" ) ) );
                if( bounce_ans == nullptr ) {
                    return tripoint_abs_omt::invalid;
                }
                if( !bounce_ans->cancelled && bounce_ans->confirmed ) {
                    const ccb::protocol::world_coord tgt_wc{ omt_tgt.x(), omt_tgt.y(), omt_tgt.z() };
                    ccb::sim::prompts::omap_line_mark( omt_wc, tgt_wc, true, "R;X: PATH" );
                    tripoint_abs_omt dest =
                        om_target_tile( omt_tgt, 2, range * .75, possible_om_types, true, omt_tgt, true,
                                        std::nullopt, world );
                    ccb::sim::prompts::omap_line_mark( omt_wc, tgt_wc, false, "R;X: PATH" );
                    return dest;
                }
            }
        }

        if( possible_om_types.empty() || possible_om_types.find( omt_ref ) != possible_om_types.end() ) {
            return omt_tgt;
        }
    }

    return om_target_tile( omt_pos, min_range, range, possible_om_types, must_see, omt_pos, false,
                           std::nullopt, world );
}

bool om_set_hide_site( npc &comp, const tripoint_abs_omt &omt_tgt,
                       const drop_locations &itms,
                       const drop_locations &itms_rem )
{
    cata_assert( comp.world() != nullptr );
    tinymap target_bay( comp.world() );
    target_bay.load( omt_tgt, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *target_bay.cast_to_map() );
    target_bay.ter_set( relay_site_stash, ter_t_improvised_shelter );
    for( drop_location it : itms_rem ) {
        item *i = it.first.get_item();
        item split_item;

        if( i->count() != it.second ) { //  We're not moving the whole stack, and so have to split it.
            split_item = i->split( it.second );
        }

        if( split_item.is_null() ) {
            comp.companion_mission_inv.add_item( *i );
            target_bay.i_rem( relay_site_stash, i );
        } else {
            comp.companion_mission_inv.add_item( split_item );
        }
    }

    for( drop_location it : itms ) {
        item *i = it.first.get_item();
        item split_item;

        if( i->count() != it.second ) { //  We're not moving the whole stack, and so have to split it.
            split_item = i->split( it.second );
        }

        if( split_item.is_null() ) {
            split_item = *i;  // create a copy of the original item, move that, and then destroy the original,
            // as drop_location knows how to do that so we don't have to search the ground and inventory for it.
            target_bay.add_item_or_charges( relay_site_stash, split_item );
            it.first.remove_item();
        } else {
            target_bay.add_item_or_charges( relay_site_stash, split_item );
        }
    }

    target_bay.save();

    cata_assert( comp.world() != nullptr && comp.world()->overmaps() != nullptr );
    overmapbuffer &omb = *comp.world()->overmaps();
    omb.ter_set( omt_tgt, oter_faction_hide_site_0 );

    omb.reveal( omt_tgt.xy(), 3, 0 );
    return true;
}

// path and travel time
time_duration companion_travel_time_calc( const pf::simple_path<tripoint_abs_omt> &journey,
        int trips )
{
    return journey.cost * trips * 1_seconds ;
}

int om_carry_weight_to_trips( const units::mass &total_mass, const units::volume &total_volume,
                              const units::mass &carry_mass, const units::volume &carry_volume )
{
    // FIXME handle single high volume items correctly
    // character can wield up to weight capacity x4, and walk at reduced speed with that single item
    // hauling may be appropriate
    int trips_m = ( total_mass + carry_mass - 1_milligram ) / carry_mass;
    int trips_v = ( total_volume + carry_volume - 1_ml ) / carry_volume;
    // return based on round trips
    return 2 * std::max( trips_m, trips_v );
}

int om_carry_weight_to_trips( const units::mass &total_mass, const units::volume &total_volume,
                              const npc_ptr &comp )
{
    units::mass max_m = comp ? comp->weight_capacity() - comp->weight_carried() : 60_kilogram;
    //Assume an additional pack will be carried in addition to normal gear
    units::volume sack_v = ccb::domains::items::get_volume_capacity( item( itype_duffelbag ) );
    units::volume max_v = comp ? ccb::domains::character::free_space( *(comp) ) : sack_v;
    max_v += sack_v;
    return om_carry_weight_to_trips( total_mass, total_volume, max_m, max_v );
}

pf::simple_path<tripoint_abs_omt> om_companion_path( const tripoint_abs_omt &start, int range_start,
        bool bounce, const ccb::sim::WorldRuntime *world )
{
    cata_assert( world != nullptr && world->overmaps() != nullptr );
    std::vector<pf::simple_path<tripoint_abs_omt>> scout_segments;
    tripoint_abs_omt last = start;
    int range = range_start;
    int def_range = range_start;
    while( true ) {
        std::optional<std::string> message;
        if( range == 0 ) {
            message = _( "Confirm again to finalize the path, or cancel to undo." );
        }
        tripoint_abs_omt spt = om_target_tile( last, 0, range, {}, false, last, false, message,
                                               world );
        if( spt.is_invalid() ) {
            if( scout_segments.empty() ) {
                return {};
            }
            {
                std::vector<ccb::protocol::world_coord> pts;
                pts.reserve( scout_segments.back().points.size() );
                for( const tripoint_abs_omt &pt : scout_segments.back().points ) {
                    pts.push_back( { pt.x(), pt.y(), pt.z() } );
                }
                ccb::sim::prompts::omap_path_mark( pts, false, "R;X: PATH" );
            }
            range += scout_segments.back().cost / 24;
            scout_segments.pop_back();
            if( scout_segments.empty() ) {
                last = start;
            } else {
                last = scout_segments.back().points.front();
            }
            continue;
        }
        if( last == spt ) {
            break;
        }
        overmapbuffer &omb = *world->overmaps();
        const pf::simple_path<tripoint_abs_omt> &note_pts = omb.get_travel_path( last, spt,
            overmap_path_params::for_npc() );
        if( note_pts.points.empty() ) {
            debugmsg( "Got empty travel path during mission planning." );
            continue;
        }
        std::vector<ccb::protocol::world_coord> note_wc;
        note_wc.reserve( note_pts.points.size() );
        for( const tripoint_abs_omt &pt : note_pts.points ) {
            note_wc.push_back( { pt.x(), pt.y(), pt.z() } );
        }
        ccb::sim::prompts::omap_path_mark( note_wc, true, "R;X: PATH" );
        if( note_pts.cost / 24 > range ) {
            ccb::sim::prompts::omap_choose_point_from(
                _( "This path is too far, continue to undo and try again." ),
                { spt.x(), spt.y(), spt.z() }, false, INT_MAX );
            ccb::sim::prompts::omap_path_mark( note_wc, false, "R;X: PATH" );
            continue;
        }
        scout_segments.emplace_back( note_pts );
        range -= note_pts.cost / 24;
        last = spt;

        const oter_type_str_id &omt_ref = omb.ter( last )->get_type_id();

        if( bounce && omt_ref == oter_type_faction_hide_site_0 ) {
            range = def_range * .75;
            def_range = range;
        }
    }
    for( const pf::simple_path<tripoint_abs_omt> &scout_segment : scout_segments ) {
        std::vector<ccb::protocol::world_coord> pts;
        pts.reserve( scout_segment.points.size() );
        for( const tripoint_abs_omt &pt : scout_segment.points ) {
            pts.push_back( { pt.x(), pt.y(), pt.z() } );
        }
        ccb::sim::prompts::omap_path_mark( pts, false, "R;X: PATH" );
    }
    return std::accumulate( scout_segments.begin(), scout_segments.end(),
                            pf::simple_path<tripoint_abs_omt>(), []( pf::simple_path<tripoint_abs_omt> a,
    const pf::simple_path<tripoint_abs_omt> &b ) {
        a.points.insert( a.points.begin(), b.points.begin(), b.points.end() );
        a.dist += b.dist;
        a.cost += b.cost;
        return a;
    }
                          );
}

// camp utility functions
// mission support functions

std::string camp_trip_description( const time_duration &total_time,
                                   const time_duration &working_time,
                                   const time_duration &travel_time, int dist_m, int trips,
                                   int need_food, const ccb::sim::WorldRuntime *const world )
{
    std::string entry = "\n";
    //A square is roughly 1 m
    if( dist_m > 1000 ) {
        entry += string_format( _( ">Distance:%15.2f (km)\n" ), dist_m / 1000.0 );
        entry += string_format( _( ">One Way: %15d trips\n" ), trips );
        entry += string_format( _( ">Covered: %15.2f (km)\n" ), dist_m / 1000.0 * trips );
    } else {
        entry += string_format( _( ">Distance:%15d (m)\n" ), dist_m );
        entry += string_format( _( ">One Way: %15d trips\n" ), trips );
        entry += string_format( _( ">Covered: %15d (m)\n" ), dist_m * trips );
    }
    entry += string_format( _( ">Travel:  %s\n" ), right_justify( to_string( world, travel_time ), 23 ) );
    entry += string_format( _( ">Working: %s\n" ), right_justify( to_string( world, working_time ), 23 ) );
    entry += "----                   ----\n";
    entry += string_format( _( "Total:    %s\n" ), right_justify( to_string( world, total_time ), 23 ) );
    entry += string_format( _( "Food:     %15d (kcal)\n\n" ), need_food );
    return entry;
}


} // namespace ccb::internal::camp_split

namespace
{
bool set_sort_points_depth( basecamp &camp, const int next_depth );

bool validate_sort_points_depth( basecamp &camp, const int depth )
{
    ccb::sim::WorldRuntime *const rt = camp.world();
    cata_assert( rt != nullptr && rt->zones() != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr );
    zone_manager &mgr = *rt->zones();
    map &here = rt->current_map();
    const tripoint_abs_ms abspos = rt->player().pos_abs();
    if( !mgr.has_near( zone_type_CAMP_STORAGE, abspos, MAX_VIEW_DISTANCE, camp.get_owner() ) ||
        !mgr.has_near( zone_type_CAMP_FOOD, abspos, MAX_VIEW_DISTANCE, camp.get_owner() ) ) {
        const std::string cid = depth == 0
                                ? "basecamp::validate_sort_points"
                                : "basecamp::validate_sort_points::" + std::to_string( depth );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    rt,
                    ccb::protocol::ChoiceSpec::confirm(
                        cid,
                        _( "You do not have sufficient sort zones.  Do you want to add them?" ) ) );
        if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
            return false;
        }
        return set_sort_points_depth( camp, depth + 1 );
    }
    camp.form_storage_zones( here, abspos );
    return true;
}

bool set_sort_points_depth( basecamp &camp, const int next_depth )
{
    ccb::sim::messages::push(
        camp.world(), m_info, "%s",
        _( "Please create some sorting zones.  You must create a camp food zone, and a camp storage zone." ) );
    ccb::sim::prompts::display_zone_manager_ui();
    return validate_sort_points_depth( camp, next_depth );
}
} // namespace

bool basecamp::validate_sort_points()
{
    return validate_sort_points_depth( *this, 0 );
}

bool basecamp::set_sort_points()
{
    return set_sort_points_depth( *this, 1 );
}

// camp analysis functions
std::vector<std::pair<std::string, tripoint_abs_omt>> ccb::internal::camp_split::om_building_region(
    const ccb::sim::WorldRuntime *const world, const tripoint_abs_omt &omt_pos, int range,
    bool purge )
{
    std::vector<std::pair<std::string, tripoint_abs_omt>> om_camp_region;
    cata_assert( world != nullptr && world->overmaps() != nullptr );
    overmapbuffer &omb = *world->overmaps();
    for( const tripoint_abs_omt &omt_near_pos : points_in_radius( omt_pos, range ) ) {
        const oter_id &omt_rnear = omb.ter( omt_near_pos );
        std::string om_rnear_id = omt_rnear.id().c_str();
        if( !purge || ( om_rnear_id.find( "faction_base_" ) != std::string::npos &&
                        // TODO: this exclusion check can be removed once primitive field camp OMTs have been purged
                        om_rnear_id.find( "faction_base_camp" ) == std::string::npos ) ) {
            om_camp_region.emplace_back( om_rnear_id, omt_near_pos );
        }
    }
    return om_camp_region;
}

std::vector<std::pair<std::string, tripoint_abs_omt>> talk_function::om_building_region(
    const ccb::sim::WorldRuntime *const world,
    const tripoint_abs_omt &omt_pos, int range, bool purge )
{
    return ccb::internal::camp_split::om_building_region( world, omt_pos, range, purge );
}

point_rel_omt talk_function::om_simple_dir( const tripoint_abs_omt &omt_pos,
        const tripoint_abs_omt &omt_tar )
{
    point_rel_omt diff = omt_tar.xy() - omt_pos.xy();
    return { clamp( diff.x(), -1, 1 ), clamp( diff.y(), -1, 1 ) };
}

// mission descriptions
