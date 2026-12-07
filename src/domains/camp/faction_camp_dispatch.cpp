#include "domains/camp/camp_internal.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/player_session_state.h"
#include "domains/npc/faction.h"
#include "domains/systems/game_constants.h"
#include "domains/map/map.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission_companion.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/overmap.h"
#include "protocol/command.h"
#include "sim/prompts/camp_mission_prompt_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

static const skill_id skill_construction( "construction" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_survival( "survival" );
static const skill_id skill_traps( "traps" );

static const std::string camp_om_fortifications_trench_parameter =
    ccb::internal::camp_split::faction_wall_level_n_0_string;

using namespace ccb::internal::camp_split;

namespace ccb::internal::camp_split
{
std::string mission_ui_activity_of( const mission_id &miss_id )
{
    const std::string dir_abbr = base_camps::all_directions.at(
                                     miss_id.dir.value() ).bracket_abbr.translated();

    switch( miss_id.id ) {
        case No_Mission:
            //  Should only happen for the unhiding functionality
            return _( "Obsolete mission" );

        case Camp_Distribute_Food:
            return _( "Distribute Food" );

        case Camp_Determine_Leadership:
            return _( "Choose New Leader" );

        case Camp_Have_Meal:
            return _( "Have A Meal" );

        case Camp_Hide_Mission:
            return _( "Hide Mission(s)" );

        case Camp_Reveal_Mission:
            return _( "Reveal Hidden Mission(s)" );

        case Camp_Assign_Jobs:
            return _( "Assign Jobs" );

        case Camp_Assign_Workers:
            return _( "Assign Workers" );

        case Camp_Abandon:
            return _( "Abandon Camp" );

        case Camp_Upgrade:
            return dir_abbr + _( " Upgrade Camp " );

        case Camp_Crafting:
            return dir_abbr + _( " Crafting" );

        case Camp_Gather_Materials:
            return dir_abbr + _( " Gather Materials" );

        case Camp_Collect_Firewood:
            return dir_abbr + _( " Collect Firewood" );

        case Camp_Menial:
            return dir_abbr + _( " Menial Labor" );

        case Camp_Survey_Field:
            return _( "Survey terrain and try to convert it to Field" );

        case Camp_Survey_Expansion:
            return _( "Expand Base" );

        case Camp_Cut_Logs:
            return dir_abbr + _( " Cut Logs" );

        case Camp_Clearcut:
            return dir_abbr + _( " Clear a forest" );

        case Camp_Setup_Hide_Site:
            return dir_abbr + _( " Setup Hide Site" );

        case Camp_Relay_Hide_Site:
            return dir_abbr + _( " Relay Hide Site" );

        case Camp_Foraging:
            return dir_abbr + _( " Forage for plants" );

        case Camp_Trapping:
            return dir_abbr + _( " Trap Small Game" );

        case Camp_Hunting:
            return dir_abbr + _( " Hunt Large Animals" );

        case Camp_OM_Fortifications:
            if( miss_id.parameters == camp_om_fortifications_trench_parameter ) {
                return dir_abbr + _( " Construct Map Fortifications" );
            } else {
                return dir_abbr + _( " Construct Spiked Trench" );
            }

        case Camp_Recruiting:
            return dir_abbr + _( " Recruit Companions" );

        case Camp_Scouting:
            return dir_abbr + _( " Scout Mission" );

        case Camp_Combat_Patrol:
            return dir_abbr + _( " Combat Patrol" );

        case Camp_Plow:
            return dir_abbr + _( " Plow Fields" );

        case Camp_Plant:
            return dir_abbr + _( " Plant Fields" );

        case Camp_Harvest:
            return dir_abbr + _( " Harvest Fields" );

        //  Actions that won't be used here
        case Scavenging_Patrol_Job:
        case Scavenging_Raid_Job:
        case Menial_Job:
        case Carpentry_Job:
        case Forage_Job:
        case Caravan_Commune_Center_Job:
        case Camp_Emergency_Recall:
        default:
            return "";

    }
}

// blueprint name, then each chosen argument's name in parentheses
std::string upgrade_mission_name( const mission_id &miss_id, const translation &bldg_name )
{
    std::string result = mission_ui_activity_of( miss_id ) + bldg_name;
    const recipe &rec = *recipe_id( miss_id.parameters );
    for( const std::pair<const std::string, cata_variant> &arg : miss_id.mapgen_args.map ) {
        result += string_format( " (%s)", rec.blueprint_parameter_ui_string( arg.first, arg.second ) );
    }
    return result;
}


} // namespace ccb::internal::camp_split

static std::optional<basecamp *> get_basecamp( npc &p,
        std::string_view camp_type = "default" )
{
    tripoint_abs_omt omt_pos = p.pos_abs_omt();
    const ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr && rt->active_map_context() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    std::optional<basecamp *> bcp = omb.find_camp( omt_pos.xy() );
    if( bcp ) {
        return bcp;
    }
    map &here = rt->current_map();
    here.add_camp( omt_pos, "faction_camp" );
    bcp = omb.find_camp( omt_pos.xy() );
    if( !bcp ) {
        return std::nullopt;
    }
    basecamp *temp_camp = *bcp;
    temp_camp->set_owner( p.get_fac_id() );
    temp_camp->define_camp( omt_pos, camp_type );
    return temp_camp;
}


void talk_function::start_camp( npc &p )
{
    const tripoint_abs_omt omt_pos = p.pos_abs_omt();
    ccb::sim::WorldRuntime *const rt = p.world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    const oter_id &omt_ref = omb.ter( omt_pos );
    const std::optional<mapgen_arguments> *maybe_args = omb.mapgen_args( omt_pos );
    const auto &pos_camps = recipe_group::get_recipes_by_id( "all_faction_base_types", omt_ref,
        maybe_args );
    if( pos_camps.empty() ) {
        ccb::sim::messages::push( rt, m_info, "%s", _( "You cannot build a camp here." ) );
        return;
    }
    std::vector<std::pair<std::string, std::string>> camp_option_pairs;
    camp_option_pairs.reserve( pos_camps.size() );
    for( const auto &entry : pos_camps ) {
        camp_option_pairs.emplace_back( entry.first.str(), entry.second.translated() );
    }
    const std::string chosen_camp_id = select_camp_option_choice(
                                           rt, camp_option_pairs, _( "Select a camp type:" ) );
    const recipe_id camp_type = chosen_camp_id.empty() ? recipe_id::NULL_ID()
                                : recipe_id( chosen_camp_id );
    if( !camp_type ) {
        return;
    }

    for( const auto &om_near : ccb::internal::camp_split::om_building_region( rt, omt_pos, 3 ) ) {
        const oter_id &om_type = oter_id( om_near.first );
        if( is_ot_match( "faction_base", om_type, ot_match_type::contains ) ||
            omb.has_camp( om_near.second ) ) {
            ccb::sim::messages::push( rt, m_info, "%s",
                                      _( "You are too close to another camp!" ) );
            return;
        }
    }
    if( !omb.find_camp( omt_pos.xy() ) ) {
        const ccb::protocol::ChoiceAnswer *const name_ans = ccb::sim::ChoiceSession::query_active(
                    rt,
                    ccb::protocol::ChoiceSpec::text_input(
                        "basecamp::query_new_name", _( "Name this camp" ), false, "faction_camp" ) );
        if( name_ans == nullptr ) {
            return;
        }
    }
    const recipe &making = camp_type.obj();
    const ret_val<void> has_vehicle_collision = run_mapgen_update_func( rt, making.get_blueprint(),
        omt_pos, {} );
    if( !has_vehicle_collision.success() ) {
        ccb::sim::messages::push( rt, m_info, "%s",
                                  string_format(
                                      _( "%1$s failed to start the %2$s basecamp, %3$s appliance/vehicle seems to be in the way." ),
                                      p.disp_name(), making.get_blueprint().str(),
                                      has_vehicle_collision.str() ) );
        return;
    }
    std::optional<basecamp *> camp = get_basecamp( p, camp_type.str() );
    if( camp.has_value() ) {
        for( int tab_num = base_camps::TAB_MAIN; tab_num <= base_camps::TAB_NW; tab_num++ ) {
            std::vector<ui_mission_id> temp;
            camp.value()->hidden_missions.push_back( temp );
        }
    }
}

void talk_function::basecamp_mission( npc &p )
{
    const std::string title = _( "Base Missions" );
    const tripoint_abs_omt omt_pos = p.pos_abs_omt();
    mission_data mission_key;
    mission_key.bind_world( p.world() );

    std::optional<basecamp *> temp_camp = get_basecamp( p );
    if( !temp_camp ) {
        return;
    }
    basecamp *bcp = *temp_camp;
    if( !bcp->allowed_access_by( p ) ) {
        ccb::sim::messages::push( bcp->world() != nullptr ? bcp->world() : p.world(), m_info, "%s",
                                  string_format( _( "%s isn't under your control!" ),
                                          bcp->camp_name() ) );
        return;
    }
    const ccb::sim::WorldRuntime *const rt = bcp->world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr );
    bcp->set_by_radio( ccb::domains::character::dialogue_by_radio( rt->u() ) );
    map &here = bcp->get_camp_map();
    bcp->form_storage_zones( here, p.pos_abs() );
    bcp->get_available_missions( mission_key, here );
    if( ccb::sim::prompts::display_and_choose_mission_opts( mission_key, ccb::protocol::world_coord{ omt_pos.x(), omt_pos.y(), omt_pos.z() }, base_camps::id, title ) ) {
        bcp->handle_mission( mission_key.cur_key.id );
    }
    here.save();
    // This is to make sure the basecamp::camp_map is always usable and valid.
    // Otherwise when quick saving unloads submaps, basecamp::camp_map is still valid but becomes unusable.
    bcp->unload_camp_map();
}


