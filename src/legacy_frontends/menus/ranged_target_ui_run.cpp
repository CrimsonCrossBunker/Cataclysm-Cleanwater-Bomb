#include "legacy_frontends/menus/ranged_target_ui_internal.h"

#include <algorithm>

#include "domains/map/map.h"
#include "domains/vehicles/vehicle.h"
#include "activities/actor_defs_combat_tech.h"
#include "legacy_frontends/tileset_bridge.h"
#if defined(TILES)
    #include "legacy_frontends/sdl/frame_clock.h"
#endif

namespace
{

int target_ui_input_timeout()
{
    const int edge_scroll = get_option<int>( "EDGE_SCROLL" );
    if( ccb::legacy_frontends::has_gliding_or_shake_anim_bridge() ) {
#if defined(TILES)
        const int anim_wait = std::max( 1, ccb::frame_clock::next_frame_wait_ms() );
#else
        const int anim_wait = 16;
#endif
        return edge_scroll >= 0 ? std::min( edge_scroll, anim_wait ) : anim_wait;
    }
#if defined(TILES)
    ccb::frame_clock::instance().reset_anim_pacing();
#endif
    return edge_scroll;
}

} // namespace

namespace ccb::internal::combat_split
{

void target_ui::set_initial_source( map &here )
{
    const tripoint_bub_ms actor = you->pos_bub( here );
    src = origin ? here.get_bub( *origin ) : ccb::domains::maps::observer_position( here, *you );
    if( src != actor ) {
        set_view_offset( src - actor );
    }
}

bool target_ui::prepare_run_initial_aim( std::string &action, bool &attack_was_confirmed )
{
    map &here = get_map();
    bool reentered = false;
    bool resume_critter = false;
    if( mode == TargetMode::Fire && !activity->action.empty() ) {
        reentered = true;
        std::string act_data = activity->action;
        if( act_data != "AIM" ) {
            action = act_data;
            attack_was_confirmed = true;
        }
        unload_RAS_weapon = activity->should_unload_RAS;
        snap_to_target = activity->snap_to_target;
        shifting_view = activity->shifting_view;
        resume_critter = activity->aiming_at_critter;
    }

    set_initial_source( here );
    if( mode == TargetMode::Fire ) {
        last_aim_pos = you->mind().last_target_pos ? here.get_bub( *you->mind().last_target_pos ) : src;
    }
    update_target_list();

    if( abort_if_no_targets && targets.empty() ) {
        if( activity ) {
            activity->aborted = true;
        }
        traj.clear();
        return false;
    }
    tripoint_bub_ms initial_dst = src;
    if( reentered ) {
        if( !try_reacquire_target( resume_critter, initial_dst ) ) {
            action.clear();
            attack_was_confirmed = false;
        }
    } else {
        initial_dst = choose_initial_target();
    }
    set_cursor_pos( initial_dst );
    if( dst != initial_dst ) {
        action.clear();
        attack_was_confirmed = false;
    }
    if( mode == TargetMode::Fire ) {
        if( activity->aif_duration > AIF_DURATION_LIMIT ) {
            action.clear();
            attack_was_confirmed = false;
        }
        if( !action.empty() && !prompt_friendlies_in_lof() ) {
            action.clear();
            attack_was_confirmed = false;
        }
        activity->acceptable_losses.clear();
        activity->aif_duration = action.empty() ? 0 : activity->aif_duration + 1;
    }
    return true;
}

bool target_ui::handle_fire_or_aim_action( const std::string &action,
        const Character &player_character, const bool attack_was_confirmed,
        const int requested_burst, ExitCode &loop_exit_code, std::string &timed_out_action )
{
    if( status != Status::Good ) {
        return false;
    }
    if( action == "FIRE" ) {
        const bool can_skip_confirm = mode == TargetMode::Spell &&
                                      ( casting->damage( player_character ) <= 0 ||
                                        casting->effect() == "pickup" ||
                                        casting->effect() == "summon" );
        if( !can_skip_confirm && !confirm_non_enemy_target() ) {
            return false;
        }
        if( sweeping && mode == TargetMode::Fire ) {
            apply_aim_turning_penalty();
        }
        set_last_target();
        if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
            cata_mp::client_request_firearm( dst, "FIRE", activity->reload_loc, requested_burst );
            timed_out_action = "AIM";
            loop_exit_code = ExitCode::Timeout;
            return true;
        }
        loop_exit_code = ExitCode::Fire;
        return true;
    }
    if( action == "AIM" ) {
        if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
            set_last_target();
            cata_mp::client_request_firearm( dst, "AIM", activity->reload_loc );
            timed_out_action = "AIM";
            loop_exit_code = ExitCode::Timeout;
            return true;
        }
        if( !action_aim() ) {
            timed_out_action = "AIM";
            loop_exit_code = ExitCode::Timeout;
            return true;
        }
        if( relevant->has_flag( flag_RELOAD_AND_SHOOT ) && !relevant->ammo_remaining() &&
            activity->reload_loc ) {
            ready_ranged_ammo( *you, *relevant, activity->reload_loc );
            activity->reload_loc = item_location();
        }
        return false;
    }
    if( action == "STOPAIM" ) {
        if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
            cata_mp::client_request_firearm( dst, "DROP_AIM", activity->reload_loc );
            timed_out_action = "AIM";
            loop_exit_code = ExitCode::Timeout;
            return true;
        }
        action_drop_aim();
        return false;
    }
    if( !attack_was_confirmed && !confirm_non_enemy_target() ) {
        return false;
    }
    if( mode == TargetMode::Fire && cata_mp::client_uses_firearm_intents( *relevant ) ) {
        set_last_target();
        cata_mp::client_request_firearm( dst, action, activity->reload_loc, requested_burst );
        timed_out_action = action;
        loop_exit_code = ExitCode::Timeout;
        return true;
    }
    if( action_aim_and_shoot( action ) ) {
        loop_exit_code = ExitCode::Fire;
    } else {
        timed_out_action = action;
        loop_exit_code = ExitCode::Timeout;
    }
    return true;
}

