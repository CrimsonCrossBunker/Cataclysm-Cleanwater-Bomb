#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/items/game_inventory.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_selector.h"
#include "domains/map/point.h"
#include "domains/map/tinymap.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/missions/mission_companion.h"
#include "domains/npc/npc.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/map/simple_pathfinding.h"
#include "domains/systems/messages.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/map/current_map.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vehicle_types.h"
#include "domains/vehicles/vpart_position.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const itype_id itype_log( "log" );
static const itype_id itype_stick_long( "stick_long" );
static const oter_type_str_id oter_type_faction_hide_site_0( "faction_hide_site_0" );
static const oter_type_str_id oter_type_field( "field" );
static const oter_type_str_id oter_type_forest( "forest" );
static const oter_type_str_id oter_type_forest_thick( "forest_thick" );
static const oter_type_str_id oter_type_forest_trail( "forest_trail" );
static const oter_type_str_id oter_type_forest_trail_intersection( "forest_trail_intersection" );
static const oter_type_str_id oter_type_forest_water( "forest_water" );
static const oter_type_str_id oter_type_rural_road( "rural_road" );
static const oter_type_str_id oter_type_rural_road_forest( "rural_road_forest" );
static const oter_type_str_id oter_type_special_forest( "special_forest" );
static const oter_type_str_id oter_type_special_forest_thick( "special_forest_thick" );
static const skill_id skill_construction( "construction" );
static const skill_id skill_fabrication( "fabrication" );
static const skill_id skill_survival( "survival" );
static const ter_str_id ter_t_tree_young( "t_tree_young" );
static const update_mapgen_id update_mapgen_faction_wall_level_E_0( "faction_wall_level_E_0" );
static const update_mapgen_id update_mapgen_faction_wall_level_E_1( "faction_wall_level_E_1" );
static const update_mapgen_id update_mapgen_faction_wall_level_N_0( "faction_wall_level_N_0" );
static const update_mapgen_id update_mapgen_faction_wall_level_N_1( "faction_wall_level_N_1" );
static const update_mapgen_id update_mapgen_faction_wall_level_S_0( "faction_wall_level_S_0" );
static const update_mapgen_id update_mapgen_faction_wall_level_S_1( "faction_wall_level_S_1" );
static const update_mapgen_id update_mapgen_faction_wall_level_W_0( "faction_wall_level_W_0" );
static const update_mapgen_id update_mapgen_faction_wall_level_W_1( "faction_wall_level_W_1" );

using namespace ccb::internal::camp_split;

