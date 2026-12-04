#include "do_turn.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

#include "mp_client_conn.h"
#include "mp_gamestate.h"
#include "mp_world_session.h"
#include "mp_inventory_activity.h"
#include "translation.h"

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <ratio>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_type.h"
#include "avatar.h"
#include "bionics.h"
#include "cached_options.h"
#include "calendar.h"
#include "character_turn.h"
#include "current_map.h"
#include "player_control.h"
#include "lua_platform_hooks.h"
#include "lua_platform_loader.h"
#include "cata_variant.h"
#include "craft_reservation.h"
#include "clzones.h"
#include "coordinates.h"
#include "creature_tracker.h"
#include "debug.h"
#include "debug_capture.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "field.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "game_constants.h"
#include "gamemode.h"
#include "help.h"
#include "input_replay.h"
#include "item_wakeup.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "memorial_logger.h"
#include "messages.h"
#include "mission.h"
#include "monster.h"
#include "mtype.h"
#include "music.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "profiling.h"
#include "rng.h"
#include "scent_map.h"
#include "sdlsound.h"
#include "simple_pathfinding.h"
#include "sounds.h"
#include "stats_tracker.h"
#include "string_formatter.h"
#include "timed_event.h"
#include "translations.h"
#include "type_id.h"
#include "uistate.h"
#include "units.h"
#include "vehicle.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "sim/prompts/prompt_port_registry.h"
#include "sim/prompts/gameplay_bridge_port.h"

class Creature;

static const activity_id ACT_AUTODRIVE( "ACT_AUTODRIVE" );
static const activity_id ACT_FIRSTAID( "ACT_FIRSTAID" );
static const activity_id ACT_MIGRATION_CANCEL( "ACT_MIGRATION_CANCEL" );
static const activity_id ACT_MOUNTED_CHARGE( "ACT_MOUNTED_CHARGE" );
static const activity_id ACT_OPERATION( "ACT_OPERATION" );

static const bionic_id bio_alarm( "bio_alarm" );

static const efftype_id effect_controlled( "controlled" );
static const efftype_id effect_npc_suspend( "npc_suspend" );
static const efftype_id effect_ridden( "ridden" );
static const efftype_id effect_sleep( "sleep" );

static const event_statistic_id event_statistic_last_words( "last_words" );

static const json_character_flag json_flag_NO_SCENT( "NO_SCENT" );

static const trait_id trait_HAS_NEMESIS( "HAS_NEMESIS" );

#if defined(__ANDROID__)
extern std::map<std::string, std::list<input_event>> quick_shortcuts_map;
extern bool add_best_key_for_action_to_quick_shortcuts( action_id action,
        const std::string &category, bool back );
#endif

#define dbg(x) DebugLog((x),D_GAME) << __FILE__ << ":" << __LINE__ << ": "

namespace turn_handler
{
namespace
{

void handle_world_end_after_death( ccb::sim::WorldRuntime &wr, const avatar &u )
{
    std::vector<std::string> characters = ccb::domains::game::list_active_saves( wr );
    // remove current player from the active characters list, as they are dead
    std::vector<std::string>::iterator curchar = std::find( characters.begin(),
            characters.end(), u.get_save_id() );
    if( curchar != characters.end() ) {
        characters.erase( curchar );
    }

    const options_manager *const opts = u.world() != nullptr ? u.world()->options() : wr.options();
    if( characters.empty() ) {
        bool queryDelete = false;
        bool queryReset = false;

        if( options_manager::get_option<std::string>( opts, "WORLD_END" ) == "query" ) {
            bool decided = false;
            std::string buffer = _( "Warning: NPC interactions and some other global flags "
                                    "will not all reset when starting a new character in an "
                                    "already-played world.  This can lead to some strange "
                                    "behavior.\n\n"
                                    "Are you sure you wish to keep this world?"
                                  );

            const std::vector<ccb::sim::prompts::PromptMenuOption> options = {
                { 0, "reset", _( "Reset world" ), true, 'r' },
                { 1, "delete", _( "Delete world" ), true, 'd' },
                { 2, "keep", _( "Keep world" ), true, 'k' },
            };
            ccb::sim::prompts::PromptMenuConfig cfg;
            cfg.title = _( "World end" );
            cfg.allow_cancel = false;

            for( int attempt = 0; !decided && attempt < 16; ++attempt ) {
                const int choice = ccb::sim::prompts::choose_gameplay_menu(
                                       "turn_handler::cleanup_at_end", cfg, options );
                switch( choice ) {
                    case 0:
                        queryReset = true;
                        decided = true;
                        break;
                    case 1:
                        queryDelete = true;
                        decided = true;
                        break;
                    case 2:
                        if( ccb::sim::prompts::confirm_gameplay_yn(
                                "turn_handler::cleanup_at_end_keep", buffer ) ) {
                            decided = true;
                        }
                        break;
                    default:
                        decided = true;
                        break;
                }
            }
        }

        if( queryDelete ||
            options_manager::get_option<std::string>( opts, "WORLD_END" ) == "delete" ||
            queryReset ||
            options_manager::get_option<std::string>( opts, "WORLD_END" ) == "reset" ) {
            ccb::sim::WorldRuntime *rt = u.world() != nullptr ? u.world() : &wr;
            worldfactory *wf = rt->worlds();
            WORLD *cur = rt->current_world();
            if( wf != nullptr && cur != nullptr ) {
                const bool delete_folder = queryDelete ||
                                           options_manager::get_option<std::string>( opts, "WORLD_END" ) == "delete";
                wf->delete_world( cur->world_name, delete_folder );
            }
        }
    } else if( options_manager::get_option<std::string>( opts, "WORLD_END" ) != "keep" ) {
        std::string tmpmessage;
        for( auto &character : characters ) {
            tmpmessage += "\n  ";
            tmpmessage += character;
        }
        const std::string retained_msg = string_format( _( "World retained.  Characters remaining:%s" ),
                                         tmpmessage );
        ccb::sim::prompts::notify_gameplay_popup(
            "turn_handler::cleanup_at_end", retained_msg );
    }
}

} // namespace

bool cleanup_at_end_for_runtime( ccb::sim::WorldRuntime &wr )
{
    // The game instance survives returning to the main menu.
    ccb::domains::game::wait_popup_reset( wr );
    ccb::domains::game::set_first_redraw_since_waiting_started( wr, true );

    avatar &u = wr.u();
    cata_mp::world_session &session = *wr.multiplayer_session();
    const std::string &client_exit_reason = session.client_turn.exit_reason;
    if( cata_mp::is_client_mode( session ) && !client_exit_reason.empty() ) {
        ccb::sim::prompts::notify_gameplay_popup(
            "turn_handler::cleanup_at_end", client_exit_reason );
    }
    ccb::sim::SimWorld &sw = *wr.sim_world();
    if( sw.uquit == QUIT_DIED || sw.uquit == QUIT_SUICIDE ) {
        // Put (non-hallucinations) into the overmap so they are not lost.
        for( monster &critter : wr.creatures()->all_monsters() ) {
            ccb::domains::game::despawn_monster( wr, critter );
        }
        // if player has "hunted" trait, remove their nemesis monster on death
        if( u.has_trait( trait_HAS_NEMESIS ) ) {
            overmapbuffer &omb = ( u.world() && u.world()->overmaps() ) ? *u.world()->overmaps() :
                                 *wr.overmaps();
            omb.remove_nemesis( u.getID() );
        }
        // Reset NPC factions and disposition
        ccb::domains::game::reset_npc_dispositions( wr );
        // Save the factions', missions and set the NPC's overmap coordinates
        // Npcs are saved in the overmap.
        ccb::domains::game::save_factions_missions_npcs(
            wr ); //missions need to be saved as they are global for all saves.

        // and the overmap, and the local map.
        ccb::domains::game::save_maps( wr ); //Omap also contains the npcs who need to be saved.

        //save achievements entry
        ccb::domains::game::save_achievements( wr );

        // Notify connected clients before the death screen takes focus so they
        // see "partner died" instead of a raw socket-drop spam.
        if( cata_mp::is_hosting( session ) ) {
            cata_mp::notify_client_host_died( session );
        }
        ccb::domains::game::death_screen( wr );
        // See game::save(): freeze the wall-clock delta under replay so playtime
        // (and anything derived from the game_over event) is reproducible.
        std::chrono::seconds time_since_load =
            replay_mode == replay_mode_t::replay
            ? std::chrono::seconds( 0 )
            : std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - sw.time_of_last_load );
        std::chrono::seconds total_time_played = sw.time_played_at_last_load + time_since_load;
        wr.events()->send<event_type::game_over>( total_time_played );
        // Struck the save_player_data here to forestall Weirdness
        ccb::domains::game::move_save_to_graveyard( wr );
        ccb::domains::game::write_memorial_file(
            wr, wr.stats()->value_of( event_statistic_last_words ).get<cata_variant_type::string>() );
        wr.memorial()->clear();
        handle_world_end_after_death( wr, u );
        if( sw.gamemode ) {
            sw.gamemode = get_special_game( special_game_type::NONE, &wr ); // null gamemode or something..
        }
    }

