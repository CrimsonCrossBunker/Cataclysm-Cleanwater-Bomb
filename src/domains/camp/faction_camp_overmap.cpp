#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <climits>
#include <numeric>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "calendar.h"
#include "character.h"
#include "clzones.h"
#include "debug.h"
#include "enums.h"
#include "game_constants.h"
#include "game_inventory.h"
#include "inventory.h"
#include "inventory_ui.h"
#include "item.h"
#include "item_group.h"
#include "item_location.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "npc.h"
#include "overmap.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "rng.h"
#include "simple_pathfinding.h"
#include "string_formatter.h"
#include "translations.h"
#include "units.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "current_map.h"
#include "omdata.h"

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
    tinymap target_bay;
    target_bay.load( omt_tgt, false );
    // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
    swap_map swap( *target_bay.cast_to_map() );
    int harvested = 0;
    int total = 0;
    const tripoint_omt_ms mapmin{ 0, 0, omt_tgt.z() };
    const tripoint_omt_ms mapmax{ 2 * SEEX - 1, 2 * SEEY - 1, omt_tgt.z() };
    for( const tripoint_omt_ms &p : target_bay.points_in_rectangle( mapmin, mapmax ) ) {
        if( target_bay.ter( p ) == t && x_in_y( chance, 100 ) ) {
            total++;
            if( estimate ) {
                continue;
            }
            if( bring_back ) {
                const std::optional<map_ter_bash_info> &bash = ter_tgt.bash;
                if( bash ) {
                    for( const item &itm : item_group::items_from( ter_tgt.bash->drop_group,
                            calendar::turn ) ) {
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

int om_cutdown_trees_est( const tripoint_abs_omt &omt_tgt, int chance )
{
    return om_cutdown_trees( omt_tgt, chance, true, false );
}
int om_cutdown_trees_logs( const tripoint_abs_omt &omt_tgt, int chance )
{
    return om_cutdown_trees( omt_tgt, chance, false, true );
}
int om_cutdown_trees_trunks( const tripoint_abs_omt &omt_tgt, int chance )
{
    return om_cutdown_trees( omt_tgt, chance, false, false );
}
int om_cutdown_trees( const tripoint_abs_omt &omt_tgt, int chance, bool estimate,
                      bool force_cut_trunk )
{
    smallmap target_bay;
    // Redundant as long as map operations used aren't using get_map() transitively, but this makes it safe to do so later.
    swap_map swap( *target_bay.cast_to_map() );
    target_bay.load( omt_tgt, false );
    int harvested = 0;
    int total = 0;
    tripoint_omt_ms mapmin{ 0, 0, omt_tgt.z() };
    tripoint_omt_ms mapmax{ 2 * SEEX - 1, 2 * SEEY - 1, omt_tgt.z() + 1 };
    for( const tripoint_omt_ms &p : target_bay.points_in_rectangle( mapmin, mapmax ) ) {
        if( target_bay.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) && rng( 0, 100 ) < chance ) {
            total++;
            if( estimate ) {
                continue;
            }
            // get a random number that is either 1 or -1
            point_rel_ms dir( 3 * ( 2 * rng( 0, 1 ) - 1 ) + rng( -1, 1 ), 3 * rng( -1, 1 ) + rng( -1, 1 ) );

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
            target_bay.spawn_item( p, itype_log, rng( 2, 3 ), 0, calendar::turn );
            harvested++;
        }
    }
    target_bay.save();
    return harvested;
}

mass_volume om_harvest_itm( const npc_ptr &comp, const tripoint_abs_omt &omt_tgt, int chance,
                            bool take )
{
    tinymap target_bay;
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
                if( take && x_in_y( chance, 100 ) ) {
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
                                 const tripoint_abs_omt &source, bool bounce, const std::optional<std::string> &message )
{
    bool errors = false;
    const std::unordered_set<oter_type_str_id> bounce_locations = { oter_type_faction_hide_site_0 };

    tripoint_abs_omt where;
    ui::omap::range_mark( omt_pos, range );
    ui::omap::range_mark( omt_pos, min_range, true, "Y;X: MIN RANGE" );
    const std::string &real_message = string_format(
                                          message ? *message : _( "Select a location from %d to %d tiles away." ), min_range, range );
    if( source.is_invalid() ) {
        where = ui::omap::choose_point( real_message );
    } else {
        where = ui::omap::choose_point( real_message, source );
    }
    ui::omap::range_mark( omt_pos, range, false );
    ui::omap::range_mark( omt_pos, min_range, false, "Y;X: MIN RANGE" );

    if( where.is_invalid() ) {
        return where;
    }
    int dist = rl_dist( where.xy(), omt_pos.xy() );
    if( dist > range || dist < min_range ) {
        notify_popup_or_headless(
            "om_target_tile",
            string_format(
                _( "You must select a target from %d to %d range.  Your selection was range %d." ),
                min_range, range, dist ) );
        errors = true;
    }

    tripoint_abs_omt omt_tgt = where;

    const oter_type_str_id &omt_ref = overmap_buffer.ter( omt_tgt )->get_type_id();

    if( must_see && overmap_buffer.seen( omt_tgt ) == om_vision_level::unseen ) {
        errors = true;
        notify_popup_or_headless(
            "om_target_tile",
            _( "You must be able to see the target that you select." ) );
    }

    if( !errors ) {
        for( const oter_type_str_id &pos_om : bounce_locations ) {
            if( bounce && pos_om == omt_ref && range > 5 ) {
                if( confirm_yn_or_headless(
                        "om_target_tile",
                        _( "Do you want to bounce off this location to extend range?" ) ) ) {
                    ui::omap::line_mark( omt_pos, omt_tgt );
                    tripoint_abs_omt dest =
                        om_target_tile( omt_tgt, 2, range * .75, possible_om_types, true, omt_tgt, true );
                    ui::omap::line_mark( omt_pos, omt_tgt, false );
                    return dest;
                }
            }
        }

        if( possible_om_types.empty() || possible_om_types.find( omt_ref ) != possible_om_types.end() ) {
            return omt_tgt;
        }
    }

    return om_target_tile( omt_pos, min_range, range, possible_om_types, must_see, omt_pos );
}

bool om_set_hide_site( npc &comp, const tripoint_abs_omt &omt_tgt,
                       const drop_locations &itms,
                       const drop_locations &itms_rem )
{
    tinymap target_bay;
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

    overmap_buffer.ter_set( omt_tgt, oter_faction_hide_site_0 );

    overmap_buffer.reveal( omt_tgt.xy(), 3, 0 );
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
    units::volume sack_v = item( itype_duffelbag ).get_volume_capacity();
    units::volume max_v = comp ? comp->free_space() : sack_v;
    max_v += sack_v;
    return om_carry_weight_to_trips( total_mass, total_volume, max_m, max_v );
}

pf::simple_path<tripoint_abs_omt> om_companion_path( const tripoint_abs_omt &start, int range_start,
        bool bounce )
{
    std::vector<pf::simple_path<tripoint_abs_omt>> scout_segments;
    tripoint_abs_omt last = start;
    int range = range_start;
    int def_range = range_start;
    while( true ) {
        std::optional<std::string> message;
        if( range == 0 ) {
            message = _( "Confirm again to finalize the path, or cancel to undo." );
        }
        tripoint_abs_omt spt = om_target_tile( last, 0, range, {}, false, last, false, message );
        if( spt.is_invalid() ) {
            if( scout_segments.empty() ) {
                return {};
            }
            ui::omap::path_mark( scout_segments.back().points, false );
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
        const pf::simple_path<tripoint_abs_omt> &note_pts = overmap_buffer.get_travel_path( last, spt,
            overmap_path_params::for_npc() );
        if( note_pts.points.empty() ) {
            debugmsg( "Got empty travel path during mission planning." );
            continue;
        }
        ui::omap::path_mark( note_pts.points );
        if( note_pts.cost / 24 > range ) {
            ui::omap::choose_point( _( "This path is too far, continue to undo and try again." ), spt );
            ui::omap::path_mark( note_pts.points, false );
            continue;
        }
        scout_segments.emplace_back( note_pts );
        range -= note_pts.cost / 24;
        last = spt;

        const oter_type_str_id &omt_ref = overmap_buffer.ter( last )->get_type_id();

        if( bounce && omt_ref == oter_type_faction_hide_site_0 ) {
            range = def_range * .75;
            def_range = range;
        }
    }
    for( const pf::simple_path<tripoint_abs_omt> &scout_segment : scout_segments ) {
        ui::omap::path_mark( scout_segment.points, false );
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
                                   int need_food )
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
    entry += string_format( _( ">Travel:  %s\n" ), right_justify( to_string( travel_time ), 23 ) );
    entry += string_format( _( ">Working: %s\n" ), right_justify( to_string( working_time ), 23 ) );
    entry += "----                   ----\n";
    entry += string_format( _( "Total:    %s\n" ), right_justify( to_string( total_time ), 23 ) );
    entry += string_format( _( "Food:     %15d (kcal)\n\n" ), need_food );
    return entry;
}


} // namespace ccb::internal::camp_split

drop_locations basecamp::give_basecamp_equipment( inventory_filter_preset &preset,
        const std::string &title, const std::string &column_title, const std::string &msg_empty ) const
{
    inventory_multiselector inv_s( get_player_character(), preset, column_title );

    inv_s.add_basecamp_items( *this );
    inv_s.set_title( title );

    if( inv_s.empty() ) {
        notify_popup_or_headless( "basecamp::give_basecamp_equipment", msg_empty, PF_GET_KEY );
        return {};
    }
    drop_locations selected = inv_s.execute();
    return selected;
}

drop_locations basecamp::give_equipment( Character *pc, const inventory_filter_preset &preset,
        const std::string &msg, const std::string &title, units::volume &total_volume,
        units::mass &total_mass )
{
    auto make_raw_stats = [&total_volume,
                           &total_mass]( const std::vector<std::pair<item_location, int>> &locs
    ) {
        total_volume = 0_ml;
        for( const auto &pair : locs ) {
            total_volume += pair.first->volume( false, true, pair.second );
        }

        total_mass = 0_gram;
        for( const auto &pair : locs ) {
            total_mass += pair.first->weight();
        }

        auto to_string = []( int val ) -> std::string {
            if( val == INT_MAX )
            {
                return pgettext( "short for infinity", "inf" );
            }
            return string_format( "%3d", val );
        };
        using stats = inventory_selector::stats;
        return inventory_selector::convert_stats_to_header_stats( stats{ {
                display_stat( _( "Volume (L)" ), total_volume.value() / 1000, INT_MAX, to_string ),
                display_stat( _( "Weight (kg)" ), total_mass.value() / 1000000, INT_MAX, to_string )
            } } );
    };

    inventory_multiselector inv_s( *pc, preset, msg,
                                   make_raw_stats, /*allow_select_contained =*/ true );

    inv_s.add_character_items( *pc );
    inv_s.add_nearby_items( pickup_range );
    inv_s.set_title( title );
    inv_s.set_hint( _( "To select items, type a number before selecting." ) );

    if( inv_s.empty() ) {
        notify_popup_or_headless(
            "basecamp::give_equipment", _( "You have nothing to send." ), PF_GET_KEY );
        return {};
    }
    drop_locations selected = inv_s.execute();
    return selected;
}

drop_locations basecamp::get_equipment( tinymap *target_bay, const tripoint_omt_ms &target,
                                        Character *pc,
                                        const inventory_filter_preset &preset,
                                        const std::string &msg, const std::string &title, units::volume &total_volume,
                                        units::mass &total_mass )
{
    auto make_raw_stats = [&total_volume,
                           &total_mass]( const std::vector<std::pair<item_location, int>> &locs
    ) {
        total_volume = 0_ml;
        for( const auto &pair : locs ) {
            total_volume += pair.first->volume( false, true, pair.second );
        }

        total_mass = 0_gram;
        for( const auto &pair : locs ) {
            total_mass += pair.first->weight();
        }

        auto to_string = []( int val ) -> std::string {
            if( val == INT_MAX )
            {
                return pgettext( "short for infinity", "inf" );
            }
            return string_format( "%3d", val );
        };
        using stats = inventory_selector::stats;
        return inventory_selector::convert_stats_to_header_stats( stats{ {
                display_stat( _( "Volume (L)" ), total_volume.value() / 1000, INT_MAX, to_string ),
                display_stat( _( "Weight (kg)" ), total_mass.value() / 1000000, INT_MAX, to_string )
            } } );
    };

    inventory_multiselector inv_s( *pc, preset, msg,
                                   make_raw_stats, /*allow_select_contained =*/ true );

    inv_s.add_remote_map_items( target_bay, target );
    inv_s.set_title( title );
    inv_s.set_hint( _( "To select items, type a number before selecting." ) );

    if( inv_s.empty() ) {
        notify_popup_or_headless(
            "basecamp::get_equipment", _( "You have nothing to retrieve." ), PF_GET_KEY );
        return {};
    }
    drop_locations selected = inv_s.execute();
    return selected;
}

bool basecamp::validate_sort_points()
{
    zone_manager &mgr = zone_manager::get_manager();
    map *here = &get_map();
    const tripoint_abs_ms abspos = get_player_character().pos_abs();
    if( !mgr.has_near( zone_type_CAMP_STORAGE, abspos, MAX_VIEW_DISTANCE, get_owner() ) ||
        !mgr.has_near( zone_type_CAMP_FOOD, abspos, MAX_VIEW_DISTANCE, get_owner() ) ) {
        if( confirm_yn_or_headless(
                "basecamp::validate_sort_points",
                _( "You do not have sufficient sort zones.  Do you want to add them?" ) ) ) {
            return set_sort_points();
        } else {
            return false;
        }
    } else {
        form_storage_zones( *here, abspos );
    }
    return true;
}

bool basecamp::set_sort_points()
{
    notify_popup_or_headless(
        "basecamp::set_sort_points",
        _( "Please create some sorting zones.  You must create a camp food zone, and a camp storage zone." ) );
    zone_manager_ui::display_zone_manager();
    return validate_sort_points();
}

// camp analysis functions
std::vector<std::pair<std::string, tripoint_abs_omt>> talk_function::om_building_region(
    const tripoint_abs_omt &omt_pos, int range, bool purge )
{
    std::vector<std::pair<std::string, tripoint_abs_omt>> om_camp_region;
    for( const tripoint_abs_omt &omt_near_pos : points_in_radius( omt_pos, range ) ) {
        const oter_id &omt_rnear = overmap_buffer.ter( omt_near_pos );
        std::string om_rnear_id = omt_rnear.id().c_str();
        if( !purge || ( om_rnear_id.find( "faction_base_" ) != std::string::npos &&
                        // TODO: this exclusion check can be removed once primitive field camp OMTs have been purged
                        om_rnear_id.find( "faction_base_camp" ) == std::string::npos ) ) {
            om_camp_region.emplace_back( om_rnear_id, omt_near_pos );
        }
    }
    return om_camp_region;
}

point_rel_omt talk_function::om_simple_dir( const tripoint_abs_omt &omt_pos,
        const tripoint_abs_omt &omt_tar )
{
    point_rel_omt diff = omt_tar.xy() - omt_pos.xy();
    return { clamp( diff.x(), -1, 1 ), clamp( diff.y(), -1, 1 ) };
}

// mission descriptions