namespace
{

void player_eats_meal_choice( basecamp &camp )
{
    ccb::sim::WorldRuntime *const wr = camp.world();
    if( wr == nullptr || wr->primary_character() == nullptr ) {
        return;
    }
    const std::vector<ccb::protocol::ChoiceOption> options = {
        { "1", _( "Snack" ), true },
        { "2", _( "Meal" ), true },
        { "3", _( "Just stuff your face.  You're hungry!" ), true }
    };
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                wr,
                ccb::protocol::ChoiceSpec::select_one(
                    "basecamp::player_eats_meal", _( "Have a meal?" ), options ) );
    if( ans == nullptr ) {
        return;
    }
    int chosen_meal = -1;
    if( !ans->cancelled ) {
        if( ans->selected_index && *ans->selected_index >= 0 && *ans->selected_index < 3 ) {
            chosen_meal = *ans->selected_index + 1;
        } else if( ans->selected_id == "1" ) {
            chosen_meal = 1;
        } else if( ans->selected_id == "2" ) {
            chosen_meal = 2;
        } else if( ans->selected_id == "3" ) {
            chosen_meal = 3;
        }
    }
    if( chosen_meal < 1 || chosen_meal > 3 ) {
        ccb::sim::messages::push( wr, m_info, "%s",
                                  _( "You decide not to have anything after all." ) );
        return;
    }
    int kcal_to_eat = chosen_meal * 750 - 250; // 500, 1250, 2000 kcal
    Character &you = wr->player();
    const int food_available = camp.fac()->food_supply().kcal();
    if( food_available <= 0 ) {
        ccb::sim::messages::push( wr, m_info, "%s",
                                  _( "You check storage for some food, but there is nothing but dust and cobwebs…" ) );
        return;
    }
    if( food_available <= kcal_to_eat ) {
        ccb::sim::messages::push( wr, "%s",
                                  _( "There's only one meal left.  Guess that's dinner!" ) );
        kcal_to_eat = food_available;
    }
    nutrients dinner = camp.camp_food_supply( -kcal_to_eat );
    camp.feed_workers( you, dinner, true );
}