    //Reset any offset due to driving
    ccb::domains::game::set_driving_view_offset( wr, point_rel_ms::zero );

    //clear all sound channels
    sfx::fade_audio_channel( sfx::channel::any, 300 );
    sfx::fade_audio_group( sfx::group::weather, 300 );
    sfx::fade_audio_group( sfx::group::time_of_day, 300 );
    sfx::fade_audio_group( sfx::group::context_themes, 300 );
    sfx::fade_audio_group( sfx::group::low_stamina, 300 );

    wr.zones()->clear();

    // Stop/join producers and invalidate session state before releasing maps.
    cata_mp::mp_on_world_exit( wr );
    if( mapbuffer *mb = wr.submaps() ) {
        mb->clear();
    }
    if( overmapbuffer *omb = wr.overmaps() ) {
        omb->clear();
    }

#if defined(__ANDROID__)
    quick_shortcuts_map.clear();
#endif
    return true;
}

} // namespace turn_handler

namespace
{
struct prefix_activity_suppression_guard {
    ccb::sim::SimWorld &sw;
    bool prev_suppress = false;
    explicit prefix_activity_suppression_guard( ccb::sim::SimWorld &sim_world_ref,
            bool suppress_prefix_activity ) noexcept
        : sw( sim_world_ref ), prev_suppress( sim_world_ref.suppress_prefix_avatar_activity ) {
        sw.suppress_prefix_avatar_activity = suppress_prefix_activity;
    }
    ~prefix_activity_suppression_guard() noexcept {
        sw.suppress_prefix_avatar_activity = prev_suppress;
    }
};
} // namespace

void handle_key_blocking_activity( int timeout )
{
    ccb::sim::prompts::poll_activity_interrupt_ui( timeout );
}

