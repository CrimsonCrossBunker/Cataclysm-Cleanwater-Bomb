#include "domains/movement/movement_system.h"
#include "domains/systems/cata_assert.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/game/world_ops.h"
#include "npc_internal.h"
#include "domains/character/player_control.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "sim/scripting/domain_script_port.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_subtile.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/map/map.h"
#include "domains/creatures/monster.h"

static const efftype_id effect_bouldering( "bouldering" );
static const json_character_flag json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const bionic_id bio_soporific( "bio_soporific" );
static const efftype_id effect_cramped_space( "cramped_space" );
static const efftype_id effect_no_sight( "no_sight" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_stumbled_into_invisible( "stumbled_into_invisible" );
static const efftype_id effect_stunned( "stunned" );
static const field_type_str_id field_fd_last_known( "fd_last_known" );
static const json_character_flag json_flag_CANNOT_ATTACK( "CANNOT_ATTACK" );

bool npc::update_path( const tripoint_bub_ms &p, const bool no_bashing, bool force )
{
    if( p == pos_bub() ) {
        path.clear();
        return true;
    }

    while( !path.empty() && path[0] == pos_bub() ) {
        path.erase( path.begin() );
    }

    if( !path.empty() ) {
        const tripoint_bub_ms &last = path[path.size() - 1];
        if( last == p && ( path[0].z() != posz() || rl_dist( path[0], pos_bub() ) <= 1 ) ) {
            // Our path already leads to that point, no need to recalculate
            return true;
        }
    }

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    std::vector<tripoint_bub_ms> new_path = ccb::domains::maps::route( here, pos_bub(),
                                            pathfinding_target::point( p ),
                                            get_pathfinding_settings( no_bashing ),
                                            get_path_avoid() );
    if( new_path.empty() ) {
        if( !ai_cache.sound_alerts.empty() ) {
            ai_cache.sound_alerts.erase( ai_cache.sound_alerts.begin() );
            add_msg_debug( debugmode::DF_NPC, "failed to path to sound alert %s->%s",
                           pos_bub().to_string_writable(), p.to_string_writable() );
        }
        add_msg_debug( debugmode::DF_NPC, "Failed to path %s->%s",
                       pos_bub().to_string_writable(), p.to_string_writable() );
    }

    while( !new_path.empty() && new_path[0] == pos_bub() ) {
        new_path.erase( new_path.begin() );
    }

    if( !new_path.empty() || force ) {
        path = std::move( new_path );
        return true;
    }

    return false;
}

static bool can_npc_open_subtile_door( const npc &who, const map &here,
                                       const tripoint_bub_ms &pos, const tripoint_bub_ms &p )
{
    if( pos.z() != p.z() ) {
        return false;
    }
    const optional_vpart_position vp_from = here.veh_at( pos );
    const optional_vpart_position vp_to = here.veh_at( p );
    if( !( ( vp_from && vp_from->vehicle().is_subtile() ) ||
           ( vp_to && vp_to->vehicle().is_subtile() ) ||
           who.body_state().in_vehicle ||
           ccb::domains::vehicles::subtile::has_nearby_subtile_boundary( here, pos, p ) ) ) {
        return false;
    }
    ccb::domains::vehicles::subtile::step_actor_ctx ctx;
    ctx.ch = &who;
    ctx.allow_interior_slide = false;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = false;
    const ccb::domains::vehicles::subtile::subtile_step_plan plan =
        ccb::domains::vehicles::subtile::evaluate_vehicle_step( here, pos, p, ctx );
    if( plan.verdict != ccb::domains::vehicles::subtile::step_verdict::blocked_door ||
        plan.target_vehicle == nullptr || plan.blocker_part_idx < 0 ||
        plan.blocker_part_idx >= plan.target_vehicle->part_count() ) {
        return false;
    }
    const vehicle_part &dvp = plan.target_vehicle->part( plan.blocker_part_idx );
    const bool outside = plan.target_vehicle->find_passenger_part( who ) < 0;
    return !dvp.locked && ( !outside || !dvp.info().has_flag( "OPENCLOSE_INSIDE" ) );
}

static std::optional<bool> evaluate_npc_subtile_move( const npc &who, map &here,
        const tripoint_bub_ms &pos, const tripoint_bub_ms &p, const bool no_bashing )
{
    if( pos.z() != p.z() ) {
        return std::nullopt;
    }
    const optional_vpart_position vp_from = here.veh_at( pos );
    const optional_vpart_position vp_to = here.veh_at( p );
    if( !( ( vp_from && vp_from->vehicle().is_subtile() ) ||
           ( vp_to && vp_to->vehicle().is_subtile() ) ||
           who.body_state().in_vehicle ||
           ccb::domains::vehicles::subtile::has_nearby_subtile_boundary( here, pos, p ) ) ) {
        return std::nullopt;
    }
    ccb::domains::vehicles::subtile::step_actor_ctx ctx;
    ctx.ch = &who;
    ctx.allow_interior_slide = false;
    ctx.allow_threshold_step = true;
    ctx.assume_inside_if_on_boardable = false;
    const ccb::domains::vehicles::subtile::subtile_step_plan plan =
        ccb::domains::vehicles::subtile::evaluate_vehicle_step( here, pos, p, ctx );
    if( plan.verdict == ccb::domains::vehicles::subtile::step_verdict::clear ) {
        if( plan.target_part_idx >= 0 || plan.is_threshold_step ) {
            const bool floor_ok = plan.target_part_idx >= 0 || here.passable_ter_furn( p );
            return floor_ok && !ccb::domains::maps::impassable_field_at( here, p );
        }
        return std::nullopt;
    }
    if( plan.verdict == ccb::domains::vehicles::subtile::step_verdict::blocked_door &&
        who.can_open_door( p, !here.is_outside( pos ) ) && !who.is_hallucination() ) {
        return true;
    }
    if( !no_bashing && plan.target_vehicle != nullptr && plan.blocker_part_idx >= 0 &&
        plan.blocker_part_idx < plan.target_vehicle->part_count() ) {
        const tripoint_bub_ms bash_pos =
            plan.target_vehicle->bub_part_pos( here, plan.blocker_part_idx );
        return ccb::domains::maps::bash_rating( here, who.smash_ability(), bash_pos ) > 0 &&
               !craft_reservation::bashing_would_break_reservation( here, who, bash_pos );
    }
    return false;
}

bool npc::can_open_door( const tripoint_bub_ms &p, const bool inside ) const
{
    if( is_hallucination() || rules.has_flag( ally_rule::avoid_doors ) ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    if( can_npc_open_subtile_door( *this, here, pos_bub( here ), p ) ) {
        return true;
    }
    return here.open_door( *this, p, inside, true );
}

bool npc::can_move_to( const tripoint_bub_ms &p, bool no_bashing ) const
{
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    const tripoint_bub_ms pos = pos_bub( here );

    if( rl_dist( pos, p ) > 1 || ccb::domains::game::is_dangerous_tile( *rt, p ) ) {
        return false;
    }
    if( const std::optional<bool> subtile_ok =
            evaluate_npc_subtile_move( *this, here, pos, p, no_bashing ) ) {
        return *subtile_ok;
    }

    // Allow moving into any bashable spots, but penalize them during pathing
    // Doors are not passable for hallucinations
    return( ccb::domains::maps::has_floor_or_water( here,  p ) &&
            ( here.passable_through( p ) || ( can_open_door( p, !here.is_outside( pos ) ) &&
                    !is_hallucination() ) ||
              ( !no_bashing && ccb::domains::maps::bash_rating( here,  smash_ability(), p ) > 0 &&
                !craft_reservation::bashing_would_break_reservation( here, *this, p ) ) )
          );
}

static bool dispatch_npc_try_move_hooks( const npc &who, const tripoint_bub_ms &pos,
        const tripoint_bub_ms &p )
{
    const ccb::sim::WorldRuntime *const rt = who.world();
    auto &script_port = ccb::sim::scripting::domain_script_port( rt );
    const bool has_npc_try_move = script_port.has_native_hook( "on_npc_try_move" );
    const bool has_character_try_move = script_port.has_native_hook( "on_character_try_move" );
    if( !has_npc_try_move && !has_character_try_move ) {
        return true;
    }
    const monster *const mount = who.is_mounted() ? who.body_state().mounted_creature.get() : nullptr;
    ccb::sim::scripting::DomainCallbackArgs payload = {
        { "npc", static_cast<const Character *>( &who ) },
        { "from", ccb::sim::scripting::DomainCallbackPoint { "bub_ms", tripoint_rel_ms( pos.x(), pos.y(), pos.z() ) } },
        { "to", ccb::sim::scripting::DomainCallbackPoint { "bub_ms", tripoint_rel_ms( p.x(), p.y(), p.z() ) } },
        { "movement_mode", who.current_movement_mode().str() },
        { "via_ramp", false },
        { "mounted", mount != nullptr },
        { "mount", static_cast<const Creature *>( mount ) }
    };
    bool allowed = true;
    if( has_npc_try_move ) {
        allowed = script_port.dispatch_native_hook( "on_npc_try_move", payload ) && allowed;
    }
    if( has_character_try_move ) {
        payload.front().name = "character";
        allowed = script_port.dispatch_native_hook( "on_character_try_move", payload ) && allowed;
    }
    return allowed;
}

static bool handle_npc_move_collision( npc &who, const map &here, const tripoint_bub_ms &pos,
                                       const tripoint_bub_ms &p, Creature &critter,
                                       const bool no_bashing, std::set<tripoint_bub_ms> *nomove )
{
    if( &critter == &who || who.has_flag( json_flag_CANNOT_ATTACK ) ) {
        who.move_pause();
        return true;
    }
    if( who.attitude_to( critter ) == Creature::Attitude::HOSTILE ) {
        if( pos.z() == p.z() &&
            ccb::domains::vehicles::subtile::is_melee_blocked_by_vehicle(
                here, pos, p, &critter, &who ) ) {
            who.move_pause();
            return true;
        }
        if( !no_bashing ) {
            who.warn_about( "cant_flee", 5_turns + ccb::sim::random::range( who.world(),  0, 5 ) * 1_turns );
            who.melee_attack( critter, true );
        } else {
            who.move_pause();
        }
        return true;
    }
    const ccb::sim::WorldRuntime *const rt = critter.world() != nullptr ? critter.world() :
            ( who.world() != nullptr ? who.world() : here.world() );
    if( rt != nullptr && rt->controls() != nullptr && rt->controls()->controlled( critter ) ) {
        if( who.sees( here, critter ) ) {
            who.say( who.chat_snippets().snip_let_me_pass.translated() );
        } else {
            who.stumble_invis( critter );
        }
    }
    if( npc *np = dynamic_cast<npc *>( &critter ); np != nullptr && !np->in_sleep_state() ) {
        std::unique_ptr<std::set<tripoint_bub_ms>> newnomove;
        std::set<tripoint_bub_ms> *realnomove = nomove;
        if( realnomove == nullptr ) {
            newnomove = std::make_unique<std::set<tripoint_bub_ms>>();
            realnomove = newnomove.get();
        }
        realnomove->insert( pos );
        who.say( who.chat_snippets().snip_let_me_pass.translated() );
        np->move_away_from( pos, true, realnomove );
        if( np->get_attitude() == NPCATT_ACTIVITY ) {
            const std::vector<tripoint_bub_ms> activity_route =
                ccb::domains::character::get_auto_move_route( *np );
            if( !activity_route.empty() && !ccb::domains::character::has_destination_activity( *np ) ) {
                const tripoint_bub_ms final_destination = who.mind().destination_point
                        ? here.get_bub( *who.mind().destination_point )
                        : activity_route.back();
                np->update_path( final_destination );
            }
        }
    }
    if( critter.pos_bub( here ) == p ) {
        who.move_pause();
        return true;
    }
    return false;
}

void npc::move_to( const tripoint_bub_ms &pt, bool no_bashing, std::set<tripoint_bub_ms> *nomove )
{
    if( has_flag( json_flag_CANNOT_MOVE ) ) {
        move_pause();
        return;
    }
    tripoint_bub_ms p = pt;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr && rt->creatures() != nullptr );
    map &here = rt->current_map();
    const tripoint_bub_ms pos = pos_bub( here );
    if( !dispatch_npc_try_move_hooks( *this, pos, p ) ) {
        return;
    }

    if( sees_dangerous_field( p ) || ( nomove != nullptr && nomove->find( p ) != nomove->end() ) ) {
        for( const tripoint_bub_ms &ot : ccb::domains::maps::get_dir_circle( here, pos, p ) ) {
            if( could_move_onto( ot ) && ( nomove == nullptr || nomove->find( ot ) == nomove->end() ) ) {
                p = ot;
                break;
            }
        }
    }

    body_state_.recoil = MAX_RECOIL;
    if( has_effect( effect_stunned ) || has_effect( effect_psi_stunned ) ) {
        p.x() = ccb::sim::random::range( here.world(),  pos.x() - 1, pos.x() + 1 );
        p.y() = ccb::sim::random::range( here.world(),  pos.y() - 1, pos.y() + 1 );
        p.z() = pos.z();
    }
    if( nomove != nullptr && nomove->find( p ) != nomove->end() ) {
        p = pos;
    }
    if( rl_dist( pos, p ) > 1 && p.z() == pos.z() ) {
        path.clear();
        move_pause();
    }

    creature_tracker &creatures = *rt->creatures();
    const bool attacking = creatures.creature_at<monster>( p ) != nullptr;
    if( !move_effects( attacking ) ) {
        mod_moves( -get_speed() );
        return;
    }

    if( Creature *critter = creatures.creature_at( p ); critter != nullptr &&
        handle_npc_move_collision( *this, here, pos, p, *critter, no_bashing, nomove ) ) {
        return;
    }

    if( const optional_vpart_position vp = here.veh_at( pos ) ) {
        const optional_vpart_position ovp = here.veh_at( p );
        if( vp->vehicle().is_moving() &&
            ( veh_pointer_or_null( ovp ) != veh_pointer_or_null( vp ) ||
              !ovp.part_with_feature( VPFLAG_BOARDABLE, true ) ) ) {
            move_pause();
            return;
        }
    }

    bool aborted = false;
    ccb::domains::movement::default_movement_system().execute_npc_step(
        *this, here, p, tripoint_bub_ms( pt ), no_bashing, aborted );
    ( void )aborted;
}


void npc::move_to_next()
{
    while( !path.empty() && pos_bub() == path[0] ) {
        path.erase( path.begin() );
    }

    if( path.empty() ) {
        add_msg_debug( debugmode::DF_NPC, "npc::move_to_next() called with an empty path or path "
                       "containing only current position" );
        move_pause();
        return;
    }

    move_to( path[0] );
    if( !path.empty() && pos_bub() == path[0] ) { // Move was successful
        path.erase( path.begin() );
    }
}

void npc::avoid_friendly_fire()
{
    // TODO: To parameter
    const tripoint_bub_ms tar = current_target()->pos_bub();
    // Calculate center of weight of friends and move away from that
    std::vector<tripoint_bub_ms> fr_pts;
    fr_pts.reserve( ai_cache.friends.size() );
    for( const auto &fr : ai_cache.friends ) {
        if( shared_ptr_fast<Creature> fr_p = fr.lock() ) {
            fr_pts.push_back( fr_p->pos_bub() );
        }
    }

    const tripoint_bub_ms center = fr_pts.empty() ? pos_bub() : midpoint_round_to_nearest( fr_pts );

    std::vector<tripoint_bub_ms> candidates = closest_points_first( pos_bub(), 1, 1 );
    std::sort( candidates.begin(), candidates.end(),
    [&tar, &center]( const tripoint_bub_ms & l, const tripoint_bub_ms & r ) {
        return ( rl_dist( l, tar ) - rl_dist( l, center ) ) <
               ( rl_dist( r, tar ) - rl_dist( r, center ) );
    } );

    ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr );
    for( const tripoint_bub_ms &pt : candidates ) {
        if( can_move_to( pt ) && ccb::domains::game::is_empty( *rt, pt ) &&
            !sees_dangerous_field( pt ) ) {
            move_to( pt );
            return;
        }
    }

    /* If we're still in the function at this point, maneuvering can't help us. So,
     * might as well address some needs.
     * We pass a <danger> value of NPC_DANGER_VERY_LOW + 1 so that we won't start
     * eating food (or, god help us, sleeping).
     */
    npc_action action = address_needs( NPC_DANGER_VERY_LOW + 1 );
    if( action == npc_undecided ) {
        move_pause();
    }
    execute_action( action );
}

