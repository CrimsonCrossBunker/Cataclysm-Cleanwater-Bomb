#include "ranged.h"

#include "combat_internal.h"

#include "map_viewpoint.h"
#include "ranged_actions.h"
#include "sling.h"
#include "mp_gamestate.h"
#include "mp_client_conn.h"
#include "fault.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <coordinates.h>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activity_actor_definitions.h"
#include "avatar.h"
#include "ballistics.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h" // IWYU pragma: keep
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "character_id.h"
#include "color.h"
#include "core/ui_prompt_hook.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "dispersion.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "explosion_light.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "gun_mode.h"
#include "input.h"
#include "input_context.h"
#include "input_enums.h"
#include "item.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_tname.h"
#include "itype.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "magic_type.h"
#include "map.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "math_defines.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "move_mode.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "panels.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "projectile.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "skill.h"
#include "sounds.h"
#include "string_formatter.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "type_id.h"
#include "ui_manager.h"
#include "uilist.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vfx_emit.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weakpoint.h"

static const skill_id skill_gun( "gun" );

using ccb::internal::combat_split::do_aim;
using ccb::internal::combat_split::target_ui;
using ccb::internal::combat_split::burst_presets;
using ccb::internal::combat_split::pl_sees;

double aim_turning_recoil( const Character &you, const tripoint_bub_ms &src,
                           const std::optional < tripoint_bub_ms > &last_aim_pos,
                           const tripoint_bub_ms &dst )
{
    const double curr_recoil = you.recoil;
    const tripoint_bub_ms curr_recoil_pos = last_aim_pos.value_or( src );

    if( curr_recoil_pos == dst ) {
        // We're aiming at that point right now, no penalty
        return curr_recoil;
    } else if( curr_recoil_pos == src ) {
        // The player wasn't aiming anywhere, max it out
        return MAX_RECOIL;
    } else {
        // Raise it proportionally to how much
        // the player has to turn from previous aiming point
        // the player loses their aim more quickly if less skilled, normalizing at 5 skill.
        /** @EFFECT_GUN increases the penalty for reorienting aim while below 5 */
        const double skill_penalty = std::max( 0.0, 5.0 - you.get_skill_level( skill_gun ) );
        const double recoil_per_degree = skill_penalty * MAX_RECOIL / 180.0;
        const units::angle angle_curr = coord_to_angle( src, curr_recoil_pos );
        const units::angle angle_desired = coord_to_angle( src, dst );
        const units::angle phi = normalize( angle_curr - angle_desired );
        const units::angle angle = std::min( phi, 360.0_degrees - phi );
        const double angle_ratio = clamp( to_degrees( angle ) / 180.0, 0.0, 1.0 );
        const double angle_penalty = to_degrees( angle ) * recoil_per_degree;

        const double displacement = last_aim_pos ? rl_dist_exact( *last_aim_pos, dst ) : 0.0;
        const double old_range = last_aim_pos ? rl_dist_exact( src, *last_aim_pos ) : 0.0;
        const double new_range = rl_dist_exact( src, dst );
        const double max_range = std::max( { 1.0, old_range, new_range } );
        const double displacement_ratio = clamp( displacement / max_range, 0.0, 1.0 );

        const point_rel_ms aim_vec = curr_recoil_pos.xy() - src.xy();
        const point_rel_ms move_vec = dst.xy() - curr_recoil_pos.xy();
        const double aim_length = std::hypot( aim_vec.x(), aim_vec.y() );
        const double move_length = std::hypot( move_vec.x(), move_vec.y() );
        double lateral_ratio = 1.0;
        if( aim_length > 0.0 && move_length > 0.0 ) {
            const double dot_product = static_cast < double >( aim_vec.x() * move_vec.x() +
                aim_vec.y() * move_vec.y() );
            const double cos_theta = clamp( dot_product / ( aim_length * move_length ),
                                            -1.0, 1.0 );
            lateral_ratio = std::sqrt( std::max( 0.0, 1.0 - cos_theta * cos_theta ) );
        }
        const double directional_factor = 0.1 + 0.9 * lateral_ratio;
        const double displacement_penalty =
            displacement_ratio * ( MAX_RECOIL - curr_recoil ) * 0.25 * directional_factor;

        const double raw_predicted_recoil = curr_recoil + angle_penalty + displacement_penalty;
        const double reset_factor = 0.5 + 0.4 * angle_ratio;
        const double recoil_cap = curr_recoil + ( MAX_RECOIL - curr_recoil ) * reset_factor;
        return std::min( { MAX_RECOIL, raw_predicted_recoil, recoil_cap } );
    }
}