namespace
{
void update_avatar_memory( avatar &u, const ccb::sim::WorldRuntime &wr )
{
    // Memory belongs to the local observer even when the host owns simulation.
    const bool view_blocked = u.has_effect( effect_sleep ) ||
                              ( u.mind().activity.id() != ACT_AUTODRIVE &&
                                static_cast<bool>( u.mind().activity.get_progress_message( u ) ) );
    if( !view_blocked ) {
        map &here = ( u.world() != nullptr && u.world()->active_map_context() != nullptr ) ?
                    u.world()->current_map() : wr.current_map();
        ccb::domains::maps::update_map_memory( here,  u );
    }
}

void process_npc_sounds( game &owner, avatar &host )
{
    map &primary = owner.sim_world().m;
    const auto &session = owner.multiplayer_session();
    const bool regional = session.has_regions();
    for( npc &actor : owner.all_npcs() ) {
        if( !regional && rl_dist( actor.pos_abs(), host.pos_abs() ) >= MAX_VIEW_DISTANCE ) {
            continue;
        }
        map *const terrain = regional ? session.loaded_map_at( primary, actor.pos_abs_sm() ) :
                             &primary;
        if( !terrain ) {
            continue;
        }
        std::optional<swap_map> context;
        if( terrain != &primary ) {
            context.emplace( *terrain );
        }
        sounds::process_sound_markers( &actor );
    }
}

void update_character_environment( Character &u, const ccb::sim::WorldRuntime &wr )
{
    ccb::domains::character::update_bodytemp( u );
    {
        weather_manager &weather = *( u.world() != nullptr ? u.world() : &wr )->weather();
        ccb::domains::character::update_body_wetness( u,  *weather.weather_precise );
        ccb::domains::character::apply_wetness_morale( u,  weather.temperature );
    }

    if( calendar::once_every( u.world(), 1_minutes ) ) {
        ccb::domains::character::update_morale( u );
    }
}

void finish_character_turn( Character &u )
{
    if( calendar::once_every( u.world(), 9_turns ) ) {
        u.check_and_recover_morale();
    }

    // reset player noise
    u.body_state().volume = 0;
}

void update_avatar_power_display( avatar &u )
{
    // Display-only delta; authoritative power itself arrives in the body frame.
    u.power_balance = u.get_power_level() - u.power_prev_turn;
    u.power_prev_turn = u.get_power_level();
}

void process_avatar_activity( avatar &u, ccb::sim::WorldRuntime &wr,
                              const bool poll_interrupt = true )
{
    // Poll between actor calls, never inside one: cancellation may destroy
    // the currently running actor.  Some zone stages do not consume moves,
    // so waiting until the whole move budget is spent can starve input.
    static std::chrono::steady_clock::time_point last_poll = std::chrono::steady_clock::now();
    ccb::sim::WorldRuntime *const rt = u.world() != nullptr ? u.world() : &wr;
    ccb::sim::ChoiceSession *const choices = &rt->activity_choices();
    std::optional<ccb::sim::ScopedChoiceSession> bind_choices;
    bind_choices.emplace( *rt, choices );
    while( u.get_moves() > 0 && u.mind().activity ) {
        if( choices != nullptr && choices->has_pending_choice() ) {
            break;
        }
        if( poll_interrupt ) {
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            // A charge advances one tile per actor call.  Poll at every tile so a
            // fast mount cannot consume all four steps before cancellation input.
            if( u.mind().activity.id() == ACT_MOUNTED_CHARGE ||
                now - last_poll >= std::chrono::milliseconds( 100 ) ) {
                last_poll = now;
                handle_key_blocking_activity( 0 );
                if( !u.mind().activity || u.get_moves() <= 0 ) {
                    break;
                }
            }
        }
        u.mind().activity.do_turn( u );
        if( choices != nullptr && choices->has_pending_choice() ) {
            break;
        }
    }
}

static void process_single_monster_turn( game &g_inst, avatar &u, map &m, monster &critter,
        bool has_creature_do_turn, bool has_monster_do_turn, std::string &mon_slow_log )
{
    const std::chrono::steady_clock::time_point mon_t0 = std::chrono::steady_clock::now();
    const tripoint_bub_ms critter_pos = critter.pos_bub( m );

    // Critters in impassable tiles get pushed away, unless it's not impassable for them
    if( !critter.is_dead() && ( m.impassable( critter_pos ) &&
                                !ccb::domains::maps::get_impassable_field_at( m, critter_pos ).has_value() ) &&
        !critter.can_move_to( critter_pos ) ) {
        dbg( D_ERROR ) << "game:monmove: " << critter.name()
                       << " can't move to its location!  (" << critter_pos.x()
                       << ":" << critter_pos.y() << ":" << critter_pos.z() << "), "
                       << m.tername( critter_pos );
        add_msg_debug( debugmode::DF_MONSTER, "%s can't move to its location!  (%d,%d,%d), %s",
                       critter.name(),
                       critter_pos.x(), critter_pos.y(), critter_pos.z(), m.tername( critter_pos ) );
        bool okay = false;
        for( const tripoint_bub_ms &dest : m.points_in_radius( critter_pos, 3 ) ) {
            if( critter.can_move_to( dest ) && g_inst.is_empty( dest ) ) {
                critter.setpos( m, dest );
                okay = true;
                break;
            }
        }
        if( !okay ) {
            // die of "natural" cause (overpopulation is natural)
            critter.die( &m, nullptr );
        }
    }

    if( !critter.is_dead() ) {
        if( has_creature_do_turn || has_monster_do_turn ) {
            cata::lua_platform::native_callback_arguments payload = {
                {
                    "creature",
                    static_cast<const Creature *>( &critter )
                }
            };
            if( has_creature_do_turn ) {
                cata::lua_platform::dispatch_native_hook(
                    "on_creature_do_turn", payload );
            }
            if( has_monster_do_turn ) {
                payload.front().name = "monster";
                cata::lua_platform::dispatch_native_hook(
                    "on_monster_do_turn", payload );
            }
        }
        if( !critter.is_dead() ) {
            critter.process_turn();
        }
    }

    ccb::domains::maps::creature_in_field( m, critter );
    if( calendar::once_every( critter.world(), 1_days ) ) {
        if( critter.has_flag( mon_flag_MILKABLE ) ) {
            critter.refill_udders();
        }
        critter.try_biosignature();
        critter.try_reproduce();
    }
    creature_tracker &creatures = *( critter.world() != nullptr ? critter.world() :
                                     &g_inst.runtime() )->creatures();
    while( critter.get_moves() > 0 && !critter.is_dead() &&
           creatures.is_present( &critter ) && !critter.has_effect( effect_ridden ) ) {
        critter.made_footstep = false;
        // Controlled critters don't make their own plans
        if( !critter.has_effect( effect_controlled ) ) {
            // Formulate a path to follow
            critter.plan();
        } else {
            critter.set_moves( 0 );
            break;
        }
        if( !critter.is_dead() && !creatures.is_present( &critter ) ) {
            break;
        }
        critter.move(); // Move one square, possibly hit u
        if( !critter.is_dead() && !creatures.is_present( &critter ) ) {
            break;
        }
        critter.process_triggers();
        ccb::domains::maps::creature_in_field( m, critter );
    }

    if( !critter.is_dead() && !critter.is_hallucination() &&
        rl_dist( u.pos_abs(), critter.pos_abs() ) < u.enchantment_cache->modify_value(
            enchant_vals::mod::MOTION_ALARM, 0 ) ) {
        if( ccb::domains::character::has_active_bionic( u, bio_alarm ) ) {
            ccb::domains::character::mod_power_level( u, -bio_alarm->power_trigger );
            ccb::sim::messages::push( u.world(),  m_warning, _( "Your motion alarm goes off!" ) );
            g_inst.cancel_activity_or_ignore_query( distraction_type::motion_alarm,
                                                    _( "Your motion alarm goes off!" ) );
        } else {
            ccb::sim::messages::push( u.world(),  m_warning, _( "You suddenly feel alerted!" ) );
            g_inst.cancel_activity_or_ignore_query( distraction_type::motion_alarm,
                                                    _( "Your instincts warn you for danger!" ) );
        }
        if( u.has_effect( effect_sleep ) ) {
            u.wake_up();
        }
    }

    if( cata_mp::is_hosting( g_inst.multiplayer_session() ) ) {
        const int mon_ms = static_cast<int>(
                               std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - mon_t0 ).count() );
        if( mon_ms >= 10 ) {
            mon_slow_log += " " + critter.type->id.str() + "=" + std::to_string( mon_ms ) + "ms";
        }
    }
}

static void process_single_npc_turn( game &g_inst, map &m, npc &guy, bool regional,
                                     bool has_creature_do_turn, bool has_npc_do_turn )
{
    if( regional ) {
        guy.update_ai_map_origin( m );
    }
    // Network input replaces AI, not physical character turns. The same
    // owned-character path below advances effects/body without NPC actions.
    const bool remote_controlled = cata_mp::prepare_remote_character_turn( guy );
    if( remote_controlled ) {
        cata_mp::mp_tick_proxy_activity( guy );
    }
    if( has_creature_do_turn || has_npc_do_turn ) {
        cata::lua_platform::native_callback_arguments payload = {
            {
                "creature",
                static_cast<const Creature *>( &guy )
            }
        };
        if( has_creature_do_turn ) {
            cata::lua_platform::dispatch_native_hook(
                "on_creature_do_turn", payload );
        }
        if( has_npc_do_turn ) {
            payload.front().name = "npc";
            cata::lua_platform::dispatch_native_hook(
                "on_npc_do_turn", payload );
        }
    }
    const std::chrono::steady_clock::time_point npc_t0 = std::chrono::steady_clock::now();
    // Ownership, not transport membership, decides who supplies actions.
    // Keep physical phases in the existing NPC order; a local controller
    // must not also have its move budget consumed by autonomous NPC AI.
    const bool player_controlled = g_inst.player_controls().is_claimed( guy );
    int turns = 0;
    int real_count = 0;
    const int count_limit = std::max( 10, guy.get_moves() / 64 );
    if( guy.is_mounted() ) {
        ccb::domains::character::check_mount_is_spooked( guy );
    }
    ccb::domains::maps::creature_in_field( m, guy );
    if( player_controlled ) {
        g_inst.player_controls().process_turn( guy );
    } else if( !guy.has_effect( effect_npc_suspend ) ) {
        guy.process_turn();
    }
    while( !player_controlled && !guy.is_dead() && ( !guy.in_sleep_state() ||
            guy.mind().activity.id() == ACT_OPERATION ||
            guy.mind().activity.id() == ACT_MIGRATION_CANCEL ) &&
           guy.get_moves() > 0 && turns < 10 ) {
        const int moves = guy.get_moves();
        const bool has_destination = guy.has_destination_activity();
        guy.move();
        if( moves == guy.get_moves() ) {
            // Count every time we exit npc::move() without spending any moves.
            real_count++;
            if( has_destination == guy.has_destination_activity() || real_count > count_limit ) {
                turns++;
            }
        }
        // Turn on debug mode when in infinite loop
        // It has to be done before the last turn, otherwise
        // there will be no meaningful debug output.
        if( turns == 9 ) {
            debugmsg( "NPC '%s' entered infinite loop, npc activity id: '%s'",
                      guy.get_name(), guy.mind().activity.id().str() );
        }
    }

    // If we spun too long trying to decide what to do (without spending moves),
    // Invoke cognitive suspension to prevent an infinite loop.
    if( turns == 10 ) {
        ccb::sim::messages::push( guy.world(),  _( "%s faints!" ), guy.get_name() );
        guy.reboot();
    }

    if( !guy.is_dead() ) {
        if( player_controlled ) {
            if( g_inst.player_controls().update_body( guy ) ) {
                // Updates last_updated as well, so release/unload cannot
                // replay this interval through NPC catch-up. AI schedules
                // must not wake or redirect a player-controlled character.
                update_character_environment( guy, g_inst.runtime() );
                finish_character_turn( guy );
            }
        } else {
            guy.npc_update_body();
        }
    }

    if( remote_controlled ) {
        cata_mp::finish_remote_character_turn( guy );
    }

    if( cata_mp::is_hosting( g_inst.multiplayer_session() ) ) {
        const int npc_ms = static_cast<int>(
                               std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now() - npc_t0 ).count() );
        if( npc_ms >= 10 ) {
            cata_mp::mp_log( "[cdda-mp] monmove slow NPC: " + guy.get_name() +
                             " activity=" + guy.mind().activity.id().str() +
                             " " + std::to_string( npc_ms ) + "ms" );
        }
    }
}

