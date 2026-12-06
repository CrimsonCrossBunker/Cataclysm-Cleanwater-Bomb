#include "domains/camp/camp_internal.h"
#include "domains/missions/mission_internal.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include <cmath>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/npc/faction.h"
#include "domains/items/item_group.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mongroup.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_groups.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/npc/npctalk.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/world/world_runtime.h"

static const item_group_id
Item_spawn_data_foraging_faction_camp_autumn( "foraging_faction_camp_autumn" );
static const item_group_id
Item_spawn_data_foraging_faction_camp_spring( "foraging_faction_camp_spring" );
static const item_group_id
Item_spawn_data_foraging_faction_camp_summer( "foraging_faction_camp_summer" );
static const item_group_id
Item_spawn_data_foraging_faction_camp_winter( "foraging_faction_camp_winter" );
static const item_group_id Item_spawn_data_forest( "forest" );
static const item_group_id
Item_spawn_data_gathering_faction_camp_firewood( "gathering_faction_camp_firewood" );

static const mongroup_id GROUP_CAMP_HUNTING( "GROUP_CAMP_HUNTING" );
static const mongroup_id GROUP_CAMP_HUNTING_LARGE( "GROUP_CAMP_HUNTING_LARGE" );
static const mongroup_id GROUP_CAMP_TRAPPING( "GROUP_CAMP_TRAPPING" );

static const skill_id skill_bashing( "bashing" );
static const skill_id skill_combat( "combat" );
static const skill_id skill_cutting( "cutting" );
static const skill_id skill_dodge( "dodge" );
static const skill_id skill_gun( "gun" );
static const skill_id skill_melee( "melee" );
static const skill_id skill_menial( "menial" );
static const skill_id skill_recruiting( "recruiting" );
static const skill_id skill_speech( "speech" );
static const skill_id skill_stabbing( "stabbing" );
static const skill_id skill_survival( "survival" );
static const skill_id skill_traps( "traps" );
static const skill_id skill_unarmed( "unarmed" );

static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_N( "faction_expansion_salt_water_pipe_N" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_swamp_N( "faction_expansion_salt_water_pipe_swamp_N" );

using namespace ccb::internal::camp_split;

static bool survive_random_encounter( npc &comp, std::string &situation, int favor, int threat );

npc_ptr basecamp::companion_choose_return( const mission_id &miss_id,
        time_duration min_duration )
{
    return ccb::internal::mission_split::companion_choose_return(
               world(), omt_pos, base_camps::id, miss_id,
               calendar::now( world() ) - min_duration );
}

npc_ptr basecamp::companion_crafting_choose_return( const mission_id &miss_id )
{
    comp_list preliminary_npc_list = get_mission_workers( miss_id, true );
    comp_list npc_list;
    std::map<std::string, comp_list> lists = companion_per_recipe_building_type( preliminary_npc_list );
    const std::string bldg = recipe_group::get_building_of_recipe( miss_id.parameters );

    for( const npc_ptr &comp : lists[bldg] ) {
        if( comp->companion_mission_time_ret < calendar::now( world() ) ) {
            npc_list.emplace_back( comp );
        }
    }

    return talk_function::companion_choose_return( npc_list );
}

void basecamp::finish_return( npc &comp, const bool fixed_time, const std::string &return_msg,
                              const std::string &skill, int difficulty, const bool cancel )
{
    ccb::sim::prompts::notify_gameplay_popup(
        "basecamp::finish_return",
        string_format( "%s %s", comp.get_name(), return_msg ) );
    // this is the time the mission was expected to take, or did take for fixed time missions
    time_duration reserve_time = comp.companion_mission_time_ret - comp.companion_mission_time;
    time_duration mission_time = reserve_time;
    if( !fixed_time ) {
        mission_time = calendar::now( world() ) - comp.companion_mission_time;
    }
    if( !cancel ) {
        talk_function::companion_skill_trainer( comp, skill, mission_time, difficulty );
    }

    // Missions that are not fixed_time pay their food costs at the end, instead of up-front.
    int need_food = 0;
    if( !fixed_time ) {
        // Assume the travel time is constant and any unplanned time was non-travel
        need_food = time_to_food( mission_time, comp.companion_mission_exertion,
                                  comp.companion_mission_travel_time );
    }
    if( fac()->food_supply().kcal() < need_food ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "basecamp::finish_return",
            _( "Your companion seems disappointed that your pantry is empty…" ) );
    }
    // movng all the logic from talk_function::companion return here instead of polluting
    // mission_companion
    comp.reset_companion_mission();
    comp.companion_mission_time = calendar::before_time_starts;
    comp.companion_mission_time_ret = calendar::before_time_starts;
    if( !cancel ) {
        for( size_t i = 0; i < comp.companion_mission_inv.size(); i++ ) {
            for( const item &it : comp.companion_mission_inv.const_stack( i ) ) {
                if( !it.is_null() && ( !it.count_by_charges() || it.charges > 0 ) ) {
                    place_results( it );
                }
            }
        }
    }
    comp.companion_mission_inv.clear();
    comp.companion_mission_points.clear();
    // npc *may* be active, or not if outside the reality bubble
    if( world() != nullptr ) {
        ccb::domains::game::reload_npcs( *world() );
    }
    validate_assignees();

    // Missions that are not fixed_time can try to draw more food than is in the food supply.
    // Fixed-time missions paid up front and have no food to deduct here.
    if( need_food > 0 ) {
        feed_workers( comp, camp_food_supply( -need_food ) );
    }
    if( has_water() ) {
        comp.set_thirst( 0 );
    }
    comp.set_sleepiness( 0 );
    comp.set_sleep_deprivation( 0 );
}