namespace ccb::internal::combat_split
{
void target_ui::recalc_aim_turning_penalty()
{
    you->mark_aim_cache_dirty();
    predicted_recoil = status == Status::Good ?
                       aim_turning_recoil( *you, src, last_aim_pos, dst ) : MAX_RECOIL;
}

void target_ui::apply_aim_turning_penalty() const
{
    you->recoil = predicted_recoil;
}

void target_ui::update_ammo_range_from_gun_mode()
{
    if( mode == TargetMode::TurretManual ) {
        itype_id ammo_current = turret->ammo_current();
        if( ammo_current.is_null() ) {
            ammo = nullptr;
            range = 0;
        } else {
            ammo = item::find_type( ammo_current );
            range = turret->range();
        }
    } else {
        if( relevant->gun_current_mode().melee() ) {
            range = relevant->current_reach_range( *you ).first;
        } else {
            ammo = activity->reload_loc ? activity->reload_loc.get_item()->type :
                   relevant->gun_current_mode().target->ammo_data();
            if( activity->reload_loc ) {
                item temp_weapon = *relevant;
                temp_weapon.ammo_set( ammo->get_id() );
                range = temp_weapon.gun_current_mode().target->gun_range( you );
            } else {
                range = relevant->gun_current_mode().target->gun_range( you );
            }
        }
    }
}

bool target_ui::action_switch_mode()
{
    const std::pair < int, int > aim_modes_range = std::make_pair( 0, 100 );
    const std::pair < int, int > firing_modes_range = std::make_pair( 100, 200 );
    const std::map < gun_mode_id, gun_mode > gun_modes = relevant->gun_all_modes();

    int selected_ret = UILIST_CANCEL;
    if( ccb::core::has_active_ui_prompt_hook() ) {
        std::vector<ccb::core::ui_prompt_option> options;
        if( !aim_types.empty() ) {
            for( auto it = aim_types.begin(); it != aim_types.end(); ++it ) {
                const bool is_active_aim_mode = aim_mode == it;
                const std::string text = ( it->name.empty() ? _( "Immediate" ) : it->name ) +
                                         ( is_active_aim_mode ? _( " (active)" ) : "" );
                const int ret_id = aim_modes_range.first + static_cast<int>( std::distance( aim_types.begin(),
                    it ) );
                options.push_back( { ret_id, it->action, text, true } );
            }
        }
        if( !gun_modes.empty() ) {
            for( auto it = gun_modes.begin(); it != gun_modes.end(); ++it ) {
                const bool active_gun_mode = relevant->gun_get_mode_id() == it->first;
                const gun_mode &firing_mode = it->second;
                std::string text = firing_mode.target == relevant ? firing_mode.tname() : firing_mode->tname();
                if( firing_mode.rpm > 0 || firing_mode.target != relevant ) {
                    text = firing_mode.firing_label( text );
                }
                text += ( active_gun_mode ? _( " (active)" ) : "" );
                const int ret_id = firing_modes_range.first + static_cast<int>( std::distance(
                        gun_modes.begin(), it ) );
                options.push_back( { ret_id, it->first.str(), text, true } );
            }
        }
        if( const std::optional<int> choice = ccb::core::try_headless_choose(
                "ranged::switch_mode", _( "Select preferences" ), options, true ) ) {
            const bool valid = std::any_of( options.begin(), options.end(),
            [&choice]( const ccb::core::ui_prompt_option & opt ) {
                return opt.enabled && opt.retval == *choice;
            } );
            selected_ret = valid ? *choice : UILIST_CANCEL;
        }
    } else {
        uilist menu;
        menu.settext( _( "Select preferences" ) );

        if( !aim_types.empty() ) {
            menu.addentry( -1, false, 0, "  " + std::string( _( "Default aiming mode" ) ) );
            menu.entries.back().force_color = true;
            menu.entries.back().text_color = c_cyan;

            for( auto it = aim_types.begin(); it != aim_types.end(); ++it ) {
                const bool is_active_aim_mode = aim_mode == it;
                const std::string text = ( it->name.empty() ? _( "Immediate" ) : it->name ) +
                                         ( is_active_aim_mode ? _( " (active)" ) : "" );
                menu.addentry( aim_modes_range.first + std::distance( aim_types.begin(), it ),
                               true, MENU_AUTOASSIGN, text );
                if( is_active_aim_mode ) {
                    menu.entries.back().text_color = c_light_green;
                }
            }
        }

        if( !gun_modes.empty() ) {
            menu.addentry( -1, false, 0, "  " + std::string( _( "Firing mode" ) ) );
            menu.entries.back().force_color = true;
            menu.entries.back().text_color = c_cyan;

            for( auto it = gun_modes.begin(); it != gun_modes.end(); ++it ) {
                const bool active_gun_mode = relevant->gun_get_mode_id() == it->first;

                const gun_mode &firing_mode = it->second;
                std::string text = firing_mode.target == relevant ? firing_mode.tname() : firing_mode->tname();
                if( firing_mode.rpm > 0 || firing_mode.target != relevant ) {
                    text = firing_mode.firing_label( text );
                }

                text += ( active_gun_mode ? _( " (active)" ) : "" );

                menu.entries.emplace_back( firing_modes_range.first + static_cast < int >( std::distance(
                            gun_modes.begin(), it ) ),
                                           true, MENU_AUTOASSIGN, text );
                if( active_gun_mode ) {
                    menu.entries.back().text_color = c_light_green;
                    if( menu.selected == 0 ) {
                        menu.selected = menu.entries.size() - 1;
                    }
                }
            }
        }

        menu.query();
        selected_ret = menu.ret;
    }

    bool refresh = false;
    if( selected_ret >= firing_modes_range.first && selected_ret < firing_modes_range.second ) {
        // gun mode select
        const std::map < gun_mode_id, gun_mode > all_gun_modes = relevant->gun_all_modes();
        int skip = selected_ret - firing_modes_range.first;
        for( const std::pair < const gun_mode_id, gun_mode > &it : all_gun_modes ) {
            if( skip-- == 0 ) {
                if( relevant->gun_current_mode().melee() ) {
                    refresh = true;
                }
                relevant->gun_set_mode( it.first );
                break;
            }
        }
    } else if( selected_ret >= aim_modes_range.first && selected_ret < aim_modes_range.second ) {
        // aiming mode select
        aim_mode = aim_types.begin();
        std::advance( aim_mode, selected_ret - aim_modes_range.first );
        you->preferred_aiming_mode = aim_mode->action;
    } // else - just refresh

    if( mode == TargetMode::TurretManual ) {
        itype_id ammo_current = turret->ammo_current();
        if( ammo_current.is_null() ) {
            ammo = nullptr;
            range = 0;
        } else {
            ammo = item::find_type( ammo_current );
            range = turret->range();
        }
    } else {
        if( relevant->gun_current_mode().melee() ) {
            refresh = true;
            range = relevant->current_reach_range( *you ).first;
        } else {
            ammo = activity->reload_loc ? activity->reload_loc.get_item()->type :
                   relevant->gun_current_mode().target->ammo_data();
            if( activity->reload_loc ) {
                item temp_weapon = *relevant;
                temp_weapon.ammo_set( ammo->get_id() );
                range = temp_weapon.gun_current_mode().target->gun_range( you );
            } else {
                range = relevant->gun_current_mode().target->gun_range( you );
            }
        }
    }

    on_range_ammo_changed();
    return refresh;
}

bool target_ui::action_switch_ammo()
{
    if( mode == TargetMode::TurretManual ) {
        // For turrets that use vehicle tanks & can fire multiple liquids
        if( turret->ammo_options().size() > 1 ) {
            const auto opts = turret->ammo_options();
            auto iter = opts.find( turret->ammo_current() );
            turret->ammo_select( ++iter != opts.end() ? *iter : *opts.begin() );
            ammo = item::find_type( turret->ammo_current() );
            range = turret->range();
        }
    } else if( mode == TargetMode::Fire && relevant->has_flag( flag_RELOAD_AND_SHOOT ) ) {
        item_location gun = you->get_wielded_item();
        item::reload_option opt = you->select_ammo( gun );
        if( opt ) {
            activity->reload_loc = opt.ammo;
            update_ammo_range_from_gun_mode();
        }
    } else {
        // Leave aiming UI and open reloading UI since
        // reloading annihilates our aim anyway
        return false;
    }
    on_range_ammo_changed();
    return true;
}

bool target_ui::action_aim()
{
    apply_aim_turning_penalty();
    const double hold_recoil = you->recoil;
    aim_gun_for_moves( *you, *relevant, dst, 10 );
    add_msg_debug( debugmode::debug_filter::DF_RANGED,
                   "you reduced recoil from %f to %f in 10 moves",
                   hold_recoil, you->recoil );
    set_last_target();
    last_aim_pos = dst;
    // We've changed pc.recoil, update penalty
    recalc_aim_turning_penalty();

    return you->get_moves() > 0;
}

bool target_ui::action_drop_aim()
{
    you->recoil = MAX_RECOIL;

    // We've changed pc.recoil, update penalty
    recalc_aim_turning_penalty();

    return true;
}


bool target_ui::action_aim_and_shoot( const std::string &action )
{
    apply_aim_turning_penalty();
    set_last_target();
    last_aim_pos = dst;
    return aim_gun_until_threshold( *you, *relevant, dst, action );
}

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
        ui_manager::redraw();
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
        ui_manager::redraw();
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
            if( friendly ) {
                const std::string msg = _( "Sweep through a non-hostile creature's line of fire?" );
                const std::optional<bool> ans = ccb::core::try_headless_confirm_yn(
                                                    "ranged::sweep_friendly", msg );
                if( ans ? !*ans : !query_yn( msg ) ) {
                    continue;
                }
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
        ui_manager::redraw();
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
} // namespace ccb::internal::combat_split

static bool aim_gun_until_recoil( Character &you, const item &weapon,
                                  const tripoint_bub_ms &dst, int aim_threshold,
                                  bool require_aim_move )
{
    const double sight_dispersion = you.most_accurate_aiming_method_limit( weapon );
    const Target_attributes target( you.pos_bub(), dst );
    const double min_recoil = calculate_aim_cap( you, dst );
    const auto aimed = [&]() {
        // Aim to the requested threshold or the best the sights and target allow.
        return you.recoil <= aim_threshold || you.recoil - sight_dispersion <= min_recoil;
    };
    if( require_aim_move ) {
        do_aim( you, weapon, target, min_recoil );
    }
    while( you.get_moves() > 0 && !aimed() ) {
        do_aim( you, weapon, target, min_recoil );
    }
    return aimed() || ( !get_creature_tracker().creature_at( dst ) && you.recoil <= min_recoil );
}

bool aim_gun_until_threshold( Character &you, const item &weapon,
                              const tripoint_bub_ms &dst, int threshold )
{
    return aim_gun_until_recoil( you, weapon, dst, threshold, false );
}

bool aim_gun_until_threshold( Character &you, const item &weapon,
                              const tripoint_bub_ms &dst, const std::string &action )
{
    const auto aim_types = you.get_aim_types( weapon );
    auto it = aim_types.begin();
    for( it = aim_types.begin(); it != aim_types.end(); it++ ) {
        if( action == it->action ) {
            break;
        }
    }
    if( it == aim_types.end() ) {
        debugmsg( "Could not find a valid aim_type for %s", action.c_str() );
        return false;
    }
    return aim_gun_until_recoil( you, weapon, dst, it->threshold, true );
}