bool handle_camp_management_mission( basecamp &camp, const ui_mission_id &miss_id )
{
    switch( miss_id.id.id ) {
        case Camp_Distribute_Food:
            camp.distribute_food();
            return true;
        case Camp_Determine_Leadership:
            camp.choose_new_leader();
            return true;
        case Camp_Have_Meal:
            player_eats_meal_choice( camp );
            return true;
        case Camp_Hide_Mission:
            camp.handle_hide_mission( miss_id.id.dir.value() );
            return true;
        case Camp_Reveal_Mission:
            camp.handle_reveal_mission( miss_id.id.dir.value() );
            return true;
        case Camp_Assign_Jobs:
            ccb::sim::prompts::run_basecamp_job_assignment_ui( camp );
            return true;
        case Camp_Assign_Workers:
            ccb::sim::prompts::run_basecamp_worker_assignment_ui( camp );
            return true;
        case Camp_Abandon:
            camp.abandon_camp();
            return true;
        case Camp_Upgrade:
            if( miss_id.ret ) {
                camp.upgrade_return( miss_id.id );
            } else {
                camp.start_upgrade( miss_id.id );
            }
            return true;
        case Camp_Emergency_Recall:
            camp.emergency_recall( miss_id.id );
            return true;
        case Camp_Crafting:
            if( miss_id.ret ) {
                const std::string bldg = recipe_group::get_building_of_recipe( miss_id.id.parameters );
                std::string msg = _( "returns to you with something…" );
                if( bldg == cook_recipe_group_string ) {
                    msg = _( "returns from your kitchen with something…" );
                } else if( bldg == farm_recipe_group_string ) {
                    msg = _( "returns from your farm with something…" );
                } else if( bldg == smith_recipe_group_string ) {
                    msg = _( "returns from your blacksmith shop with something…" );
                }
                camp.crafting_mission_return( miss_id.id, msg, skill_construction.str(), 2 );
            } else {
                camp.start_crafting( miss_id.id );
            }
            return true;
        case Camp_Gather_Materials:
            if( miss_id.ret ) {
                camp.gathering_return( miss_id.id, 3_hours );
            } else {
                camp.start_mission( miss_id.id, 3_hours, true,
                                    _( "departs to search for materials…" ), false, {}, skill_survival, 0, LIGHT_EXERCISE );
            }
            return true;
        case Camp_Collect_Firewood:
            if( miss_id.ret ) {
                camp.gathering_return( miss_id.id, 3_hours );
            } else {
                camp.start_mission( miss_id.id, 3_hours, true,
                                    _( "departs to search for firewood…" ), false, {}, skill_survival, 0, LIGHT_EXERCISE );
            }
            return true;
        case Camp_Menial:
            if( miss_id.ret ) {
                camp.menial_return( miss_id.id );
            } else {
                camp.start_menial_labor();
            }
            return true;
        case Camp_Survey_Field:
            if( miss_id.ret ) {
                camp.survey_field_return( miss_id.id );
            } else {
                camp.start_mission( miss_id.id, 0_hours, true,
                                    _( "departs to look for suitable fields…" ), false, {}, skill_gun, 0, MODERATE_EXERCISE );
            }
            return true;
        case Camp_Survey_Expansion:
            if( miss_id.ret ) {
                camp.survey_return( miss_id.id );
            } else {
                camp.start_mission( miss_id.id, 3_hours, true,
                                    _( "departs to survey land…" ), false, {}, skill_gun, 0, MODERATE_EXERCISE );
            }
            return true;
        default:
            return false;
    }
}