npc_ptr basecamp::mission_return( const mission_id &miss_id, time_duration min_duration,
                                  bool fixed_time, const std::string &return_msg,
                                  const std::string &skill, int difficulty )
{
    npc_ptr comp = companion_choose_return( miss_id, min_duration );
    if( comp != nullptr ) {
        finish_return( *comp, fixed_time, return_msg, skill, difficulty );
    }
    return comp;
}

npc_ptr basecamp::crafting_mission_return( const mission_id &miss_id, const std::string &return_msg,
        const std::string &skill, int difficulty )
{
    npc_ptr comp = companion_crafting_choose_return( miss_id );
    if( comp != nullptr ) {
        finish_return( *comp, false, return_msg, skill, difficulty );
    }
    return comp;
}

npc_ptr basecamp::emergency_recall( const mission_id &miss_id )
{
    npc_ptr comp = ccb::internal::mission_split::companion_choose_return(
                   world(), omt_pos, base_camps::id, miss_id,
                   calendar::now( world() ) - 24_hours, false );
    if( comp != nullptr ) {

        //  Special handing for camp upgrades. If multiple companions are assigned, the remaining time
        //  is divided between the remaining workers. Note that this logic relies on there being only
        //  a single instance of each construction active, and thus all workers assigned to that
        //  blueprint are on the same mission. Won't work with e.g. crafting, as different instances of
        //  the same crafting mission may be in various stages of completion concurrently.
        if( comp->get_companion_mission().miss_id.id == Camp_Upgrade ) {
            comp_list npc_list = get_mission_workers( comp->get_companion_mission().miss_id );

            if( npc_list.size() > 1 ) {
                time_duration remaining_time = comp->companion_mission_time_ret - calendar::now( world() );
                if( remaining_time > time_duration::from_turns( 0 ) ) {
                    remaining_time = remaining_time * npc_list.size() / ( npc_list.size() - 1 );
                }

                for( npc_ptr &worker : npc_list ) {
                    if( worker != comp ) {
                        worker->companion_mission_time_ret = calendar::now( world() ) + remaining_time;
                    }
                }
            }
        }

        const std::string return_msg = _( "responds to the emergency recall…" );
        // FIXME this might charge food for someone who was already fed?
        finish_return( *comp, false, return_msg, skill_menial.str(), 0, true );
    }
    return comp;

}