namespace
{

bool select_equipment_candidates_choice(
    ccb::sim::WorldRuntime *const world,
    const std::vector<item_location> &candidates,
    const std::string &choice_id,
    const std::string &title,
    const std::string &empty_msg,
    std::int64_t &total_volume_ml,
    std::int64_t &total_mass_gram,
    drop_locations &out_selected )
{
    total_volume_ml = 0;
    total_mass_gram = 0;
    out_selected.clear();
    if( candidates.empty() ) {
        ccb::sim::messages::push( world, m_info, "%s", empty_msg );
        return true;
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( candidates.size() );
    for( size_t idx = 0; idx < candidates.size(); ++idx ) {
        options.push_back( { std::to_string( idx ), candidates[idx]->tname(), true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world,
                ccb::protocol::ChoiceSpec::select_many(
                    choice_id, title, std::move( options ) ) );
    if( ans == nullptr ) {
        return false;
    }
    if( ans->cancelled ) {
        return true;
    }
    units::volume total_vol = 0_ml;
    units::mass total_mass = 0_gram;
    std::vector<bool> picked( candidates.size(), false );
    for( const int idx : ans->selected_indices ) {
        if( idx >= 0 && static_cast<size_t>( idx ) < candidates.size() &&
            !picked[static_cast<size_t>( idx )] ) {
            picked[static_cast<size_t>( idx )] = true;
            const item_location &loc = candidates[static_cast<size_t>( idx )];
            const int count = loc->count();
            total_vol += loc->volume( false, true, count );
            total_mass += loc->weight();
            out_selected.emplace_back( loc, count );
        }
    }
    total_volume_ml = static_cast<std::int64_t>( units::to_milliliter( total_vol ) );
    total_mass_gram = static_cast<std::int64_t>( units::to_gram( total_mass ) );
    return true;
}

bool select_give_equipment_choice(
    ccb::sim::WorldRuntime *const world,
    Character *const pc,
    const std::function<bool( const item_location & )> &filter,
    const std::string &choice_id,
    const std::string &title,
    std::int64_t &total_volume_ml,
    std::int64_t &total_mass_gram,
    drop_locations &out_selected )
{
    std::vector<item_location> candidates;
    std::unordered_set<const item *> seen;
    if( pc != nullptr ) {
        for( const item_location &loc : pc->all_items_loc() ) {
            collect_item_tree_choice( loc, filter, seen, candidates );
        }
        if( world != nullptr && pickup_range >= 0 ) {
            map &here = world->current_map();
            const tripoint_bub_ms origin = pc->pos_bub( here );
            for( const tripoint_bub_ms &pos : closest_points_first( origin, pickup_range ) ) {
                if( origin != pos &&
                    !here.clear_path( origin, pos, rl_dist( origin, pos ), 1, 100 ) ) {
                    continue;
                }
                if( ccb::domains::maps::accessible_items( here, pos ) ) {
                    for( item &it : here.i_at( pos ) ) {
                        collect_item_tree_choice( item_location( map_cursor( here, pos ), &it ),
                                                  filter, seen, candidates );
                    }
                }
                const std::optional<vpart_reference> ovp = here.veh_at( pos ).cargo();
                if( ovp ) {
                    const vehicle_cursor cursor( ovp->vehicle(), ovp->part_index() );
                    for( item &it : ovp->items() ) {
                        collect_item_tree_choice( item_location( cursor, &it ),
                                                  filter, seen, candidates );
                    }
                }
            }
        }
    }
    return select_equipment_candidates_choice(
               world, candidates, choice_id, title, _( "You have nothing to send." ),
               total_volume_ml, total_mass_gram, out_selected );
}

bool select_get_equipment_choice(
    ccb::sim::WorldRuntime *const world,
    tinymap *const target_bay,
    const tripoint_omt_ms &target_omt_ms,
    const std::function<bool( const item_location & )> &filter,
    const std::string &choice_id,
    const std::string &title,
    std::int64_t &total_volume_ml,
    std::int64_t &total_mass_gram,
    drop_locations &out_selected )
{
    std::vector<item_location> candidates;
    std::unordered_set<const item *> seen;
    if( target_bay != nullptr ) {
        map &remote_map = *target_bay->cast_to_map();
        const tripoint_bub_ms target_bub = rebase_bub( target_omt_ms );
        for( item &it : target_bay->i_at( target_omt_ms ) ) {
            collect_item_tree_choice( item_location( map_cursor( remote_map, target_bub ), &it ),
                                      filter, seen, candidates );
        }
    }
    return select_equipment_candidates_choice(
               world, candidates, choice_id, title, _( "You have nothing to retrieve." ),
               total_volume_ml, total_mass_gram, out_selected );
}

} // namespace

static void change_cleared_terrain( tripoint_abs_omt forest, const ccb::sim::WorldRuntime *world )
{
    if( om_cutdown_trees_est( forest, 100, world ) < 5 ) {
        cata_assert( world != nullptr && world->overmaps() != nullptr );
        overmapbuffer &omb = *world->overmaps();
        const oter_id &omt_trees = omb.ter( forest );

        // Oter types before and after clear cutting, if value (after) is linear, key (before) should also be linear, otherwise any combination of rotatable/linear/not rotatable should work
        static const std::unordered_map<oter_type_str_id, oter_type_str_id> clear_cut_conversion = {
            { oter_type_forest, oter_type_field },
            { oter_type_forest_thick, oter_type_field },
            { oter_type_forest_trail, oter_type_field },
            { oter_type_forest_trail_intersection, oter_type_field },
            { oter_type_rural_road_forest, oter_type_rural_road },
            { oter_type_special_forest, oter_type_field },
            { oter_type_special_forest_thick, oter_type_field }
        };

        auto converted_it = clear_cut_conversion.find( omt_trees->get_type_id() );
        if( converted_it == clear_cut_conversion.end() ) {
            ccb::sim::messages::push(
                world, m_info, "%s",
                string_format( _( "%s isn't a recognized terrain.  Please file a bug report." ),
                               omt_trees.id().c_str() ) );
            return;
        } else {
            const oter_type_str_id &oter_type_clearcut = converted_it->second;
            oter_id oter_to_place;
            // Maintain rotation
            if( oter_type_clearcut->is_linear() ) {
                oter_to_place = oter_type_clearcut->get_linear( omt_trees->get_line() );
            } else {
                oter_to_place = oter_type_clearcut->get_rotated( omt_trees->get_dir() );
            }
            omb.ter_set( forest, oter_to_place );
        }
        ccb::sim::messages::push(
            world, m_info, "%s",
            _( "The logged tile has been cleared and cannot be logged further after this mission." ) );
    }
}

static const std::unordered_set<oter_type_str_id> terrains_forest = { oter_type_forest, oter_type_forest_thick, oter_type_forest_trail, oter_type_forest_trail_intersection, oter_type_rural_road_forest, oter_type_special_forest, oter_type_special_forest_thick };
static const std::unordered_set<oter_type_str_id> terrains_field_swamp_forest = [] {
    std::unordered_set<oter_type_str_id> tmp = terrains_forest;
    tmp.insert( oter_type_field );
    tmp.insert( oter_type_forest_water );
    return tmp;
}();

void basecamp::start_cut_logs( const mission_id &miss_id, float exertion_level )
{
    tripoint_abs_omt forest = om_target_tile( omt_pos, 1, 50, terrains_forest, true,
        tripoint_abs_omt::invalid, false,
        _( "Select a forest (or road/trail) from %d to %d tiles away." ), world() );
    if( !forest.is_invalid() ) {
        standard_npc sample_npc( world(), "Temp" );
        sample_npc.set_fake( true );
        sample_npc.bind_world( world() );
        const int tree_est = om_cutdown_trees_est( forest, 50, world() );
        const int tree_young_est = om_harvest_ter_est( sample_npc, forest,
            ter_t_tree_young, 50 );
        const ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->overmaps() != nullptr );
        overmapbuffer &omb = *rt->overmaps();
        pf::simple_path<tripoint_abs_omt> path = omb.get_travel_path( omt_pos, forest,
            overmap_path_params::for_npc() );
        //Very roughly what the player does  + 6 hours for prep, clean up
        time_duration chop_time = 6_hours + 1_hours * tree_est + 7_minutes * tree_young_est;
        // approximate average yields
        // TODO use bash results from t_tree_young to get a better estimate
        const int trips = om_carry_weight_to_trips(
                              tree_est * itype_log->weight * 7.5 + tree_young_est * itype_stick_long->weight * 2.5,
                              tree_est * itype_log->volume * 7.5 + tree_young_est * itype_stick_long->volume * 2.5
                          );
        const time_duration travel_time = companion_travel_time_calc( path, trips );
        const time_duration total_time = base_camps::to_workdays( travel_time + chop_time );
        const int need_food = time_to_food( total_time, exertion_level, travel_time );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "basecamp::start_cut_logs",
                        string_format( _( "Trip Estimate:\n%s" ),
                                       camp_trip_description( total_time, chop_time, travel_time,
                                               path.dist, trips, need_food, world() ) ) ) );
        if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
            return;
        }

