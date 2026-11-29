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
#include "creature.h"
#include "legacy_frontends/menus/combat_prompts.h"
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
#include "legacy_frontends/input/input.h"
#include "legacy_frontends/input/input_context.h"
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
#include "legacy_frontends/menus/panels.h"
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
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "vehicle.h"
#include "vfx_emit.h"
#include "viewer.h"
#include "vpart_position.h"
#include "weakpoint.h"
#include "domains/character/char_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_vision_ops.h"

static constexpr int AIF_DURATION_LIMIT = 10;

namespace ccb::internal::combat_split
{

target_handler::trajectory target_ui::run()
{
    if( mode == TargetMode::Spell && !no_mana && !casting->can_cast( *you ) ) {
        you->add_msg_if_player( m_bad, _( "You don't have enough %s to cast this spell" ),
                                casting->energy_string() );
    } else if( mode == TargetMode::Fire ) {
        update_ammo_range_from_gun_mode();
        sight_dispersion = ccb::domains::character::most_accurate_aiming_method_limit( *(you),  *relevant );
    }

    map &here = get_map();
    // Load settings
    unload_RAS_weapon = get_option < bool > ( "UNLOAD_RAS_WEAPON" );
    snap_to_target = get_option < bool > ( "SNAP_TO_TARGET" );
    if( mode == TargetMode::Turrets ) {
        // Due to how cluttered the display would become, disable it by default
        // unless aiming a single turret.
        draw_turret_lines = vturrets->size() == 1;
    }

    avatar &player_character = get_avatar();
    on_out_of_scope cleanup( [&here, &player_character]() {
        here.invalidate_map_cache( player_character.posz() + player_character.mind().view_offset.z() );
    } );

    shared_ptr_fast < game::draw_callback_t > target_ui_cb = make_shared_fast <
        game::draw_callback_t > (
    [&]() {
        draw_terrain_overlay();
    } );
    g->add_draw_callback( target_ui_cb );

    std::shared_ptr<void> ui_session = create_ui_session();

    // Handle multi-turn aiming
    std::string action;
    bool attack_was_confirmed = false;
    bool reentered = false;
    bool resume_critter = false;
    if( mode == TargetMode::Fire && !activity->action.empty() ) {
        // We were in this UI during previous turn...
        reentered = true;
        std::string act_data = activity->action;
        if( act_data == "AIM" ) {
            // ...and ran out of moves while aiming.
        } else {
            // ...and selected 'aim and shoot', but ran out of moves.
            // So, skip retrieving input and go straight to the action.
            action = act_data;
            attack_was_confirmed = true;
        }
        // Load state to keep the ui consistent across turns
        unload_RAS_weapon = activity->should_unload_RAS;
        snap_to_target = activity->snap_to_target;
        shifting_view = activity->shifting_view;
        resume_critter = activity->aiming_at_critter;
    }

    // Initialize cursor position
    src = ccb::domains::maps::observer_position( here,  *you );
    if( src != you->pos_bub( here ) ) {
        set_view_offset( src - you->pos_bub( here ) );
    }
    if( mode == TargetMode::Fire ) {
        last_aim_pos = you->mind().last_target_pos ? here.get_bub( *you->mind().last_target_pos ) : src;
    }
    update_target_list();

    if( abort_if_no_targets && targets.empty() ) {
        // this branch is taken when already shot once and re-entered
        // aiming, if no targets are available we want to abort so
        // players don't arrive at aiming ui with nothing to shoot at.
        if( activity ) {
            activity->aborted = true;
        }
        traj.clear();
        return traj;
    }
    tripoint_bub_ms initial_dst = src;
    if( reentered ) {
        if( !try_reacquire_target( resume_critter, initial_dst ) ) {
            // Target lost
            action.clear();
            attack_was_confirmed = false;
        }
    } else {
        initial_dst = choose_initial_target();
    }
    set_cursor_pos( initial_dst );
    if( dst != initial_dst ) {
        // Our target moved out of range
        action.clear();
        attack_was_confirmed = false;
    }
    if( mode == TargetMode::Fire ) {
        if( activity->aif_duration > AIF_DURATION_LIMIT ) {
            // Break long (potentially infinite) aim-and-fire loop.
            // May happen if e.g. avatar tries to get 'precise' shot while being
            // attacked by multiple zombies, which triggers dodges and corresponding aim loss.
            action.clear();
            attack_was_confirmed = false;
        }
        if( !action.empty() && !prompt_friendlies_in_lof() ) {
            // A friendly creature moved into line of fire during aim-and-shoot,
            // and player decided to stop aiming
            action.clear();
            attack_was_confirmed = false;
        }
        activity->acceptable_losses.clear();
        if( action.empty() ) {
            activity->aif_duration = 0;
        } else {
            activity->aif_duration += 1;
        }
    }

    // Event loop!
    ExitCode loop_exit_code;
    std::string timed_out_action;
    bool skip_redraw = false;
    int requested_burst = mode == TargetMode::Fire && !action.empty() ? activity->burst_rounds : 0;
    for( ;; action.clear() ) {
        if( !skip_redraw ) {
            g->invalidate_main_ui_adaptor();
            ccb::legacy_frontends::menus::redraw_combat_ui();
        }
        skip_redraw = false;

        // Wait for user input (or use value retrieved from activity)
        if( action.empty() ) {
            requested_burst = 0;
            int timeout = get_option < int > ( "EDGE_SCROLL" );
            action = ctxt.handle_input( timeout );
        }

        const bool attempted_shot = action == "FIRE" || action == "AIMED_SHOT" ||
                                    action == "CAREFUL_SHOT" || action == "PRECISE_SHOT";
        if( mode == TargetMode::Fire && status == Status::OutOfAmmo && attempted_shot ) {
            const gun_mode gun = ccb::domains::items::gun_current_mode( *(relevant) );
            if( !ccb::domains::items::ammo_sufficient( *(gun),  you ) &&
                !gun->has_flag( flag_RELOAD_AND_SHOOT ) &&
                !gun->ammo_remaining() ) {
                sfx::play_variant_sound( "fire_gun", "empty",
                                         sfx::get_heard_volume( you->pos_bub() ) );
            }
            continue;
        }

        // If an aiming mode is selected, use "*_SHOT" instead of "FIRE"
        if( mode == TargetMode::Fire && action == "FIRE" && aim_mode->has_threshold ) {
            action = aim_mode->action;
        }

        if( mode == TargetMode::Fire && !sweeping && status == Status::Good && attempted_shot ) {
            if( !ccb::domains::items::gun_current_mode( *(relevant) ).full_auto() ) {
                requested_burst = 0;
            } else if( !valid_firearm_burst_rounds( requested_burst ) ) {
                requested_burst = select_burst_rounds();
                if( requested_burst == 0 ) {
                    attack_was_confirmed = false;
                    continue;
                }
            }
        }

        // Handle received input
        if( handle_cursor_movement( action, skip_redraw ) ) {
            continue;
        } else if( action == "TOGGLE_UNLOAD_RAS_WEAPON" ) {
            unload_RAS_weapon = !unload_RAS_weapon;
            activity->should_unload_RAS = unload_RAS_weapon;
        } else if( action == "TOGGLE_SNAP_TO_TARGET" ) {
            toggle_snap_to_target();
        } else if( action == "TOGGLE_TURRET_LINES" ) {
            draw_turret_lines = !draw_turret_lines;
        } else if( action == "TOGGLE_MOVE_CURSOR_VIEW" ) {
            if( snap_to_target ) {
                toggle_snap_to_target();
            }
            shifting_view = !shifting_view;
        } else if( action == "zoom_in" ) {
            g->zoom_in();
            g->mark_main_ui_adaptor_resize();
        } else if( action == "zoom_out" ) {
            g->zoom_out();
            g->mark_main_ui_adaptor_resize();
        } else if( action == "QUIT" ) {
            loop_exit_code = ExitCode::Abort;
            break;
        } else if( action == "SWITCH_MODE" ) {
            if( action_switch_mode() ) {
                loop_exit_code = ExitCode::Abort;
                break;
            }
        } else if( action == "SWITCH_AMMO" ) {
            if( !action_switch_ammo() ) {
                loop_exit_code = ExitCode::Reload;
                break;
            }
        } else if( action == "FIRE" ) {
            if( status != Status::Good ) {
                continue;
            }
            bool can_skip_confirm = mode == TargetMode::Spell && ( casting->damage( player_character ) <= 0 ||
                casting->effect() == "pickup" || casting->effect() == "summon" );
            if( !can_skip_confirm && !confirm_non_enemy_target() ) {
                continue;
            }
            if( sweeping && mode == TargetMode::Fire ) {
                apply_aim_turning_penalty();
            }
            set_last_target();
            if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
                cata_mp::client_request_firearm( dst, "FIRE", activity->reload_loc, requested_burst );
                timed_out_action = "AIM";
                loop_exit_code = ExitCode::Timeout;
                break;
            }
            loop_exit_code = ExitCode::Fire;
            break;
        } else if( action == "AIM" ) {
            if( status != Status::Good ) {
                continue;
            }

            // No confirm_non_enemy_target here because we have not initiated the firing.
            // Aiming can be stopped / aborted at any time.

            if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
                set_last_target();
                cata_mp::client_request_firearm( dst, "AIM", activity->reload_loc );
                timed_out_action = "AIM";
                loop_exit_code = ExitCode::Timeout;
                break;
            }
            if( !action_aim() ) {
                timed_out_action = "AIM";
                loop_exit_code = ExitCode::Timeout;
                break;
            }

            if( relevant->has_flag( flag_RELOAD_AND_SHOOT ) ) {
                if( !relevant->ammo_remaining( ) && activity->reload_loc ) {
                    ready_ranged_ammo( *you, *relevant, activity->reload_loc );
                    activity->reload_loc = item_location();
                }
            }
        } else if( action == "STOPAIM" ) {
            if( status != Status::Good ) {
                continue;
            }

            if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
                cata_mp::client_request_firearm( dst, "DROP_AIM", activity->reload_loc );
                timed_out_action = "AIM";
                loop_exit_code = ExitCode::Timeout;
                break;
            }
            action_drop_aim();
        } else if( action == "AIMED_SHOT" || action == "CAREFUL_SHOT" || action == "PRECISE_SHOT" ) {
            if( status != Status::Good ) {
                continue;
            }

            // This action basically means "Fire" as well; the actual firing may be delayed
            // through aiming, but there is usually no means to abort it. Therefore we query now
            if( !attack_was_confirmed && !confirm_non_enemy_target() ) {
                continue;
            }

            if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
                set_last_target();
                cata_mp::client_request_firearm( dst, action, activity->reload_loc, requested_burst );
                timed_out_action = action;
                loop_exit_code = ExitCode::Timeout;
                break;
            }
            if( action_aim_and_shoot( action ) ) {
                loop_exit_code = ExitCode::Fire;
            } else {
                timed_out_action = action;
                loop_exit_code = ExitCode::Timeout;
            }
            break;
        }
    } // for(;;)

    switch( loop_exit_code ) {
        case ExitCode::Abort: {
            traj.clear();
            if( mode == TargetMode::Fire || ( mode == TargetMode::Reach && activity ) ) {
                activity->aborted = true;
                activity->should_unload_RAS = unload_RAS_weapon;
            }
            break;
        }
        case ExitCode::Fire: {
            if( sweeping && !select_sweep() ) {
                traj.clear();
                if( activity ) {
                    activity->aborted = true;
                }
                break;
            }
            if( mode == TargetMode::Fire ) {
                activity->burst_rounds = requested_burst;
                if( selected_sweep ) {
                    activity->sweep_end = here.get_abs( selected_sweep->end );
                    activity->sweep_speed = selected_sweep->speed;
                }
            }
            if( mode != TargetMode::SelectOnly && !defer_target_effects ) {
                bool harmful = !( mode == TargetMode::Spell && casting->damage( player_character ) <= 0 );
                on_target_accepted( harmful );
            }
            break;
        }
        case ExitCode::Timeout: {
            // We've ran out of moves, save UI state
            activity->acceptable_losses = list_friendlies_in_lof();
            traj.clear();
            activity->action = timed_out_action;
            activity->burst_rounds = requested_burst;
            activity->should_unload_RAS = unload_RAS_weapon;
            activity->snap_to_target = snap_to_target;
            activity->shifting_view = shifting_view;
            activity->aiming_at_critter = !!dst_critter;
            break;
        }
        case ExitCode::Reload: {
            traj.clear();
            activity->aborted = true;
            activity->reload_requested = true;
            break;
        }
    }

    return traj;
}

