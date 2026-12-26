#include "npc_internal.h"
#include "domains/character/char_thermal_wounds_ops.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "domains/systems/calendar.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"
#include "activities/activity_helpers.h"

static const efftype_id effect_bouldering( "bouldering" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_riding( "riding" );
static const efftype_id effect_wet( "wet" );
static const trait_id trait_HALLUCINATION( "HALLUCINATION" );

namespace
{

std::atomic<std::uint64_t> next_platform_npc_identity_generation { 1 };

std::uint64_t allocate_platform_npc_identity_generation()
{
    const std::uint64_t result = next_platform_npc_identity_generation.fetch_add(
                                     1, std::memory_order_relaxed );
    if( result == 0 || result == std::numeric_limits<std::uint64_t>::max() ) {
        std::terminate();
    }
    return result;
}

} // namespace

void reserve_platform_npc_identity_generation( const std::uint64_t id )
{
    if( id == 0 ) {
        return;
    }
    if( id == std::numeric_limits<std::uint64_t>::max() ) {
        std::terminate();
    }
    std::uint64_t next = next_platform_npc_identity_generation.load(
                             std::memory_order_relaxed );
    while( next <= id && !next_platform_npc_identity_generation.compare_exchange_weak(
               next, id + 1, std::memory_order_relaxed ) ) {
    }
}

namespace io
{
template<>
std::string enum_to_string<npc_mission>( npc_mission data )
{
    switch( data ) {
            // *INDENT-OFF*
        case npc_mission::NPC_MISSION_NULL: return "NULL";
        case npc_mission::NPC_MISSION_LEGACY_1: return "LEGACY_1";
        case npc_mission::NPC_MISSION_SHELTER: return "SHELTER";
        case npc_mission::NPC_MISSION_SHOPKEEP: return "SHOPKEEP";
        case npc_mission::NPC_MISSION_GUARD_ALLY: return "GUARD_ALLY";
        case npc_mission::NPC_MISSION_GUARD: return "GUARD";
        case npc_mission::NPC_MISSION_GUARD_PATROL: return "GUARD_PATROL";
        case npc_mission::NPC_MISSION_ACTIVITY: return "ACTIVITY";
        case npc_mission::NPC_MISSION_TRAVELLING: return "TRAVELLING";
        case npc_mission::NPC_MISSION_CAMP_RESIDENT: return "CAMP_RESIDENT";
        case npc_mission::NPC_MISSION_LAST: break;
            // *INDENT-ON*
    }
    cata_fatal( "Invalid npc_mission" );
}
} // namespace io

bool job_data::set_task_priority( const activity_id &task, int new_priority )
{
    auto it = task_priorities.find( task );
    if( it != task_priorities.end() ) {
        task_priorities[task] = new_priority;
        return true;
    }
    return false;
}
void job_data::set_all_priorities( int new_priority )
{
    for( auto &elem : task_priorities ) {
        elem.second = new_priority;
    }
}
void job_data::clear_all_priorities()
{
    for( auto &elem : task_priorities ) {
        elem.second = 0;
    }
}
bool job_data::has_job() const
{
    for( const auto &elem : task_priorities ) {
        if( elem.second > 0 ) {
            return true;
        }
    }
    return false;
}
int job_data::get_priority_of_job( const activity_id &req_job ) const
{
    auto it = task_priorities.find( req_job );
    if( it != task_priorities.end() ) {
        return it->second;
    } else {
        return 0;
    }
}

std::vector<activity_id> job_data::get_prioritised_vector() const
{
    std::vector<std::pair<activity_id, int>> pairs( begin( task_priorities ), end( task_priorities ) );

    std::vector<activity_id> ret;
    sort( begin( pairs ), end( pairs ), []( const std::pair<activity_id, int> &a,
    const std::pair<activity_id, int> &b ) {
        return a.second > b.second;
    } );
    ret.reserve( pairs.size() );
    for( const std::pair<activity_id, int> &elem : pairs ) {
        ret.push_back( elem.first );
    }
    return ret;
}

npc_state_base::npc_state_base()
    : Character( no_player_session_tag{} )
    , restock( calendar::turn_zero )
    , companion_mission_time( calendar::before_time_starts )
    , companion_mission_time_ret( calendar::before_time_starts )
{
}

npc_state_base::npc_state_base( npc_state_base && ) noexcept( map_is_noexcept ) = default;
npc_state_base &npc_state_base::operator=( npc_state_base && ) = default;
npc_state_base::~npc_state_base() = default;

npc::npc()
    : npc_state_base()
{
    platform_identity_generation_ = allocate_platform_npc_identity_generation();
    last_updated = calendar::now( world() );
    last_player_seen_pos = std::nullopt;
    last_seen_player_turn = 999;
    wanted_item_pos = tripoint_bub_ms::invalid;
    guard_pos = std::nullopt;
    goal = tripoint_abs_omt::invalid;
    fetching_item = false;
    has_new_items = true;
    worst_item_value = 0;
    marked_for_death = false;
    identity_.death_drops = true;
    dead = false;
    hit_by_player = false;
    hallucination = false;
    moves = 100;
    mission = NPC_MISSION_NULL;
    myclass = npc_class_id::NULL_ID();
    idz = string_id<npc_template>::NULL_ID();
    identity_.fac_id = faction_id::NULL_ID();
    patience = 0;
    attitude = NPCATT_NULL;

    *mind_.path_settings = pathfinding_settings( {}, 1000, 1000, 10, true, true, true, true, false,
                           true,
                           get_size() );
    ai_cache.threat_map.clear();
    ai_cache.danger_cache.reset();
}

standard_npc::standard_npc( ccb::sim::WorldRuntime *const rt,
                            const std::string &name, const tripoint_bub_ms &pos,
                            const std::vector<itype_id> &clothing,
                            int sk_lvl, int s_str, int s_dex, int s_int, int s_per )
{
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    bind_world( rt );
    map &here = rt->current_map();

    this->identity().name = name;
    set_pos_bub_only( here, pos );
    if( !getID().is_valid() ) {
        ccb::domains::character::setID( *this, ccb::domains::game::assign_npc_id( *rt ) );
    }

    set_str_base( s_str );
    set_dex_base( s_dex );
    set_per_base( s_per );
    set_int_base( s_int );

    set_body();
    ccb::domains::character::recalc_hp( *this );

    for( const Skill &e : Skill::skills ) {
        set_skill_level( e.ident(), std::max( sk_lvl, 0 ) );
    }

    for( const itype_id &e : clothing ) {
        wear_item( item( e ), false );
    }

    inventory_.worn.set_fitted();
}

npc::npc( npc && ) noexcept( map_is_noexcept ) = default;
npc &npc::operator=( npc && ) = default;


npc::~npc() = default;

void npc::revert_after_activity()
{
    mission = previous_mission;
    attitude = previous_attitude;
    mind_.activity = player_activity();
    current_activity_id = activity_id::NULL_ID();
    ccb::domains::character::clear_destination( *this );
    mind_.backlog.clear();
    activity_helpers::clean_may_activity_occupancy_items_var( *this );
}

npc_mission npc::get_previous_mission() const
{
    return previous_mission;
}

npc_attitude npc::get_previous_attitude()
{
    return previous_attitude;
}

bool npc::get_known_to_u() const
{
    return known_to_u;
}

void npc::set_known_to_u( bool known )
{
    known_to_u = known;
    if( identity_.my_fac ) {
        identity_.my_fac->add_to_membership( getID(), disp_name(), known_to_u );
    }
}

void npc::on_move( const tripoint_abs_ms &old_pos )
{
    Character::on_move( old_pos );
    const point_abs_om pos_om_old = project_to<coords::om>( old_pos.xy() );
    const point_abs_om pos_om_new = project_to<coords::om>( pos_abs().xy() );
    if( !is_fake() && getID().is_valid() && pos_om_old != pos_om_new ) {
        ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->overmaps() != nullptr );
        overmapbuffer &omb = *rt->overmaps();
        overmap &om_old = omb.get( pos_om_old );
        overmap &om_new = omb.get( pos_om_new );
        if( !unique_id.empty() ) {
            ccb::domains::game::update_unique_npc_location( *rt, unique_id, pos_om_new );
        }
        if( const auto ptr = om_old.erase_npc( getID() ) ) {
            om_new.insert_npc( ptr );
        } else {
            // Don't move the npc pointer around to avoid having two overmaps
            // with the same npc pointer
            debugmsg( "could not find npc %s on its old overmap", get_name() );
        }
    }
}