        npc_ptr comp = start_mission( miss_id,
                                      total_time, true,
                                      _( "departs to cut logs…" ), false, {},
                                      skill_fabrication, 2, exertion_level, travel_time );
        if( comp != nullptr ) {
            om_cutdown_trees_logs( forest, 50, world() );
            om_harvest_ter( *comp, forest, ter_t_tree_young, 50 );
            const mass_volume results = om_harvest_itm( comp, forest, 95 );
            const int trips = om_carry_weight_to_trips( results.wgt, results.vol, comp );
            const time_duration travel_time = companion_travel_time_calc( path, trips );
            const time_duration total_time = base_camps::to_workdays( travel_time + chop_time );
            comp->companion_mission_time_ret = calendar::now( world() ) + total_time;
            change_cleared_terrain( forest, world() );
        }
    }
}

void basecamp::start_clearcut( const mission_id &miss_id, float exertion_level )
{
    ccb::sim::messages::push(
        world(), m_info, "%s",
        _( "Forests are the only valid cutting locations, with forest dirt roads, forest rural roads, and trails being valid as well.  Note that it's likely both forest and field roads look exactly the same after having been cleared." ) );
    tripoint_abs_omt forest = om_target_tile( omt_pos, 1, 50, terrains_forest, true,
        tripoint_abs_omt::invalid, false, std::nullopt, world() );
    if( !forest.is_invalid() ) {
        standard_npc sample_npc( world(), "Temp" );
        sample_npc.set_fake( true );
        sample_npc.bind_world( world() );
        const int tree_est = om_cutdown_trees_est( forest, 95, world() );
        const int tree_young_est = om_harvest_ter_est( sample_npc, forest,
            ter_t_tree_young, 95 );
        const ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->overmaps() != nullptr );
        overmapbuffer &omb = *rt->overmaps();
        pf::simple_path<tripoint_abs_omt> path = omb.get_travel_path( omt_pos, forest,
            overmap_path_params::for_npc() );
        //Very roughly what the player does + 6 hours for prep, clean up
        const time_duration chop_time = 6_hours + 1_hours * tree_est + 7_minutes * tree_young_est;
        const time_duration travel_time = companion_travel_time_calc( path, 2 );
        const time_duration total_time = base_camps::to_workdays( travel_time + chop_time );
        const int need_food = time_to_food( total_time, exertion_level, travel_time );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "basecamp::start_clearcut",
                        string_format( _( "Trip Estimate:\n%s" ),
                                       camp_trip_description( total_time, chop_time, travel_time,
                                               path.dist, 2, need_food, world() ) ) ) );
        if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
            return;
        }

        npc_ptr comp = start_mission( miss_id,
                                      total_time,
                                      true, _( "departs to clear a forest…" ), false, {},
                                      skill_fabrication, 1, exertion_level, travel_time );
        if( comp != nullptr ) {
            om_cutdown_trees_trunks( forest, 95, world() );
            om_harvest_ter_break( *comp, forest, ter_t_tree_young, 95 );
            change_cleared_terrain( forest, world() );
        }
    }
}

