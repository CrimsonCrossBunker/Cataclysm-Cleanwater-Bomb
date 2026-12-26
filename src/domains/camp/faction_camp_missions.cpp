#include "domains/camp/camp_internal.h"
#include "domains/missions/mission_internal.h"

#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/actor_defs_common.h"
#include "activities/actor_defs_sort_mount.h"
#include "domains/crafting/build_reqs.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character_id.h"
#include "domains/character/player_session_state.h"
#include "domains/systems/enums.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_components.h"
#include "domains/items/itype.h"
#include "domains/map/map_scale_constants.h"
#include "domains/systems/mapgendata.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission_companion.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/map/map_world_ops.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/map/map.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    #include "sim/scripting/domain_script_port.h"
#endif

static const efftype_id effect_HACK_camp_vision_for_npc( "HACK_camp_vision_for_npc" );
static const skill_id skill_menial( "menial" );
static const skill_id skill_speech( "speech" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_N( "faction_expansion_salt_water_pipe_N" );
static const update_mapgen_id
update_mapgen_faction_expansion_salt_water_pipe_swamp_N( "faction_expansion_salt_water_pipe_swamp_N" );

static const std::string var_time_between_succession = "time_between_succession";
static const std::string var_timer_time_of_last_succession = "timer_time_of_last_succession";

using namespace ccb::internal::camp_split;

namespace
{

int query_leader_choice_method( ccb::sim::WorldRuntime *const rt )
{
    std::vector<ccb::protocol::ChoiceOption> method_opts;
    method_opts.reserve( 3 );
    method_opts.push_back( { "autocratic", _( "autocratic" ), true } );
    method_opts.push_back( { "sortition", _( "sortition" ), true } );
    method_opts.push_back( { "democratic", _( "democratic" ), true } );
    const ccb::protocol::ChoiceAnswer *const method_ans = ccb::sim::ChoiceSession::query_active(
                rt,
                ccb::protocol::ChoiceSpec::select_one(
                    "basecamp::choose_new_leader::method",
                    _( "Choose how the new leader will be determined." ),
                    std::move( method_opts ) ) );
    if( method_ans == nullptr ) {
        return -2;
    }
    int choice = -1;
    if( !method_ans->cancelled ) {
        if( method_ans->selected_index && *method_ans->selected_index >= 0 &&
            *method_ans->selected_index < 3 ) {
            choice = *method_ans->selected_index;
        } else if( method_ans->selected_id == "autocratic" ) {
            choice = 0;
        } else if( method_ans->selected_id == "sortition" ) {
            choice = 1;
        } else if( method_ans->selected_id == "democratic" ) {
            choice = 2;
        }
    }
    return choice;
}

bool confirm_leader_method( ccb::sim::WorldRuntime *const rt, const int choice )
{
    const char *id = choice == 0 ? "basecamp::choose_new_leader::autocratic" :
                     ( choice == 1 ? "basecamp::choose_new_leader::sortition" :
                       "basecamp::choose_new_leader::democratic" );
    const std::string prompt = choice == 0 ?
                               _( "As an experienced leader, only you know what will be required of future leaders.  You will choose.\n\nIs this acceptable?" )
                               :
                               ( choice == 1 ?
                                 _( "You will allow fate to choose the next leader.  Whether it's by dice, drawing straws, or picking names out of a hat, it will be purely random.\n\nIs this acceptable?" )
                                 :
                                 _( "A leader can only lead those willing to follow.  Everyone must get a say in choosing the new leader.\n\nIs this acceptable?" ) );
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                rt, ccb::protocol::ChoiceSpec::confirm( id, prompt ) );
    return ans != nullptr && !ans->cancelled && ans->confirmed;
}

void add_unique_pseudo_item( std::vector<itype_id> &pseudo_items, const itype_id &item_id )
{
    if( std::find( pseudo_items.begin(), pseudo_items.end(), item_id ) == pseudo_items.end() ) {
        pseudo_items.push_back( item_id );
    }
}

void scan_expansion_pseudo_items( ccb::sim::WorldRuntime *const rt, map &here,
                                  const tripoint_abs_omt &tile,
                                  std::vector<itype_id> &pseudo_items )
{
    pseudo_items.clear();
    tinymap expansion_map( rt );
    expansion_map.load( tile, false );

    const tripoint_omt_ms mapmin{ 0, 0, tile.z() };
    const tripoint_omt_ms mapmax{ 2 * SEEX - 1, 2 * SEEY - 1, tile.z() };
    for( const tripoint_omt_ms &pos : expansion_map.points_in_rectangle( mapmin, mapmax ) ) {
        const furn_id &f = expansion_map.furn( pos );
        if( f != furn_str_id::NULL_ID() &&
            f.obj().crafting_pseudo_item.is_valid() &&
            f.obj().crafting_pseudo_item.obj().has_flag( flag_ALLOWS_REMOTE_USE ) ) {
            add_unique_pseudo_item( pseudo_items, f.obj().crafting_pseudo_item );
        }
        const optional_vpart_position &vp = expansion_map.veh_at( pos );
        if( !vp.has_value() || !vp->vehicle().is_appliance() ) {
            continue;
        }
        for( const auto &[tool, discard_] : vp->get_tools( here ) ) {
            if( tool.has_flag( flag_PSEUDO ) && tool.has_flag( flag_ALLOWS_REMOTE_USE ) ) {
                add_unique_pseudo_item( pseudo_items, tool.typeId() );
            }
        }
    }
}

void build_camp_crafting_dummy( const basecamp &camp, ccb::sim::WorldRuntime *const rt,
                                const comp_list &assigned_npcs, npc &dummy )
{
    dummy.bind_world( rt );
    for( const recipe_id &some_known_recipe : camp.recipe_deck_all() ) {
        dummy.learn_recipe( &*some_known_recipe, true );
    }
    for( const npc_ptr &guy : assigned_npcs ) {
        if( !guy.get() ) {
            continue;
        }
        for( auto &skill_level_pair : ccb::domains::character::get_all_skills( *( guy ) ) ) {
            if( skill_level_pair.second.level() > dummy.get_skill_level( skill_level_pair.first ) ) {
                dummy.set_skill_level( skill_level_pair.first, skill_level_pair.second.level() );
            }
        }
        for( auto &some_proficiency : ccb::domains::character::known_proficiencies( *( guy ) ) ) {
            dummy.add_proficiency( some_proficiency, true, true );
        }
    }
    // Force dummy to always be able to see for crafting. We don't care if it's dark out.
    dummy.add_effect( effect_HACK_camp_vision_for_npc, 1_turns, true );
}

} // namespace

