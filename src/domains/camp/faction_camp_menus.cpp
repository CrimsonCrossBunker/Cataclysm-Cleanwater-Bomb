#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/color.h"
#include "domains/npc/faction.h"
#include "domains/systems/localized_comparator.h"
#include "sim/map/map_world_access.h"
#include "domains/map/map_query_ops.h"
#include "domains/missions/mission_companion.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/game_constants.h"
#include "domains/items/visitable.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

static const faction_mission_id faction_mission_camp_clearcut( "camp_clearcut" );
static const faction_mission_id faction_mission_camp_collect_firewood( "camp_collect_firewood" );
static const faction_mission_id faction_mission_camp_combat_patrol( "camp_combat_patrol" );
static const faction_mission_id faction_mission_camp_cut_logs( "camp_cut_logs" );
static const faction_mission_id faction_mission_camp_foraging( "camp_foraging" );
static const faction_mission_id faction_mission_camp_gathering( "camp_gathering" );
static const faction_mission_id faction_mission_camp_harvest( "camp_harvest" );
static const faction_mission_id faction_mission_camp_hunting( "camp_hunting" );
static const faction_mission_id faction_mission_camp_menial( "camp_menial" );
static const faction_mission_id faction_mission_camp_plant( "camp_plant" );
static const faction_mission_id faction_mission_camp_plow( "camp_plow" );
static const faction_mission_id faction_mission_camp_relay_hide_site( "camp_relay_hide_site" );
static const faction_mission_id faction_mission_camp_scouting( "camp_scouting" );
static const faction_mission_id faction_mission_camp_setup_hide_site( "camp_setup_hide_site" );
static const faction_mission_id faction_mission_camp_survey_expansion( "camp_survey_expansion" );
static const faction_mission_id faction_mission_camp_survey_field( "camp_survey_field" );
static const faction_mission_id faction_mission_camp_trapping( "camp_trapping" );

static const itype_id itype_seed_buckwheat( "seed_buckwheat" );
static const oter_type_str_id oter_type_field( "field" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );

static const std::string camp_om_fortifications_trench_parameter =
    ccb::internal::camp_split::faction_wall_level_n_0_string;
static const std::string camp_om_fortifications_spiked_trench_parameter =
    ccb::internal::camp_split::faction_wall_level_n_1_string;

using namespace ccb::internal::camp_split;

namespace base_camps
{
static const translation recover_ally_string = to_translation( "Recover Ally, " );
static const translation expansion_string = to_translation( " Expansion" );
} // namespace base_camps

static bool update_time_left( std::string &entry, const comp_list &npc_list,
                              const ccb::sim::WorldRuntime *world )
{
    bool avail = false;
    const ccb::sim::WorldRuntime *const rt = world != nullptr ? world :
            ( !npc_list.empty() && npc_list.front() != nullptr ? npc_list.front()->world() : nullptr );
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    const time_point now = calendar::now( *rt );
    for( const auto &comp : npc_list ) {
        entry += comp->get_name();
        if( comp->companion_mission_time_ret < now ) {
            entry +=  _( " [DONE]\n" );
            avail = true;
        } else {
            entry += " [" +
                     to_string( rt, comp->companion_mission_time_ret - now ) +
                     _( " left]\n" );
            avail = player_character.has_trait( trait_DEBUG_HS );
        }
    }
    if( avail ) {
        entry += _( "\n\nDo you wish to bring your allies back into your party?" );
    }
    return avail;
}

static bool update_time_fixed( std::string &entry, const comp_list &npc_list,
                               const time_duration &duration, const time_point &now )
{
    bool avail = false;
    for( const auto &comp : npc_list ) {
        const time_duration elapsed = now - comp->companion_mission_time;
        const ccb::sim::WorldRuntime *const comp_world = comp != nullptr ? comp->world() : nullptr;
        entry += "\n  " + comp->get_name() + " [" + to_string( comp_world, elapsed ) + " / " +
                 to_string( comp_world, duration ) + "]";
        avail |= elapsed >= duration;
    }
    if( avail ) {
        entry += _( "\n\nDo you wish to bring your allies back into your party?" );
    }
    return avail;
}