void basecamp::start_setup_hide_site( const mission_id &miss_id, float exertion_level )
{
    tripoint_abs_omt forest = om_target_tile( omt_pos, 10, 90, terrains_field_swamp_forest, true,
        omt_pos, true, _( "Select a forest, swamp, or field from %d to %d tiles away." ), world() );
    if( !forest.is_invalid() ) {
        ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->overmaps() != nullptr && rt->primary_character() != nullptr );
        overmapbuffer &omb = *rt->overmaps();
        pf::simple_path<tripoint_abs_omt> path = omb.get_travel_path( omt_pos, forest,
            overmap_path_params::for_npc() );
        Character *pc = &rt->player();
        const auto equipment_filter = []( const item_location & location ) {
            return !ccb::domains::items::can_revive( *(location) ) && !ccb::domains::items::will_spill( *(location) );
        };

        units::volume total_volume;
        units::mass total_mass;

        drop_locations losing_equipment;
        std::int64_t total_volume_ml = 0;
        std::int64_t total_mass_gram = 0;
        if( !select_give_equipment_choice(
                rt, pc, equipment_filter, "basecamp::start_setup_hide_site::give_equipment",
                _( "Select items to send" ), total_volume_ml, total_mass_gram,
                losing_equipment ) ) {
            return;
        }
        total_volume = units::from_milliliter( total_volume_ml );
        total_mass = units::from_gram( total_mass_gram );

        const int trips = om_carry_weight_to_trips( total_mass, total_volume );
        const time_duration build_time = 6_hours;
        const time_duration travel_time = companion_travel_time_calc( path, trips );
        const time_duration total_time = base_camps::to_workdays( travel_time + build_time );
        const int need_food = time_to_food( total_time, exertion_level, travel_time );
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                    rt,
                    ccb::protocol::ChoiceSpec::confirm(
                        "basecamp::start_setup_hide_site",
                        string_format( _( "Trip Estimate:\n%s" ),
                                       camp_trip_description( total_time, build_time, travel_time,
                                               path.dist, trips, need_food, rt ) ) ) );
        if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
            return;
        }
        npc_ptr comp = start_mission( miss_id,
                                      total_time, true,
                                      _( "departs to build a hide site…" ), false, {},
                                      skill_survival, 3, exertion_level, travel_time );
        if( comp != nullptr ) {
            const int trips = om_carry_weight_to_trips( total_mass, total_volume, comp );
            const time_duration travel_time = companion_travel_time_calc( path, trips );
            const time_duration total_time = base_camps::to_workdays( travel_time + build_time );
            comp->companion_mission_time_ret = calendar::now( world() ) + total_time;
            om_set_hide_site( *comp, forest, losing_equipment );
        }
    }
}