void npc::travel_overmap( const tripoint_abs_omt &pos )
{
    const point_abs_om pos_om_old = project_to<coords::om>( pos_abs_omt().xy() );
    spawn_at_omt( pos );
    const point_abs_om pos_om_new = project_to<coords::om>( pos_abs_omt().xy() );
    if( pos_abs_omt() == goal ) {
        reach_omt_destination();
    }
    if( !is_fake() && getID().is_valid() && pos_om_old != pos_om_new ) {
        const ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->overmaps() != nullptr );
        overmapbuffer &omb = *rt->overmaps();
        overmap &om_old = omb.get( pos_om_old );
        overmap &om_new = omb.get( pos_om_new );
        if( const auto ptr = om_old.erase_npc( getID() ) ) {
            om_new.insert_npc( ptr );
        } else {
            // Don't move the npc pointer around to avoid having two overmaps
            // with the same npc pointer
            debugmsg( "could not find npc %s on its old overmap", get_name() );
        }
    }
}

void npc::spawn_at_omt( const tripoint_abs_omt &p )
{
    const int max_coord = coords::map_squares_per( coords::omt ) - 1;
    const point_rel_ms local_pos( ccb::sim::random::range( world(),  0, max_coord ),
                                  ccb::sim::random::range( world(),  0, max_coord ) );
    spawn_at_precise( project_to<coords::ms>( p ) + local_pos );
}

