#include "npc_internal.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "domains/character/player_control.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/map/clzones.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"
#include "activities/actor_defs_zone_multi.h"
#include "activities/actor_defs_sort_mount.h"

static const activity_id ACT_MOVE_LOOT( "ACT_MOVE_LOOT" );
static const activity_id ACT_MULTIPLE_BUTCHER( "ACT_MULTIPLE_BUTCHER" );
static const activity_id ACT_MULTIPLE_CHOP_PLANKS( "ACT_MULTIPLE_CHOP_PLANKS" );
static const activity_id ACT_MULTIPLE_CHOP_TREES( "ACT_MULTIPLE_CHOP_TREES" );
static const activity_id ACT_MULTIPLE_CONSTRUCTION( "ACT_MULTIPLE_CONSTRUCTION" );
static const activity_id ACT_MULTIPLE_CRAFT( "ACT_MULTIPLE_CRAFT" );
static const activity_id ACT_MULTIPLE_DIS( "ACT_MULTIPLE_DIS" );
static const activity_id ACT_MULTIPLE_FARM( "ACT_MULTIPLE_FARM" );
static const activity_id ACT_MULTIPLE_FISH( "ACT_MULTIPLE_FISH" );
static const activity_id ACT_MULTIPLE_READ( "ACT_MULTIPLE_READ" );
static const activity_id ACT_MULTIPLE_STUDY( "ACT_MULTIPLE_STUDY" );
static const activity_id ACT_VEHICLE_DECONSTRUCTION( "ACT_VEHICLE_DECONSTRUCTION" );
static const activity_id ACT_VEHICLE_REPAIR( "ACT_VEHICLE_REPAIR" );
static const zone_type_id zone_type_NPC_NO_GO( "NPC_NO_GO" );

void npc::set_guard_pos( const tripoint_abs_ms &p )
{
    guard_pos = p;
    ai_cache.guard_pos = p;
}

bool npc::is_no_go_position( const tripoint_abs_ms &p ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->zones() != nullptr );
    return rt->zones()->has( zone_type_NPC_NO_GO, p, identity_.fac_id );
}

bool npc::is_valid_sleep_candidate( const tripoint_bub_ms &p ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    if( is_no_go_position( here.get_abs( p ) ) ) {
        return false;
    }
    // Only allow allies to sleep in your vehicle
    if( !is_player_ally() ) {
        const optional_vpart_position vp = here.veh_at( p );
        cata_assert( rt->primary_character() != nullptr );
        if( vp && vp->vehicle().is_owned_by( rt->player() ) ) {
            return false;
        }
    }
    if( p == pos_bub() ) {
        return true;
    }
    return !ccb::domains::maps::route( here,  pos_bub(), pathfinding_target::point( p ),
                                       get_pathfinding_settings( true ), get_path_avoid() ).empty();
}