void basecamp::choose_new_leader()
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_avatar() != nullptr &&
                 rt->primary_character() != nullptr &&
                 rt->global_vars() != nullptr && rt->overmaps() != nullptr );
    Character &u = rt->u();
    Character &player_character = rt->player();
    time_point last_succession_time = time_point::from_turn(
                                          u.get_value( var_timer_time_of_last_succession ).dbl() );
    time_duration succession_cooldown = time_duration::from_turns(
                                            rt->global_vars()->get_global_value(
                                                    var_time_between_succession ).dbl() );
    time_point next_succession_chance = last_succession_time + succession_cooldown;
    int current_time_int = to_seconds<int>( calendar::now( world() ) - calendar::turn_zero );
    if( next_succession_chance >= calendar::now( world() ) ) {
        ccb::sim::messages::push( rt, m_info, "%s",
                                  string_format(
                                      _( "It's too early for that.  A new leader can be chosen in %s." ),
                                      to_string( rt, next_succession_chance - calendar::now( world() ) ) ) );
        return;
    }
    const int choice = query_leader_choice_method( rt );
    if( choice == -2 ) {
        return;
    }
    if( choice < 0 || choice >= 3 ) {
        ccb::sim::messages::push( rt, m_info, "%s", _( "You choose to wait…" ) );
        return;
    }
    if( !confirm_leader_method( rt, choice ) ) {
        return;
    }

    // Autocratic
    if( choice == 0 ) {
        ccb::domains::character::control_npc_menu( u, false );
        // Possible to exit menu and not choose a *new* leader. However this doesn't reset global timer. 100% on purpose, since you are "choosing" yourself.
        player_character.set_value( var_timer_time_of_last_succession, current_time_int );
        return;
    }

    // Vector of pairs containing a pointer to an NPC and their modified social score
    std::vector<std::pair<shared_ptr_fast<npc>, int>> followers;
    // You is still a nullptr! We never want to actually call the first value, this will crash.
    shared_ptr_fast<npc> you;
    followers.emplace_back( you, ccb::sim::random::range( rt, 0, 5 ) +
                            ccb::sim::random::range( rt, 0,
                                    u.get_skill_level( skill_speech ) * 2 ) );
    int charnum = 0;
    overmapbuffer &omb = *rt->overmaps();
    for( const character_id &elem : ccb::domains::game::get_follower_list( *rt ) ) {
        shared_ptr_fast<npc> follower = omb.find_npc( elem );
        if( follower ) {
            // Yes this is a very barren representation of who gets elected in a democracy. Too bad!
            int popularity = ccb::sim::random::range( rt, 0, 5 ) +
                             ccb::sim::random::range( rt, 0,
                                     follower->get_skill_level( skill_speech ) * 2 );
            followers.emplace_back( follower, popularity );
            charnum++;
        }
    }
    // Sortition
    if( choice == 1 ) {
        int selected = ccb::sim::random::range( rt, 0, charnum );
        // Vector starts at 0, we inserted 'you' first, 0 will always be 'you' pre-sort (that's why we don't sort unless democracy is called)
        if( selected == 0 ) {
            ccb::sim::messages::push( rt, m_info, "%s",
                                      _( "Fate calls for you to remain in your role as leader… for now." ) );
            player_character.set_value( var_timer_time_of_last_succession, current_time_int );
            return;
        }
        npc_ptr chosen = followers.at( selected ).first;
        ccb::sim::messages::push( rt, m_info, "%s",
                                  string_format( _( "Fate chooses %s to lead your faction." ),
                                          chosen->get_name() ) );
        ccb::domains::character::control_npc( u, *chosen, false );
        return;
    }

    // Democratic
    if( choice == 2 ) {
        std::sort( followers.begin(), followers.end(), []( const auto & x, const auto & y ) {
            return x.second > y.second;
        } );
        npc_ptr elected = followers.at( 0 ).first;
        // you == nullptr
        if( elected == nullptr ) {
            ccb::sim::messages::push( rt, m_info, "%s", _( "You win the election!" ) );
            player_character.set_value( var_timer_time_of_last_succession, current_time_int );
            return;
        }
        ccb::sim::messages::push( rt, m_info, "%s",
                                  string_format(
                                      _( "%1$s wins the election with a popularity of %2$s!  The runner-up had a popularity of %3$s." ),
                                      elected->get_name(), followers.at( 0 ).second,
                                      followers.at( 1 ).second ) );
        ccb::domains::character::control_npc( u, *elected, false );
    }
}