target_ui::ExitCode target_ui::run_target_event_loop( std::string &action,
        bool &attack_was_confirmed, std::string &timed_out_action, int &requested_burst )
{
    const avatar &player_character = get_avatar();
    ExitCode loop_exit_code = ExitCode::Abort;
    bool skip_redraw = false;
    for( ;; action.clear() ) {
        if( !skip_redraw ) {
            g->invalidate_main_ui_adaptor();
            ccb::sim::prompts::redraw_combat_ui();
        }
        skip_redraw = false;
        if( action.empty() ) {
            requested_burst = 0;
            action = ctxt.handle_input( target_ui_input_timeout() );
        }
        const bool attempted_shot = action == "FIRE" || action == "AIMED_SHOT" ||
                                    action == "CAREFUL_SHOT" || action == "PRECISE_SHOT";
        if( mode == TargetMode::Fire && status == Status::OutOfAmmo && attempted_shot ) {
            const gun_mode gun = ccb::domains::items::gun_current_mode( *relevant );
            if( !ccb::domains::items::ammo_sufficient( *gun, you ) &&
                !gun->has_flag( flag_RELOAD_AND_SHOOT ) && !gun->ammo_remaining() ) {
                sfx::play_variant_sound( "fire_gun", "empty", sfx::get_heard_volume( you->pos_bub() ) );
            }
            continue;
        }
        if( mode == TargetMode::Fire && action == "FIRE" && aim_mode->has_threshold ) {
            action = aim_mode->action;
        }
        if( mode == TargetMode::Fire && !sweeping && status == Status::Good && attempted_shot ) {
            if( !ccb::domains::items::gun_current_mode( *relevant ).full_auto() ) {
                requested_burst = 0;
            } else if( !valid_firearm_burst_rounds( requested_burst ) ) {
                requested_burst = select_burst_rounds();
                if( requested_burst == 0 ) {
                    attack_was_confirmed = false;
                    continue;
                }
            }
        }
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
            return ExitCode::Abort;
        } else if( action == "SWITCH_MODE" ) {
            if( action_switch_mode() ) {
                return ExitCode::Abort;
            }
        } else if( action == "SWITCH_AMMO" ) {
            if( !action_switch_ammo() ) {
                return ExitCode::Reload;
            }
        } else if( action == "FIRE" || action == "AIM" || action == "STOPAIM" ||
                   action == "AIMED_SHOT" || action == "CAREFUL_SHOT" ||
                   action == "PRECISE_SHOT" ) {
            if( handle_fire_or_aim_action( action, player_character, attack_was_confirmed,
                                           requested_burst, loop_exit_code, timed_out_action ) ) {
                return loop_exit_code;
            }
        }
    }
}