void target_ui::init_window_and_input()
{
    init_window_layout();

    ctxt = input_context( "TARGET" );
#if defined(__ANDROID__)
    ctxt.set_hud_scene( "gameplay.target", _( "Aiming" ) );
#endif
    ctxt.set_iso( true );
    ctxt.register_directions();
    ctxt.register_action( "COORDINATE" );
    ctxt.register_action( "SELECT" );
    ctxt.register_action( "FIRE" );
    ctxt.register_action( "NEXT_TARGET" );
    ctxt.register_action( "PREV_TARGET" );
    ctxt.register_action( "CENTER" );
    if( mode == TargetMode::Fire && relevant->has_flag( flag_RELOAD_AND_SHOOT ) ) {
        ctxt.register_action( "TOGGLE_UNLOAD_RAS_WEAPON" );
    }
    ctxt.register_action( "TOGGLE_SNAP_TO_TARGET" );
    ctxt.register_action( "HELP_KEYBINDINGS" );
    ctxt.register_action( "QUIT" );
    ctxt.register_action( "MOUSE_MOVE" );
    ctxt.register_action( "zoom_out" );
    ctxt.register_action( "zoom_in" );
    ctxt.register_action( "TOGGLE_MOVE_CURSOR_VIEW" );
    if( !sweeping && ccb::domains::maps::observer_z_range( get_map(),  *you ) > 0 ) {
        ctxt.register_action( "LEVEL_UP" );
        ctxt.register_action( "LEVEL_DOWN" );
    }
    if( mode == TargetMode::Fire || mode == TargetMode::TurretManual || ( mode == TargetMode::Reach &&
            ( relevant && relevant->is_gun() ) && ccb::domains::character::get_aim_types( *(you),  *relevant ).size() > 1 ) ) {
        if( !sweeping ) {
            ctxt.register_action( "SWITCH_MODE" );
        }
        if( mode == TargetMode::Fire || mode == TargetMode::TurretManual ) {
            ctxt.register_action( "SWITCH_AMMO" );
        }
    }
    if( mode == TargetMode::Fire ) {
        ctxt.register_action( "AIM" );
        ctxt.register_action( "STOPAIM" );

        aim_types = ccb::domains::character::get_aim_types( *(you),  *relevant );
        for( aim_type &type : aim_types ) {
            if( type.has_threshold ) {
                ctxt.register_action( type.action );
            }
        }
        aim_mode = aim_types.begin();
        for( auto it = aim_types.begin(); it != aim_types.end(); ++it ) {
            if( you->get_preferred_aiming_mode() == it->action ) {
                aim_mode = it; // default to persisted mode if possible
            }
        }
    }
    if( mode == TargetMode::Turrets ) {
        ctxt.register_action( "TOGGLE_TURRET_LINES" );
    }
}