npc_ptr basecamp::start_mission( const mission_id &miss_id, time_duration total_time,
                                 bool must_feed, const std::string &desc, bool /*group*/,
                                 const std::vector<item *> &equipment,
                                 const skill_id &skill_tested, int skill_level,
                                 float exertion_level, const time_duration &travel_time )
{
    std::map<skill_id, int> required_skills;
    required_skills[ skill_tested ] = skill_level;
    return start_mission( miss_id, total_time, must_feed, desc, false, equipment,
                          required_skills, exertion_level, travel_time );
}

npc_ptr basecamp::start_mission( const mission_id &miss_id, time_duration total_time,
                                 bool must_feed, const std::string &desc, bool /*group*/,
                                 const std::vector<item *> &equipment, const std::map<skill_id, int> &required_skills,
                                 float exertion_level, const time_duration &travel_time, const npc_ptr &preselected_choice )
{
    if( must_feed &&
        fac()->food_supply().kcal() < time_to_food( total_time, exertion_level, travel_time ) ) {
        ccb::sim::messages::push( world(), m_info, "%s",
                                  _( "You don't have enough food stored to feed your companion." ) );
        return nullptr;
    }
    npc_ptr comp = ccb::internal::mission_split::individual_mission(
                       world(), omt_pos, base_camps::id, desc, miss_id,
                       false, equipment, required_skills, false, preselected_choice );
    if( comp != nullptr ) {
        comp->companion_mission_time_ret = calendar::now( world() ) + total_time;
        comp->companion_mission_exertion = exertion_level;
        if( must_feed ) {
            // TODO update spent food after assigning a specific worker to the mission and recalculating travel time
            feed_workers( *comp, time_to_food( total_time, exertion_level,
                                               travel_time ) );
        }
        if( !equipment.empty() ) {
            map &target_map = get_camp_map();
            std::vector<tripoint_bub_ms> src_set_pt;
            src_set_pt.resize( src_set.size() );
            for( const tripoint_abs_ms &p : src_set ) {
                src_set_pt.emplace_back( target_map.get_bub( p ) );
            }
            for( item *i : equipment ) {
                int count = i->count();
                if( i->count_by_charges() ) {
                    target_map.use_charges( src_set_pt, i->typeId(), count );
                } else {
                    target_map.use_amount( src_set_pt, i->typeId(), count );
                }
            }
            target_map.save();
        }
    }
    return comp;
}