static void monmove( game &g_inst, avatar &u )
{
    CATA_PROFILE_SCOPE();
    g_inst.cleanup_dead();
    map &primary = ( u.world() != nullptr && u.world()->active_map_context() != nullptr ) ?
                   u.world()->current_map() : g_inst.runtime().current_map();
    const cata_mp::world_session &session = g_inst.multiplayer_session();
    const bool regional = session.has_regions();

    int mon_count = 0;
    std::string mon_slow_log;
    const bool has_creature_do_turn =
        cata::lua_platform::has_native_hook( "on_creature_do_turn" );
    const bool has_monster_do_turn =
        cata::lua_platform::has_native_hook( "on_monster_do_turn" );
    const bool has_npc_do_turn =
        cata::lua_platform::has_native_hook( "on_npc_do_turn" );
    for( monster &critter : g_inst.all_monsters() ) {
        map *const owner = regional ? session.loaded_map_at( primary, critter.pos_abs_sm() ) :
                           &primary;
        if( !owner || !owner->inbounds( critter.pos_abs() ) ) {
            continue;
        }
        map &m = *owner;
        std::optional<swap_map> context;
        if( &m != &primary ) {
            context.emplace( m );
        }
        ++mon_count;
        process_single_monster_turn( g_inst, u, m, critter, has_creature_do_turn,
                                     has_monster_do_turn, mon_slow_log );
    }

    if( cata_mp::is_hosting( session ) && !mon_slow_log.empty() ) {
        cata_mp::mp_log( "[cdda-mp] monmove slow monsters (count=" +
                         std::to_string( mon_count ) + "):" + mon_slow_log );
    }

    g_inst.cleanup_dead();

    // The remaining monsters are all alive, but may be outside of the reality bubble.
    // If so, despawn them. This is not the same as dying, they will be stored for later and the
    // monster::die function is not called.
    g_inst.despawn_nonlocal_monsters();

    // Now, do active NPCs.
    for( npc &guy : g_inst.all_npcs() ) {
        map *const owner = regional ? session.loaded_map_at( primary, guy.pos_abs_sm() ) :
                           &primary;
        if( !owner ) {
            continue;
        }
        map &m = *owner;
        std::optional<swap_map> context;
        if( &m != &primary ) {
            context.emplace( m );
        }
        process_single_npc_turn( g_inst, m, guy, regional, has_creature_do_turn, has_npc_do_turn );
    }
    g_inst.cleanup_dead();
}

void overmap_npc_move( game &g_inst, const avatar &u )
{
    std::vector<npc *> travelling_npcs;
    static constexpr int move_search_radius = 600;
    overmapbuffer &omb = ( u.world() && u.world()->overmaps() ) ? *u.world()->overmaps() :
                         *g_inst.runtime().overmaps();
    for( auto &elem : omb.get_npcs_near_player( move_search_radius ) ) {
        if( !elem ) {
            continue;
        }
        npc *npc_to_add = elem.get();
        // A native player supplies travel decisions even outside the local
        // action radius. Preserve the legacy network proxy path until migrated.
        if( npc_to_add->has_native_player_control() ) {
            continue;
        }
        if( ( !npc_to_add->is_active() || rl_dist( u.pos_bub(), npc_to_add->pos_bub() ) > SEEX * 2 ) &&
            npc_to_add->mission == NPC_MISSION_TRAVELLING ) {
            travelling_npcs.push_back( npc_to_add );
        }
    }
    bool npcs_need_reload = false;
    for( npc *&elem : travelling_npcs ) {
        if( elem->has_omt_destination() ) {
            if( !elem->mind().omt_path.empty() ) {
                if( rl_dist( elem->mind().omt_path.back(), elem->pos_abs_omt() ) > 2 ) {
                    // recalculate path, we got distracted doing something else probably
                    elem->mind().omt_path.clear();
                } else if( elem->mind().omt_path.back() == elem->pos_abs_omt() ) {
                    elem->mind().omt_path.pop_back();
                }
            }
            if( elem->mind().omt_path.empty() ) {
                elem->mind().omt_path = omb.get_travel_path( elem->pos_abs_omt(), elem->goal,
                                                      overmap_path_params::for_npc() ).points;
                if( elem->mind().omt_path.empty() ) { // goal is unreachable, or already reached goal, reset it
                    elem->goal = npc::no_goal_point;
                }
            } else {
                elem->travel_overmap( elem->mind().omt_path.back() );
                npcs_need_reload = true;
            }
        }
        if( !elem->has_omt_destination() && calendar::once_every( &g_inst.runtime(), 1_hours ) &&
            ccb::sim::random::chance( u.world(),  3 ) ) {
            // travelling destination is reached/not set, try different one
            elem->set_omt_destination();
        }
    }
    if( npcs_need_reload ) {
        g_inst.reload_npcs();
    }
}

} // namespace