void handle_camp_field_mission( basecamp &camp, const ui_mission_id &miss_id,
                                const point_rel_omt &miss_dir )
{
    switch( miss_id.id.id ) {
        case Camp_Cut_Logs:
            if( miss_id.ret ) {
                camp.mission_return( miss_id.id, 6_hours, true,
                                     _( "returns from working in the woods…" ), skill_construction.str(), 2 );
            } else {
                camp.start_cut_logs( miss_id.id, ACTIVE_EXERCISE );
            }
            break;
        case Camp_Clearcut:
            if( miss_id.ret ) {
                camp.mission_return( miss_id.id, 6_hours, true,
                                     _( "returns from working in the woods…" ), skill_construction.str(), 1 );
            } else {
                camp.start_clearcut( miss_id.id, ACTIVE_EXERCISE );
            }
            break;
        case Camp_Setup_Hide_Site:
            if( miss_id.ret ) {
                camp.mission_return( miss_id.id, 3_hours, true,
                                     _( "returns from working on the hide site…" ), skill_survival.str(), 3 );
            } else {
                camp.start_setup_hide_site( miss_id.id, LIGHT_EXERCISE );
            }
            break;
        case Camp_Relay_Hide_Site:
            if( miss_id.ret ) {
                const std::string msg = _( "returns from shuttling gear between the hide site…" );
                camp.mission_return( miss_id.id, 3_hours, true, msg, skill_survival.str(), 3 );
            } else {
                camp.start_relay_hide_site( miss_id.id, LIGHT_EXERCISE );
            }
            break;
        case Camp_Foraging:
            if( miss_id.ret ) {
                camp.gathering_return( miss_id.id, 4_hours );
            } else {
                camp.start_mission( miss_id.id, 4_hours, true,
                                    _( "departs to search for edible plants…" ), false, {}, skill_survival, 0, LIGHT_EXERCISE );
            }
            break;
        case Camp_Trapping:
            if( miss_id.ret ) {
                camp.gathering_return( miss_id.id, 6_hours );
            } else {
                camp.start_mission( miss_id.id, 6_hours, true,
                                    _( "departs to set traps for small animals…" ), false, {}, skill_traps, 0, LIGHT_EXERCISE );
            }
            break;
        case Camp_Hunting:
            if( miss_id.ret ) {
                camp.gathering_return( miss_id.id, 6_hours );
            } else {
                camp.start_mission( miss_id.id, 6_hours, true,
                                    _( "departs to hunt for meat…" ), false, {}, skill_gun, 0, MODERATE_EXERCISE );
            }
            break;
        case Camp_OM_Fortifications:
            if( miss_id.ret ) {
                camp.fortifications_return( miss_id.id );
            } else {
                camp.start_fortifications( miss_id.id, ACTIVE_EXERCISE );
            }
            break;
        case Camp_Recruiting:
            if( miss_id.ret ) {
                camp.recruit_return( miss_id.id, camp.recruit_evaluation() );
            } else {
                camp.start_mission( miss_id.id, 4_days, true,
                                    _( "departs to search for recruits…" ), false, {}, skill_gun, 0, MODERATE_EXERCISE );
            }
            break;
        case Camp_Scouting:
            if( miss_id.ret ) {
                camp.combat_mission_return( miss_id.id );
            } else {
                camp.start_combat_mission( miss_id.id, MODERATE_EXERCISE );
            }
            break;
        case Camp_Combat_Patrol:
            if( miss_id.ret ) {
                camp.combat_mission_return( miss_id.id );
            } else {
                camp.start_combat_mission( miss_id.id, BRISK_EXERCISE );
            }
            break;
        case Camp_Plow:
        case Camp_Plant:
        case Camp_Harvest:
            if( miss_id.ret ) {
                camp.farm_return( miss_id.id, miss_dir );
            } else {
                camp.start_farm_op( miss_dir, miss_id.id, MODERATE_EXERCISE );
            }
            break;
        default:
            break;
    }
}

} // namespace