void npc::spawn_at_precise( const tripoint_abs_ms &p )
{
    set_pos_abs_only( p );
}

void npc::place_on_map( map *here )
{
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() :
                                       ( here != nullptr ? here->world() : nullptr );
    cata_assert( rt != nullptr );
    if( ccb::domains::game::is_empty( *rt, here, pos_abs() ) || is_mounted() ) {
        return;
    }

    const tripoint_bub_ms pos = pos_bub( *here );

    for( const tripoint_bub_ms &p : closest_points_first( pos, 1, SEEX + 1 ) ) {
        if( here->has_loaded_submap( p ) &&
            ccb::domains::game::is_empty( *rt, here, here->get_abs( p ) ) ) {
            setpos( *here, p );
            return;
        }
    }

    debugmsg( "Failed to place NPC in a valid location near %s", pos.to_string() );
}

static void maybe_shift( tripoint_bub_ms &pos, const point_rel_ms &d )
{
    if( !pos.is_invalid() ) {
        pos += d.raw();  // TODO: Make += etc. available to corresponding relative coordinates.
    }
}

void npc::shift( const point_rel_sm &s )
{
    const point_rel_ms shift = coords::project_to<coords::ms>( s );
    // TODO: convert these to absolute coords and get rid of shift()
    maybe_shift( wanted_item_pos, -shift );
    path.clear();
    if( ai_map_origin ) {
        *ai_map_origin += s;
    }
}

void npc::update_ai_map_origin( const map &terrain )
{
    const point_abs_sm origin = terrain.get_abs_sub().xy();
    if( ai_map_origin && origin != *ai_map_origin ) {
        shift( origin - *ai_map_origin );
    }
    ai_map_origin = origin;
}

bool npc::is_dead() const
{
    return dead || is_dead_state();
}

void npc::reboot()
{
    autonomy = {};
    //The NPC got into an infinite loop, in game.cpp  -monmove() - a debugmsg just popped up
    // informing player of this.
    // put them to sleep and reboot their brain.
    // they can be woken up by the player, and if their brain is fixed, great,
    // if not, they will faint again, and the NPC can be kept asleep until the bug is fixed.
    cancel_activity();
    path.clear();
    last_player_seen_pos = std::nullopt;
    last_seen_player_turn = 999;
    wanted_item_pos = tripoint_bub_ms::invalid;
    guard_pos = std::nullopt;
    goal = no_goal_point;
    fetching_item = false;
    has_new_items = true;
    worst_item_value = 0;
    mission = NPC_MISSION_NULL;
    patience = 0;
    ai_cache.danger = 0;
    ai_cache.total_danger = 0;
    ai_cache.danger_assessment = 0;
    ai_cache.target.reset();
    ai_cache.ally.reset();
    ai_cache.can_heal.clear_all();
    ai_cache.sound_alerts.clear();
    ai_cache.s_abs_pos = tripoint_abs_ms::zero;
    ai_cache.stuck = 0;
    ai_cache.guard_pos = std::nullopt;
    ai_cache.my_weapon_value = 0;
    ai_cache.friends.clear();
    ai_cache.dangerous_explosives.clear();
    ai_cache.threat_map.clear();
    ai_cache.danger_cache.reset();
    ai_cache.searched_tiles.clear();
    mind_.activity = player_activity();
    ccb::domains::character::clear_destination( *this );
    activity_helpers::clean_may_activity_occupancy_items_var( *this );
    add_effect( effect_npc_suspend, 24_hours, true, 1 );
}