void game::handle_progress_ui()
{

    // handle activity/progress/waiting UI
    const bool player_is_sleeping = sim_world().u.has_effect( effect_sleep );
    bool wait_redraw = false;
    std::string wait_message;
    time_duration wait_refresh_rate;
    if( player_is_sleeping ) {
        wait_redraw = true;
        wait_message = _( "Wait till you wake up…" );
        wait_refresh_rate = 30_minutes;
    } else if( const std::optional<std::string> progress = sim_world().u.mind().activity.get_progress_message( sim_world().u ) ) {
        wait_redraw = true;
        wait_message = *progress;
        // MP: when our local activity is ACT_HELP_PARTNER, mirror the partner's
        // reported progress.  Our own moves_total uses a long fallback that
        // doesn't track the actual craft/build/etc the partner is doing.
        if( ( cata_mp::is_client_mode( multiplayer_session() ) ||
              cata_mp::is_hosting( multiplayer_session() ) ) &&
            sim_world().u.mind().activity.id().str() == "ACT_HELP_PARTNER" ) {
            wait_message = string_format( _( "%s: %d%%" ),
                                          sim_world().u.mind().activity.get_verb().translated(),
                                          cata_mp::partner_activity_pct( runtime() ) );
        }
        if( sim_world().u.mind().activity.is_interruptible() && sim_world().u.mind().activity.interruptable_with_kb ) {
            wait_message += string_format( _( "\n%s to interrupt" ), press_x( ACTION_PAUSE ) );
        }
        if( sim_world().u.mind().activity.id() == ACT_AUTODRIVE ) {
            wait_refresh_rate = 1_turns;
        } else if( sim_world().u.mind().activity.id() == ACT_FIRSTAID ) {
            wait_refresh_rate = 5_turns;
        } else {
            wait_refresh_rate = 5_minutes;
        }
        // In lockstep MP, cap to 1_turns so the progress bar updates every grant
        // cycle.  In FF mode turns race at CPU speed — don't cap here, handled below.
        if( cata_mp::is_client_mode( multiplayer_session() ) ||
            cata_mp::is_hosting( multiplayer_session() ) ) {
            if( !cata_mp::should_fast_forward( runtime() ) ) {
                wait_refresh_rate = 1_turns;
            }
        }
    }
    if( wait_redraw ) {
        // FF mode: bypass the calendar gate entirely and use a wall-clock cap
        // (~100ms = ~10 Hz).  This lets thousands of game turns race through
        // per second while the progress popup still updates smoothly.
        static std::chrono::steady_clock::time_point s_last_ff_redraw =
            std::chrono::steady_clock::time_point {};
        const bool ff_active = cata_mp::should_fast_forward( runtime() );
        const bool ff_redraw_due = [&] {
            if( !ff_active )
        {
            return false;
        }
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        if( first_redraw_since_waiting_started ||
                std::chrono::duration_cast<std::chrono::milliseconds>( now - s_last_ff_redraw ).count() >= 100 )
            {
                s_last_ff_redraw = now;
                return true;
            }
            return false;
        }();
        if( ff_redraw_due ||
            ( !ff_active && ( first_redraw_since_waiting_started ||
                              calendar::once_every( runtime(), std::min( 1_minutes, wait_refresh_rate ) ) ) ) ) {
            if( ff_redraw_due || first_redraw_since_waiting_started ||
                calendar::once_every( runtime(), wait_refresh_rate ) ) {
                ccb::sim::prompts::redraw_gameplay_ui();
            }

            ccb::sim::prompts::show_gameplay_wait_overlay( wait_message );
            first_redraw_since_waiting_started = false;
        }
    } else {
        // Nothing to wait for now
        wait_popup_reset();
        first_redraw_since_waiting_started = true;
    }
}

bool game::do_turn()
{
    CATA_PROFILE_SCOPE();
    // If a replay's input log has drained, save and request quit before doing
    // any more simulation. Checked at the top of every turn so it fires no matter
    // which input path drained the log (avatar action loop, a modal menu, a
    // query); a single in-loop check missed cases where the avatar loop was not
    // re-entered. One-shot, so it only triggers the save once.
    if( input_replay::replay_just_finished() ) {
        if( input_replay::had_input_failure() || !save() ) {
            throw input_replay::replay_error( "Replay did not reach a successful save boundary" );
        }
        sim_world().uquit = QUIT_SAVED;
    }

    if( is_game_over() ) {
        return turn_handler::cleanup_at_end_for_runtime( runtime() );
    }

    ccb::sim::session::drain_renderer_recovery();

    if( cata_mp::is_client_mode( multiplayer_session() ) ) {
        // The host advances the world. View updates and input polling cannot
        // tick terrain, monsters, missions or world Lua hooks a second time.
        cata_mp::process_session_turn( runtime() );
        if( is_game_over() ) {
            return turn_handler::cleanup_at_end_for_runtime( runtime() );
        }
        cata_mp::client_finish_ready_firearm_activity( runtime() );
        cata_mp::client_update_inventory_activity_view( runtime() );
        const bool advance_view = cata_mp::client_begin_simulation_turn( multiplayer_session() );
        map &here = runtime().current_map();
        if( advance_view ) {
            if( sim_world().new_game ) {
                sim_world().new_game = false;
                runtime().weather()->on_game_start();
            }
            runtime().weather()->temperature_cache.clear();
            runtime().weather()->update_weather();
            reset_light_level();
            for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; ++z ) {
                ccb::domains::maps::set_lightmap_cache_dirty( here,  z );
            }
            const bool sleeping = sim_world().u.has_effect( effect_sleep );
            const int moves = sim_world().u.get_moves();
            const activity_id activity = sim_world().u.mind().activity.id();
            cata_mp::set_client_turn_activity( multiplayer_session(),
                                               sim_world().u.mind().activity ? activity.str() : "" );
            process_avatar_activity( sim_world().u, runtime() );
            if( moves > 0 && ( sleeping || sim_world().u.has_effect( effect_sleep ) ) ) {
                sim_world().u.set_moves( 0 );
            }
            if( moves > 0 && sim_world().u.get_moves() <= 0 ) {
                cata_mp::client_dispatch_wait_for_activity( runtime(), activity, true );
            }
        }
        if( do_avatar_action_loop() ) {
            return turn_handler::cleanup_at_end_for_runtime( runtime() );
        }
        if( sim_world().u.get_moves() <= 0 ) {
            ccb::sim::session::pump_input_events();
            handle_key_blocking_activity( 0 );
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
        }
        if( advance_view ) {
            update_avatar_memory( sim_world().u, runtime() );
            here.invalidate_visibility_cache();
            // Body, effects, item processing and recurring scripts belong to
            // the server. A new view clock only advances presentation/input.
            sim_world().u.body_state().volume = 0;
            update_avatar_power_display( sim_world().u );
            sounds::process_sound_markers( &sim_world().u );
        }
        present_turn();
        return false;
    }

    simulate_turn_prefix();

    // Keep multiplayer entirely outside the single-player turn path.  The
    // false branch is stable for the lifetime of a solo session, so it is
    // cheap for the CPU to predict and no MP queue, cleanup, logging or UI
    // synchronization function is entered.
    if( cata_mp::is_session_active( multiplayer_session() ) ) {
        cata_mp::process_session_turn( runtime() );
    }

    if( do_avatar_action_loop() ) {
        return turn_handler::cleanup_at_end_for_runtime( runtime() );
    }
    simulate_turn_suffix();
    save_pending_dimension_checkpoint();
    present_turn();

    return false;
}

bool game::step_headless_turn( bool process_avatar_activities )
{
    CATA_PROFILE_SCOPE();
    if( is_game_over() ) {
        return true;
    }

    const prefix_activity_suppression_guard suppress_guard( sim_world(), true );
    simulate_turn_prefix();
    if( is_game_over() ) {
        return true;
    }

    if( process_avatar_activities && sim_world().u.mind().activity ) {
        process_avatar_activity( sim_world().u, runtime(), /*poll_interrupt=*/false );
        if( is_game_over() ) {
            return true;
        }
    }

    simulate_turn_suffix();
    save_pending_dimension_checkpoint();
    return is_game_over();
}