bool basecamp::handle_mission( const ui_mission_id &miss_id )
{
    if( miss_id.id.id == No_Mission ) {
        return true;
    }

    const point_rel_omt &miss_dir = miss_id.id.dir.value();
    //  All missions should supply dir. Bug if they don't, so blow up during testing.

    if( !handle_camp_management_mission( *this, miss_id ) ) {
        handle_camp_field_mission( *this, miss_id, miss_dir );
    }

    return true;
}

// camp faction companion mission start functions

std::string talk_function::name_mission_tabs(
    const ccb::sim::WorldRuntime *const world,
    const tripoint_abs_omt &omt_pos, const std::string &role_id,
    const std::string &cur_title, base_camps::tab_mode cur_tab )
{
    if( role_id != base_camps::id || world == nullptr || world->overmaps() == nullptr ) {
        return cur_title;
    }
    std::optional<basecamp *> temp_camp = world->overmaps()->find_camp( omt_pos.xy() );
    if( !temp_camp ) {
        return cur_title;
    }
    basecamp *bcp = *temp_camp;
    for( const auto &direction : base_camps::all_directions ) {
        if( cur_tab == direction.second.tab_order ) {
            return bcp->expansion_tab( direction.first );
        }
    }
    return bcp->expansion_tab( base_camps::base_dir );
}