comp_list basecamp::start_multi_mission( const mission_id &miss_id,
        bool must_feed, const std::string &desc,
        // const std::vector<item*>& equipment, //  No support for extracting equipment from recipes currently..
        const skill_id &skill_tested, int skill_level )
{
    std::map<skill_id, int> required_skills;
    required_skills[skill_tested] = skill_level;
    return start_multi_mission( miss_id, must_feed, desc, required_skills );
}

comp_list basecamp::start_multi_mission( const mission_id &miss_id,
        bool must_feed, const std::string &desc,
        // const std::vector<item*>& equipment, //  No support for extracting equipment from recipes currently..
        const std::map<skill_id, int> &required_skills )
{
    const recipe &making = *recipe_id( miss_id.parameters );
    auto req_it = making.blueprint_build_reqs().reqs_by_parameters.find( miss_id.mapgen_args );
    cata_assert( req_it != making.blueprint_build_reqs().reqs_by_parameters.end() );
    const build_reqs &bld_reqs = req_it->second;
    time_duration base_time = time_duration::from_moves( bld_reqs.time );

    comp_list picked;
    std::unordered_set<int> excluded_ids;
    time_duration work_days;

    while( true ) { //  We'll break out of the loop when all the workers have been assigned
        work_days = base_camps::to_workdays( base_time / ( picked.size() + 1 ) );

        if( must_feed &&
            fac()->food_supply().kcal() < time_to_food( work_days * ( picked.size() + 1 ),
                    making.exertion_level() ) ) {
            if( picked.empty() ) {
                ccb::sim::messages::push(
                    world(), m_info, "%s",
                    _( "You don't have enough food stored to feed your companion for this task." ) );
                return {};
            } else {
                ccb::sim::messages::push(
                    world(), m_info, "%s",
                    _( "You don't have enough food stored to feed a larger work crew." ) );
                break;
            }
        }

        npc_ptr comp = ccb::internal::mission_split::companion_choose_choice(
                           world(), required_skills, !picked.empty(),
                           "basecamp::start_multi_mission::worker_" +
                           std::to_string( picked.size() ), excluded_ids );
        if( comp == nullptr ) {
            const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( world() );
            if( cs != nullptr && cs->has_pending_choice() ) {
                return {};
            }
            break;
        }
        excluded_ids.insert( comp->getID().get_value() );
        picked.push_back( comp );
    }

    comp_list result;
    for( const npc_ptr &chosen : picked ) {
        npc_ptr comp = ccb::internal::mission_split::individual_mission(
                           world(), omt_pos, base_camps::id, desc, miss_id,
                           false, {}, required_skills, false, chosen );
        if( comp != nullptr ) {
            result.push_back( comp );
        }
    }

    if( result.empty() ) {
        return result;
    } else {
        work_days = base_camps::to_workdays( base_time / result.size() );

        for( npc_ptr &comp : result ) {
            comp->companion_mission_time_ret = calendar::now( world() ) + work_days;
            comp->companion_mission_exertion = making.exertion_level();
        }
        if( must_feed ) {
            std::vector<std::reference_wrapper <Character>> work_party;
            for( npc_ptr &comp : result ) {
                work_party.emplace_back( *comp );
            }
            feed_workers( work_party, time_to_food( work_days * result.size(), making.exertion_level() ) );
        }
        return result;
    }
}