bool basecamp::upgrade_return( const mission_id &miss_id )
{
    const point_rel_omt dir = miss_id.dir.value();  //  Will always have a value
    const std::string bldg = miss_id.parameters.empty() ? next_upgrade( dir, 1 ) : miss_id.parameters;
    if( bldg == "null" ) {
        return false;
    }

    auto e = expansions.find( dir );
    if( e == expansions.end() ) {
        return false;
    }
    const tripoint_abs_omt upos = e->second.pos;
    const recipe &making = *recipe_id( bldg );

    comp_list npc_list = get_mission_workers( miss_id );
    if( npc_list.empty() ) {
        return false;
    }

    std::string companion_list;
    for( const npc_ptr &comp : npc_list ) {
        if( comp != npc_list[0] ) {
            companion_list += ", ";
        }
        companion_list += comp->disp_name();
    }

    bool mirror_horizontal;
    bool mirror_vertical;
    int rotation;

    if( !extract_and_check_orientation_flags( making.ident(),
            dir,
            mirror_horizontal,
            mirror_vertical,
            rotation,
            "%s failed to build the %s upgrade",
            companion_list ) ) {
        return false;
    }

    if( making.get_blueprint() == update_mapgen_faction_expansion_salt_water_pipe_swamp_N ) {
        return salt_water_pipe_swamp_return( miss_id, npc_list );
    } else if( making.get_blueprint() == update_mapgen_faction_expansion_salt_water_pipe_N ) {
        return salt_water_pipe_return( miss_id, npc_list );
    }

    const ret_val<void> has_vehicle_collision = run_mapgen_update_func(
        world(), making.get_blueprint(), upos, miss_id.mapgen_args, nullptr, true,
        mirror_horizontal, mirror_vertical, rotation );
    if( !has_vehicle_collision.success() ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "basecamp::upgrade_return",
            string_format(
                _( "%1$s failed to build the %2$s upgrade, %3$s vehicle/appliance seems to be in the way." ),
                companion_list,
                making.get_blueprint().str(),
                has_vehicle_collision.str() ) );
        return false;
    }

    apply_construction_marker( world(), making.get_blueprint(), upos,
                               miss_id.mapgen_args, mirror_horizontal,
                               mirror_vertical, rotation, false );

    update_provides( bldg, e->second );
    update_resources( bldg );
    if( oter_str_id( bldg ).is_valid() ) {
        cata_assert( world() != nullptr && world()->overmaps() != nullptr );
        world()->overmaps()->ter_set( upos, oter_id( bldg ) );
    }
    const std::string msg = _( "returns from upgrading the camp having earned a bit of "
                               "experience…" );

    for( const npc_ptr &comp : npc_list ) {
        finish_return( *comp, false, msg, "construction", making.difficulty );
    }

    return true;
}

bool basecamp::menial_return( const mission_id &miss_id )
{
    const std::string msg = _( "returns from doing the dirty work to keep the camp running…" );
    npc_ptr comp = mission_return( miss_id,
                                   3_hours, true, msg, skill_menial.str(), 2 );
    if( comp == nullptr ) {
        return false;
    }
    comp->revert_after_activity();
    return true;
}

bool basecamp::gathering_return( const mission_id &miss_id, time_duration min_time )
{
    npc_ptr comp = companion_choose_return( miss_id, min_time );
    if( comp == nullptr ) {
        return false;
    }

    std::string task_description = _( "gathering materials" );
    int danger = 20;
    int favor = 2;
    int threat = 10;
    std::string skill_group = "gathering";
    float skill = 2 * comp->get_skill_level( skill_survival ) + comp->get_per();
    int checks_per_cycle = 6;
    if( miss_id.id == Camp_Foraging ) {
        task_description = _( "foraging for edible plants" );
        danger = 15;
        checks_per_cycle = 12;
    } else if( miss_id.id == Camp_Trapping ) {
        task_description = _( "trapping small animals" );
        favor = 1;
        danger = 15;
        skill_group = "trapping";
        skill = 2 * comp->get_skill_level( skill_traps ) + comp->get_per();
        checks_per_cycle = 4;
    } else if( miss_id.id == Camp_Hunting ) {
        task_description = _( "hunting for meat" );
        danger = 10;
        favor = 0;
        skill_group = "hunting";
        skill = 1.5 * comp->get_skill_level( skill_gun ) + comp->get_per() / 2.0;
        threat = 12;
        checks_per_cycle = 2;
    }

    time_duration mission_time = calendar::now( world() ) - comp->companion_mission_time;
    if( ccb::sim::random::chance( ( comp != nullptr ? comp->world() : nullptr ),  danger ) &&
        !survive_random_encounter( *comp, task_description, favor, threat ) ) {
        return false;
    }
    const std::string msg = string_format( _( "returns from %s carrying supplies and has a bit "
                                              "more experience…" ), task_description );
    finish_return( *comp, false, msg, skill_group, 1 );

    item_group_id itemlist( "forest" );
    if( miss_id.id == Camp_Collect_Firewood ) {
        itemlist = Item_spawn_data_gathering_faction_camp_firewood;
    } else if( miss_id.id == Camp_Gather_Materials ) {
        itemlist = Item_spawn_data_forest;
    } else if( miss_id.id == Camp_Foraging ) {
        switch( season_of_year( world(), calendar::now( world() ) ) ) {
            case SPRING:
                itemlist = Item_spawn_data_foraging_faction_camp_spring;
                break;
            case SUMMER:
                itemlist = Item_spawn_data_foraging_faction_camp_summer;
                break;
            case AUTUMN:
                itemlist = Item_spawn_data_foraging_faction_camp_autumn;
                break;
            case WINTER:
                itemlist = Item_spawn_data_foraging_faction_camp_winter;
                break;
            default:
                debugmsg( "Invalid season" );
        }
    }
    if( miss_id.id == Camp_Trapping ||
        miss_id.id == Camp_Hunting ) {
        hunting_results( round( skill ), miss_id, checks_per_cycle * mission_time / min_time, 30 );
    } else {
        search_results( round( skill ), itemlist, checks_per_cycle * mission_time / min_time, 15 );
    }

    return true;
}