static const tripoint_omt_ms relay_site_stash{ 11, 10, 0 };

void basecamp::start_relay_hide_site( const mission_id &miss_id, float exertion_level )
{
    const std::unordered_set<oter_type_str_id> hide_locations = { oter_type_faction_hide_site_0 };
    tripoint_abs_omt forest = om_target_tile( omt_pos, 10, 90, hide_locations, true, omt_pos, true,
        string_format( _( "Select an existing hide site from %d to %d tiles away." ), 10, 90 ),
        world() );
    if( !forest.is_invalid() ) {
        ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->overmaps() != nullptr && rt->primary_character() != nullptr );
        overmapbuffer &omb = *rt->overmaps();
        pf::simple_path<tripoint_abs_omt> path = omb.get_travel_path( omt_pos, forest,
            overmap_path_params::for_npc() );
        Character *pc = &rt->player();
        const auto equipment_filter = []( const item_location & location ) {
            return !ccb::domains::items::can_revive( *(location) ) && !ccb::domains::items::will_spill( *(location) );
        };

        units::volume total_export_volume;
        units::mass total_export_mass;

        drop_locations losing_equipment;
        std::int64_t total_export_volume_ml = 0;
        std::int64_t total_export_mass_gram = 0;
        if( !select_give_equipment_choice(
                rt, pc, equipment_filter, "basecamp::start_relay_hide_site::give_equipment",
                _( "Select items to send" ), total_export_volume_ml, total_export_mass_gram,
                losing_equipment ) ) {
            return;
        }
        total_export_volume = units::from_milliliter( total_export_volume_ml );
        total_export_mass = units::from_gram( total_export_mass_gram );

        //Check items in improvised shelters at hide site
        cata_assert( world() != nullptr );
        tinymap target_bay( world() );
        target_bay.load( forest, false );
        // Redundant as long as map operations aren't using get_map() in a transitive call chain. Added for future proofing.
        swap_map swap( *target_bay.cast_to_map() );

        units::volume total_import_volume;
        units::mass total_import_mass;

        drop_locations gaining_equipment;
        std::int64_t total_import_volume_ml = 0;
        std::int64_t total_import_mass_gram = 0;
        if( !select_get_equipment_choice(
                rt, &target_bay, relay_site_stash, equipment_filter,
                "basecamp::start_relay_hide_site::get_equipment",
                _( "Select items to bring back" ), total_import_volume_ml, total_import_mass_gram,
                gaining_equipment ) ) {
            return;
        }
        total_import_volume = units::from_milliliter( total_import_volume_ml );
        total_import_mass = units::from_gram( total_import_mass_gram );

        if( !losing_equipment.empty() || !gaining_equipment.empty() ) {
            // After calculating round trips for each direction, only the greater one is used.
            const int trips = std::max(
                                  om_carry_weight_to_trips( total_import_mass, total_import_volume ),
                                  om_carry_weight_to_trips( total_export_mass, total_export_volume )
                              );
            // We're not actually constructing anything, just loading/unloading/performing very light maintenance
            const time_duration build_time = 5_minutes;
            const time_duration travel_time = companion_travel_time_calc( path, trips );
            const time_duration total_time = base_camps::to_workdays( travel_time + build_time );
            const int need_food = time_to_food( total_time, exertion_level, travel_time );
            const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                        rt,
                        ccb::protocol::ChoiceSpec::confirm(
                            "basecamp::start_relay_hide_site",
                            string_format( _( "Trip Estimate:\n%s" ),
                                           camp_trip_description( total_time, build_time,
                                                   travel_time, path.dist, trips, need_food,
                                                   rt ) ) ) );
            if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
                return;
            }

            npc_ptr comp = start_mission( miss_id,
                                          total_time, true,
                                          _( "departs for the hide site…" ), false, {},
                                          skill_survival, 3, exertion_level, travel_time );
            if( comp != nullptr ) {
                // recalculate trips based on actual load
                const int trips = std::max(
                                      om_carry_weight_to_trips( total_import_mass, total_import_volume, comp ),
                                      om_carry_weight_to_trips( total_export_mass, total_export_volume, comp )
                                  );
                const time_duration travel_time = companion_travel_time_calc( path, trips );
                const time_duration total_time = base_camps::to_workdays( travel_time + build_time );
                comp->companion_mission_time_ret = calendar::now( world() ) + total_time;
                om_set_hide_site( *comp, forest, losing_equipment, gaining_equipment );
            }
        } else {
            ccb::sim::messages::push(
                rt, m_info, "%s",
                _( "You need equipment to transport to/from the hide site…" ) );
        }
    }
}