void target_ui::finalize_run_exit( const ExitCode loop_exit_code,
                                   const std::string &timed_out_action, const int requested_burst )
{
    map &here = get_map();
    const avatar &player_character = get_avatar();
    switch( loop_exit_code ) {
        case ExitCode::Abort:
            traj.clear();
            if( mode == TargetMode::Fire || ( mode == TargetMode::Reach && activity ) ) {
                activity->aborted = true;
                activity->should_unload_RAS = unload_RAS_weapon;
            }
            break;
        case ExitCode::Fire:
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
        case ExitCode::Timeout:
            activity->acceptable_losses = list_friendlies_in_lof();
            traj.clear();
            activity->action = timed_out_action;
            activity->burst_rounds = requested_burst;
            activity->should_unload_RAS = unload_RAS_weapon;
            activity->snap_to_target = snap_to_target;
            activity->shifting_view = shifting_view;
            activity->aiming_at_critter = !!dst_critter;
            break;
        case ExitCode::Reload:
            traj.clear();
            activity->aborted = true;
            activity->reload_requested = true;
            break;
    }
}

target_handler::trajectory target_ui::run()
{
    if( mode == TargetMode::Spell && !no_mana && !casting->can_cast( *you ) ) {
        you->add_msg_if_player( m_bad, _( "You don't have enough %s to cast this spell" ),
                                casting->energy_string() );
    } else if( mode == TargetMode::Fire ) {
        update_ammo_range_from_gun_mode();
        sight_dispersion = ccb::domains::character::most_accurate_aiming_method_limit( *you, *relevant );
    }

    map &here = get_map();
    unload_RAS_weapon = get_option<bool>( "UNLOAD_RAS_WEAPON" );
    snap_to_target = get_option<bool>( "SNAP_TO_TARGET" );
    if( mode == TargetMode::Turrets ) {
        draw_turret_lines = vturrets->size() == 1;
    }

    avatar &player_character = get_avatar();
    on_out_of_scope cleanup( [&here, &player_character]() {
        here.invalidate_map_cache( player_character.posz() + player_character.mind().view_offset.z() );
    } );

    shared_ptr_fast<game::draw_callback_t> target_ui_cb = make_shared_fast<game::draw_callback_t>(
    [&]() {
        draw_terrain_overlay();
    } );
    g->add_draw_callback( target_ui_cb );

    std::shared_ptr<void> ui_session = create_ui_session();
    std::string action;
    bool attack_was_confirmed = false;
    if( !prepare_run_initial_aim( action, attack_was_confirmed ) ) {
        return traj;
    }

    std::string timed_out_action;
    int requested_burst = mode == TargetMode::Fire && !action.empty() ? activity->burst_rounds : 0;
    const ExitCode loop_exit_code = run_target_event_loop( action, attack_was_confirmed,
                                    timed_out_action, requested_burst );
    finalize_run_exit( loop_exit_code, timed_out_action, requested_burst );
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
            ( relevant && relevant->is_gun() ) &&
            ccb::domains::character::get_aim_types( *( you ),  *relevant ).size() > 1 ) ) {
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

        aim_types = ccb::domains::character::get_aim_types( *( you ),  *relevant );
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


void target_ui::recalc_aim_turning_penalty()
{
    you->mark_aim_cache_dirty();
    predicted_recoil = status == Status::Good ?
                       aim_turning_recoil( *you, src, last_aim_pos, dst ) : MAX_RECOIL;
}

void target_ui::apply_aim_turning_penalty() const
{
    you->body_state().recoil = predicted_recoil;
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
        if( ccb::domains::items::gun_current_mode( *( relevant ) ).melee() ) {
            range = ccb::domains::items::current_reach_range( *( relevant ),  *you ).first;
        } else {
            ammo = activity->reload_loc ? activity->reload_loc.get_item()->type :
                   ccb::domains::items::ammo_data( *( ccb::domains::items::gun_current_mode( *
                                                   ( relevant ) ).target ) );
            if( activity->reload_loc ) {
                item temp_weapon = *relevant;
                temp_weapon.ammo_set( ammo->get_id() );
                range = ccb::domains::items::gun_range( *( ccb::domains::items::gun_current_mode(
                        temp_weapon ).target ),  you );
            } else {
                range = ccb::domains::items::gun_range( *( ccb::domains::items::gun_current_mode( *
                                                        ( relevant ) ).target ),  you );
            }
        }
    }
}