void basecamp::search_results( int skill, const item_group_id &group_id, int attempts,
                               int difficulty )
{
    for( int i = 0; i < attempts; i++ ) {
        if( skill > ccb::sim::random::range( world(),  0, difficulty ) ) {
            item result = item_group::item_from( group_id, calendar::now( world() ) );
            if( !result.is_null() ) {
                place_results( result );
            }
        }
    }
}

void basecamp::hunting_results( int skill, const mission_id &miss_id, int attempts, int difficulty )
{
    // corpses do not exist as discrete items, so we use monster groups instead
    int base_group_chance = GROUP_CAMP_HUNTING->freq_total;
    int mission_specific_chance = 0;
    mongroup_id mission_specific_group;
    if( miss_id.id == Camp_Trapping ) {
        mission_specific_group = GROUP_CAMP_TRAPPING;
        mission_specific_chance += GROUP_CAMP_TRAPPING->freq_total;
    } else if( miss_id.id == Camp_Hunting ) {
        mission_specific_group = GROUP_CAMP_HUNTING_LARGE;
        mission_specific_chance += GROUP_CAMP_HUNTING_LARGE->freq_total;
    }
    const int total_chance = base_group_chance + mission_specific_chance;
    int successful_hunts = 0;
    for( int i = 0; i < attempts; i++ ) {
        if( skill > ccb::sim::random::range( world(),  0, difficulty ) ) {
            successful_hunts++;
        }
    }

    if( successful_hunts <= 0 ) {
        return;
    }

    int results_from_base_group = 0;
    int results_from_mission_group = 0;
    for( ; successful_hunts > 0; successful_hunts-- ) {
        if( ccb::sim::random::ratio( world(),  base_group_chance, total_chance ) ) {
            results_from_base_group++;
        } else {
            results_from_mission_group++;
        }
    }

    while( results_from_base_group > 0 ) {
        make_corpse_from_group( MonsterGroupManager::GetResultFromGroup( GROUP_CAMP_HUNTING,
                                &results_from_base_group, nullptr, false, nullptr, false, world() ) );
    }

    while( results_from_mission_group > 0 ) {
        make_corpse_from_group( MonsterGroupManager::GetResultFromGroup( mission_specific_group,
                                &results_from_mission_group, nullptr, false, nullptr, false, world() ) );
    }
}

void basecamp::make_corpse_from_group( const std::vector<MonsterGroupResult> &group )
{
    for( const MonsterGroupResult &monster : group ) {
        const mtype_id target = monster.id;

        // This prevents followers from bringing back human corpses if a null is rolled on the hunting mongroups
        if( target == mtype_id::NULL_ID() ) {
            continue;
        }
        item result = item::make_corpse( target, calendar::now( world() ), "" );
        if( !result.is_null() ) {
            int num_to_spawn = monster.pack_size;
            do {
                place_results( result );
                num_to_spawn--;
            } while( num_to_spawn > 0 );
        }
    }
}