// Stupid "the const qualified parameter 'comp' is copied for each invocation; consider making it a reference [performance-unnecessary-value-param,-warnings-as-errors]" demands the pointer to be referenced...
static void apply_fortifications( ccb::sim::WorldRuntime *const rt, const mission_id &miss_id,
                                  const npc_ptr *comp, bool start )
{
    std::vector<tripoint_abs_omt> &build_point = comp[0]->companion_mission_points;
    static const std::array<std::pair<update_mapgen_id, update_mapgen_id>, 4> pits { {
            { update_mapgen_faction_wall_level_S_0, update_mapgen_faction_wall_level_N_0 },
            { update_mapgen_faction_wall_level_E_0,  update_mapgen_faction_wall_level_W_0 },
            { update_mapgen_faction_wall_level_S_1, update_mapgen_faction_wall_level_N_1 },
            { update_mapgen_faction_wall_level_E_1,  update_mapgen_faction_wall_level_W_1 }
        } };
    const bool is_ns = build_point[0].y() != build_point[1].y();
    const bool is_spiked =  miss_id.parameters == faction_wall_level_n_1_string ||
                            //  Handling of old format (changed mid 0.F) below
                            ( miss_id.parameters.empty() &&
                              comp[0]->companion_mission_role_id == faction_wall_level_n_1_string );
    const std::pair<update_mapgen_id, update_mapgen_id> &build = is_spiked ?
        ( is_ns ? pits[0] : pits[1] ) :
        ( is_ns ? pits[2] : pits[3] );

    //Add fences
    for( size_t pt = 0; pt < build_point.size(); pt++ ) {
        //First point is always at top or west since they are built in a line and sorted
        if( pt == 0 ) {
            if( !start ) {
                run_mapgen_update_func( rt, build.first, build_point[pt], {} );
            }
            apply_construction_marker( rt, build.first, build_point[pt],
                                       miss_id.mapgen_args, false,
                                       false, false, start );
        } else if( pt == build_point.size() - 1 ) {
            if( !start ) {
                run_mapgen_update_func( rt, build.second, build_point[pt], {} );
            }
            apply_construction_marker( rt, build.second, build_point[pt],
                                       miss_id.mapgen_args, false,
                                       false, false, start );
        } else {
            if( !start ) {
                run_mapgen_update_func( rt, build.first, build_point[pt], {} );
                run_mapgen_update_func( rt, build.second, build_point[pt], {} );
            }
            apply_construction_marker( rt, build.first, build_point[pt],
                                       miss_id.mapgen_args, false,
                                       false, false, start );
            apply_construction_marker( rt, build.second, build_point[pt],
                                       miss_id.mapgen_args, false,
                                       false, false, start );
        }
    }
}