void game::simulate_turn_prefix()
{
    CATA_PROFILE_SCOPE();
    weather_manager &weather = *runtime().weather();

    // Increment game turn
    if( sim_world().new_game ) {
        sim_world().new_game = false;
        weather.on_game_start();
    } else {
        sim_world().gamemode->per_turn( &runtime() );
        // Only the authority advances the calendar; clients observe host time.
        if( cata_mp::should_advance_calendar( multiplayer_session() ) ) {
            calendar::advance( runtime(), 1_turns );
        }
    }
    if constexpr( cata::lua_platform::is_enabled() ) {
        cata::lua_platform::on_turn();
    }
    //used for dimension swapping
    if( sim_world().swapping_dimensions ) {
        sim_world().swapping_dimensions = false;
    }
    play_music( music::get_music_id_string() );

    // starting a new turn, clear out temperature cache
    weather.temperature_cache.clear();

    if( sim_world().npcs_dirty ) {
        load_npcs();
    }

    timed_event_manager &timed_events = *runtime().timed_events();
    timed_events.process();
    runtime().item_wakeups()->process( calendar::now( runtime() ) );
    if( calendar::once_every( runtime(), 1_hours ) ) {
        get_craft_reservations().bind_world( &runtime() );
        get_craft_reservations().sweep_expired_records();
    }
    runtime().missions()->process_all();
    map &m = runtime().current_map();
    if( calendar::once_every( runtime(), 1_days ) && !sim_world().u.in_sleep_state() ) {
        ccb::domains::character::maybe_gain_insensitivity( sim_world().u );
    }
    // If controlling a vehicle that is owned by someone else
    if( calendar::once_every( runtime(), 1_minutes ) ) {
        if( sim_world().u.body_state().in_vehicle && sim_world().u.body_state().controlling_vehicle ) {
            vehicle *veh = veh_pointer_or_null( m.veh_at( sim_world().u.pos_bub() ) );
            if( veh && !veh->handle_potential_theft( sim_world().u, true ) ) {
                veh->handle_potential_theft( sim_world().u, false, false );
            }
        }
    }

    // If you're inside a wall or something and haven't been telefragged, let's get you out.
    // In client MP mode the server is authoritative for position.
    if( !cata_mp::is_client_mode( multiplayer_session() ) &&
        ( m.impassable( sim_world().u.pos_bub() ) && !ccb::domains::maps::impassable_field_at( m,  sim_world().u.pos_bub() ) ) &&
        !m.has_flag( ter_furn_flag::TFLAG_CLIMBABLE, sim_world().u.pos_bub() ) ) {
        ccb::domains::character::stagger( sim_world().u );
    }

    // If riding a horse - chance to spook
    if( sim_world().u.is_mounted() ) {
        ccb::domains::character::check_mount_is_spooked( sim_world().u );
    }
    overmapbuffer &omb = *runtime().overmaps();
    if( calendar::once_every( runtime(), 1_days ) ) {
        omb.process_mongroups();
    }

    // Move hordes every turn, move_hordes has its own rate limiting
    omb.move_hordes();
    if( !cata_mp::is_client_mode( multiplayer_session() ) &&
        calendar::once_every( runtime(), time_duration::from_minutes( 2.5 ) ) ) {
        omb.move_nemesis();
    }

    debug_hour_timer.print_time( &runtime() );

    local_player_controller().update_body();

    // Use the normal character and map save cycle for eviction. Check cache
    // pressure at most once per game minute.
    if( !cata_mp::is_client_mode( multiplayer_session() ) &&
        options_manager::get_option<bool>( runtime().options(),  "AUTOSAVE" ) &&
        !sim_world().u.is_dead_state() ) {
        if( calendar::once_every( runtime(),
                                  1_turns * options_manager::get_option<int>( runtime().options(),
                                          "AUTOSAVE_TURNS" ) ) ) {
            autosave();
        } else if( calendar::once_every( runtime(), 1_minutes ) ) {
            std::size_t resident_capacity = 0;
            multiplayer_session().visit_resident_maps( m, [&]( const map & terrain ) {
                const std::size_t width = terrain.getmapsize();
                const std::size_t levels = terrain.supports_zlevels() ? OVERMAP_LAYERS : 1;
                resident_capacity += width * width * levels;
            } );
            if( runtime().submaps()->submap_count() > 2 * resident_capacity ) {
                autosave();
            }
        }
    }

    weather.update_weather();

    reset_light_level();
    for( int z = -OVERMAP_DEPTH; z <= OVERMAP_HEIGHT; z++ ) {
        ccb::domains::maps::set_lightmap_cache_dirty( m,  z );
    }

    perhaps_add_random_npc( /* ignore_spawn_timers_and_rates = */ false );

    // In server mode the avatar is a simulation host, not a controllable player.
    if( cata_mp::is_server_mode( multiplayer_session() ) ) {
        sim_world().u.set_moves( 0 );
        sim_world().u.set_hunger( 0 );
        sim_world().u.set_thirst( 0 );
        sim_world().u.set_sleep_deprivation( 0 );
        sim_world().u.set_stamina( sim_world().u.get_stamina_max() );
        sim_world().u.healall( 100 );
    }

    // Clients use their host-clocked character phase in do_turn().
    if( !sim_world().suppress_prefix_avatar_activity ) {
        process_avatar_activity( sim_world().u, runtime() );
    }

    // Process NPC sound events before they move or they hear themselves talking
    process_npc_sounds( *this, sim_world().u );

    music::deactivate_music_id( music::music_id::sound );

    // Process sound events into sound markers for display to the player.
    sounds::process_sound_markers( &sim_world().u );

    if( sim_world().u.is_deaf() ) {
        sfx::do_hearing_loss( -1, &runtime() );
    }
}

static void end_client_activity_turn( ccb::sim::WorldRuntime &rt, const std::string &ended_id,
                                      const bool zero_moves )
{
    cata_mp::world_session &session = *rt.multiplayer_session();
    cata_mp::set_client_turn_activity( session, std::string() );
    cata_mp::client_send_activity_end( session, ended_id );
    if( !cata_mp::is_client_waiting_for_ack( session ) ) {
        if( zero_moves ) {
            rt.u().set_moves( 0 );
        }
        cata_mp::client_dispatch_wait_for_activity( rt, activity_id(), /*force_idle=*/true );
    }
}