void basecamp::start_upgrade( const mission_id &miss_id )
{
    const recipe &making = *recipe_id( miss_id.parameters );
    if( making.get_blueprint() == update_mapgen_faction_expansion_salt_water_pipe_swamp_N ) {
        start_salt_water_pipe( miss_id );
        return;
    } else if( making.get_blueprint() == update_mapgen_faction_expansion_salt_water_pipe_N ) {
        continue_salt_water_pipe( miss_id );
        return;
    }

    auto req_it = making.blueprint_build_reqs().reqs_by_parameters.find( miss_id.mapgen_args );
    cata_assert( req_it != making.blueprint_build_reqs().reqs_by_parameters.end() );
    const build_reqs &bld_reqs = req_it->second;
    const requirement_data &reqs = bld_reqs.consolidated_reqs;

    //Stop upgrade if you don't have materials
    if( reqs.can_make_with_inventory( nullptr, _inv, making.get_component_filter(), 1,
                                      craft_flags::none, false ) ) {
        bool must_feed = !making.has_flag( "NO_FOOD_REQ" );

        basecamp_action_components components( making, miss_id.mapgen_args, 1, *this );
        if( !components.choose_components() ) {
            return;
        }

        comp_list comp;
        if( bld_reqs.skills.empty() ) {
            if( making.skill_used.is_valid() ) {
                comp = start_multi_mission( miss_id, must_feed,
                                            _( "begins to upgrade the camp…" ),
                                            making.skill_used, making.difficulty );
            } else {
                comp = start_multi_mission( miss_id, must_feed,
                                            _( "begins to upgrade the camp…" ) );
            }
        } else {
            comp = start_multi_mission( miss_id, must_feed, _( "begins to upgrade the camp…" ),
                                        bld_reqs.skills );
        }
        if( comp.empty() ) {
            return;
        }
        components.consume_components();
        const point_rel_omt dir = miss_id.dir.value();  //  Will always have a value

        update_in_progress( miss_id.parameters,
                            dir );

        bool mirror_horizontal;
        bool mirror_vertical;
        int rotation;

        auto e = expansions.find( dir );
        if( e == expansions.end() ) {
            return;
        }
        const tripoint_abs_omt upos = e->second.pos;

        extract_and_check_orientation_flags( making.ident(),
                                             dir,
                                             mirror_horizontal,
                                             mirror_vertical,
                                             rotation,
                                             "%s failed to build the %s upgrade",
                                             "" );

        apply_construction_marker( world(), making.get_blueprint(), upos,
                                   miss_id.mapgen_args, mirror_horizontal,
                                   mirror_vertical, rotation, true );
    } else {
        ccb::sim::messages::push( world(), m_info, "%s",
                                  _( "You don't have the materials for the upgrade." ) );
    }
}