static bool update_emergency_recall( std::string &entry, const comp_list &npc_list,
                                     const time_duration &duration, const time_point &now )
{
    bool avail = false;
    for( const auto &comp : npc_list ) {
        const time_duration elapsed = now - comp->companion_mission_time;
        const mission_id miss_id = comp->get_companion_mission().miss_id;
        const ccb::sim::WorldRuntime *const comp_world = comp != nullptr ? comp->world() : nullptr;

        entry += "\n  " + comp->get_name() + " [" + to_string( comp_world, elapsed ) + " / " +
                 to_string( comp_world, duration ) + "] " + mission_ui_activity_of( miss_id );
        avail |= elapsed >= duration;
    }
    if( avail ) {
        entry += _( "\n\nDo you wish to bring your allies back into your party?" );
    }
    return avail;
}


namespace
{

void add_upgrade_dir_missions( basecamp &camp, temp_crafting_inventory &inv,
                               const std::function<int()> &get_available_calories,
                               mission_data &mission_key, const point_rel_omt &dir,
                               const std::string &dir_abbr )
{
    std::string entry;
    // return legacy workers. How old is this legacy?...
    mission_id miss_id = { Camp_Upgrade, "", {}, dir };
    comp_list npc_list = camp.get_mission_workers( miss_id ); // Don't match any blueprints

    if( !npc_list.empty() ) {
        entry = action_of( miss_id.id );
        bool avail = update_time_left( entry, npc_list, camp.world() );
        mission_key.add_return( miss_id, base_camps::recover_ally_string.translated()
                                + dir_abbr + base_camps::expansion_string.translated(),
                                entry, avail );
    }
    // Generate upgrade missions for expansions
    // no inventory-backed item or power changes until this block ends, so query caches hold
    scoped_provider_quality_cache cache_scope( inv );
    std::vector<basecamp_upgrade> upgrades = camp.available_upgrades( dir );

    std::sort( upgrades.begin(), upgrades.end(), []( const basecamp_upgrade & p,
            const basecamp_upgrade & q )->bool {return p.name.translated_lt( q.name ); } );

    for( const basecamp_upgrade &upgrade : upgrades ) {
        miss_id.parameters = upgrade.bldg;
        miss_id.mapgen_args = upgrade.args;

        comp_list upgrade_workers = camp.get_mission_workers( miss_id );

        if( upgrade_workers.empty() ) {
            std::string display_name = upgrade_mission_name( miss_id, upgrade.name );
            const recipe &making = *recipe_id( miss_id.parameters );
            const int foodcost = camp.time_to_food( base_camps::to_workdays( time_duration::from_moves(
                    making.blueprint_build_reqs().reqs_by_parameters.find( miss_id.mapgen_args )->second.time ) ),
                                                    making.exertion_level() );
            const int available_calories = get_available_calories();
            bool can_upgrade = upgrade.avail;
            entry = camp.om_upgrade_description( upgrade.bldg, upgrade.args );
            if( foodcost > available_calories ) {
                can_upgrade = false;
                entry += string_format( _( "Total calorie cost: %s (have %d)" ),
                                        colorize( std::to_string( foodcost ), c_red ),
                                        available_calories );
            } else {
                entry += string_format( _( "Total calorie cost: %s (have %d)" ),
                                        colorize( std::to_string( foodcost ), c_green ),
                                        available_calories );
            }
            mission_key.add_start( miss_id, display_name, entry, can_upgrade );
        } else {
            entry = action_of( miss_id.id );
            bool avail = update_time_left( entry, upgrade_workers, camp.world() );
            mission_key.add_return( miss_id,
                                    base_camps::recover_ally_string.translated() + dir_abbr +
                                    " " + upgrade.name, entry, avail );
        }
    }
}

void add_standard_dir_mission( basecamp &camp, mission_data &mission_key,
                               const point_rel_omt &dir, const std::string &dir_abbr,
                               const std::string &provides, mission_kind kind,
                               const faction_mission_id &fmission,
                               const std::string &recover_label,
                               std::optional<time_duration> fixed_duration )
{
    if( !camp.has_provides( provides, dir ) ) {
        return;
    }
    const mission_id miss_id = { kind, "", {}, dir };
    comp_list npc_list = camp.get_mission_workers( miss_id );
    std::string entry = fmission->describe( npc_list.size() );

    mission_key.add_start( miss_id, camp.name_display_of( miss_id ),
                           entry, npc_list.size() < fmission->positions );
    if( !npc_list.empty() ) {
        entry = action_of( miss_id.id );
        bool avail = fixed_duration ? update_time_fixed( entry, npc_list, *fixed_duration,
                     calendar::now( camp.world() ) )
                     : update_time_left( entry, npc_list, camp.world() );
        mission_key.add_return( miss_id, dir_abbr + recover_label, entry, avail );
    }
}

void add_fortification_dir_missions( basecamp &camp, mission_data &mission_key,
                                     const point_rel_omt &dir, const std::string &dir_abbr )
{
    if( !camp.has_provides( "walls", dir ) ) {
        return;
    }
    mission_id miss_id = {
        Camp_OM_Fortifications, camp_om_fortifications_trench_parameter, {}, dir
    };
    comp_list npc_list = camp.get_mission_workers( miss_id );
    std::string entry = camp.om_upgrade_description( faction_wall_level_n_0_string, {} );
    //  Should add check for materials as well as active mission.
    mission_key.add_start( miss_id, camp.name_display_of( miss_id ),
                           entry, npc_list.empty() );
    if( !npc_list.empty() ) {
        entry = action_of( miss_id.id );
        bool avail = update_time_left( entry, npc_list, camp.world() );
        mission_key.add_return( miss_id, dir_abbr + _( " Finish Map Fortifications" ),
                                entry, avail );
    }

    entry = camp.om_upgrade_description( faction_wall_level_n_1_string, {} );
    miss_id.parameters = camp_om_fortifications_spiked_trench_parameter;
    npc_list = camp.get_mission_workers( miss_id );
    //  Should add check for materials as well as active mission.
    //  Should also check if there are any trenches to improve.
    mission_key.add_start( miss_id, camp.name_display_of( miss_id ),
                           entry,
                           npc_list.empty() );
    if( !npc_list.empty() ) {
        entry = action_of( miss_id.id );
        bool avail = update_time_left( entry, npc_list, camp.world() );
        mission_key.add_return( miss_id, dir_abbr + _( " Finish Map Fortification Update" ),
                                entry, avail );
    }

    //  Code to deal with legacy construction (Changed during 0.F)
    miss_id.parameters.clear();
    npc_list = camp.get_mission_workers( miss_id );

    if( !npc_list.empty() ) {
        entry = action_of( miss_id.id );
        bool avail = update_time_left( entry, npc_list, camp.world() );
        mission_key.add_return( miss_id, dir_abbr + _( " Finish Map Fortifications" ),
                                entry, avail );
    }
}

void add_crafting_and_visibility_dir_missions( basecamp &camp, mission_data &mission_key,
        const point_rel_omt &dir, const std::string &dir_abbr )
{
    std::string entry;
    std::unordered_set<recipe_id> craft_recipes = camp.recipe_deck_all();
    ( void )craft_recipes;
    mission_id miss_id = { Camp_Crafting, "", {}, dir };
    comp_list npc_list = camp.get_mission_workers( miss_id, true );
    // WTF?
    if( npc_list.size() < 3 ) {
        camp.add_available_recipes( mission_key, Camp_Crafting, dir );
    }

    if( !npc_list.empty() ) {
        std::map<std::string, comp_list> lists = companion_per_recipe_building_type( npc_list );

        for( std::pair<std::string, comp_list> npcs : lists ) {
            const std::string bldg = npcs.first;
            miss_id.parameters = npcs.second.at( 0 )->get_companion_mission().miss_id.parameters;
            bool avail = false;
            entry.clear();

            //  Room for moving the match of recipe group 'building_type' to return string into JSON
            std::string return_craft;

            if( bldg == base_recipe_group_string ) {
                return_craft = _( " (Finish) Crafting" );
            } else if( bldg == cook_recipe_group_string ) {
                return_craft = _( " (Finish) Cooking" );
            } else if( bldg == farm_recipe_group_string ) {
                return_craft = _( " (Finish) Crafting" );
            } else if( bldg == smith_recipe_group_string ) {
                return_craft = _( " (Finish) Smithing" );
            } else {  //  No matching recipe group
                return_craft = _( " (Finish) Crafting" );
            }

            for( npc_ptr &comp : npcs.second ) {
                const bool done = comp->companion_mission_time_ret < calendar::now( camp.world() );
                avail |= done;
                entry += comp->get_name() + " ";
                if( done ) {
                    entry += _( "[DONE]\n" );
                } else {
                    entry += " [" +
                             to_string( camp.world(), comp->companion_mission_time_ret - calendar::now( camp.world() ) ) +
                             _( " left] " ) + action_of( miss_id.id );
                }
            }

            mission_key.add_return( miss_id, dir_abbr + return_craft, entry, avail );
        }
    }

    if( !mission_key.entries[size_t( base_camps::all_directions.at( dir ).tab_order ) + 1].empty() ||
        ( !camp.hidden_missions.empty() &&
          !camp.hidden_missions[size_t( base_camps::all_directions.at( dir ).tab_order )].empty() ) ) {
        {
            const mission_id hide_id = { Camp_Hide_Mission, "", {}, dir };
            entry = string_format( _( "Hide one or more missions to clean up the UI." ) );
            mission_key.add( { hide_id, false }, camp.name_display_of( hide_id ), entry );
        }
        {
            int count = 0;
            if( !camp.hidden_missions.empty() ) {
                count = camp.hidden_missions[base_camps::all_directions.at( dir ).tab_order].size();
            }

            const mission_id reveal_id = { Camp_Reveal_Mission, "", {}, dir };
            entry = string_format( _( "Reveal one or more missions previously hidden.\n"
                                      "Current number of hidden missions: %d" ),
                                   count );
            mission_key.add( { reveal_id, false }, camp.name_display_of( reveal_id ),
                             entry, false, count != 0 );
        }
    }
}

void add_farming_dir_missions( basecamp &camp, mission_data &mission_key,
                               const point_rel_omt &dir, const std::string &dir_abbr )
{
    if( !camp.has_provides( "farming", dir ) ) {
        return;
    }
    std::string entry;
    {
        size_t plots = 0;
        const mission_id miss_id = { Camp_Plow, "", {}, dir };
        comp_list npc_list = camp.get_mission_workers( miss_id );
        if( npc_list.size() < faction_mission_camp_plow->positions ) {
            entry = faction_mission_camp_plow->describe( npc_list.size(), nullptr, std::function( [&camp, &dir,
            &plots]() {
                return camp.farm_description( dir, plots, farm_ops::plow );
            } ) );

            mission_key.add_start( miss_id, camp.name_display_of( miss_id ), entry, plots > 0 );
        }
        if( !npc_list.empty() ) {
            entry = action_of( miss_id.id );
            bool avail = update_time_left( entry, npc_list, camp.world() );
            mission_key.add_return( miss_id, dir_abbr + _( " (Finish) Plow fields" ), entry, avail );
        }
    }
    {
        size_t plots = 0;
        const mission_id miss_id = { Camp_Plant, "", {}, dir };
        comp_list npc_list = camp.get_mission_workers( miss_id );
        if( npc_list.size() < faction_mission_camp_plant->positions ) {
            entry = faction_mission_camp_plant->describe( npc_list.size(), nullptr, std::function( [&camp, &dir,
            &plots]() {
                return camp.farm_description( dir, plots, farm_ops::plant );
            } ) );
            const tripoint_abs_omt target_omt = camp.camp_omt_pos() + dir;
            const ccb::sim::WorldRuntime *const rt = camp.world();
            cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->weather() != nullptr );
            const map &here = rt->current_map();
            const tripoint_bub_ms target_pnt = ccb::domains::maps::get_bub( here, project_to<coords::ms>( target_omt ) );
            // FIXME/HACK: Always checks buckwheat seeds!
            mission_key.add_start( miss_id, camp.name_display_of( miss_id ), entry,
                                   plots > 0 &&
                                   warm_enough_to_plant( *rt->weather(), target_pnt, itype_seed_buckwheat ).success() );
        }
        if( !npc_list.empty() ) {
            entry = action_of( miss_id.id );
            bool avail = update_time_left( entry, npc_list, camp.world() );
            mission_key.add_return( miss_id, dir_abbr + _( " (Finish) Plant Fields" ), entry, avail );
        }
    }
    {
        size_t plots = 0;
        const mission_id miss_id = { Camp_Harvest, "", {}, dir };
        comp_list npc_list = camp.get_mission_workers( miss_id );
        if( npc_list.size() < faction_mission_camp_harvest->positions ) {
            entry = faction_mission_camp_harvest->describe( npc_list.size(), nullptr, std::function( [&camp,
                &dir, &plots]() {
                return camp.farm_description( dir, plots, farm_ops::harvest );
            } ) );
            mission_key.add_start( miss_id, camp.name_display_of( miss_id ), entry, plots > 0 );
        }
        if( !npc_list.empty() ) {
            entry = action_of( miss_id.id );
            bool avail = update_time_left( entry, npc_list, camp.world() );
            mission_key.add_return( miss_id, dir_abbr + _( " (Finish) Harvest Fields" ), entry, avail );
        }
    }
}