bool game::do_avatar_action_loop()
{
    CATA_PROFILE_SCOPE();
    map &m = runtime().current_map();

    // Capture pre-loop state for MP client dispatch.
    const int pre_act_moves = sim_world().u.get_moves();
    const bool pre_act_had_activity = static_cast<bool>( sim_world().u.mind().activity );

    // avatar processes human input through handle_action()
    if( !sim_world().u.has_effect( effect_sleep ) || sim_world().uquit == QUIT_WATCH ) {
        if( sim_world().u.get_moves() > 0 || sim_world().uquit == QUIT_WATCH ) {
            // Tracks the position last memorized inside the step loop below.
            // Seeded with the turn-start position, which the previous turn's
            // end-of-turn update_map_memory already recorded, so a turn that is
            // a single step (the common case) triggers no extra memorise here.
            tripoint_bub_ms last_memorized_pos = sim_world().u.pos_bub( m );
            while( sim_world().u.get_moves() > 0 || sim_world().uquit == QUIT_WATCH ) {

                // handle_action() may cause map updates, creatures to die
                ccb::domains::maps::process_falling( m );
                cleanup_dead();

                mon_info_update();
                // Process any new sounds the player caused during their turn.
                process_npc_sounds( *this, sim_world().u );
                explosion_handler::process_explosions( runtime() );
                sounds::process_sound_markers( &sim_world().u );
                if( !sim_world().u.mind().activity && sim_world().uquit != QUIT_WATCH
                    && ( !ccb::domains::character::has_distant_destination( sim_world().u ) ||
                         calendar::once_every( runtime(), 10_seconds ) ) ) {
                    render_mid_step( sim_world().u, m, last_memorized_pos );
                }

                if( queue_screenshot ) {
                    ccb::sim::session::take_screenshot();
                    queue_screenshot = false;
                }

                {
                    save_pending_dimension_checkpoint();
                    const bool had_pending_choice = runtime().activity_choices().has_pending_choice();
                    if( ccb::sim::prompts::handle_player_turn_action() ) {
                        ++sim_world().moves_since_last_save;
                        ccb::domains::character::action_taken( sim_world().u );
                        if( cata_mp::is_hosting( multiplayer_session() ) ) {
                            cata_mp::host_broadcast_post_action( runtime() );
                        }
                    } else if( had_pending_choice && runtime().activity_choices().has_pending_choice() ) {
                        // Headless or non-interactive loop did not answer the pending choice:
                        // yield cleanly rather than spinning on remaining moves.
                        break;
                    }
                }

                // Pump MP events after each host action so the remote player's
                // queued actions are processed immediately.
                if( cata_mp::is_hosting( multiplayer_session() ) ) {
                    cata_mp::process_mp_events( runtime() );
                    ccb::sim::session::ensure_mp_hud();
                }

                if( is_game_over() ) {
                    return true;
                }

                if( sim_world().uquit == QUIT_WATCH ) {
                    break;
                }

                // avatar processes moves for activities started by handle_action()
                const activity_id iter_pre_act = sim_world().u.mind().activity ? sim_world().u.mind().activity.id()
                                                 : activity_id::NULL_ID();
                process_avatar_activity( sim_world().u, runtime() );
                // Client: if a multi-turn activity just ended mid-input-loop,
                // emit the end signal immediately and burn remaining moves to ack.
                cata_mp::world_session &session = multiplayer_session();
                const std::string &mid_iter_act = cata_mp::get_client_turn_activity( session );
                const bool mid_iter_orphan =
                    !mid_iter_act.empty() && !sim_world().u.mind().activity;
                if( cata_mp::is_client_mode( session ) && ( iter_pre_act || mid_iter_orphan ) &&
                    !sim_world().u.mind().activity ) {
                    const std::string ended_id = iter_pre_act ? iter_pre_act.str() : mid_iter_act;
                    end_client_activity_turn( runtime(), ended_id, true );
                }
            }
            // Client: detect activity end post-loop.
            cata_mp::world_session &session = multiplayer_session();
            const std::string &post_loop_act = cata_mp::get_client_turn_activity( session );
            const bool post_orphan = !post_loop_act.empty() && !sim_world().u.mind().activity;
            const bool activity_just_ended = ( pre_act_had_activity || post_orphan ) && !sim_world().u.mind().activity;
            const bool moves_consumed = pre_act_moves > 0 && sim_world().u.get_moves() <= 0;
            if( cata_mp::is_client_mode( session ) && activity_just_ended ) {
                const std::string ended_id = pre_act_had_activity ? sim_world().u.mind().activity ?
                                             activity_id::NULL_ID().str() : "" : post_loop_act;
                cata_mp::set_client_turn_activity( session, std::string() );
                if( !ended_id.empty() ) {
                    cata_mp::client_send_activity_end( session, ended_id );
                }
            }
            if( cata_mp::is_client_mode( session ) &&
                ( moves_consumed || activity_just_ended ) &&
                !cata_mp::is_client_waiting_for_ack( session ) ) {
                cata_mp::client_dispatch_wait_for_activity(
                    runtime(), sim_world().u.mind().activity ? sim_world().u.mind().activity.id() :
                    activity_id::NULL_ID(), /*force_idle=*/true );
            }
            // Reset displayed sound markers now that the turn is over.
            sounds::reset_markers();
        } else {
            // Rate limit key polling to 10 times a second.
            // Client mode: enabled — handle_input(0) is non-blocking unless the
            // user actually presses an interrupt key, in which case the
            // cancel-confirmation popup blocking briefly is the correct UX.
            static auto start = std::chrono::time_point_cast<std::chrono::milliseconds>(
                                    std::chrono::steady_clock::now() );
            const auto now = std::chrono::time_point_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() );
            if( ( now - start ).count() > 100 ) {
                // Client: detect activity cancellation during passive wait.
                cata_mp::world_session &session = multiplayer_session();
                const bool had_act_pre = cata_mp::is_client_mode( session ) && sim_world().u.mind().activity;
                handle_key_blocking_activity( 0 );
                if( cata_mp::is_client_mode( session ) && had_act_pre && !sim_world().u.mind().activity ) {
                    end_client_activity_turn( runtime(), "", false );
                }
                start = now;
            }

            mon_info_update();

            // If player is performing a task, a monster is dangerously close,
            // and monster can reach to the player or it has some sort of a ranged attack,
            // warn them regardless of previous safemode warnings
            if( sim_world().u.mind().activity ) {
                for( std::pair<const distraction_type, std::string> &dist :
                     sim_world().u.mind().activity.get_distractions( sim_world().u ) ) {
                    if( cancel_activity_or_ignore_query( dist.first, dist.second ) ) {
                        break;
                    }
                }
            }
        }
    }
    return false;
}