aim_type target_ui::get_selected_aim_type() const
{
    return this->aim_mode != this->aim_types.end() ? *( this->aim_mode ) : get_default_aim_type();
}

int target_ui::get_sight_dispersion() const
{
    return sight_dispersion;
}

double target_ui::get_predicted_recoil() const
{
    return predicted_recoil;
}

std::string target_ui::uitext_title() const
{
    if( sweeping ) {
        return sweep_start ? selecting_sweep_speed ? _( "Sweep speed" ) : _( "Sweep endpoint" ) :
               _( "Aim at the sweep start" );
    }
    if( burst_rounds > 0 ) {
        return string_format( _( "Burst length: %s" ), relevant->tname() );
    }
    switch( mode ) {
        case TargetMode::Fire:
        case TargetMode::TurretManual:
            return string_format( _( "Firing %s" ), relevant->tname() );
        case TargetMode::Throw:
            return string_format( sling_moves > 0 ? _( "Launching %s" ) : _( "Throwing %s" ),
                                  relevant->tname() );
        case TargetMode::ThrowBlind:
            return string_format( _( "Blind throwing %s" ), relevant->tname() );
        default:
            return _( "Set target" );
    }
}

std::string target_ui::uitext_fire() const
{
    if( sling_moves > 0 ) {
        return to_translation( "[Hotkey] to launch", "to launch" ).translated();
    }
    if( mode == TargetMode::Throw || mode == TargetMode::ThrowBlind ) {
        return to_translation( "[Hotkey] to throw", "to throw" ).translated();
    } else if( mode == TargetMode::Reach ) {
        return to_translation( "[Hotkey] to attack", "to attack" ).translated();
    } else if( mode == TargetMode::Spell ) {
        return to_translation( "[Hotkey] to cast the spell", "to cast" ).translated();
    } else {
        return to_translation( "[Hotkey] to fire", "to fire" ).translated();
    }
}

} // namespace ccb::internal::combat_split