void add_central_survey_missions( basecamp &camp,
                                  const std::map<point_rel_omt, expansion_data> &expansions,
                                  mission_data &mission_key, const point_rel_omt &base_dir )
{
    if( camp.directions.size() >= 8 ) {
        return;
    }
    bool free_non_field_found = false;
    bool possible_expansion_found = false;

    const ccb::sim::WorldRuntime *const rt = camp.world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    for( const auto &dir : base_camps::all_directions ) {
        if( dir.first != base_camps::base_dir && expansions.find( dir.first ) == expansions.end() ) {
            const oter_id &omt_ref = omb.ter( camp.camp_omt_pos() + dir.first );
            if( !free_non_field_found && omt_ref->get_type_id() != oter_type_field ) {
                free_non_field_found = true;
            }
            if( !possible_expansion_found ) {
                const std::optional<mapgen_arguments> *maybe_args =
                    omb.mapgen_args( camp.camp_omt_pos() + dir.first );
                possible_expansion_found = recipe_group::has_recipes_by_id( "all_faction_base_expansions",
                    omt_ref, maybe_args );
            }
            if( free_non_field_found && possible_expansion_found ) {
                break;
            }
        }
    }

    std::string entry;
    if( free_non_field_found ) {
        const mission_id miss_id = { Camp_Survey_Field, "", {}, base_dir };
        comp_list npc_list = camp.get_mission_workers( miss_id );
        entry = faction_mission_camp_survey_field->describe( npc_list.size() );
        mission_key.add_start( miss_id, camp.name_display_of( miss_id ),
                               entry, npc_list.size() < faction_mission_camp_survey_field->positions );
        if( !npc_list.empty() ) {
            entry = action_of( miss_id.id );
            bool avail = update_time_left( entry, npc_list, camp.world() );
            mission_key.add_return( miss_id, _( "Recover Field Surveyor" ), entry, avail );
        }
    }

    const mission_id miss_id = { Camp_Survey_Expansion, "", {}, base_dir };
    comp_list npc_list = camp.get_mission_workers( miss_id );
    entry = faction_mission_camp_survey_expansion->describe( npc_list.size() );
    mission_key.add_start( miss_id, camp.name_display_of( miss_id ),
                           entry, npc_list.size() < faction_mission_camp_survey_expansion->positions &&
                           possible_expansion_found );
    if( !npc_list.empty() ) {
        entry = action_of( miss_id.id );
        bool avail = update_time_left( entry, npc_list, camp.world() );
        mission_key.add_return( miss_id, _( "Recover Surveyor" ), entry, avail );
    }
}