std::string basecamp::name_display_of( const mission_id &miss_id )
{
    const std::string dir_abbr = base_camps::all_directions.at(
                                     miss_id.dir.value() ).bracket_abbr.translated();
    std::vector<basecamp_upgrade> upgrades;
    std::vector<std::string> pos_names;

    switch( miss_id.id ) {
        case No_Mission:
        case Scavenging_Patrol_Job:
        case Scavenging_Raid_Job:
        case Menial_Job:
        case Carpentry_Job:
        case Forage_Job:
        case Caravan_Commune_Center_Job:

        //  Faction camp tasks
        case Camp_Distribute_Food:
        case Camp_Determine_Leadership:
        case Camp_Have_Meal:
        case Camp_Hide_Mission:
        case Camp_Reveal_Mission:
        case Camp_Assign_Jobs:
        case Camp_Assign_Workers:
        case Camp_Abandon:
        case Camp_Emergency_Recall:
        case Camp_Gather_Materials:
        case Camp_Collect_Firewood:
        case Camp_Menial:
        case Camp_Survey_Field:
        case Camp_Survey_Expansion:
        case Camp_Cut_Logs:
        case Camp_Clearcut:
        case Camp_Setup_Hide_Site:
        case Camp_Relay_Hide_Site:
        case Camp_Foraging:
        case Camp_Trapping:
        case Camp_Hunting:
        case Camp_OM_Fortifications:
        case Camp_Recruiting:
        case Camp_Scouting:
        case Camp_Combat_Patrol:
        case Camp_Plow:
        case Camp_Plant:
        case Camp_Harvest:
            return mission_ui_activity_of( miss_id );

        case Camp_Upgrade: {
            upgrades = available_upgrades( miss_id.dir.value() );

            auto upgrade_it = std::find_if(
                                  upgrades.begin(), upgrades.end(),
            [&]( const basecamp_upgrade & upgrade ) {
                return upgrade.bldg == miss_id.parameters;
            } );
            if( upgrade_it == upgrades.end() ) {
                return mission_ui_activity_of( miss_id ) + _( "<No longer valid construction>" );
            }
            return upgrade_mission_name( miss_id, upgrade_it->name );
        }
        case Camp_Crafting: {
            const std::string dir_id = base_camps::all_directions.at( miss_id.dir.value() ).id;
            const std::string dir_abbr = base_camps::all_directions.at(
                                             miss_id.dir.value() ).bracket_abbr.translated();

            const std::map<recipe_id, translation> &recipes = recipe_deck( miss_id.dir.value() );
            const auto it = recipes.find( recipe_id( miss_id.parameters ) );
            if( it != recipes.end() ) {
                return dir_abbr + it->second;
            } else {
                return dir_abbr + _( " <Unsupported recipe>" );
            }
        }
        default:
            return "";
    }
}

