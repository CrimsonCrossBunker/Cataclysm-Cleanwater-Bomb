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
#include "domains/character/player_session_state.h"
#include "domains/game/game_internal.h"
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
#include "do_turn_split_internal.h"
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
#include "units.h"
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

    Character &u = wr.u();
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
    const auto &session = *wr.multiplayer_session();
    const bool regional = session.has_regions();
    for( npc &actor : all_npcs( wr ) ) {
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

void finish_character_turn( Character &u )
{
    if( calendar::once_every( u.world(), 9_turns ) ) {
        u.check_and_recover_morale();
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
                ::handle_key_blocking_activity( 0 );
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

} // namespace ccb::domains::game