void npc::escape_explosion()
{
    if( ai_cache.dangerous_explosives.empty() ) {
        return;
    }

    warn_about( "explosion", 1_minutes );

    move_away_from( ai_cache.dangerous_explosives, true );
}

void npc::move_away_from( const tripoint_bub_ms &pt, bool no_bash_atk,
                          std::set<tripoint_bub_ms> *nomove )
{
    tripoint_bub_ms best_pos = pos_bub();
    int best = -1;
    int chance = 2;
    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr &&
                 rt->primary_character() != nullptr );
    map &here = rt->current_map();
    for( const tripoint_bub_ms &p : here.points_in_radius( pos_bub(), 1 ) ) {
        if( nomove != nullptr && nomove->find( p ) != nomove->end() ) {
            continue;
        }

        if( p == pos_bub() ) {
            continue;
        }

        if( p == rt->player().pos_bub() ) {
            continue;
        }

        const int cost = ccb::domains::maps::combined_movecost( here,  pos_bub(), p );
        if( cost <= 0 ) {
            continue;
        }

        const int dst = std::abs( p.x() - pt.x() ) + std::abs( p.y() - pt.y() ) + std::abs(
                            p.z() - pt.z() );
        const int val = dst * 1000 / cost;
        if( val > best && can_move_to( p, no_bash_atk ) ) {
            best_pos = p;
            best = val;
            chance = 2;
        } else if( ( val == best && ccb::sim::random::chance( here.world(),  chance ) ) &&
                   can_move_to( p, no_bash_atk ) ) {
            best_pos = p;
            best = val;
            chance++;
        }
    }

    move_to( best_pos, no_bash_atk, nomove );
}