void basecamp::handle_reveal_mission( const point_rel_omt &dir )
{
    if( hidden_missions.empty() ) { //  Should never happen
        return;
    }
    const base_camps::direction_data &base_data = base_camps::all_directions.at( dir );
    std::vector<ui_mission_id> &hidden_list = hidden_missions[size_t( base_data.tab_order )];
    if( hidden_list.empty() ) {
        ccb::sim::messages::push( world(), m_info, "%s", _( "You're done for now…" ) );
        return;
    }
    std::vector<ccb::protocol::ChoiceOption> options;
    options.reserve( hidden_list.size() );
    for( size_t idx = 0; idx < hidden_list.size(); ++idx ) {
        options.push_back( { std::to_string( idx ), name_display_of( hidden_list[idx].id ), true } );
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world(),
                ccb::protocol::ChoiceSpec::select_many(
                    "basecamp::handle_reveal_mission",
                    _( "Select mission(s) to reveal, escape when done" ), std::move( options ) ) );
    if( ans == nullptr ) {
        return;
    }
    if( !ans->cancelled ) {
        std::vector<bool> to_remove( hidden_list.size(), false );
        for( const int idx : ans->selected_indices ) {
            if( idx >= 0 && static_cast<size_t>( idx ) < hidden_list.size() ) {
                to_remove[static_cast<size_t>( idx )] = true;
            }
        }
        std::vector<ui_mission_id> kept;
        kept.reserve( hidden_list.size() );
        for( size_t idx = 0; idx < hidden_list.size(); ++idx ) {
            if( !to_remove[idx] ) {
                kept.push_back( hidden_list[idx] );
            }
        }
        hidden_list = std::move( kept );
    }
    ccb::sim::messages::push( world(), m_info, "%s", _( "You're done for now…" ) );
}

void basecamp::handle_hide_mission( const point_rel_omt &dir )
{
    const base_camps::direction_data &base_data = base_camps::all_directions.at( dir );
    std::vector<ui_mission_id> &hidden_list = hidden_missions[size_t( base_data.tab_order )];
    std::vector<ui_mission_id> reference;
    std::vector<ccb::protocol::ChoiceOption> options;
    for( ui_mission_id &miss_id : temp_ui_mission_keys[size_t( base_data.tab_order )] ) {
        if( !miss_id.ret && miss_id.id.id != Camp_Reveal_Mission ) {
            options.push_back( {
                std::to_string( reference.size() ), name_display_of( miss_id.id ), true
            } );
            reference.push_back( miss_id );
        }
    }
    if( options.empty() ) {
        ccb::sim::messages::push( world(), m_info, "%s", _( "You're done for now…" ) );
        return;
    }
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                world(),
                ccb::protocol::ChoiceSpec::select_many(
                    "basecamp::handle_hide_mission",
                    _( "Select mission(s) to hide, escape when done" ), std::move( options ) ) );
    if( ans == nullptr ) {
        return;
    }
    if( !ans->cancelled ) {
        std::vector<bool> selected( reference.size(), false );
        for( const int idx : ans->selected_indices ) {
            if( idx >= 0 && static_cast<size_t>( idx ) < reference.size() ) {
                selected[static_cast<size_t>( idx )] = true;
            }
        }
        for( size_t idx = 0; idx < reference.size(); ++idx ) {
            if( selected[idx] ) {
                hidden_list.push_back( reference[idx] );
            }
        }
    }
    ccb::sim::messages::push( world(), m_info, "%s", _( "You're done for now…" ) );
}