void add_central_in_person_missions( basecamp &camp, int available_calories,
                                     mission_data &mission_key, const point_rel_omt &base_dir )
{
    std::string entry;
    {
        const mission_id miss_id = { Camp_Distribute_Food, "", {}, base_dir };
        entry = string_format( _( "Notes:\n"
                                  "Distribute food to your followers and fill your larders.  "
                                  "Place the food you wish to distribute in the camp food zone.  "
                                  "You must have a camp food zone, and a camp storage zone, "
                                  "or you will be prompted to create them using the zone manager.\n"
                                  "Effects:\n"
                                  "> Increases your faction's food supply value which in "
                                  "turn is used to pay laborers for their time\n\n"
                                  "Must have enjoyability >= -6\n"
                                  "Total faction food stock: %d kcal\nor %d / %d / %d days' rations\n"
                                  "where the days is measured for Extra / Moderate / No exercise levels" ),
                               available_calories, camp.camp_food_supply_days( EXTRA_EXERCISE ),
                               camp.camp_food_supply_days( MODERATE_EXERCISE ),
                               camp.camp_food_supply_days( NO_EXERCISE ) );
        mission_key.add( { miss_id, false }, camp.name_display_of( miss_id ), entry );
    }
    {
        const mission_id miss_id = { Camp_Determine_Leadership, "", {}, base_dir };
        entry = string_format( _( "Notes:\n"
                                  "Choose a new leader for your faction.\n"
                                  "<color_yellow>You will switch to playing as the new leader.</color>\n"
                                  "Difficulty: N/A\n"
                                  "Risk: None\n" ) );
        mission_key.add( { miss_id, false }, camp.name_display_of( miss_id ), entry );
    }
    {
        const mission_id miss_id = { Camp_Have_Meal, "", {}, base_dir };
        entry = string_format( _( "Notes:\n"
                                  "Eat some food from the larder.\n"
                                  "Nutritional value depends on food stored in the larder.\n"
                                  "Difficulty: N/A\n"
                                  "Risk: None\n" ) );
        mission_key.add( { miss_id, false }, camp.name_display_of( miss_id ), entry );
    }
    {
        camp.validate_assignees();
        const mission_id miss_id = { Camp_Assign_Jobs, "", {}, base_dir };
        entry = string_format( _( "Notes:\n"
                                  "Assign repeating job duties to NPCs stationed here.\n"
                                  "Difficulty: N/A\n"
                                  "Effects:\n"
                                  "\n\nRisk: None\n"
                                  "Time: Ongoing" ) );
        mission_key.add( {miss_id, false}, camp.name_display_of( miss_id ), entry );
    }
    {
        const mission_id miss_id = { Camp_Assign_Workers, "", {}, base_dir };
        entry = string_format( _( "Notes:\n"
                                  "Assign followers to work at this camp." ) );
        mission_key.add( {miss_id, false}, camp.name_display_of( miss_id ), entry );
    }
    {
        const mission_id miss_id = { Camp_Abandon, "", {}, base_dir };
        entry = _( "Notes:\nAbandon this camp" );
        mission_key.add( {miss_id, false}, camp.name_display_of( miss_id ), entry );
    }
}

} // namespace