void basecamp::remove_camp( bool remove_from_overmap )
{
    std::string removal_error;
    if( !platform_can_remove( removal_error ) ) {
        return;
    }
    if( !platform_retire_tasks_for_camp() ) {
        return;
    }
    ccb::sim::WorldRuntime *const rt = world();
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    ccb::sim::scripting::domain_script_port( rt ).retire_camp_handle_identity( *this );
#endif
    cata_assert( rt != nullptr && rt->primary_character() != nullptr &&
                 rt->active_map_context() != nullptr );
    std::set<tripoint_abs_omt> &known_camps = rt->player().identity().camps;
    known_camps.erase( omt_pos );

    if( remove_from_overmap ) {
        cata_assert( rt->overmaps() != nullptr );
        overmapbuffer &omb = *rt->overmaps();
        omb.remove_camp( omt_pos.xy() );
    }

    map &here = rt->current_map();
    tripoint_bub_ms pos_bub;
    // bb_pos may be {0,0,0} if you haven't examined the bulletin board on camp ever
    if( bb_pos != tripoint_abs_ms::zero ) {
        pos_bub = here.get_bub( bb_pos );
    } else {
        const tripoint_abs_sm sm_pos = coords::project_to<coords::sm>( omt_pos );
        const tripoint_abs_ms ms_pos = coords::project_to<coords::ms>( sm_pos );
        pos_bub = here.get_bub( ms_pos );
    }
    if( here.inbounds( pos_bub ) ) {
        ccb::domains::maps::remove_submap_camp( here,  pos_bub );
    }
}

void basecamp::abandon_camp()
{
    validate_assignees();
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    for( npc_ptr &guy : omb.get_companion_mission_npcs( 10 ) ) {
        npc_companion_mission c_mission = guy->get_companion_mission();
        if( c_mission.role_id != base_camps::id ) {
            continue;
        }
        const std::string return_msg = _( "responds to the emergency recall…" );
        finish_return( *guy, false, return_msg, skill_menial.str(), 0, true );
    }
    for( npc_ptr &guy : get_npcs_assigned() ) {
        talk_function::stop_guard( *guy );
    }
    // We must send this message early, before the name is erased.
    ccb::sim::messages::push( omb.world(),  m_info, _( "You abandon %s." ), name );
    remove_camp();
}

void basecamp::scan_pseudo_items()
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    for( auto &expansion : expansions ) {
        scan_expansion_pseudo_items( rt, here, omt_pos + expansion.first,
                                     expansion.second.available_pseudo_items );
    }
}


void basecamp::start_menial_labor()
{
    if( fac()->food_supply().kcal() < time_to_food( 3_hours ) ) {
        ccb::sim::messages::push( world(), m_info, "%s",
                                  _( "You don't have enough food stored to feed your companion." ) );
        return;
    }
    const npc_ptr comp = ccb::internal::mission_split::companion_choose_choice(
                             world(), {}, false, "basecamp::start_menial_labor::companion" );
    if( comp == nullptr ) {
        return;
    }
    validate_sort_points();
    if( const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( world() );
        cs != nullptr && cs->has_pending_choice() ) {
        return;
    }

    comp->assign_activity( zone_sort_activity_actor() );
    ccb::sim::messages::push( world(), m_info, "%s",
                              string_format( _( "%s goes off to clean toilets and sort loot." ),
                                      comp->disp_name() ) );
}