void basecamp::start_fortifications( const mission_id &miss_id, float exertion_level )
{
    ccb::sim::messages::push(
        world(), m_info, "%s",
        _( "Select a start and end point.  Line must be straight.  Fields, forests, and "
           "swamps are valid fortification locations.  In addition to existing fortification "
           "constructions." ) );
    tripoint_abs_omt start = om_target_tile( omt_pos, 2, 90, terrains_field_swamp_forest, true, omt_pos,
        false, _( "Select a start point from %d to %d tiles away." ), world() );
    if( start.is_invalid() ) {
        return;
    }
    tripoint_abs_omt stop = om_target_tile( omt_pos, 2, 90, terrains_field_swamp_forest, true, start,
                                            false, _( "Select an end point from %d to %d tiles away." ),
                                            world() );
    if( stop.is_invalid() ) {
        return;
    }
    const recipe &making = recipe_id( miss_id.parameters ).obj();
    bool change_x = start.x() != stop.x();
    bool change_y = start.y() != stop.y();
    if( change_x && change_y ) {
        ccb::sim::messages::push(
            world(), m_info, "%s",
            _( "Construction line must be straight!" ) );
        return;
    }
    if( miss_id.parameters == faction_wall_level_n_1_string ) {
        std::vector<tripoint_abs_omt> tmp_line = line_to( stop, start );
        // line_to doesn't include the origin point
        tmp_line.emplace_back( stop );
        int line_count = tmp_line.size();
        int yes_count = 0;
        for( tripoint_abs_omt &elem : tmp_line ) {
            if( std::find( fortifications.begin(), fortifications.end(), elem ) != fortifications.end() ) {
                yes_count += 1;
            }
        }
        if( yes_count < line_count ) {
            ccb::sim::messages::push(
                world(), m_info, "%s",
                _( "Spiked pits must be built over existing trenches!" ) );
            return;
        }
    }
    std::vector<tripoint_abs_omt> fortify_om;
    if( ( change_x && stop.x() < start.x() ) || ( change_y && stop.y() < start.y() ) ) {
        //line_to doesn't include the origin point
        fortify_om.push_back( stop );
        std::vector<tripoint_abs_omt> tmp_line = line_to( stop, start );
        fortify_om.insert( fortify_om.end(), tmp_line.begin(), tmp_line.end() );
    } else {
        fortify_om.push_back( start );
        std::vector<tripoint_abs_omt> tmp_line = line_to( start, stop );
        fortify_om.insert( fortify_om.end(), tmp_line.begin(), tmp_line.end() );
    }
    int trips = 0;
    time_duration build_time = 0_hours;
    time_duration travel_time = 0_hours;
    int dist = 0;
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr && rt->primary_character() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    for( tripoint_abs_omt &fort_om : fortify_om ) {
        const oter_type_str_id &omt_ref = omb.ter( fort_om )->get_type_id();
        if( terrains_field_swamp_forest.find( omt_ref ) == terrains_field_swamp_forest.end() ) {
            ccb::sim::messages::push(
                rt, m_info, "%s",
                _( "Invalid terrain in construction path." ) );
            return;
        }
        // spiked pit requires traveling back and forth to carry components
        // TODO calculate whether one trip can carry multiple tiles worth of components
        if( miss_id.parameters == faction_wall_level_n_1_string ) {
            trips += 2;
            const pf::simple_path<tripoint_abs_omt> &path = omb.get_travel_path( omt_pos, fort_om,
                overmap_path_params::for_npc() );
            travel_time += companion_travel_time_calc( path, 2 );
            dist += path.dist * 2;
        }
        Character &who = rt->player();
        build_time += making.batch_duration( who,
                                             crafting_cost_context::for_recipe( who,
                                                 making ) ); // TODO calculate for NPC, not player
    }
    // trench requires just one triangular trip
    if( miss_id.parameters != faction_wall_level_n_1_string ) {
        trips = 1;
        const pf::simple_path<tripoint_abs_omt> &path1 = omb.get_travel_path( omt_pos, start,
            overmap_path_params::for_npc() );
        const pf::simple_path<tripoint_abs_omt> &path2 = omb.get_travel_path( start, stop,
            overmap_path_params::for_npc() );
        const pf::simple_path<tripoint_abs_omt> &path3 = omb.get_travel_path( stop, omt_pos,
            overmap_path_params::for_npc() );
        travel_time = companion_travel_time_calc( path1, 1 ) +
                      companion_travel_time_calc( path2, 1 ) +
                      companion_travel_time_calc( path3, 1 );
        dist = path1.dist + path2.dist + path3.dist;
    }
    const time_duration total_time = base_camps::to_workdays( travel_time + build_time );
    const int need_food = time_to_food( total_time, exertion_level, travel_time );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                rt,
                ccb::protocol::ChoiceSpec::confirm(
                    "basecamp::start_fortifications",
                    string_format( _( "Trip Estimate:\n%s" ),
                                   camp_trip_description( total_time, build_time, travel_time,
                                           dist, trips, need_food, rt ) ) ) );
    if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
        return;
    } else if( !making.deduped_requirements().can_make_with_inventory( nullptr, _inv,
            making.get_component_filter(), ( fortify_om.size() * 2 ) - 2 ) ) {
        ccb::sim::messages::push(
            rt, m_info, "%s",
            _( "You don't have the material to build the fortification." ) );
        return;
    }

    const int batch_size = fortify_om.size() * 2 - 2;
    mapgen_arguments arg;  //  Created with a default value.
    basecamp_action_components components( making, arg, batch_size, *this );
    if( !components.choose_components() ) {
        return;
    }

    npc_ptr comp = start_mission(
                       miss_id, total_time, true,
                       _( "begins constructing fortifications…" ), false, {},
                       making.required_skills, exertion_level, travel_time );
    if( comp != nullptr ) {
        components.consume_components();
        for( tripoint_abs_omt &pt : fortify_om ) {
            comp->companion_mission_points.push_back( pt );
        }

        apply_fortifications( world(), miss_id, &comp, true );
    }
}