// combat and danger
// this entire system is stupid
bool survive_random_encounter( npc &comp, std::string &situation, int favor, int threat )
{
    ccb::sim::prompts::notify_gameplay_popup(
        "survive_random_encounter",
        string_format( _( "While %s, a silent specter approaches %s…" ), situation, comp.get_name() ) );
    float skill_1 = comp.get_skill_level( skill_survival );
    float skill_2 = comp.get_skill_level( skill_speech );
    if( skill_1 + favor > ccb::sim::random::range( comp.world(),  0, 10 ) ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "survive_random_encounter",
            string_format( _( "%s notices the antlered horror and slips away before it gets too close." ),
                           comp.get_name() ) );
        talk_function::companion_skill_trainer( comp, "gathering", 10_minutes, 10 - favor );
    } else if( skill_2 + favor > ccb::sim::random::range( comp.world(),  0, 10 ) ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "survive_random_encounter",
            string_format( _( "Another survivor approaches %s asking for directions." ), comp.get_name() ) );
        ccb::sim::prompts::notify_gameplay_popup(
            "survive_random_encounter",
            string_format( _( "Fearful that he may be an agent of some hostile faction, "
                              "%s doesn't mention the camp." ), comp.get_name() ) );
        ccb::sim::prompts::notify_gameplay_popup(
            "survive_random_encounter",
            _( "The two part on friendly terms and the survivor isn't seen again." ) );
        talk_function::companion_skill_trainer( comp, skill_recruiting, 10_minutes, 10 - favor );
    } else {
        ccb::sim::prompts::notify_gameplay_popup(
            "survive_random_encounter",
            string_format( _( "%s didn't detect the ambush until it was too late!" ), comp.get_name() ) );
        float skill = comp.get_skill_level( skill_melee ) +
                      0.5 * comp.get_skill_level( skill_survival ) +
                      comp.get_skill_level( skill_bashing ) +
                      comp.get_skill_level( skill_cutting ) +
                      comp.get_skill_level( skill_stabbing ) +
                      comp.get_skill_level( skill_unarmed ) + comp.get_skill_level( skill_dodge );
        int monsters = ccb::sim::random::range( comp.world(),  0, threat );
        if( skill * ccb::sim::random::range( comp.world(),  8,
                                             12 ) > ( monsters * ccb::sim::random::range( comp.world(),  8, 12 ) ) ) {
            if( ccb::sim::random::chance( comp.world(),  2 ) ) {
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    string_format( _( "The bull moose charged %s from the tree line…" ), comp.get_name() ) );
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    string_format( _( "Despite being caught off guard %s was able to run away until the "
                                      "moose gave up pursuit." ), comp.get_name() ) );
            } else {
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    string_format( _( "The jabberwock grabbed %s by the arm from behind and "
                                      "began to scream." ), comp.get_name() ) );
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    string_format( _( "Terrified, %s spun around and delivered a massive kick "
                                      "to the creature's torso…" ), comp.get_name() ) );
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    string_format( _( "Collapsing into a pile of gore, %s walked away unscathed…" ),
                                   comp.get_name() ) );
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    _( "(Sounds like bullshit, you wonder what really happened.)" ) );
            }
            talk_function::companion_skill_trainer( comp, skill_combat, 10_minutes, 10 - favor );
        } else {
            if( ccb::sim::random::chance( comp.world(),  2 ) ) {
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    string_format( _( "%s turned to find the hideous black eyes of a giant wasp "
                                      "staring back from only a few feet away…" ), comp.get_name() ) );
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    _( "The screams were terrifying, there was nothing anyone could do." ) );
            } else {
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    string_format( _( "Pieces of %s were found strewn across a few bushes." ), comp.get_name() ) );
                ccb::sim::prompts::notify_gameplay_popup(
                    "survive_random_encounter",
                    _( "(You wonder if your companions are fit to work on their own…)" ) );
            }
            ccb::sim::WorldRuntime *const rt = comp.world();
            if( rt != nullptr && rt->overmaps() != nullptr ) {
                rt->overmaps()->remove_npc( comp.getID() );
            }
            return false;
        }
    }
    return true;
}