void basecamp::start_crafting( const mission_id &miss_id )
{
    if( assigned_npcs.empty() ) {
        ccb::sim::messages::push( world(), m_info, "%s",
                                  _( "There's nobody assigned to work at the camp!" ) );
        return;
    }
    int num_to_make = 1;
    npc dummy;
    build_camp_crafting_dummy( *this, world(), assigned_npcs, dummy );

    validate_sort_points();
    if( const ccb::sim::ChoiceSession *const cs = ccb::sim::active_choice_session( world() );
        cs != nullptr && cs->has_pending_choice() ) {
        return;
    }
    form_crafting_inventory( get_camp_map() );

    const recipe *making = select_camp_recipe_choice( *this, num_to_make, dummy, _inv );
    if( !making ) {
        return; // player aborted crafting
    }

    // validates if we have anywhere to place liquid
    form_storage_zones( get_camp_map(), bb_pos );

    if( making->result()->phase != phase_id::SOLID && get_liquid_dumping_spot().empty() ) {
        // we do a little shuffling to minimize unique strings to translate
        std::string query_msg = string_format(
                                    _( "You don't have anything in which to store %s and may have to pour it out as soon as it is prepared!  Proceed?" ),
                                    making->result()->nname( num_to_make ) );
        query_msg += "\n\n";
        query_msg +=
            _( "Eligible locations must be a terrain OR furniture (not item) that can contain liquid, and does not already have any items on its tile." );
        const ccb::protocol::ChoiceAnswer *const liq_ans = ccb::sim::ChoiceSession::query_active(
                    world(),
                    ccb::protocol::ChoiceSpec::confirm(
                        "basecamp::start_crafting::liquid_storage", query_msg ) );
        if( liq_ans == nullptr || liq_ans->cancelled || !liq_ans->confirmed ) {
            return;
        }
    }

    std::vector<const npc *> crafter_ptrs;
    crafter_ptrs.reserve( assigned_npcs.size() );
    for( const npc_ptr &guy : assigned_npcs ) {
        crafter_ptrs.push_back( guy.get() );
    }
    const int chosen_crafter = choose_camp_crafter_choice( world(), crafter_ptrs, *making );

    if( chosen_crafter < 0 || static_cast<size_t>( chosen_crafter ) >= assigned_npcs.size() ) {
        return; // player aborted selection
    }

    npc_ptr guy_to_send = assigned_npcs[chosen_crafter];

    mapgen_arguments arg;  //  Created with a default value.
    basecamp_action_components components( *making, arg, num_to_make, *this );
    if( !components.choose_components() ) {
        return;
    }

    time_duration work_days = base_camps::to_workdays( making->batch_duration( *guy_to_send,
                              crafting_cost_context::for_recipe( *guy_to_send, *making ), num_to_make ) );

    int kcal_consumed = time_to_food( work_days, making->exertion_level() );
    int kcal_have = fac()->food_supply().kcal();

    // TODO: Some way to optionally skip this or default cursor selection to "Yes", it could be annoying
    const ccb::protocol::ChoiceAnswer *const kcal_ans = ccb::sim::ChoiceSession::query_active(
                world(),
                ccb::protocol::ChoiceSpec::confirm(
                    "basecamp::start_crafting::kcal",
                    string_format( _( "This will cost %i kcal (you have %i stored), is that acceptable?" ),
                                   kcal_consumed, kcal_have ) ) );
    if( kcal_ans == nullptr || kcal_ans->cancelled || !kcal_ans->confirmed ) {
        return; // won't spend food on this
    }

    if( kcal_consumed > kcal_have ) {
        ccb::sim::messages::push( world(), m_info, "%s", _( "Not enough stored food." ) );
        return;
    }

    // Move this to applying when they return?
    making->apply_all_morale_mods( *guy_to_send );

    // Now that we know the actual thing we're crafting we will properly form our mission_id
    mission_id actual_id = {miss_id.id, making->ident().str(), miss_id.mapgen_args, miss_id.dir };
    npc_ptr comp = start_mission( actual_id, work_days, true,
                                  _( "begins to work…" ), false, {}, making->required_skills, making->exertion_level(),
                                  0_hours, guy_to_send );
    if( comp != nullptr ) {
        components.consume_components();
        item_components used = components.consumed_components();
        // Practice recipes train a skill but have no physical result.  Their
        // null result must not become an item in the companion's return cargo.
        if( !making->is_practice() ) {
            const time_point now = calendar::now( world() );
            for( const item &results : making->create_results( num_to_make, &used, now ) ) {
                if( !results.is_null() ) {
                    comp->companion_mission_inv.add_item( results );
                }
            }
        }
        for( const item &byproducts : making->create_byproducts( num_to_make, calendar::now( world() ) ) ) {
            comp->companion_mission_inv.add_item( byproducts );
        }
    }
}