void basecamp::add_available_recipes( mission_data &mission_key, mission_kind kind,
                                      const point_rel_omt &dir )
{
    const mission_id miss_id = {kind, "DUMMY_RECIPE_REPLACED_IN_CAMP", {}, dir};
    std::string miss_desc = string_format( _( "Notes:\n"
                                              "This will open the regular crafting screen where you may select a recipe and batch size.\n\n"
                                              "You will be prompted to select an NPC to perform the craft after selecting the recipe.\n\n"
                                              "Kcal cost will be shown last, you will be prompted to accept or back out." ) );
    mission_key.add_start( miss_id, _( "Crafting" ), miss_desc, true );
}

void basecamp::get_available_missions_by_dir( mission_data &mission_key, const point_rel_omt &dir )
{
    if( mission_key.world() == nullptr && world() != nullptr ) {
        mission_key.bind_world( world() );
    }
    std::string entry;
    const std::string dir_abbr = base_camps::all_directions.at( dir ).bracket_abbr.translated();

    add_upgrade_dir_missions( *this, _inv, [this]() {
        return fac()->food_supply().kcal();
    }, mission_key, dir, dir_abbr );

    if( has_provides( "gathering", dir ) ) {
        const mission_id miss_id = { Camp_Gather_Materials, "", {}, dir };
        comp_list npc_list = get_mission_workers( miss_id );
        entry = faction_mission_camp_gathering->describe( npc_list.size(), std::function( [this]() {
            return gathering_description();
        } ) );

        mission_key.add_start( miss_id, name_display_of( miss_id ),
                               entry, npc_list.size() < faction_mission_camp_gathering->positions );
        if( !npc_list.empty() ) {
            entry = action_of( miss_id.id );
            bool avail = update_time_fixed( entry, npc_list, 3_hours, calendar::now( world() ) );
            mission_key.add_return( miss_id, dir_abbr + _( " Recover Ally from Gathering" ),
                                    entry, avail );
        }
    }
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "firewood", Camp_Collect_Firewood,
                              faction_mission_camp_collect_firewood, _( " Recover Firewood Gatherers" ),
                              3_hours );
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "sorting", Camp_Menial,
                              faction_mission_camp_menial, _( " Recover Menial Laborer" ), std::nullopt );
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "logging", Camp_Cut_Logs,
                              faction_mission_camp_cut_logs, _( " Recover Log Cutter" ), std::nullopt );
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "logging", Camp_Clearcut,
                              faction_mission_camp_clearcut, _( " Recover Clearcutter" ), std::nullopt );
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "relaying", Camp_Setup_Hide_Site,
                              faction_mission_camp_setup_hide_site, _( " Recover Hide Setup" ),
                              std::nullopt );
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "relaying", Camp_Relay_Hide_Site,
                              faction_mission_camp_relay_hide_site, _( " Recover Hide Relay" ),
                              std::nullopt );
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "foraging", Camp_Foraging,
                              faction_mission_camp_foraging, _( " Recover Foragers" ), 4_hours );
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "trapping", Camp_Trapping,
                              faction_mission_camp_trapping, _( " Recover Trappers" ), 6_hours );
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "hunting", Camp_Hunting,
                              faction_mission_camp_hunting, _( " Recover Hunter" ), 6_hours );

    add_fortification_dir_missions( *this, mission_key, dir, dir_abbr );

    if( has_provides( "recruiting", dir ) ) {
        const mission_id miss_id = { Camp_Recruiting, "", {}, dir };
        comp_list npc_list = get_mission_workers( miss_id );
        entry = recruit_description( npc_list.size() );
        mission_key.add_start( miss_id, name_display_of( miss_id ), entry,
                               npc_list.empty() );
        if( !npc_list.empty() ) {
            entry = action_of( miss_id.id );
            bool avail = update_time_left( entry, npc_list, world() );
            mission_key.add_return( miss_id, dir_abbr + _( " Recover Recruiter" ),
                                    entry, avail );
        }
    }

    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "scouting", Camp_Scouting,
                              faction_mission_camp_scouting, _( " Recover Scout" ), std::nullopt );
    add_standard_dir_mission( *this, mission_key, dir, dir_abbr, "patrolling", Camp_Combat_Patrol,
                              faction_mission_camp_combat_patrol, _( " Recover Combat Patrol" ),
                              std::nullopt );

    add_crafting_and_visibility_dir_missions( *this, mission_key, dir, dir_abbr );
    add_farming_dir_missions( *this, mission_key, dir, dir_abbr );
}