static const bionic_id bio_leukocyte( "bio_leukocyte" );
static const bionic_id bio_plutfilter( "bio_plutfilter" );

static const std::vector<bionic_id> health_cbms = { {
        bio_leukocyte,
        bio_plutfilter
    }
};

void npc::move_pause()

{
    // make sure we're using the best weapon
    if( calendar::once_every( world(), 1_hours ) ) {
        deactivate_bionic_by_id( bio_soporific );
        for( const bionic_id &bio_id : health_cbms ) {
            activate_bionic_by_id( bio_id );
        }
        if( wield_better_weapon() ) {
            return;
        }
    }
    ccb::domains::character::pause( *this );
}

void npc::move_away_from( const std::vector<sphere> &spheres, bool no_bashing )
{
    if( spheres.empty() ) {
        return;
    }

    tripoint_bub_ms minp( pos_bub() );
    tripoint_bub_ms maxp( pos_bub() );

    for( const sphere &elem : spheres ) {
        minp.x() = std::min( minp.x(), elem.center.x - elem.radius );
        minp.y() = std::min( minp.y(), elem.center.y - elem.radius );
        maxp.x() = std::max( maxp.x(), elem.center.x + elem.radius );
        maxp.y() = std::max( maxp.y(), elem.center.y + elem.radius );
    }

    const tripoint_range<tripoint_bub_ms> range( minp, maxp );

    std::vector<tripoint_bub_ms> escape_points;

    const ccb::sim::WorldRuntime *const rt = world();
    cata_assert( rt != nullptr && rt->active_map_context() != nullptr );
    map &here = rt->current_map();
    std::copy_if( range.begin(), range.end(), std::back_inserter( escape_points ),
    [&here]( const tripoint_bub_ms & elem ) {
        return here.passable( elem ) && ccb::domains::maps::has_floor_or_water( here,  elem );
    } );

    cata::sort_by_rating( escape_points.begin(),
    escape_points.end(), [&]( const tripoint_bub_ms & elem ) {
        const int danger = std::accumulate( spheres.begin(), spheres.end(), 0,
        [&]( const int sum, const sphere & s ) {
            return sum + std::max( s.radius - rl_dist( elem.raw(), s.center ), 0 );
        } );

        const int distance = rl_dist( pos_bub(), elem );
        const int move_cost = here.move_cost( elem );

        return std::make_tuple( danger, distance, move_cost );
    } );

    for( const tripoint_bub_ms &elem : escape_points ) {
        update_path( elem, no_bashing );

        if( elem == pos_bub() || !path.empty() ) {
            break;
        }
    }

    if( !path.empty() ) {
        move_to_next();
    } else {
        move_pause();
    }
}