void npc::die( map *here, Creature *nkiller )
{
    if( dead ) {
        // We are already dead, don't die again, note that npc::dead is
        // *only* set to true in this function!
        return;
    }
    prevent_death_reminder = false;
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() :
                                       ( here != nullptr ? here->world() : nullptr );
    cata_assert( rt != nullptr );
    if( !ccb::sim::scripting::domain_script_port( rt ).dispatch_npc_fatal( *this, nkiller ) ) {
        return;
    }
    const std::optional<bool> continue_death =
        ccb::sim::scripting::domain_script_port( rt ).invoke_npc_death_handler(
            idz.str(), identity_.lua_platform_death_mod, identity_.lua_platform_death_handler,
            *this, nkiller, ccb::sim::scripting::to_domain_point3( pos_abs() ) );
    if( continue_death && !*continue_death ) {
        return;
    }
    if( rt->events() != nullptr ) {
        rt->events()->send<event_type::character_dies>( getID() );
    }
    // Check if npc doesn't die due to EoC as a result
    if( prevent_death_reminder ) {
        prevent_death_reminder = false;
        if( !is_dead() ) {
            return;
        }
    }

    cata_assert( rt->overmaps() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    if( assigned_camp ) {
        std::optional<basecamp *> bcp = omb.find_camp( ( *assigned_camp ).xy() );
        if( bcp ) {
            ( *bcp )->remove_assignee( getID() );
        }
    }
    assigned_camp = std::nullopt;
    // Need to unboard from vehicle before dying, otherwise
    // the vehicle code cannot find us
    if( body_state_.in_vehicle ) {
        ccb::domains::maps::unboard_vehicle( *( here ),  pos_bub( *here ), true );
    }
    if( is_mounted() ) {
        monster *critter = body_state_.mounted_creature.get();
        critter->remove_effect( effect_ridden );
        critter->mounted_player = nullptr;
        critter->mounted_player_id = character_id();
    }
    // if this NPC was the only member of a micro-faction, clean it up.
    if( identity_.my_fac ) {
        if( !is_fake() && !is_hallucination() ) {
            if( identity_.my_fac->members.size() == 1 ) {
                for( const item *elem : inv_dump() ) {
                    ccb::domains::items::remove_owner( *( elem ) );
                    ccb::domains::items::remove_old_owner( *( elem ) );
                }
            }
            identity_.my_fac->remove_member( getID() );
            identity_.my_fac = nullptr;
        }
    }
    dead = true;
    if( rt->creatures() != nullptr ) {
        rt->creatures()->notify_npc_died();
    }
    omb.foreach_loaded_camp( [this]( basecamp & camp ) {
        camp.platform_retire_tasks_for_worker( *this );
    } );
    omb.platform_unregister_npc( *this );
    ccb::sim::scripting::domain_script_port( rt ).retire_npc_handle_identity( *this );
    const safe_reference<Creature> self_ref = get_safe_reference();
    Character::die( here, nkiller );
    if( !self_ref ) {
        return;
    }

    if( !quiet_death ) {
        if( is_hallucination() || lifespan_end ) {
            add_msg_if_player_sees( *this, _( "%s disappears." ), get_name().c_str() );
            return;
        }

        add_msg_if_player_sees( *this, _( "%s dies!" ), get_name() );
    }

    if( const std::optional<int> killer_id = killer != nullptr ? killer->character_stable_id() :
            std::nullopt ) {
        if( rt->events() != nullptr ) {
            rt->events()->send<event_type::character_kills_character>( character_id( *killer_id ),
                    getID(), get_name(), myclass.c_str() );
        }
    }
    cata_assert( rt->primary_character() != nullptr );
    Character &player_character = rt->player();
    if( killer == &player_character ) {
        ccb::domains::character::apply_murder_penalties( player_character,  this );
    }

    if( spawn_corpse ) {
        ccb::domains::character::place_corpse( *this,  here );
    }
}

void npc::prevent_death()
{
    marked_for_death = false;
    prevent_death_reminder = true;
    Character::prevent_death();
}

void npc::on_unload()
{
    // The overmap keeps the same shared NPC object while it is outside the
    // active map.  Retire the actor-bound handle lifetime and release only
    // the ephemeral live reservation; the durable Platform task record must
    // survive until this stable NPC id is reconciled after load.
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->overmaps() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    omb.foreach_loaded_camp( [this]( basecamp & camp ) {
        camp.platform_release_worker_reservation( *this );
    } );
    omb.platform_unregister_npc( *this );
    ccb::sim::scripting::domain_script_port( rt ).retire_npc_handle_identity( *this );
}

bool npc::npc_update_body()
{
    const time_point now = calendar::now( world() );
    if( activating || last_live_environment_update == now ) {
        return true;
    }
    const bool consecutive_turn = now - last_live_environment_update == 1_turns;
    last_live_environment_update = now;

    const bool body_tick = calendar::once_every( world(), 10_seconds );
    if( body_tick ) {
        update_body( last_updated, now );
        last_updated = now;
    }

    if( !update_live_bodytemp( body_tick, consecutive_turn ) ) {
        return false;
    }
    if( is_underwater() || has_effect( effect_wet ) ||
        has_atleast_one_wet_part() ) {
        const ccb::sim::WorldRuntime *const rt = world();
        cata_assert( rt != nullptr && rt->weather() != nullptr );
        ccb::domains::character::update_body_wetness( *this, *rt->weather()->weather_precise );
    }

    if( body_tick ) {
        reconcile_schedule();
    }
    return true;
}

static void reconcile_npc_load_position_and_camp( npc &who, map *here )
{
    who.gravity_check( here );
    if( here->has_flag( ter_furn_flag::TFLAG_UNSTABLE, who.pos_bub( *here ) ) &&
        !ccb::domains::maps::has_vehicle_floor( *( here ), who.pos_bub( *here ) ) ) {
        who.add_effect( effect_bouldering, 1_turns, true );
    } else if( who.has_effect( effect_bouldering ) ) {
        who.remove_effect( effect_bouldering );
    }
    if( here->veh_at( who.pos_abs() ).part_with_feature( VPFLAG_BOARDABLE, true ) &&
        !who.body_state().in_vehicle ) {
        ccb::domains::maps::board_vehicle( *( here ), who.pos_bub( *here ), &who );
    }
    if( who.has_effect( effect_riding ) && !who.body_state().mounted_creature ) {
        const ccb::sim::WorldRuntime *const rt = who.world() != nullptr ? who.world() :
                ( here != nullptr ? here->world() : nullptr );
        cata_assert( rt != nullptr && rt->creatures() != nullptr );
        if( const monster *const mon = rt->creatures()->creature_at<monster>( who.pos_abs() ) ) {
            who.body_state().mounted_creature = rt->creatures()->shared_from( *mon );
        } else {
            add_msg_debug( debugmode::DF_NPC,
                           "NPC is meant to be riding, though the mount is not found when %s is loaded",
                           who.disp_name() );
        }
    }
    if( who.has_trait( trait_HALLUCINATION ) ) {
        who.hallucination = true;
    }
    who.clear_bodytemp_target_environment();
    ccb::domains::character::refresh_bodytemp( who );
    ccb::domains::character::init_existing_character( who );

    const bool legacy_camp_guard = who.assigned_camp &&
                                   who.chatbin.first_topic != "TALK_FRIEND_GUARD_CAMP";
    const bool migrate_current = legacy_camp_guard && who.mission == NPC_MISSION_GUARD_ALLY;
    const bool migrate_previous = legacy_camp_guard && who.previous_mission == NPC_MISSION_GUARD_ALLY;
    if( migrate_current || migrate_previous ) {
        if( migrate_current ) {
            who.mission = NPC_MISSION_CAMP_RESIDENT;
        }
        if( migrate_previous ) {
            who.previous_mission = NPC_MISSION_CAMP_RESIDENT;
        }
        who.guard_pos = std::nullopt;
        who.clear_ai_guard_pos();
        if( who.mission != NPC_MISSION_ACTIVITY ) {
            who.goal = npc::no_goal_point;
            who.mind().omt_path.clear();
            who.path.clear();
            who.chair_pos = std::nullopt;
            who.wander_pos = std::nullopt;
            ccb::domains::character::clear_destination( who );
            who.clear_committed_goal();
            who.chatbin.first_topic = "TALK_FRIEND_CAMP_RESIDENT";
        }
    }
}

void npc::on_load( map *here )
{
    if( world() == nullptr && here != nullptr && here->world() != nullptr ) {
        bind_world( here->world() );
    }
    const safe_reference<Creature> activation_actor = get_safe_reference();
    const character_id activation_id = getID();
    const auto original_npc = [&activation_actor, activation_id]() -> npc * {
        Creature *live = activation_actor.get();
        npc *original = live != nullptr ? live->as_npc() : nullptr;
        return original != nullptr && original->getID() == activation_id ? original : nullptr;
    };
    const bool was_activating = activating;
    const on_out_of_scope restore_activating( [&original_npc, was_activating]() {
        if( npc *original = original_npc() ) {
            original->activating = was_activating;
        }
    } );
    activating = true;

    activate_npc_lifetime( *this );
    const character_action_guard lifetime( *this );

    update_ai_map_origin( *here );
    autonomy = npc_autonomy_state{};
    generate_personality_traits();

    const auto advance_effects = [&]( const time_duration & elapsed_dur ) {
        for( auto &elem : *effects ) {
            for( auto &_effect_it : elem.second ) {
                effect &e = _effect_it.second;
                const time_duration &time_left = e.get_duration();
                if( time_left > 1_turns ) {
                    e.set_duration( time_left < elapsed_dur ? 1_turns : time_left - elapsed_dur );
                }
            }
        }
    };
    const auto advance_focus = [this]( const int minutes ) {
        const int equilibrium = 1000 * ccb::domains::character::focus_equilibrium_sleepiness_cap(
                                    *this, ccb::domains::character::calc_focus_equilibrium( *this ) );
        const double focus_ratio = std::pow( 0.99, minutes );
        mind_.focus_pool =
            static_cast<int>( focus_ratio * mind_.focus_pool + ( 1 - focus_ratio ) * equilibrium );
    };

    const time_point now = calendar::now( world() );
    const time_duration dt = std::min( now - last_updated, 2_days );
    last_updated = now;
    time_point cur = now - dt;
    add_msg_debug( debugmode::DF_NPC, "on_load() by %s, dt=%d turns, activity=%s, has_dest=%s",
                   get_name(), to_turns<int>( dt ), mind_.activity ? "yes" : "no",
                   has_destination() ? "yes" : "no" );
    for( ; cur < now - 30_minutes; cur += 30_minutes + 1_turns ) {
        update_body( cur, cur + 30_minutes );
        advance_effects( 30_minutes );
        advance_focus( 30 );
    }
    for( ; cur < now - 5_minutes; cur += 5_minutes + 1_turns ) {
        update_body( cur, cur + 5_minutes );
        advance_effects( 5_minutes );
        advance_focus( 5 );
    }
    for( ; cur < now; cur += 1_turns ) {
        update_body( cur, cur + 1_turns );
        {
            const bool was_replaying = replaying_effects_on_load;
            const on_out_of_scope restore_replay( [&original_npc, was_replaying]() {
                if( npc *original = original_npc() ) {
                    original->replaying_effects_on_load = was_replaying;
                }
            } );
            replaying_effects_on_load = true;
            if( !process_effects() || !lifetime ) {
                return;
            }
        }
        if( ( cur - calendar::turn_zero ) % 1_minutes == 0_turns ) {
            ccb::domains::character::update_mental_focus( *this );
        }
    }

    if( dt > 0_turns ) {
        ccb::domains::character::process_items( *this, here );
        if( has_destination() || mind_.activity ) {
            mod_moves( to_moves<int>( dt ) );
        }
    }
    has_new_items = true;

    reconcile_npc_load_position_and_camp( *this, here );
    reconcile_schedule_on_load();
    shop_restock();

    if( !getID().is_valid() || !lifetime ) {
        return;
    }
    ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() :
                                       ( here != nullptr ? here->world() : nullptr );
    cata_assert( rt != nullptr && rt->overmaps() != nullptr );
    overmapbuffer &omb = *rt->overmaps();
    omb.platform_register_npc( *this );
    omb.reconcile_platform_camp_tasks();

    const ccb::sim::scripting::DomainCallbackArgs payload = {
        { "creature", static_cast<const Creature *>( this ) },
        { "npc", static_cast<const Character *>( this ) }
    };
    auto &script_port = ccb::sim::scripting::domain_script_port( rt );
    if( script_port.has_native_hook( "on_creature_loaded" ) ) {
        script_port.dispatch_native_hook( "on_creature_loaded", payload );
    }
    if( script_port.has_native_hook( "on_npc_loaded" ) ) {
        script_port.dispatch_native_hook( "on_npc_loaded", payload );
    }
}