// recipes and craft support functions
int basecamp::recipe_batch_max( const recipe &making ) const
{
    int max_batch = 0;
    const int max_checks = 9;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &who = rt->player();
    for( size_t batch_size = 1000; batch_size > 0; batch_size /= 10 ) {
        for( int iter = 0; iter < max_checks; iter++ ) {
            const time_duration &work_days = base_camps::to_workdays( making.batch_duration(
                                                 who,
                                                 crafting_cost_context::for_recipe( who, making ),
                                                 max_batch + batch_size ) );
            int food_req = time_to_food( work_days );
            bool can_make = making.deduped_requirements().can_make_with_inventory(
                                nullptr, _inv, making.get_component_filter(), max_batch + batch_size );
            if( can_make && fac()->food_supply().kcal() > food_req ) {
                max_batch += batch_size;
            } else {
                break;
            }
        }
    }
    return max_batch;
}


// morale
int basecamp::camp_discipline( int change ) const
{
    fac()->respects_u += change;
    return fac()->respects_u;
}

int basecamp::camp_morale( int change ) const
{
    fac()->likes_u += change;
    return fac()->likes_u;
}

static void apply_camp_ownership( map &here, const tripoint_bub_ms &camp_pos, int radius )
{
    const ccb::sim::WorldRuntime *const rt = here.world();
    cata_assert( rt != nullptr && rt->primary_character() != nullptr );
    Character &who = rt->player();
    for( const tripoint_bub_ms &p : here.points_in_rectangle( camp_pos + point(
                -radius, -radius ),
            camp_pos + point( radius, radius ) ) ) {
        map_stack items = here.i_at( p.xy() );
        for( item &elem : items ) {
            elem.set_owner( who );
        }
    }
}

void basecamp::place_results( const item &result )
{
    if( result.is_null() ) {
        return;
    }
    map &target_bay = get_camp_map();
    form_storage_zones( target_bay, bb_pos );
    tripoint_bub_ms new_spot = target_bay.get_bub( get_dumping_spot() );
    // Special handling for liquids
    // find any storage-zoned LIQUIDCONT we can dump them in, set that as the item's destination instead
    if( result.made_of( phase_id::LIQUID ) ) {
        for( tripoint_abs_ms potential_spot : get_liquid_dumping_spot() ) {
            // No items at a potential spot? Set the destination there and stop checking.
            // We could check if the item at the tile are the same as the item we're placing, but liquids of the same typeid
            // don't always mix depending on their components...
            if( target_bay.i_at( target_bay.get_bub( potential_spot ) ).empty() ) {
                new_spot = target_bay.get_bub( potential_spot );
                break;
            }
            // We've processed the last spot and haven't found anywhere to put it, we'll end up using dumping_spot.
            // Throw a warning to let players know what's going on. Unfortunately we can't back out of finishing the mission this deep in the process.
            if( potential_spot == get_liquid_dumping_spot().back() ) {
                ccb::sim::messages::push(
                    world(), m_info, "%s",
                    _( "No eligible locations found to place resulting liquids, placing them at random.\n\nEligible locations must be a terrain OR furniture (not item) that can contain liquid, and does not already have any items on its tile." ) );
            }
        }
    }
    target_bay.add_item_or_charges( new_spot, result, true );
    apply_camp_ownership( target_bay, new_spot, 10 );
    target_bay.save();
}