void basecamp::start_combat_mission( const mission_id &miss_id, float exertion_level )
{
    ccb::sim::messages::push(
        world(), m_info, "%s",
        _( "Select checkpoints until you reach maximum range or select the last point again "
           "to end.  Cancel to undo a selection." ) );
    tripoint_abs_omt start = omt_pos;
    const pf::simple_path<tripoint_abs_omt> &scout_path = om_companion_path( start, 90,
        true, world() );
    const std::vector<tripoint_abs_omt> &scout_points = scout_path.points;
    if( scout_points.empty() ) {
        return;
    }
    int trips = 2;
    if( scout_points.front() == start ) {
        trips = 1;
    }
    const time_duration travel_time = companion_travel_time_calc( scout_path, trips );
    const time_duration total_time = base_camps::to_workdays( travel_time );
    // on this mission, all time is travel, but different exertion level for scout vs combat,
    // so we use work time calculation instead of travel time to avoid the constant travel exertion
    const int need_food = time_to_food( total_time, exertion_level );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world(),
                ccb::protocol::ChoiceSpec::confirm(
                    "basecamp::start_combat_mission",
                    string_format( _( "Trip Estimate:\n%s" ),
                                   camp_trip_description( total_time, 0_hours, travel_time,
                                           scout_path.dist, trips, need_food, world() ) ) ) );
    if( ans == nullptr || ans->cancelled || !ans->confirmed ) {
        return;
    }
    npc_ptr comp = start_mission( miss_id, travel_time, true, _( "departs on patrol…" ),
                                  false, {}, skill_survival, 3, exertion_level );
    if( comp != nullptr ) {
        comp->companion_mission_points = scout_points;
    }
}


void basecamp::fortifications_return( const mission_id &miss_id )
{
    npc_ptr comp = companion_choose_return( miss_id, 3_hours );
    if( comp != nullptr ) {
        std::vector<tripoint_abs_omt> &build_point = comp->companion_mission_points;
        for( std::vector<tripoint_abs_omt>::iterator::value_type point : build_point ) {
            if( miss_id.parameters == faction_wall_level_n_0_string ||
                //  Handling of old format (changed mid 0.F) below
                ( miss_id.parameters.empty() &&
                  comp->companion_mission_role_id == faction_wall_level_n_0_string ) ) {
                tripoint_abs_omt fort_point = point;
                fortifications.push_back( fort_point );
            }
        }

        apply_fortifications( world(), miss_id, &comp, false );

        const std::string msg = _( "returns from constructing fortifications…" );
        finish_return( *comp, true, msg, skill_construction.str(), 2 );
    }
}