void game::simulate_turn_suffix()
{
    CATA_PROFILE_SCOPE();
    if( cata_mp::is_hosting( multiplayer_session() ) ) {
        cata_mp::refresh_resident_regions( runtime() );
    }
    map &m = runtime().current_map();

    if( driving_view_offset.x() != 0 || driving_view_offset.y() != 0 ) {
        // Still have a view offset, but might not be driving anymore,
        // or the option has been deactivated,
        // might also happen when someone dives from a moving car.
        // or when using the handbrake.
        vehicle *veh = veh_pointer_or_null( m.veh_at( sim_world().u.pos_bub() ) );
        calc_driving_offset( veh );
    }

    scent_map &scent = *runtime().scent();
    overmapbuffer &omb = *runtime().overmaps();
    // No-scent debug mutation has to be processed here or else it takes time to start working
    if( !sim_world().u.has_flag( json_flag_NO_SCENT ) ) {
        scent.set( sim_world().u.pos_bub(), sim_world().u.body_state().scent, ccb::domains::character::get_type_of_scent( sim_world().u ) );
        omb.set_scent( sim_world().u.pos_abs_omt(), sim_world().u.body_state().scent );
    }
    scent.update( sim_world().u.pos_bub(), m );

    // We need floor cache before checking falling 'n stuff
    ccb::domains::maps::build_floor_caches( m );

    ccb::domains::maps::process_falling( m );
    auto &session = multiplayer_session();
    if( session.has_regions() ) {
        const map_simulation_regions regions = session.simulation_regions( m );
        const auto views = session.active_maps( m );
        for( map &terrain : views ) {
            if( &terrain != &m ) {
                const swap_map context( terrain );
                ccb::domains::maps::build_floor_caches( terrain );
            }
        }
        ccb::domains::maps::vehmove( m,  views, regions );
        ccb::domains::maps::process_fields( m,  scent, regions );
        ccb::domains::maps::process_items( m,  &regions );
        for( const auto &entry : session.active_regions() ) {
            cata_mp::resident_region &region = entry.get();
            map &terrain = *region.terrain;
            const swap_map context( terrain );
            if( const Character *actor = player_controls().find( region.player ).resolve(
                                             player_controls() ) ) {
                const tripoint_bub_ms position = actor->pos_bub( terrain );
                if( !actor->has_flag( json_flag_NO_SCENT ) ) {
                    region.scent->set( position, actor->body_state().scent, ccb::domains::character::get_type_of_scent( *(actor) ) );
                    omb.set_scent( actor->pos_abs_omt(), actor->body_state().scent );
                }
                region.scent->update( position, terrain );
            }
            ccb::domains::maps::process_fields( terrain,  *region.scent, regions );
            ccb::domains::maps::process_items( terrain,  &regions );
            ccb::domains::maps::build_map_cache( terrain,  terrain.get_abs_sub().z(), true );
        }
    } else {
        ccb::domains::maps::vehmove( m );
        ccb::domains::maps::process_fields( m );
        ccb::domains::maps::process_items( m );
    }
    explosion_handler::process_explosions( runtime() );
    ccb::domains::maps::creature_in_field( m,  sim_world().u );

    // Apply sounds from previous turn to monster and NPC AI.
    sounds::process_sounds( runtime() );
    const int levz = m.get_abs_sub().z();
    // Update vision caches for monsters. If this turns out to be expensive,
    // consider a stripped down cache just for monsters.
    ccb::domains::maps::build_map_cache( m,  levz, true );

    // Compute zones in original creature order. Optional workers prepare only
    // owned geometry values; no worker reads or mutates a live creature.
    runtime().creatures()->precompute_all_zones();

    // Host waiting and sleep still advance every monster turn. Fast-forward
    // changes presentation cadence, never simulation or acknowledgements.
    if( cata_mp::is_hosting( session ) ) {
        cata_mp::wait_for_client_action( runtime() );
    }
    monmove( *this, sim_world().u );

    if( calendar::once_every( runtime(), time_between_npc_OM_moves ) ) {
        overmap_npc_move( *this, sim_world().u );
    }
    if( session.has_regions() ) {
        const map_simulation_regions regions = session.simulation_regions( m );
        session.visit_resident_maps( m, [&]( map & terrain ) {
            const swap_map context( terrain );
            ccb::domains::maps::furniture_terrain_emit_fields( terrain,  &regions );
        } );
    } else {
        ccb::domains::maps::furniture_terrain_emit_fields( m );
    }
    // required after monsters move and fields emit
    mon_info_update();

    // Replenish moves through the current local character assignment.
    local_player_controller().process_turn();

    update_avatar_memory( sim_world().u, runtime() );

    // Per-turn world-state updates previously ran inside present_turn().
    // Moving them here keeps simulation advancing every tick regardless of
    // whether the renderer is gated.
    if( session.has_regions() || ( levz >= 0 && !sim_world().u.is_underwater() ) ) {
        handle_weather_effects( *runtime().weather(), runtime().weather()->weather_id );
    }

    m.invalidate_visibility_cache();

    update_character_environment( sim_world().u, runtime() );
    if( calendar::once_every( runtime(), 1_minutes ) ) {
        for( npc &guy : all_npcs() ) {
            if( guy.has_native_player_control() ) {
                continue; // Already advanced with the owned character above.
            }
            ccb::domains::character::update_morale( guy );
            guy.check_and_recover_morale();
        }
    }

    finish_character_turn( sim_world().u );
    update_avatar_power_display( sim_world().u );
}

void game::present_turn()
{
    CATA_PROFILE_SCOPE();

    if( sim_world().u.get_moves() < 0 &&
        options_manager::get_option<bool>( runtime().options(),  "FORCE_REDRAW" ) ) {
        ccb::sim::prompts::redraw_gameplay_ui();
        ccb::sim::session::refresh_display();
    }

    handle_progress_ui();

    if( !sim_world().u.is_deaf() ) {
        sfx::remove_hearing_loss( &runtime() );
    }
    sfx::do_danger_music( &runtime() );
    sfx::do_vehicle_engine_sfx( &runtime() );
    sfx::do_vehicle_exterior_engine_sfx( &runtime() );
    sfx::do_low_stamina_sfx( &runtime() );

#if defined(EMSCRIPTEN)
    // This will cause a prompt to be shown if the window is closed, until the
    // game is saved.
    EM_ASM( window.game_unsaved = true; );
#endif

    debug_menu::debug_capture::tick_if_active();
    CATA_PROFILE_FRAME();
}

void game::render_mid_step( avatar &u, map &m, tripoint_bub_ms &last_memorized_pos )
{
    // Includes visibility and map-memory maintenance as well as optional drawing.
    CATA_PROFILE_SCOPE_NAMED( "game.mid_step" );
    // Prepare sight and lighting before calculating visibility. Otherwise a
    // dirty lightmap makes this grid stale before the next input frame rebuilds
    // it again. Skipped frames and intermediate map memory use the same state.
    ccb::domains::maps::build_map_cache( m,  u.posz() );
    m.update_visibility_cache( u.posz() );

    if( !skip_mid_step_render ) {
        wait_popup_reset();
        // Animated single-player input redraws after binding its overlay
        // callback.  Request that frame here instead of drawing the same view
        // twice.  Routes, resumed menus, screenshots and other input paths keep
        // their immediate frame.
        const bool input_owns_redraw = options_manager::get_option<bool>( runtime().options(),
            "ANIMATIONS" ) &&
                                       !u.has_destination() && !u.has_destination_activity() &&
                                       !uistate.open_menu &&
                                       !cata_mp::is_hosting( *runtime().multiplayer_session() ) &&
                                       !cata_mp::is_client_mode( *runtime().multiplayer_session() );
        if( input_owns_redraw && !queue_screenshot ) {
            ccb::sim::session::invalidate_main_ui();
        } else {
            ccb::sim::prompts::redraw_gameplay_ui();
        }
    }

    // A single turn can span several steps (roads, speed effects,
    // partial-move loops).  The end-of-turn update_map_memory call
    // only sees the avatar's final position, so terrain visible only
    // mid-step would never be memorized.  That is invisible for
    // self-connecting terrain (re-memorized every pass) but loses
    // non-connecting terrain such as grass, which is memorized
    // exactly once.  Memorize the current field of view whenever the
    // avatar has actually moved since the last memorize, using the
    // visibility cache updated above.  The position guard keeps
    // single-step turns (the common case) free: their start position
    // was already memorized at the previous turn's end.
    const tripoint_bub_ms mem_pos = u.pos_bub( m );
    if( mem_pos != last_memorized_pos ) {
        ccb::domains::maps::update_map_memory( m,  u );
        last_memorized_pos = mem_pos;
    }
}

namespace turn_handler
{
// STEP3-LEGACY-WRAPPER (LF-ONLY)
bool cleanup_at_end()
{
    return g != nullptr ? cleanup_at_end_for_runtime( g->runtime() ) : true;
}
} // namespace turn_handler
