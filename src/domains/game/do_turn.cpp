#include "domains/game/do_turn.h"
#include "sim/session/sim_ui_marshal_port.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

#include "sim/world/world_session_hooks.h"
#include "domains/systems/translation.h"

#if defined(EMSCRIPTEN)
    #include <emscripten.h>
#endif

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_type.h"
#include "domains/character/bionics.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_turn.h"
#include "domains/map/current_map.h"
#include "domains/character/player_control.h"
#include "domains/systems/cata_variant.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/map/clzones.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/debug_capture.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/map/field.h"
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
#include "domains/game/game_io_internal.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/game/gamemode.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/session_prompt_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/game/do_turn_internal.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/sounds.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/systems/input_enums.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/npc/npc.h"

class Creature;

static const activity_id ACT_AUTODRIVE( "ACT_AUTODRIVE" );
static const activity_id ACT_MOUNTED_CHARGE( "ACT_MOUNTED_CHARGE" );
static const efftype_id effect_sleep( "sleep" );
static const event_statistic_id event_statistic_last_words( "last_words" );
static const trait_id trait_HAS_NEMESIS( "HAS_NEMESIS" );

#if defined(__ANDROID__)
extern std::map<std::string, std::list<input_event>> quick_shortcuts_map;
extern bool add_best_key_for_action_to_quick_shortcuts( action_id action,
        const std::string &category, bool back );
#endif

namespace turn_handler
{
namespace
{

void handle_world_end_after_death( ccb::sim::WorldRuntime &wr, const Character &u )
{
    std::vector<std::string> characters = ccb::domains::game::list_active_saves( wr );
    // remove current player from the active characters list, as they are dead
    std::vector<std::string>::iterator curchar = std::find( characters.begin(),
            characters.end(), ccb::domains::character::get_save_id( u ) );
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
        ccb::sim::messages::push( &wr, m_info, "%s", retained_msg );
    }
}

} // namespace

bool cleanup_at_end_for_runtime( ccb::sim::WorldRuntime &wr )
{
    if( !ccb::domains::savegame::flush_async_saves( &wr ) ) {
        debugmsg( "Failed to flush pending async saves during session cleanup." );
    }
    ccb::internal::game_io_split::poll_async_save_completion( wr );
    if( mapbuffer *const mb = wr.submaps() ) {
        mb->drain_retired_submaps( 0 );
    }
    // The game instance survives returning to the main menu.
    ccb::domains::game::wait_popup_reset( wr );
    ccb::domains::game::set_first_redraw_since_waiting_started( wr, true );

    Character &u = wr.u();
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    if( hooks != nullptr && hooks->is_client_mode( wr ) ) {
        const std::string client_exit_reason = hooks->client_exit_reason( wr );
        if( !client_exit_reason.empty() ) {
            ccb::sim::messages::push( &wr, m_info, "%s", client_exit_reason );
        }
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
        if( hooks != nullptr && hooks->is_hosting( wr ) ) {
            hooks->notify_client_host_died( wr );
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
        ccb::domains::game::discard_dimension_rollback_snapshot( wr );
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
    if( hooks != nullptr ) {
        hooks->mp_on_world_exit( wr );
    }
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

namespace ccb::domains::game
{

void handle_key_blocking_activity( const int timeout )
{
    ::handle_key_blocking_activity( timeout );
}

void update_avatar_memory( Character &u, const ccb::sim::WorldRuntime &wr )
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

void process_npc_sounds( ccb::sim::WorldRuntime &wr, Character &host )
{
    map &primary = ccb::internal::game_split::sim_world_ref( wr ).m;
    const ccb::sim::session::IMpSessionHooks *const hooks = wr.mp_hooks();
    const bool regional = hooks != nullptr && hooks->has_regions( wr );
    for( npc &actor : all_npcs( wr ) ) {
        if( !regional && rl_dist( actor.pos_abs(), host.pos_abs() ) >= MAX_VIEW_DISTANCE ) {
            continue;
        }
        const tripoint_abs_sm actor_sm = actor.pos_abs_sm();
        map *const terrain = regional
                             ? hooks->loaded_map_at_sm(
                                 wr, primary,
                                 protocol::world_coord{ actor_sm.x(), actor_sm.y(), actor_sm.z() } )
                             : &primary;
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

void finish_character_turn( Character &u )
{
    if( calendar::once_every( u.world(), 9_turns ) ) {
        ccb::domains::character::check_and_recover_morale( u );
    }

    // reset player noise
    u.body_state().volume = 0;
}

void update_avatar_power_display( Character &u )
{
    // Display-only delta; authoritative power itself arrives in the body frame.
    ccb::domains::character::power_balance( u ) =
        u.get_power_level() - ccb::domains::character::power_prev_turn( u );
    ccb::domains::character::power_prev_turn( u ) = u.get_power_level();
}

void process_avatar_activity( Character &u, ccb::sim::WorldRuntime &wr,
                              const bool poll_interrupt )
{
    // Poll between actor calls, never inside one: cancellation may destroy
    // the currently running actor.  Some zone stages do not consume moves,
    // so waiting until the whole move budget is spent can starve input.
    ccb::sim::WorldRuntime *const rt = u.world() != nullptr ? u.world() : &wr;
    std::chrono::steady_clock::time_point &last_poll = rt->activity_interrupt_poll_time();
    ccb::sim::ChoiceSession *const choices = &rt->activity_choices();
    int zero_move_steps = 0;
    while( u.mind().activity &&
           ( choices == nullptr || !choices->has_pending_choice() ) &&
           ( u.get_moves() > 0 ||
             ( ( ( u.mind().activity.id()->based_on() != based_on_type::NEITHER &&
                   u.mind().activity.moves_left <= 0 ) ||
                 ( choices != nullptr && !choices->empty() ) ) &&
               zero_move_steps++ < 16 ) ) ) {
        if( poll_interrupt && u.get_moves() > 0 ) {
            const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
            const bool async_ff_active = ccb::sim::session::is_activity_progress_active();
            bool interrupt_signaled = false;
            if( async_ff_active ) {
                const bool key_int = ccb::sim::session::consume_key_interrupt_from_sim();
                const bool cancel_int = ccb::sim::session::consume_cancel_from_sim();
                interrupt_signaled = key_int || cancel_int;
            }
            const bool periodic_poll =
                !async_ff_active && now - last_poll >= std::chrono::milliseconds( 100 );
            // A charge advances one tile per actor call.  Poll at every tile so a
            // fast mount cannot consume all four steps before cancellation input.
            if( u.mind().activity.id() == ACT_MOUNTED_CHARGE || interrupt_signaled ||
                periodic_poll ) {
                ::handle_key_blocking_activity( 0 );
                last_poll = std::chrono::steady_clock::now();
                if( !u.mind().activity || u.get_moves() <= 0 ) {
                    break;
                }
            }
        }
        {
            const ccb::sim::ScopedChoiceSession bind_choices( *rt, choices );
            u.mind().activity.do_turn( u );
        }
        if( choices != nullptr ) {
            if( choices->has_pending_choice() ) {
                break;
            }
            choices->clear();
        }
    }
}

} // namespace ccb::domains::game