bool npc::find_job_to_perform()
{
    // cleanup history
    auto fetch_itr = job.fetch_history.begin();
    while( fetch_itr != job.fetch_history.end() ) {
        if( fetch_itr->second != calendar::now( world() ) ) {
            fetch_itr = job.fetch_history.erase( fetch_itr );
        } else {
            fetch_itr++;
        }
    }

    auto tasks = job.get_prioritised_vector();
    const faction *fac = get_faction();
    const bool food_shortage = ccb::domains::character::needs_food( *this ) && fac &&
                               fac->food_supply().kcal() < ccb::domains::character::get_bmr( *this ) * 3;
    const auto relevance = [food_shortage]( const activity_id & task ) {
        if( food_shortage && ( task == ACT_MULTIPLE_FARM || task == ACT_MULTIPLE_FISH ||
                               task == ACT_MULTIPLE_BUTCHER ) ) {
            return 2;
        }
        return task == ACT_MOVE_LOOT ? 1 : 0;
    };
    // Explicit priorities remain authoritative; adapt only equally ranked, approved work.
    std::stable_sort( tasks.begin(), tasks.end(), [this, &relevance]( const auto & a, const auto & b ) {
        const int ap = job.get_priority_of_job( a );
        const int bp = job.get_priority_of_job( b );
        return ap == bp ? relevance( a ) > relevance( b ) : ap > bp;
    } );
    for( const activity_id &elem : tasks ) {
        if( job.get_priority_of_job( elem ) == 0 ) {
            continue;
        }
        player_activity scan_act = player_activity( elem );
        // TODO: remove if-else blocks once player_activity is obsoleted
        if( elem == ACT_MOVE_LOOT ) {
            assign_activity( zone_sort_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_CHOP_TREES ) {
            assign_activity( multi_chop_trees_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_CHOP_PLANKS ) {
            assign_activity( multi_chop_planks_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_FARM ) {
            assign_activity( multi_farm_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_FISH ) {
            assign_activity( multi_fish_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_READ ) {
            assign_activity( multi_read_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_STUDY ) {
            assign_activity( multi_study_activity_actor() );
            return true;
        } else if( elem == ACT_VEHICLE_DECONSTRUCTION ) {
            assign_activity( multi_vehicle_deconstruct_activity_actor() );
            return true;
        } else if( elem == ACT_VEHICLE_REPAIR ) {
            assign_activity( multi_vehicle_repair_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_CRAFT ) {
            assign_activity( multi_craft_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_DIS ) {
            assign_activity( multi_disassemble_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_CONSTRUCTION ) {
            assign_activity( multi_build_construction_activity_actor() );
            return true;
        } else if( elem == ACT_MULTIPLE_BUTCHER ) {
            assign_activity( multi_butchery_activity_actor() );
            return true;
        }
    }
    return false;
}

void npc::worker_downtime()
{
    if( autonomous_follow_maintenance() ) {
        return;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    map &here = rt->current_map();
    creature_tracker &creatures = *rt->creatures();
    // are we already in a chair
    if( here.has_flag_furn( ter_furn_flag::TFLAG_CAN_SIT, pos_bub() ) ) {
        // just chill here
        move_pause();
        return;
    }
    //  already know of a chair, go there - if there isn't already another creature there.
    //  this is a bit of behind the scene omniscience for the npc, since ideally the npc
    //  should walk to the chair and then change their destination due to the seat being taken.
    tripoint_bub_ms local_chair_pos = chair_pos ? here.get_bub( *chair_pos ) :
                                      tripoint_bub_ms::zero;
    if( chair_pos && !creatures.creature_at( local_chair_pos ) ) {
        if( here.has_flag_furn( ter_furn_flag::TFLAG_CAN_SIT, local_chair_pos ) ) {
            update_path( local_chair_pos );
            if( pos_abs() == *chair_pos || path.empty() ) {
                move_pause();
                path.clear();
            } else {
                move_to_next();
            }
            wander_pos = std::nullopt;
            return;
        } else {
            chair_pos = std::nullopt;
        }
    }
    if( !is_mounted() ) {
        cata_assert( rt->overmaps() != nullptr );
        overmapbuffer &omb = *rt->overmaps();
        for( const tripoint_bub_ms &elem : here.points_in_radius( pos_bub(), 30 ) ) {
            if( !here.has_flag_furn( ter_furn_flag::TFLAG_CAN_SIT, elem ) ||
                creatures.creature_at( elem ) || !could_move_onto( elem ) || !assigned_camp ) {
                continue;
            }
            std::optional<basecamp *> camp = omb.find_camp( assigned_camp->xy() );
            if( camp && *camp &&
                ( *camp )->point_within_camp( project_to<coords::omt>( here.get_abs( elem ) ) ) ) {
                chair_pos = here.get_abs( elem );
                return;
            }
        }
    }
    // Without a free chair, stay available for camp work instead of pacing
    // around the bulletin board and repeatedly crossing construction tiles.
    if( wander_pos ) {
        wander_pos = std::nullopt;
        path.clear();
    }
    move_pause();
}

void npc::mug_player( Character &mark )
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr );
    const map &here = rt->current_map();

    if( mark.is_armed() ) {
        make_angry();
    }

    if( rl_dist( pos_bub(), mark.pos_bub() ) > 1 ) { // We have to travel
        update_path( mark.pos_bub() );
        move_to_next();
        return;
    }

    Character &player_character = rt->player();
    const bool u_see = player_character.sees( here, *this ) || player_character.sees( here, mark );
    if( mark.identity().cash > 0 ) {
        if( !is_hallucination() ) { // hallucinations can't take items
            identity_.cash += mark.identity().cash;
            mark.identity().cash = 0;
        }
        set_moves( 0 );
        // Describe the action
        if( &mark != &player_character ) {
            if( u_see ) {
                ccb::sim::messages::push( player_character.world(),  _( "%1$s takes %2$s's money!" ), get_name(),
                                          mark.get_name() );
            }
        } else {
            ccb::sim::messages::push( player_character.world(),  m_bad, _( "%s takes your money!" ),
                                      get_name() );
        }
        return;
    }

    // We already have their money; take some goodies!
    // value_mod affects at what point we "take the money and run"
    // A lower value means we'll take more stuff
    double value_mod = 1 - ( ( 10 - personality.bravery ) * .05 ) -
                       ( ( 10 - personality.aggression ) * .04 ) -
                       ( ( 10 - personality.collector ) * .06 );
    if( &mark == &player_character ) {
        value_mod += ( op_of_u.fear * .08 );
        value_mod -= ( ( 8 - op_of_u.value ) * .07 );
    }
    double best_value = minimum_item_value() * value_mod;
    item *to_steal = nullptr;
    std::vector<const item *> pseudo_items = ccb::domains::character::get_pseudo_items( mark );
    const auto inv_valuables = mark.items_with( [this, pseudo_items]( const item & itm ) {
        return std::find( pseudo_items.begin(), pseudo_items.end(), &itm ) == pseudo_items.end() &&
               !craft_reservation::contains_reserved( world(), itm ) &&
               !itm.has_flag( flag_INTEGRATED ) && !itm.has_flag( flag_NO_TAKEOFF ) && value( itm ) > 0;
    } );
    for( item *it : inv_valuables ) {
        item &front_stack = *it; // is this safe?
        if( value( front_stack ) >= best_value &&
            can_pickVolume( front_stack, true ) &&
            ccb::domains::character::can_pickWeight( *this,  front_stack, true ) ) {
            best_value = value( front_stack );
            to_steal = &front_stack;
        }
    }
    if( to_steal == nullptr ) { // Didn't find anything worthwhile!
        set_attitude( NPCATT_FLEE_TEMP );
        if( !ccb::sim::random::chance( player_character.world(),  3 ) ) {
            say( chat_snippets().snip_done_mugging.translated() );
        }
        mod_moves( -get_speed() );
        return;
    }
    item stolen;
    if( !is_hallucination() ) {
        stolen = mark.i_rem( to_steal );
        i_add( stolen );
    }
    if( &mark != &player_character ) {
        if( u_see ) {
            ccb::sim::messages::push( player_character.world(),  _( "%1$s takes %2$s's %3$s." ), get_name(),
                                      mark.get_name(), stolen.tname() );
        }
    } else {
        ccb::sim::messages::push( player_character.world(),  m_bad, _( "%1$s takes your %2$s." ),
                                  get_name(), stolen.tname() );
    }
    mod_moves( -get_speed() );
    if( &mark == &player_character ) {
        op_of_u.value -= ccb::sim::random::range( player_character.world(),  0,
                         1 );  // Decrease the value of the player
    }
}

void npc::look_for_player( const Character &sought )
{
    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    if( sees( here, sought ) ) {
        last_player_seen_pos = sought.pos_abs();
        autonomy.leader_seen = calendar::now( world() );
        autonomy.search_goal.reset();
        update_path( sought.pos_bub() );
        move_to_next();
        return;
    }
    if( rules.has_flag( ally_rule::hold_the_line ) ||
        rules.engagement == combat_engagement::NO_MOVE ||
        rules.engagement == combat_engagement::FREE_FIRE || !last_player_seen_pos ||
        !here.inbounds( *last_player_seen_pos ) ) {
        move_pause();
        return;
    }
    if( autonomy.search_origin != last_player_seen_pos ) {
        autonomy.search_origin = last_player_seen_pos;
        autonomy.search_goal = last_player_seen_pos;
        autonomy.search_started = calendar::now( rt );
        autonomy.searched_positions.clear();
    }
    if( is_following() && calendar::now( rt ) - autonomy.search_started >= 30_seconds &&
        autonomy.lost_reported < autonomy.search_started ) {
        autonomy.lost_reported = calendar::now( rt );
        sought.add_msg_if_player( m_warning, _( "%s has lost track of you." ), disp_name() );
    }
    for( auto it = autonomy.searched_positions.begin(); it != autonomy.searched_positions.end(); ) {
        if( it->second <= calendar::now( world() ) ) {
            it = autonomy.searched_positions.erase( it );
        } else {
            ++it;
        }
    }
    const auto advance = [this, &here]() {
        if( !autonomy.search_goal ) {
            return false;
        }
        const tripoint_bub_ms p = here.get_bub( *autonomy.search_goal );
        if( here.inbounds( p ) && pos_bub() != p && !sees_dangerous_field( p ) &&
            update_path( p, true ) && !path.empty() ) {
            const bool unsafe = std::any_of( path.begin(), path.end(), [this, &here]( const auto & step ) {
                return sees_dangerous_field( step ) || is_no_go_position( here.get_abs( step ) );
            } );
            if( !unsafe ) {
                move_to_next();
                return true;
            }
            path.clear();
        }
        if( autonomy.searched_positions.size() >= 64 ) {
            autonomy.searched_positions.clear();
        }
        autonomy.searched_positions[*autonomy.search_goal] = calendar::now( world() ) + 30_seconds;
        autonomy.search_goal.reset();
        return false;
    };
    if( advance() ) {
        return;
    }
    if( calendar::now( world() ) - autonomy.search_checked < 2_seconds ) {
        move_pause();
        return;
    }
    autonomy.search_checked = calendar::now( world() );
    if( is_following() && calendar::now( rt ) - autonomy.search_started >= 5_minutes ) {
        autonomy.search_goal = sought.pos_abs();
        if( advance() ) {
            autonomy.reason = _( "Heading for the team's current position." );
            return;
        }
    }
    autonomous_announce( "search", _( "I've lost sight of you; I'll check where I last saw you." ) );
    const tripoint_bub_ms origin = here.get_bub( *autonomy.search_origin );
    std::vector<std::pair<int, tripoint_bub_ms>> candidates;
    for( const tripoint_bub_ms &p : here.points_in_radius( origin, 8 ) ) {
        if( !here.inbounds( p ) || p == pos_bub() || !could_move_onto( p ) ||
            !ccb::domains::game::is_empty( *rt, p ) || sees_dangerous_field( p ) ||
            is_no_go_position( here.get_abs( p ) ) ||
            autonomy.searched_positions.count( here.get_abs( p ) ) ) {
            continue;
        }
        const int score = rl_dist( pos_bub(), p ) + rl_dist( origin, p ) * 2 +
                          ( sees( here, p ) ? 12 : 0 );
        candidates.emplace_back( score, p );
    }
    std::stable_sort( candidates.begin(), candidates.end(), []( const auto & a, const auto & b ) {
        return a.first < b.first;
    } );
    for( size_t i = 0; i < std::min<size_t>( candidates.size(), 4 ); ++i ) {
        autonomy.search_goal = here.get_abs( candidates[i].second );
        if( advance() ) {
            return;
        }
    }
    autonomy.reason = _( "Searching near the last known team position." );
    move_pause();
}

bool npc::saw_player_recently() const
{
    if( !last_player_seen_pos ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    const map &here = rt->current_map();
    return here.inbounds( *last_player_seen_pos ) &&
           last_seen_player_turn > 0 &&
           ( autonomy.leader_seen == calendar::before_time_starts ||
             calendar::now( world() ) - autonomy.leader_seen < 5_minutes );
}

bool npc::has_omt_destination() const
{
    return goal != no_goal_point;
}

void npc::reach_omt_destination()
{
    if( !mind_.omt_path.empty() ) {
        mind_.omt_path.clear();
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    if( is_travelling() ) {
        guard_pos = pos_abs();
        goal = no_goal_point;
        if( is_player_ally() ) {
            cata_assert( rt->primary_character() != nullptr );
            Character &player_character = rt->player();
            talk_function::assign_guard( *this );
            if( rl_dist( player_character.pos_bub(), pos_bub() ) > SEEX * 2 ) {
                if( ccb::domains::character::cache_has_item_with_flag( player_character,  flag_TWO_WAY_RADIO,
                        true ) &&
                    ccb::domains::character::cache_has_item_with_flag( *this,  flag_TWO_WAY_RADIO, true ) ) {
                    add_msg_if_player_sees( rt, pos_bub(), m_info,
                                            _( "From your two-way radio you hear %s reporting in, 'I've arrived, boss!'" ),
                                            disp_name() );
                }
            }
        } else {
            // for now - they just travel to a nearby place they want as a base
            // and chill there indefinitely, the plan is to add systems for them to build
            // up their base, then go out on looting missions,
            // then return to base afterwards.
            set_mission( NPC_MISSION_GUARD );
            if( !needs.empty() && needs[0] == need_safety ) {
                // we found our base.
                base_location = pos_abs_omt();
            }
        }
        return;
    }
    // Guarding NPCs want a specific point, not just an overmap tile
    // Rest stops having a goal after reaching it
    if( !( is_guarding() || is_patrolling() ) ) {
        goal = no_goal_point;
        return;
    }
    // If we are guarding, remember our position in case we get forcibly moved
    goal = pos_abs_omt();
    if( guard_pos && *guard_pos == pos_abs() ) {
        // This is the specific point
        return;
    }

    if( path.size() > 1 ) {
        // No point recalculating the path to get home
        move_to_next();
    } else if( guard_pos ) {
        update_path( here.get_bub( *guard_pos ) );
        move_to_next();
    } else {
        guard_pos = pos_abs();
    }
}

void npc::set_omt_destination()
{
    /* TODO: Make NPCs' movement more intelligent.
     * Right now this function just makes them attempt to address their needs:
     *  if we need ammo, go to a gun store, if we need food, go to a grocery store,
     *  and if we don't have any needs, pick a random spot.
     * What it SHOULD do is that, if there's time; but also look at our mission and
     *  our faction to determine more meaningful actions, such as attacking a rival
     *  faction's base, or meeting up with someone friendly.  NPCs should also
     *  attempt to reach safety before nightfall, and possibly similar goals.
     * Also, NPCs should be able to assign themselves missions like "break into that
     *  lab" or "map that river bank."
     */
    if( is_stationary( true ) ) {
        guard_current_pos();
        return;
    }

    tripoint_abs_omt surface_omt_loc = pos_abs_omt();
    // We need that, otherwise find_closest won't work properly
    surface_omt_loc.z() = 0;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr );
    overmapbuffer &omb = *rt->overmaps();

    decide_needs();
    if( needs.empty() ) { // We don't need anything in particular.
        needs.push_back( need_none );

        // also, don't bother looking if the city_size is 0, just go somewhere at random
        const int city_size = omb.get_settings(
                                  this->pos_abs_omt() ).get_settings_city().city_size;
        if( city_size == 0 ) {
            goal = surface_omt_loc + point( ccb::sim::random::range( omb.world(),  -90, 90 ),
                                            ccb::sim::random::range( omb.world(),  -90, 90 ) );
            return;
        }
    }

    std::string dest_type;
    for( const npc_need &fulfill : needs ) {
        auto cache_iter = goal_cache.find( fulfill );
        if( cache_iter != goal_cache.end() && cache_iter->second.omt_loc == surface_omt_loc ) {
            goal = cache_iter->second.goal;
        } else {
            // look for the closest occurrence of any of that locations terrain types
            omt_find_params find_params;
            for( const oter_type_str_id &elem : get_location_for( fulfill )->get_all_terrains() ) {
                std::pair<std::string, ot_match_type> temp_pair;
                temp_pair.first = elem.str();
                temp_pair.second = ot_match_type::type;
                find_params.types.push_back( temp_pair );
            }
            // note: no shuffle of `find_params.types` is needed, because `find_closest`
            // disregards `types` order anyway, and already returns random result among
            // those having equal minimal distance
            find_params.search_range = 75;
            find_params.existing_only = false;
            // force finding goal on the same zlevel (for random spawned NPCs that's z=0), otherwise
            // we may target unreachable overmap tiles (no ramp up/down) which makes
            // overmap_buffer.get_travel_path waste a lot of time
            find_params.min_z = surface_omt_loc.z();
            find_params.max_z = surface_omt_loc.z();
            goal = omb.find_closest( surface_omt_loc, find_params );
            npc_need_goal_cache &cache = goal_cache[fulfill];
            cache.goal = goal;
            cache.omt_loc = surface_omt_loc;
        }
        mind_.omt_path.clear();
        if( !goal.is_invalid() ) {
            mind_.omt_path = omb.get_travel_path( surface_omt_loc, goal,
                                                  overmap_path_params::for_npc() ).points;
        }
        if( !mind_.omt_path.empty() ) {
            dest_type = omb.ter( goal )->get_type_id().str();
            break;
        }
    }

    // couldn't find any places to go, so go somewhere.
    if( goal.is_invalid() || mind_.omt_path.empty() ) {
        goal = surface_omt_loc + point( ccb::sim::random::range( omb.world(),  -90, 90 ),
                                        ccb::sim::random::range( omb.world(),  -90, 90 ) );
        mind_.omt_path = omb.get_travel_path( surface_omt_loc, goal,
                                              overmap_path_params::for_npc() ).points;
        // try one more time
        if( mind_.omt_path.empty() ) {
            goal = surface_omt_loc + point( ccb::sim::random::range( omb.world(),  -90, 90 ),
                                            ccb::sim::random::range( omb.world(),  -90, 90 ) );
            mind_.omt_path = omb.get_travel_path( surface_omt_loc, goal,
                                                  overmap_path_params::for_npc() ).points;
        }
        if( mind_.omt_path.empty() ) {
            goal = no_goal_point;
        }
        return;
    }

    DebugLog( D_INFO, DC_ALL ) << "npc::set_omt_destination - new goal for NPC [" << get_name() <<
                               "] with [" << get_need_str_id( needs.front() ) <<
                               "] is [" << dest_type <<
                               "] in " << goal.to_string() << ".";
}

void npc::go_to_omt_destination()
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    if( ai_cache.guard_pos ) {
        if( pos_abs() == *ai_cache.guard_pos ) {
            path.clear();
            ai_cache.guard_pos = std::nullopt;
            move_pause();
            return;
        }
    }
    if( goal == no_goal_point || mind_.omt_path.empty() ) {
        add_msg_debug( debugmode::DF_NPC, "npc::go_to_destination with no goal" );
        move_pause();
        reach_omt_destination();
        return;
    }
    const tripoint_abs_omt omt_pos = pos_abs_omt();
    if( goal == omt_pos ) {
        // We're at our desired map square!  Pause to keep the NPC infinite loop counter happy
        move_pause();
        reach_omt_destination();
        return;
    }
    if( !path.empty() ) {
        // we already have a path, just use that until we can't.
        move_to_next();
        return;
    }
    // get the next path point
    if( mind_.omt_path.back() == omt_pos ) {
        // this should be the square we are at.
        mind_.omt_path.pop_back();
    }
    if( !mind_.omt_path.empty() ) {
        point_rel_omt omt_diff = mind_.omt_path.back().xy() - omt_pos.xy();
        if( omt_diff.x() > 3 || omt_diff.x() < -3 || omt_diff.y() > 3 || omt_diff.y() < -3 ) {
            // we've gone wandering somehow, reset destination.
            if( mission == NPC_MISSION_CAMP_RESIDENT && assigned_camp ) {
                goal = *assigned_camp;
                tripoint_abs_omt surface = pos_abs_omt();
                surface.z() = 0;
                cata_assert( rt->overmaps() != nullptr );
                overmapbuffer &omb = *rt->overmaps();
                mind_.omt_path = omb.get_travel_path( surface, *assigned_camp,
                                                      overmap_path_params::for_npc() ).points;
            } else if( !is_player_ally() ) {
                set_omt_destination();
            } else {
                talk_function::assign_guard( *this );
            }
            return;
        }
    }
    tripoint_bub_ms sm_tri = here.get_bub( project_to<coords::ms>( mind_.omt_path.back() ) );
    tripoint_bub_ms centre_sub = sm_tri + point( SEEX, SEEY );
    path = ccb::domains::maps::route( here,  *this, pathfinding_target::radius( centre_sub, 2 ) );
    add_msg_debug( debugmode::DF_NPC, "%s going %s->%s", get_name(), omt_pos.to_string_writable(),
                   goal.to_string_writable() );

    if( !path.empty() ) {
        move_to_next();
        return;
    }
    move_pause();
}

void npc::guard_current_pos()
{
    goal = pos_abs_omt();
    guard_pos = pos_abs();
}

const Creature *npc::current_target() const
{
    // TODO: Arguably we should return a shared_ptr to ensure that the returned
    // object stays alive while the caller uses it.  Not doing that for now.
    return ai_cache.target.lock().get();
}

// NOLINTNEXTLINE(readability-make-member-function-const)
Creature *npc::current_target()
{
    // TODO: As above.
    return ai_cache.target.lock().get();
}

const Creature *npc::current_ally() const
{
    // TODO: Arguably we should return a shared_ptr to ensure that the returned
    // object stays alive while the caller uses it.  Not doing that for now.
    return ai_cache.ally.lock().get();
}

// NOLINTNEXTLINE(readability-make-member-function-const)
Creature *npc::current_ally()
{
    // TODO: As above.
    return ai_cache.ally.lock().get();
}

void npc::set_movement_mode( const move_mode_id &new_mode )
{
    if( world() != nullptr && world()->controls() != nullptr ?
        world()->controls()->controlled( *this ) : has_native_player_control() ) {
        ccb::domains::character::set_player_movement_mode( *this,  new_mode );
        return;
    }
    // Enchantments based on move modes can stack inappropriately without a recalc here
    recalculate_enchantment_cache();
    mod_moves( -ccb::domains::character::move_mode_switch_cost( *this,  body_state_.move_mode,
               new_mode ) );
    body_state_.move_mode = new_mode;
    body_state_.desired_move_mode = new_mode;
}