bool target_ui::action_switch_mode()
{
    const std::pair < int, int > aim_modes_range = std::make_pair( 0, 100 );
    const std::pair < int, int > firing_modes_range = std::make_pair( 100, 200 );
    const std::map < gun_mode_id, gun_mode > gun_modes = ccb::domains::items::gun_all_modes( *
            ( relevant ) );

    std::vector<ccb::sim::prompts::PromptMenuOption> menu_options;
    menu_options.reserve( aim_types.size() + gun_modes.size() + 2 );
    if( !aim_types.empty() ) {
        menu_options.emplace_back( -1, "", "  " + std::string( _( "Default aiming mode" ) ), false, 0 );
        menu_options.back().is_header = true;
        for( auto it = aim_types.begin(); it != aim_types.end(); ++it ) {
            const bool is_active_aim_mode = aim_mode == it;
            const std::string text = ( it->name.empty() ? _( "Immediate" ) : it->name ) +
                                     ( is_active_aim_mode ? _( " (active)" ) : "" );
            const int ret_id = aim_modes_range.first + static_cast<int>( std::distance( aim_types.begin(),
                               it ) );
            menu_options.emplace_back( ret_id, it->action, text, true, -1 );
            menu_options.back().highlight_green = is_active_aim_mode;
        }
    }
    if( !gun_modes.empty() ) {
        menu_options.emplace_back( -1, "", "  " + std::string( _( "Firing mode" ) ), false, 0 );
        menu_options.back().is_header = true;
        for( auto it = gun_modes.begin(); it != gun_modes.end(); ++it ) {
            const bool active_gun_mode = ccb::domains::items::gun_get_mode_id( *( relevant ) ) == it->first;
            const gun_mode &firing_mode = it->second;
            std::string text = firing_mode.target == relevant ? firing_mode.tname() : firing_mode->tname();
            if( firing_mode.rpm > 0 || firing_mode.target != relevant ) {
                text = firing_mode.firing_label( text );
            }
            text += ( active_gun_mode ? _( " (active)" ) : "" );
            const int ret_id = firing_modes_range.first + static_cast<int>( std::distance(
                                   gun_modes.begin(), it ) );
            menu_options.emplace_back( ret_id, it->first.str(), text, true, -1 );
            menu_options.back().highlight_green = active_gun_mode;
        }
    }
    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = _( "Select preferences" );
    cfg.allow_cancel = true;
    const int selected_ret = ccb::sim::prompts::choose_combat_menu(
                                 "ranged::switch_mode", cfg, menu_options );

    bool refresh = false;
    if( selected_ret >= firing_modes_range.first && selected_ret < firing_modes_range.second ) {
        // gun mode select
        const std::map < gun_mode_id, gun_mode > all_gun_modes = ccb::domains::items::gun_all_modes( *
                ( relevant ) );
        int skip = selected_ret - firing_modes_range.first;
        for( const std::pair < const gun_mode_id, gun_mode > &it : all_gun_modes ) {
            if( skip-- == 0 ) {
                if( ccb::domains::items::gun_current_mode( *( relevant ) ).melee() ) {
                    refresh = true;
                }
                ccb::domains::items::gun_set_mode( *( relevant ),  it.first );
                break;
            }
        }
    } else if( selected_ret >= aim_modes_range.first && selected_ret < aim_modes_range.second ) {
        // aiming mode select
        aim_mode = aim_types.begin();
        std::advance( aim_mode, selected_ret - aim_modes_range.first );
        you->set_preferred_aiming_mode( aim_mode->action );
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
        if( ccb::domains::items::gun_current_mode( *( relevant ) ).melee() ) {
            refresh = true;
            range = ccb::domains::items::current_reach_range( *( relevant ),  *you ).first;
        } else {
            ammo = activity->reload_loc ? activity->reload_loc.get_item()->type :
                   ccb::domains::items::ammo_data( *( ccb::domains::items::gun_current_mode( *
                                                   ( relevant ) ).target ) );
            if( activity->reload_loc ) {
                item temp_weapon = *relevant;
                temp_weapon.ammo_set( ammo->get_id() );
                range = ccb::domains::items::gun_range( *( ccb::domains::items::gun_current_mode(
                        temp_weapon ).target ),  you );
            } else {
                range = ccb::domains::items::gun_range( *( ccb::domains::items::gun_current_mode( *
                                                        ( relevant ) ).target ),  you );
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
        item::reload_option opt = ccb::legacy_frontends::menus::run_with_interactive_choices(
        you->world() != nullptr ? *you->world() : g->runtime(), [&]() {
            return you->select_ammo( gun );
        } );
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
    const double hold_recoil = you->body_state().recoil;
    aim_gun_for_moves( *you, *relevant, dst, 10 );
    add_msg_debug( debugmode::debug_filter::DF_RANGED,
                   "you reduced recoil from %f to %f in 10 moves",
                   hold_recoil, you->body_state().recoil );
    set_last_target();
    last_aim_pos = dst;
    // We've changed pc.recoil, update penalty
    recalc_aim_turning_penalty();

    return you->get_moves() > 0;
}

bool target_ui::action_drop_aim()
{
    you->body_state().recoil = MAX_RECOIL;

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

} // namespace ccb::internal::combat_split