void basecamp::get_available_missions( mission_data &mission_key, map &here )
{
    if( mission_key.world() == nullptr ) {
        mission_key.bind_world( world() != nullptr ? world() : ccb::sim::map_world( here ) );
    }
    const point_rel_omt &base_dir = base_camps::base_dir;
    reset_camp_resources( here );

    // Missions that belong exclusively to the central tile
    add_central_survey_missions( *this, expansions, mission_key, base_dir );

    if( !by_radio ) {
        add_central_in_person_missions( *this, fac()->food_supply().kcal(), mission_key, base_dir );
    }
    // Missions assigned to the central tile that could be done by an expansion
    get_available_missions_by_dir( mission_key, base_camps::base_dir );

    // Loop over expansions
    for( const point_rel_omt &dir : directions ) {
        get_available_missions_by_dir( mission_key, dir );
    }

    if( !camp_workers.empty() ) {
        const mission_id miss_id = { Camp_Emergency_Recall, "", {}, base_dir };
        std::string entry = string_format( _( "Notes:\n"
                                              "Cancel a current mission and force the immediate return of a "
                                              "companion.  No work will be done on the mission and all "
                                              "resources used on the mission will be lost.\n\n"
                                              "WARNING: All resources used on the mission will be lost and "
                                              "no work will be done.  Only use this mission to recover a "
                                              "companion who cannot otherwise be recovered.\n\n"
                                              "Companions must be on missions for at least 24 hours before "
                                              "emergency recall becomes available." ) );
        bool avail = update_emergency_recall( entry, camp_workers, 24_hours, calendar::now( world() ) );
        mission_key.add_return( miss_id, _( "Emergency Recall" ),
                                entry, avail );
    }

    std::vector<ui_mission_id> k;
    for( int tab_num = base_camps::TAB_MAIN; tab_num <= base_camps::TAB_NW; tab_num++ ) {
        if( temp_ui_mission_keys.size() < size_t( tab_num ) + 1 ) {
            temp_ui_mission_keys.push_back( k );
        } else {
            temp_ui_mission_keys[tab_num].clear();
        }

        //  mission_key offsets its entries by 1, reserving 0 for high prio entries.
        for( mission_entry &entry : mission_key.entries[size_t( tab_num ) + 1] ) {
            if( !entry.id.ret && entry.id.id.id != Camp_Reveal_Mission ) {
                temp_ui_mission_keys[tab_num].push_back( entry.id );
            }
        }
    }
}

