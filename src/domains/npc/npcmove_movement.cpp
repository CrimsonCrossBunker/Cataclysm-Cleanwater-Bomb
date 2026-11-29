#include "domains/movement/movement_system.h"
#include "npc_internal.h"
#include "domains/character/char_movement_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_pathfinding_ops.h"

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

    std::vector<tripoint_bub_ms> new_path = ccb::domains::maps::route( get_map(),  pos_bub(), pathfinding_target::point( p ),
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

bool npc::can_open_door( const tripoint_bub_ms &p, const bool inside ) const
{
    return !is_hallucination() && !rules.has_flag( ally_rule::avoid_doors ) &&
           get_map().open_door( *this, p, inside, true );
}

bool npc::can_move_to( const tripoint_bub_ms &p, bool no_bashing ) const
{
    map &here = get_map();

    // Allow moving into any bashable spots, but penalize them during pathing
    // Doors are not passable for hallucinations
    return( rl_dist( pos_bub(), p ) <= 1 && ccb::domains::maps::has_floor_or_water( here,  p ) &&
            !g->is_dangerous_tile( p ) &&
            ( here.passable_through( p ) || ( can_open_door( p, !here.is_outside( pos_bub() ) ) &&
                    !is_hallucination() ) ||
              ( !no_bashing && ccb::domains::maps::bash_rating( here,  smash_ability(), p ) > 0 &&
                !craft_reservation::bashing_would_break_reservation( here, *this, p ) ) )
          );
}

void npc::move_to( const tripoint_bub_ms &pt, bool no_bashing, std::set<tripoint_bub_ms> *nomove )
{
    if( has_flag( json_flag_CANNOT_MOVE ) ) {
        move_pause();
        return;
    }
    tripoint_bub_ms p = pt;
    map &here = get_map();
    const tripoint_bub_ms pos = pos_bub( here );

    const bool has_npc_try_move =
        cata::lua_platform::has_native_hook( "on_npc_try_move" );
    const bool has_character_try_move =
        cata::lua_platform::has_native_hook( "on_character_try_move" );
    if( has_npc_try_move || has_character_try_move ) {
        const monster *const mount =
            is_mounted() ? body_state_.mounted_creature.get() : nullptr;
        cata::lua_platform::native_callback_arguments payload = {
            { "npc", static_cast<const Character *>( this ) },
            {
                "from", cata::lua_platform::native_callback_point {
                    "bub_ms", tripoint_rel_ms( pos.x(), pos.y(), pos.z() )
                }
            },
            {
                "to", cata::lua_platform::native_callback_point {
                    "bub_ms", tripoint_rel_ms( p.x(), p.y(), p.z() )
                }
            },
            { "movement_mode", current_movement_mode().str() },
            { "via_ramp", false },
            { "mounted", mount != nullptr },
            { "mount", static_cast<const Creature *>( mount ) }
        };
        bool allowed = true;
        if( has_npc_try_move ) {
            const bool npc_allowed =
                cata::lua_platform::dispatch_native_hook(
                    "on_npc_try_move", payload );
            allowed = npc_allowed && allowed;
        }
        if( has_character_try_move ) {
            payload.front().name = "character";
            const bool character_allowed =
                cata::lua_platform::dispatch_native_hook(
                    "on_character_try_move", payload );
            allowed = character_allowed && allowed;
        }
        if( !allowed ) {
            return;
        }
    }

    if( sees_dangerous_field( p )
        || ( nomove != nullptr && nomove->find( p ) != nomove->end() ) ) {
        // Move to a neighbor field instead, if possible.
        // Maybe this code already exists somewhere?
        std::vector<tripoint_bub_ms> other_points = ccb::domains::maps::get_dir_circle( here,  pos, p );
        for( const tripoint_bub_ms &ot : other_points ) {
            if( could_move_onto( ot )
                && ( nomove == nullptr || nomove->find( ot ) == nomove->end() ) ) {

                p = ot;
                break;
            }
        }
    }

    body_state_.recoil = MAX_RECOIL;

    if( has_effect( effect_stunned ) || has_effect( effect_psi_stunned ) ) {
        p.x() = rng( pos.x() - 1, pos.x() + 1 );
        p.y() = rng( pos.y() - 1, pos.y() + 1 );
        p.z() = pos.z();
    }

    // nomove is used to resolve recursive invocation, so reset destination no
    // matter it was changed by stunned effect or not.
    if( nomove != nullptr && nomove->find( p ) != nomove->end() ) {
        p = pos;
    }

    // "Long steps" are allowed when crossing z-levels
    // Stairs teleport the player too
    if( rl_dist( pos, p ) > 1 && p.z() == pos.z() ) {
        // On the same level? Not so much. Something weird happened
        path.clear();
        move_pause();
    }
    creature_tracker &creatures = get_creature_tracker();
    bool attacking = false;
    if( creatures.creature_at<monster>( p ) ) {
        attacking = true;
    }
    if( !move_effects( attacking ) ) {
        mod_moves( -get_speed() );
        return;
    }

    Creature *critter = creatures.creature_at( p );
    if( critter != nullptr ) {
        if( critter == this || has_flag( json_flag_CANNOT_ATTACK ) ) { // We're just pausing!
            move_pause();
            return;
        }
        const Creature::Attitude att = attitude_to( *critter );
        if( att == Attitude::HOSTILE ) {
            if( !no_bashing ) {
                warn_about( "cant_flee", 5_turns + rng( 0, 5 ) * 1_turns );
                melee_attack( *critter, true );
            } else {
                move_pause();
            }

            return;
        }

        if( critter->capabilities().requires_prompts ) {
            if( sees( here, *critter ) ) {
                say( chat_snippets().snip_let_me_pass.translated() );
            } else {
                stumble_invis( *critter );
            }
        }

        // Let NPCs push each other when non-hostile
        // TODO: Have them attack each other when hostile
        npc *np = dynamic_cast<npc *>( critter );
        if( np != nullptr && !np->in_sleep_state() ) {
            std::unique_ptr<std::set<tripoint_bub_ms>> newnomove;
            std::set<tripoint_bub_ms> *realnomove;
            if( nomove != nullptr ) {
                realnomove = nomove;
            } else {
                // create the no-move list
                newnomove = std::make_unique<std::set<tripoint_bub_ms>>();
                realnomove = newnomove.get();
            }
            // other npcs should not try to move into this npc anymore,
            // so infinite loop can be avoided.
            realnomove->insert( pos );
            say( chat_snippets().snip_let_me_pass.translated() );
            np->move_away_from( pos, true, realnomove );
            // if we moved NPC, readjust their path, so NPCs don't jostle each other out of their activity paths.
            if( np->attitude == NPCATT_ACTIVITY ) {
                std::vector<tripoint_bub_ms> activity_route = ccb::domains::character::get_auto_move_route( *(np) );
                if( !activity_route.empty() && !np->has_destination_activity() ) {
                    tripoint_bub_ms final_destination;
                    if( mind_.destination_point ) {
                        final_destination = here.get_bub( *mind_.destination_point );
                    } else {
                        final_destination = activity_route.back();
                    }
                    np->update_path( final_destination );
                }
            }
        }

        if( critter->pos_bub( here ) == p ) {
            move_pause();
            return;
        }
    }

    // Boarding moving vehicles is fine, unboarding isn't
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

    for( const tripoint_bub_ms &pt : candidates ) {
        if( can_move_to( pt ) && g->is_empty( pt ) && !sees_dangerous_field( pt ) ) {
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
    map &here = get_map();
    for( const tripoint_bub_ms &p : here.points_in_radius( pos_bub(), 1 ) ) {
        if( nomove != nullptr && nomove->find( p ) != nomove->end() ) {
            continue;
        }

        if( p == pos_bub() ) {
            continue;
        }

        if( p == get_player_character().pos_bub() ) {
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
        } else if( ( val == best && one_in( chance ) ) && can_move_to( p, no_bash_atk ) ) {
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
    if( calendar::once_every( 1_hours ) ) {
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

    map &here = get_map();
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
