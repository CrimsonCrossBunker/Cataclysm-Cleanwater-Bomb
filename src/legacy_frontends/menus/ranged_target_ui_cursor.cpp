#include "legacy_frontends/menus/ranged_target_ui_internal.h"
#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "domains/npc/npc.h"
#include "activities/actor_defs_combat_tech.h"
#include "legacy_frontends/tileset_bridge.h"

static const trap_str_id tr_practice_target( "tr_practice_target" );
static const trap_str_id tr_target_spinner( "tr_target_spinner" );

namespace ccb::internal::combat_split
{

bool target_ui::select_sweep()
{
    sweep_start = dst;
    const auto initial_trajectory = traj;
    const tripoint_bub_ms start = dst;
    on_out_of_scope restore( [&]() {
        sweep_start.reset();
        selecting_sweep_speed = false;
        set_cursor_pos( start );
        traj = initial_trajectory;
    } );

    while( true ) {
        g->invalidate_main_ui_adaptor();
        ccb::sim::prompts::redraw_combat_ui();
        const std::string action = ctxt.handle_input();
        bool skip_redraw = false;
        if( action == "QUIT" ) {
            return false;
        }
        if( handle_cursor_movement( action, skip_redraw ) ) {
            continue;
        }
        if( action == "FIRE" && status == Status::Good &&
            firearm_sweep{ start, dst, 2 }.duration( src ) > 0.0 ) {
            break;
        }
    }

    const tripoint_bub_ms end = dst;
    selecting_sweep_speed = true;
    burst_ctxt = input_context( "TARGET" );
    burst_ctxt.register_action( "QUIT" );
    burst_ctxt.register_action( "HELP_KEYBINDINGS" );
    for( const auto &preset : burst_presets ) {
        burst_ctxt.register_action( preset.first );
    }
    while( true ) {
        g->invalidate_main_ui_adaptor();
        ccb::sim::prompts::redraw_combat_ui();
        const std::string action = burst_ctxt.handle_input();
        if( action == "QUIT" ) {
            return false;
        }
        for( int i = 0; i < 3; ++i ) {
            if( action != burst_presets[i].first ) {
                continue;
            }
            const firearm_sweep sweep{ start, end, i + 1 };
            bool friendly = false;
            for( const Creature &critter : g->all_creatures() ) {
                const tripoint_bub_ms pos = critter.pos_bub();
                if( &critter != you && !critter.is_dead_state() && pl_sees( critter ) &&
                    dist_fn( pos ) <= range && you->attitude_to( critter ) != Creature::Attitude::HOSTILE &&
                    sweep.contains( src, pos, M_PI / 4.0 ) ) {
                    friendly = true;
                    break;
                }
            }
            if( friendly && !ccb::sim::prompts::confirm_combat_yn(
                    "ranged::sweep_friendly",
                    _( "Sweep through a non-hostile creature's line of fire?" ) ) ) {
                continue;
            }
            selected_sweep = sweep;
            return true;
        }
    }
}

int target_ui::select_burst_rounds()
{
    burst_rounds = min_firearm_burst_rounds;
    on_out_of_scope reset( [&]() {
        burst_rounds = 0;
    } );
    burst_ctxt = input_context( "TARGET" );
    burst_ctxt.register_action( "FIRE" );
    burst_ctxt.register_action( "AIM" );
    burst_ctxt.register_action( "QUIT" );
    burst_ctxt.register_action( "HELP_KEYBINDINGS" );
    for( const auto &preset : burst_presets ) {
        burst_ctxt.register_action( preset.first );
    }

    for( ;; ) {
        g->invalidate_main_ui_adaptor();
        ccb::sim::prompts::redraw_combat_ui();
        const std::string action = burst_ctxt.handle_input();
        if( action == "QUIT" ) {
            return 0;
        }
        if( action == "AIM" ) {
            burst_rounds = std::min( burst_rounds + 1, max_firearm_burst_rounds );
        } else if( action == "FIRE" ) {
            return burst_rounds;
        } else {
            for( const auto &[preset, rounds] : burst_presets ) {
                if( action == preset ) {
                    return rounds;
                }
            }
        }
    }
}

bool target_ui::handle_cursor_movement( const std::string &action, bool &skip_redraw )
{
    std::optional < tripoint_bub_ms > mouse_pos;
    const auto shift_view_or_cursor = [this]( const tripoint_rel_ms & delta ) {
        if( this->shifting_view ) {
            this->set_view_offset( this->you->mind().view_offset + delta );
        } else {
            this->set_cursor_pos( dst + delta );
        }
    };

    if( action == "MOUSE_MOVE" || action == "TIMEOUT" ) {
        // Shift pos and/or view via edge scrolling
        tripoint_rel_ms edge_scroll = g->mouse_edge_scrolling_terrain( ctxt );
        if( edge_scroll == tripoint_rel_ms::zero ) {
            skip_redraw = !ccb::legacy_frontends::has_gliding_or_shake_anim_bridge();
        } else {
            if( action == "MOUSE_MOVE" ) {
                edge_scroll.raw() *= 2; // TODO: Make *= etc. available to relative coordinates.
            }
            if( snap_to_target ) {
                set_cursor_pos( dst + edge_scroll );
            } else {
                set_view_offset( you->mind().view_offset + edge_scroll );
            }
        }
    } else if( const std::optional < tripoint_rel_ms > delta = ctxt.get_direction_rel_ms( action ) ) {
        // Shift view/cursor with directional keys
        shift_view_or_cursor( delta.value() );
    } else if( action == "SELECT" &&
               ( mouse_pos = ccb::legacy_frontends::menus::get_terrain_mouse_coordinates(
                                 *g, ctxt, g->ter_view_p.raw().xy() ) ) ) {
        // Set pos by clicking with mouse
        mouse_pos->z() = you->posz() + you->mind().view_offset.z();
        set_cursor_pos( *mouse_pos );
    } else if( action == "LEVEL_UP" || action == "LEVEL_DOWN" ) {
        // Shift view/cursor up/down one z level
        tripoint_rel_ms delta = tripoint_rel_ms(
                                    0,
                                    0,
                                    action == "LEVEL_UP" ? 1 : -1
                                );
        shift_view_or_cursor( delta );
    } else if( action == "NEXT_TARGET" ) {
        cycle_targets( 1 );
    } else if( action == "PREV_TARGET" ) {
        cycle_targets( -1 );
    } else if( action == "CENTER" ) {
        if( shifting_view ) {
            set_view_offset( src - you->pos_bub() );
        } else {
            set_cursor_pos( src );
        }
    } else {
        return false;
    }

    return true;
}

bool target_ui::compute_target_z_and_trajectory( const tripoint_bub_ms &new_pos,
        tripoint_bub_ms &valid_pos, std::vector<tripoint_bub_ms> &new_traj )
{
    map &here = get_map();
    if( new_pos == src ) {
        new_traj.push_back( src );
        return true;
    }
    const int vertical_range = std::min( range, ccb::domains::maps::observer_z_range( here, *you ) );
    valid_pos.z() = clamp( valid_pos.z(), src.z() - vertical_range, src.z() + vertical_range );
    if( mode == TargetMode::Reach && src.z() != valid_pos.z() ) {
        int vert_reach = relevant ? ccb::domains::items::current_reach_range( *relevant, *you ).second :
                         ccb::domains::items::current_reach_range( null_item_reference(), *you ).second;
        const int horiz_reach = relevant ? ccb::domains::items::reach_range( *relevant, *you ).first :
                                ccb::domains::items::reach_range( null_item_reference(), *you ).first;
        if( horiz_reach > 1 && vert_reach < 1 ) {
            vert_reach = 1;
        }
        if( std::abs( src.z() - valid_pos.z() ) > vert_reach ) {
            return false;
        }
    }
    const int previous_origin = here.z_origin();
    if( !here.ensure_z_in_window( valid_pos ) ) {
        return false;
    }
    if( here.z_origin() != previous_origin ) {
        ccb::domains::maps::build_map_cache(
            here, ccb::domains::maps::observer_position( here, *you ).z() );
    }
    new_traj = ccb::domains::maps::find_clear_path( here, src, valid_pos );
    if( range == 1 ) {
        if( square_dist( src, valid_pos ) > 1 ) {
            valid_pos = new_traj[0];
        }
        return true;
    }
    if( !trigdist ) {
        const tripoint_rel_ms delta = valid_pos - src;
        valid_pos = src + tripoint(
                        clamp( delta.x(), -range, range ),
                        clamp( delta.y(), -range, range ),
                        clamp( delta.z(), -range, range ) );
        return true;
    }
    if( dist_fn( valid_pos ) > range ) {
        for( size_t i = new_traj.size(); i > 0; i-- ) {
            if( dist_fn( new_traj[i - 1] ) <= range ) {
                valid_pos = new_traj[i - 1];
                break;
            }
        }
        if( dist_fn( valid_pos ) > range ) {
            debugmsg( "Exceeded allowed range!" );
            valid_pos = src;
        }
    }
    return true;
}

void target_ui::update_cursor_facing_and_cache()
{
    const point_rel_ms d( dst.xy() - src.xy() );
    if( !g->is_tileset_isometric() ) {
        if( d.x() > 0 ) {
            you->facing = FacingDirection::RIGHT;
        } else if( d.x() < 0 ) {
            you->facing = FacingDirection::LEFT;
        }
    } else {
        if( d.x() >= 0 && d.y() >= 0 ) {
            you->facing = FacingDirection::RIGHT;
        }
        if( d.y() <= 0 && d.x() <= 0 ) {
            you->facing = FacingDirection::LEFT;
        }
    }
    if( src == dst ) {
        dst_critter = nullptr;
        dst_veh = nullptr;
        return;
    }
    map &here = get_map();
    if( targeting_Mode != LegalTargets::Vehicles ) {
        Creature *cr = get_creature_tracker().creature_at( dst, true );
        if( cr && pl_sees( *cr ) ) {
            dst_critter = cr;
            dst_veh = nullptr;
            return;
        }
        dst_critter = nullptr;
    }
    if( targeting_Mode != LegalTargets::Creatures ) {
        optional_vpart_position ovp = here.veh_at( dst );
        dst_veh = ( ovp.has_value() && pl_sees( ovp ) ) ? &ovp.value().vehicle() : nullptr;
        if( targeting_Mode == LegalTargets::Vehicles ) {
            return;
        }
        dst_critter = nullptr;
    } else {
        dst_veh = nullptr;
    }
}

void target_ui::update_spell_aoe_for_cursor()
{
    switch( casting->shape() ) {
        case spell_shape::blast:
            spell_aoe = spell_effect::spell_effect_blast(
                            spell_effect::override_parameters( *casting, get_player_character() ), src, dst );
            break;
        case spell_shape::cone:
            spell_aoe = spell_effect::spell_effect_cone(
                            spell_effect::override_parameters( *casting, get_player_character() ), src, dst );
            break;
        case spell_shape::line:
            spell_aoe = spell_effect::spell_effect_line(
                            spell_effect::override_parameters( *casting, get_player_character() ), src, dst );
            break;
        default:
            spell_aoe.clear();
            debugmsg( "%s does not have valid spell shape", casting->id().str() );
            break;
    }
}

bool target_ui::set_cursor_pos( const tripoint_bub_ms &new_pos )
{
    if( dst == new_pos || ( status == Status::OutOfAmmo && new_pos != src ) ) {
        return false;
    }
    if( sweeping && new_pos.z() != src.z() ) {
        return false;
    }

    std::vector<tripoint_bub_ms> new_traj;
    tripoint_bub_ms valid_pos = new_pos;
    if( !compute_target_z_and_trajectory( new_pos, valid_pos, new_traj ) ) {
        return false;
    }
    if( valid_pos == dst ) {
        return false;
    }

    map &here = get_map();
    dst = valid_pos;
    traj = ( new_pos == valid_pos ) ?
           std::move( new_traj ) :
           ccb::domains::maps::find_clear_path( here, src, dst );

    if( snap_to_target ) {
        set_view_offset( dst - you->pos_bub() );
    }
    update_cursor_facing_and_cache();

    if( mode == TargetMode::Fire ) {
        recalc_aim_turning_penalty();
    } else if( mode == TargetMode::Spell ) {
        update_spell_aoe_for_cursor();
    } else if( mode == TargetMode::Turrets ) {
        update_turrets_in_range();
    }
    update_status();
    return true;
}

void target_ui::on_range_ammo_changed()
{
    update_status();
    update_target_list();
}

void target_ui::update_target_list()
{
    if( range == 0 ) {
        targets.clear();
        return;
    }

    // Get targets in range and sort them by distance (targets[0] is the closest)
    if( targeting_Mode == LegalTargets::Both || targeting_Mode == LegalTargets::Vehicles ) {
        for( vehicle *target : ccb::domains::character::get_visible_vehicles( *( you ),  range ) ) {
            targets.push_back( target->pos_bub( get_map() ) );
        }
    }
    if( targeting_Mode == LegalTargets::Both || targeting_Mode == LegalTargets::Creatures ) {
        for( Creature *target : ccb::domains::character::get_targetable_creatures( *( you ),  range,
                mode == TargetMode::Reach ) ) {
            targets.push_back( target->pos_bub() );
        }
    }
    // Sort hostile creatures first, then by distance within each group.
    creature_tracker &creatures = get_creature_tracker();
    std::sort( targets.begin(), targets.end(), [&]( const tripoint_bub_ms lhs,
    const tripoint_bub_ms rhs ) {
        const Creature *cl = creatures.creature_at( lhs, true );
        const Creature *cr = creatures.creature_at( rhs, true );
        const bool lhs_hostile = cl && cl->attitude_to( *you ) == Creature::Attitude::HOSTILE;
        const bool rhs_hostile = cr && cr->attitude_to( *you ) == Creature::Attitude::HOSTILE;
        if( lhs_hostile != rhs_hostile ) {
            return lhs_hostile;
        }
        return rl_dist_exact( lhs, src ) < rl_dist_exact( rhs, src );
    } );
}

tripoint_bub_ms target_ui::choose_initial_target()
{
    map &here = get_map();

    // Try previously targeted creature
    shared_ptr_fast < Creature > cr = you->mind().last_target.lock();
    if( cr && !cr->is_dead_state() && pl_sees( *cr ) && dist_fn( cr->pos_bub() ) <= range ) {
        return cr->pos_bub();
    }

    // Try closest creature
    if( !targets.empty() ) {
        return targets[0];
    }

    // Try closest practice/spinner target
    std::optional < tripoint_bub_ms > target_spot = find_point_closest_first( src, 0, range, [this,
    &here]( const tripoint_bub_ms & pt ) {
        return ( here.tr_at( pt ).id == tr_practice_target || here.tr_at( pt ).id == tr_target_spinner ) &&
               this->you->sees( here, pt );
    } );

    if( target_spot != std::nullopt ) {
        return *target_spot;
    }

    // We've got nothing.
    return src;
}

bool target_ui::try_reacquire_target( bool critter, tripoint_bub_ms &new_dst )
{
    if( critter ) {
        // Try to re-acquire the creature
        shared_ptr_fast < Creature > cr = you->mind().last_target.lock();
        if( cr && cr->is_dead_state() ) {
            new_dst = choose_initial_target();
            return false;
        }
        if( cr && pl_sees( *cr ) && dist_fn( cr->pos_bub() ) <= range ) {
            new_dst = cr->pos_bub();
            return true;
        }
    }

    if( !you->mind().last_target_pos.has_value() ) {
        // This shouldn't happen
        return false;
    }

    // Try to re-acquire target tile or tile where the target creature used to be
    tripoint_bub_ms local_lt = get_map().get_bub( *you->mind().last_target_pos );
    if( dist_fn( local_lt ) <= range ) {
        new_dst = local_lt;
        // Abort aiming if a creature moved in
        return !critter && !get_creature_tracker().creature_at( local_lt, true );
    }

    // We moved out of range
    return false;
}

void target_ui::update_status()
{
    std::vector < std::string > msgbuf;
    if( mode == TargetMode::Turrets && turrets_in_range.empty() ) { // NOLINT(bugprone-branch-clone)
        // None of the turrets are in range
        status = Status::OutOfRange;
    } else if( mode == TargetMode::Fire &&
               ( ccb::domains::items::firing_mode_blocked( *( relevant ),
                       ccb::domains::items::gun_get_mode_id( *( relevant ) ) ) ||
                 !gunmode_checks_common( *you, get_map(), msgbuf,
                                         ccb::domains::items::gun_current_mode( *( relevant ) ) ) ||
                 !gunmode_checks_weapon( *you, get_map(), msgbuf,
                                         ccb::domains::items::gun_current_mode( *( relevant ) ) ) )
             ) { // NOLINT(bugprone-branch-clone)
        // Selected gun mode is empty
        // TODO: it might be some other error, but that's highly unlikely to happen, so a catch-all 'Out of ammo' is fine
        status = Status::OutOfAmmo;
    } else if( mode == TargetMode::TurretManual && ( turret->query() != turret_data::status::ready ||
               !gunmode_checks_common( *you, get_map(), msgbuf,
                                       ccb::domains::items::gun_current_mode( *( relevant ) ) ) ) ) {
        status = Status::OutOfAmmo;
    } else if( ( src == dst ) && !( mode == TargetMode::Spell &&
                                    casting->is_valid_target( spell_target::self ) ) ) {
        // TODO: consider allowing targeting yourself with turrets
        status = Status::BadTarget;
    } else if( dist_fn( dst ) > range ) {
        // We're out of range. This can happen if we switch from long-ranged
        // gun mode to short-ranged. We can, of course, move the cursor into range automatically,
        // but that would be rude. Instead, wait for directional keys/etc. and *then* move the cursor.
        status = Status::OutOfRange;
    } else if( mode == TargetMode::Reach && src.z() != dst.z() &&
               !reach_z_in_range( dst ) ) {
        // CCB: only cross-z targets outside the weapon's vertical reach are
        // out of range.
        status = Status::OutOfRange;
    } else {
        status = Status::Good;
    }
}

// CCB: whether p is within the weapon's vertical reach on another z-level.
// Matches can_reach_attack and the cursor-movement check in set_cursor_pos.
bool target_ui::reach_z_in_range( const tripoint_bub_ms &p )
{
    int vert_reach = relevant ? ccb::domains::items::current_reach_range( *( relevant ),
                     *you ).second :
                     ccb::domains::items::current_reach_range( null_item_reference(),  *you ).second;
    const int horiz_reach = relevant ? ccb::domains::items::reach_range( *( relevant ),  *you ).first :
                            ccb::domains::items::reach_range( null_item_reference(),  *you ).first;
    if( horiz_reach > 1 && vert_reach < 1 ) {
        vert_reach = 1;
    }
    return std::abs( src.z() - p.z() ) <= vert_reach;
}

int target_ui::dist_fn( const tripoint_bub_ms &p ) const
{
    return static_cast < int >( std::round( rl_dist_exact( src, p ) ) );
}

void target_ui::set_last_target()
{
    map &here = get_map();

    if( !you->mind().last_target_pos.has_value() ||
        you->mind().last_target_pos.value() != here.get_abs( dst ) ) {
        you->mark_aim_cache_dirty();
    }
    you->mind().last_target_pos = here.get_abs( dst );
    if( dst_critter ) {
        you->mind().last_target = g->shared_from( *dst_critter );
    } else {
        you->mind().last_target.reset();
    }
}

bool target_ui::confirm_non_enemy_target()
{
    // Check if you are casting a spell at yourself.
    if( mode == TargetMode::Spell && ( src == dst || spell_aoe.count( src ) == 1 ) ) {
        if( !ccb::sim::prompts::confirm_combat_yn(
                "ranged::confirm_self_attack", _( "Really attack yourself?" ) ) ) {
            return false;
        }
    }
    if( targeting_Mode == LegalTargets::Vehicles ) {
        return true;
    }
    npc *const who = dynamic_cast < npc * >( dst_critter );
    if( who && !who->guaranteed_hostile() ) {
        const std::string msg = string_format( _( "Really attack %s?" ), who->get_name() );
        return ccb::sim::prompts::confirm_combat_yn(
                   "ranged::confirm_non_hostile_attack", msg );
    }
    return true;
}

bool target_ui::prompt_friendlies_in_lof()
{
    if( mode != TargetMode::Fire ) {
        debugmsg( "Not implemented" );
        return true;
    }

    std::vector < weak_ptr_fast < Creature>> in_lof = list_friendlies_in_lof();
    std::vector < Creature * > new_in_lof;
    for( const weak_ptr_fast < Creature > &cr_ptr : in_lof ) {
        bool found = false;
        Creature *cr = cr_ptr.lock().get();
        for( const weak_ptr_fast < Creature > &cr2_ptr : activity->acceptable_losses ) {
            Creature *cr2 = cr2_ptr.lock().get();
            if( cr == cr2 ) {
                found = true;
                break;
            }
        }
        if( !found ) {
            new_in_lof.push_back( cr );
        }
    }

    if( new_in_lof.empty() ) {
        return true;
    }

    std::string msg = _( "There are friendly creatures in line of fire:\n" );
    for( Creature *cr : new_in_lof ) {
        msg += "  " + cr->disp_name() + "\n";
    }
    msg += _( "Proceed with the attack?" );
    return ccb::sim::prompts::confirm_combat_yn(
               "ranged::friendlies_in_lof", msg );
}

std::vector < weak_ptr_fast < Creature>> target_ui::list_friendlies_in_lof()
{
    const map &here = get_map();

    std::vector < weak_ptr_fast < Creature>> ret;
    if( mode == TargetMode::Turrets || mode == TargetMode::Spell ) {
        debugmsg( "Not implemented" );
        return ret;
    }
    creature_tracker &creatures = get_creature_tracker();
    for( const tripoint_bub_ms &p : traj ) {
        if( p != dst && p != src ) {
            Creature *cr = creatures.creature_at( p, true );
            if( cr && you->sees( here, *cr ) ) {
                Creature::Attitude a = cr->attitude_to( *this->you );
                const bool is_non_player_char = cr->script_actor_kind() == "npc";
                if( ( is_non_player_char && a != Creature::Attitude::HOSTILE ) ||
                    ( !is_non_player_char && a == Creature::Attitude::FRIENDLY ) ) {
                    ret.emplace_back( g->shared_from( *cr ) );
                }
            }
        }
    }
    return ret;
}

void target_ui::toggle_snap_to_target()
{
    shifting_view = false;
    if( snap_to_target ) {
        // Keep current view offset
    } else {
        set_view_offset( dst - you->pos_bub() );
    }
    snap_to_target = !snap_to_target;
}

void target_ui::cycle_targets( int direction )
{
    if( targets.empty() ) {
        // Nothing to cycle
        return;
    }

    tripoint_bub_ms dst_pos;
    if( dst_critter ) {
        dst_pos = dst_critter->pos_bub();
    } else if( dst_veh ) {
        dst_pos = dst_veh->pos_bub( get_map() );
    }
    if( dst_critter || dst_veh ) {
        auto t = std::find( targets.begin(), targets.end(), dst_pos );
        size_t new_target = 0;
        if( t != targets.end() ) {
            size_t idx = std::distance( targets.begin(), t );
            new_target = ( idx + targets.size() + direction ) % targets.size();
            set_cursor_pos( targets[new_target] );
            return;
        }
    }

    // There is either no creature under the cursor or the player can't see it.
    // Use the closest/farthest target in this case
    if( direction == 1 ) {
        set_cursor_pos( targets.front() );
    } else {
        set_cursor_pos( targets.back() );
    }
}

void target_ui::set_view_offset( const tripoint_rel_ms &new_offset ) const
{
    map &here = get_map();
    const int desired_z = you->posz() + new_offset.z();
    const int vertical_range = ccb::domains::maps::observer_z_range( here, *you );
    const int target_z = clamp( desired_z, src.z() - vertical_range, src.z() + vertical_range );
    const int previous_origin = here.z_origin();
    if( !here.ensure_z_in_window( tripoint_bub_ms( you->pos_bub( here ).xy() + new_offset.xy(),
                                  target_z ) ) ) {
        return;
    }
    if( here.z_origin() != previous_origin ) {
        ccb::domains::maps::build_map_cache(
            here, ccb::domains::maps::observer_position( here, *you ).z() );
    }
    tripoint_rel_ms new_( new_offset.xy(), target_z - you->posz() );
    const bool changed_z = you->mind().view_offset.z() != new_.z();
    you->mind().view_offset = new_;
    if( changed_z ) {
        here.invalidate_map_cache( target_z );
    }
}

void target_ui::update_turrets_in_range()
{
    map &here = get_map();

    turrets_in_range.clear();
    for( vehicle_part *t : *vturrets ) {
        turret_data td = ccb::domains::vehicles::interaction::turret_query( *( veh ),  *t );
        if( td.in_range( here.get_abs( dst ) ) ) {
            tripoint_bub_ms src = veh->bub_part_pos( here, *t );
            turrets_in_range.push_back( {t, line_to( src, dst )} );
        }
    }
}


int target_ui::get_dist( const tripoint_bub_ms &p ) const
{
    return dist_fn( p );
}


void target_ui::on_target_accepted( bool harmful ) const
{
    mark_ranged_target( *you, harmful );
}

} // namespace ccb::internal::combat_split
