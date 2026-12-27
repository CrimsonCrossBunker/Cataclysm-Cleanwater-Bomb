#include "domains/systems/sounds.h"

#include <algorithm>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "activities/activity_type.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/items/itype.h" // IWYU pragma: keep
#include "domains/map/line.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/systems/messages.h"
#include "sim/session/viewport_presentation_port.h"
#include "sim/world/world_session_hooks.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/systems/safemode_ui.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h" // IWYU pragma: keep
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/systems/sounds_internal.h"
#include "domains/character/char_health_ops.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const bionic_id bio_sleep_shutdown( "bio_sleep_shutdown" );
static const efftype_id effect_alarm_clock( "alarm_clock" );
static const efftype_id effect_deaf( "deaf" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_slept_through_alarm( "slept_through_alarm" );
static const json_character_flag json_flag_ALARMCLOCK( "ALARMCLOCK" );
static const json_character_flag json_flag_HEARING_PROTECTION( "HEARING_PROTECTION" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const trait_id trait_HEAVYSLEEPER( "HEAVYSLEEPER" );
static const trait_id trait_HEAVYSLEEPER2( "HEAVYSLEEPER2" );

using ccb::internal::sounds_split::centroid;
using ccb::internal::sounds_split::cluster_sounds;
using ccb::internal::sounds_split::find_sound_state;
using ccb::internal::sounds_split::monster_sound_event;
using ccb::internal::sounds_split::season_str;
using ccb::internal::sounds_split::sound_distance;
using ccb::internal::sounds_split::sound_event;
using ccb::internal::sounds_split::SoundWorldState;

// skip some sounds to avoid message spam
static bool describe_sound( sounds::sound_t category, bool from_player_position,
                            const ccb::sim::WorldRuntime *world )
{
    if( from_player_position ) {
        switch( category ) {
            case sounds::sound_t::LAST:
                debugmsg( "ERROR: Incorrect sound category" );
                return false;
            case sounds::sound_t::background:
            case sounds::sound_t::weather:
            case sounds::sound_t::sensory:
            case sounds::sound_t::music:
            // detailed music descriptions are printed in iuse::play_music
            case sounds::sound_t::movement:
            case sounds::sound_t::activity:
            case sounds::sound_t::destructive_activity:
            case sounds::sound_t::combat:
            case sounds::sound_t::alert:
            case sounds::sound_t::order:
            case sounds::sound_t::speech:
                return false;
            case sounds::sound_t::electronic_speech:
            case sounds::sound_t::alarm:
                return true;
        }
    } else {
        switch( category ) {
            case sounds::sound_t::background:
            case sounds::sound_t::weather:
            case sounds::sound_t::sensory:
            case sounds::sound_t::music:
            case sounds::sound_t::movement:
            case sounds::sound_t::activity:
            case sounds::sound_t::destructive_activity:
                return ccb::sim::random::chance( world,  100 );
            case sounds::sound_t::speech:
            case sounds::sound_t::electronic_speech:
            case sounds::sound_t::alarm:
            case sounds::sound_t::combat:
            case sounds::sound_t::alert:
            case sounds::sound_t::order:
                return true;
            case sounds::sound_t::LAST:
                debugmsg( "ERROR: Incorrect sound category" );
                return false;
        }
    }
    return true;
}

namespace
{

bool apply_sound_deafening( Character *you, int felt_volume, bool &is_deaf )
{
    // Deafening is based on the felt volume, as a player may be too deaf to
    // hear the deafening sound but still suffer additional hearing loss.
    const bool is_sound_deafening = ccb::sim::random::range( ( you != nullptr ? you->world() :
                                    nullptr ),  felt_volume / 2, felt_volume ) >= 150;

    // Deaf players hear no sound, but still are at risk of additional hearing loss.
    if( is_deaf ) {
        if( is_sound_deafening && !you->is_immune_effect( effect_deaf ) ) {
            you->add_effect( effect_deaf, std::min( 4_minutes,
                                                    time_duration::from_turns( felt_volume - 130 ) / 8 ) );
            if( !you->has_flag( json_flag_PAIN_IMMUNE ) ) {
                you->add_msg_if_player( m_bad, _( "Your eardrums suddenly ache!" ) );
                if( you->get_pain() < 10 ) {
                    you->mod_pain( ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  0, 2 ) );
                }
            }
        }
        return true;
    }

    if( is_sound_deafening && !you->is_immune_effect( effect_deaf ) ) {
        const time_duration deafness_duration = time_duration::from_turns( felt_volume - 130 ) / 4;
        you->add_effect( effect_deaf, deafness_duration );
        if( you->is_deaf() && !is_deaf ) {
            is_deaf = true;
            return true;
        }
    }
    return false;
}

void report_heard_sound_to_player( Character *you, const map &here, const tripoint_bub_ms &pos,
                                   const sound_event &sound, const std::string &description,
                                   int distance_to_sound, bool client_view, bool slept_through )
{
    if( sound.category == sounds::sound_t::music ) {
        ccb::sim::session::activate_music_id( ccb::sim::session::SoundMusicId::sound );
    }

    ccb::sim::WorldRuntime *const wr = ( you != nullptr && you->world() != nullptr ) ?
                                       you->world() : here.world();
    // don't print our own noise or things without descriptions
    if( !sound.ambient && ( pos != you->pos_bub() ) && !here.pl_sees( pos, distance_to_sound ) ) {
        if( ( wr != nullptr ? wr->distractions().distraction_noise : true ) &&
            !you->mind().activity.is_distraction_ignored( distraction_type::noise ) &&
            ( wr == nullptr ||
              !get_safemode( *wr ).is_sound_safe( sound.description, distance_to_sound,
                      you->body_state().controlling_vehicle ) ) ) {
            const std::string query = string_format( _( "Heard %s!" ),
                                      trim_trailing_punctuations( description ) );
            if( wr != nullptr ) {
                ccb::domains::game::cancel_activity_or_ignore_query( *wr, distraction_type::noise,
                        query );
            }
        }
    }

    // skip some sounds to avoid message spam
    const bool from_player = pos == you->pos_bub() || ( sound.category == sounds::sound_t::movement &&
                             distance_to_sound <= 1 );
    if( describe_sound( sound.category, from_player, here.world() ) ) {
        game_message_type severity = m_info;
        if( sound.category == sounds::sound_t::combat || sound.category == sounds::sound_t::alarm ) {
            severity = m_warning;
        }
        // if we can see it, don't print a direction
        if( pos == you->pos_bub( here ) ) {
            ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),  severity,
                                      _( "From your position you hear %1$s" ), description );
        } else if( you->sees( here, pos ) ) {
            ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),  severity,
                                      _( "You hear %1$s" ), description );
        } else {
            std::string direction = direction_name( direction_from( you->pos_bub(), pos ) );
            ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),  severity,
                                      _( "From the %1$s you hear %2$s" ), direction, description );
        }
    }

    if( !client_view && !you->has_effect( effect_sleep ) && you->has_effect( effect_alarm_clock ) &&
        !you->has_flag( json_flag_ALARMCLOCK ) ) {
        // if we don't have effect_sleep but we're in_sleep_state, either
        // we were trying to fall asleep for so long our alarm is now going
        // off or something disturbed us while trying to sleep
        const bool trying_to_sleep = you->in_sleep_state();
        if( you->get_effect( effect_alarm_clock ).get_duration() == 1_turns ) {
            if( slept_through ) {
                ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),
                                          _( "Your alarm clock finally wakes you up." ) );
            } else if( !trying_to_sleep ) {
                ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),
                                          _( "Your alarm clock wakes you up." ) );
            } else {
                ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),
                                          _( "Your alarm clock goes off and you haven't slept a wink." ) );
                you->mind().activity.set_to_null();
            }
            ccb::sim::messages::push( ( you != nullptr ? you->world() : nullptr ),
                                      _( "You turn off your alarm-clock." ) );
            you->get_effect( effect_alarm_clock ).set_duration( 0_turns );
        }
    }

    const std::string &sfx_id = sound.id;
    const std::string &sfx_variant = sound.variant;
    const std::string &sfx_season = sound.season;
    if( wr != nullptr && !sfx_id.empty() ) {
        const Character &player_character = wr->player();
        const bool indoors = !is_creature_outside( player_character );
        const bool night = is_night( wr, calendar::now( wr ) );
        std::string_view resolved_variant = sfx_variant;
        if( sfx_id == "misc" && ( sfx_variant == "cough_m" || sfx_variant == "cough_f" ) &&
            !ccb::sim::session::has_exact_variant_sound(
                sfx_id, sfx_variant, sfx_season, indoors, night ) ) {
            resolved_variant = "cough";
        }
        ccb::sim::session::play_variant_sound(
            sfx_id, resolved_variant, sfx_season, indoors, night,
            sfx::get_heard_volume( wr, pos ) );
    }
}

void place_sound_marker( SoundWorldState &state, Character *you, const map &here,
                         const tripoint_bub_ms &pos, const sound_event &sound,
                         int heard_volume, int distance_to_sound )
{
    // Place footstep markers.
    if( pos == you->pos_bub() || ( you->sees( here, pos ) &&
                                   ( sound.category != sounds::sound_t::sensory ) ) ) {
        // If we are or can see the source, don't draw a marker, except for sonar etc
        return;
    }

    int err_offset;
    if( ( heard_volume + distance_to_sound ) / distance_to_sound < 2 ) {
        err_offset = ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  0, 3 );
    } else if( ( heard_volume + distance_to_sound ) / distance_to_sound < 3 ) {
        err_offset = ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  0, 2 );
    } else {
        err_offset = ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  0, 1 );
    }

    // Echolocation has to be fairly precise or it's worse than useless.
    // However, it is never perfect.
    if( sound.category == sounds::sound_t::sensory ) {
        if( ( heard_volume + distance_to_sound ) / distance_to_sound < 2 ) {
            err_offset = ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  0, 3 );
        } else if( ( heard_volume + distance_to_sound ) / distance_to_sound < 3 ) {
            err_offset = ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  0, 2 );
        } else if( ccb::sim::random::chance( ( you != nullptr ? you->world() : nullptr ),  3 ) ) {
            err_offset = ccb::sim::random::range( ( you != nullptr ? you->world() : nullptr ),  0, 1 );
        } else {
            err_offset = 0;
        }
    }

    // If Z-coordinate is different, draw even when you can see the source
    const bool diff_z = pos.z() != you->posz();

    // Enumerate the valid points the player *cannot* see.
    // Unless the source is on a different z-level, then any point is fine
    // Also show sensory sounds like SONAR even if we can see the point.
    std::vector<tripoint_bub_ms> unseen_points;
    for( const tripoint_bub_ms &newp : here.points_in_radius( pos, err_offset ) ) {
        if( diff_z || sound.category == sounds::sound_t::sensory || !you->sees( here, newp ) ) {
            unseen_points.emplace_back( newp );
        }
    }

    // Then place the sound marker in a random one.
    if( !unseen_points.empty() ) {
        state.sound_markers.emplace( random_entry( ( you != nullptr ? you->world() : nullptr ),
                                     unseen_points ),
                                     sound );
    }
}

} // namespace

void sounds::process_sound_markers( Character *you )
{
    const ccb::sim::WorldRuntime *const wr = you != nullptr ? you->world() : nullptr;
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        return;
    }
    SoundWorldState *const state = find_sound_state( *wr );
    if( state == nullptr ) {
        return;
    }
    const bool client_view = you == wr->primary_character() && wr->mp_hooks() != nullptr &&
                             wr->mp_hooks()->is_client_mode( *wr );
    if( client_view && you->in_sleep_state() ) {
        // The host resolves sleep and alarm sounds. Local audio must not wake
        // the replica or expire its alarm before the next authoritative state.
        state->sounds_since_last_turn.clear();
        return;
    }
    const map &here = wr->current_map();

    bool is_deaf = you->is_deaf();
    const float volume_multiplier = ccb::domains::character::hearing_ability( *you );
    const int weather_vol = wr->weather() != nullptr ? wr->weather()->weather_id->sound_attn : 0;
    // NOLINTNEXTLINE(modernize-loop-convert)
    for( std::size_t i = 0; i < state->sounds_since_last_turn.size(); i++ ) {
        // copy values instead of making references here to fix use-after-free error
        // sounds_since_last_turn may be inserted with new elements inside the loop
        // so the references may become invalid after the vector enlarged its internal buffer
        const tripoint_bub_ms pos = here.get_bub( state->sounds_since_last_turn[i].first );
        const sound_event sound = state->sounds_since_last_turn[i].second;
        const int distance_to_sound = sound_distance( you->pos_bub(), pos );
        const int raw_volume = sound.volume;

        // The felt volume of a sound is not affected by negative multipliers, such as already
        // deafened players or players with sub-par hearing to begin with.
        int felt_volume = static_cast<int>( raw_volume * std::min( 1.0f,
                                            volume_multiplier ) ) - distance_to_sound;
        if( you->has_flag( json_flag_HEARING_PROTECTION ) ) {
            felt_volume /= 2;
        }
        if( apply_sound_deafening( you, felt_volume, is_deaf ) ) {
            continue;
        }

        // The heard volume of a sound is the player heard volume, regardless of true volume level.
        const int heard_volume = static_cast<int>( ( raw_volume - weather_vol ) *
                                 volume_multiplier ) - distance_to_sound;

        if( heard_volume <= 0 && pos != you->pos_bub() ) {
            continue;
        }

        // Player volume meter includes all sounds from their tile and adjacent tiles
        if( distance_to_sound <= 1 ) {
            you->body_state().volume = std::max( you->body_state().volume, heard_volume );
        }

        // Noises from vehicle player is in.
        if( you->body_state().controlling_vehicle ) {
            vehicle *veh = veh_pointer_or_null( here.veh_at( you->pos_abs() ) );
            const int noise = veh ? static_cast<int>( veh->vehicle_noise ) : 0;

            you->body_state().volume = std::max( you->body_state().volume, noise );
        }

        // Secure the flag before wake_up() clears the effect
        bool slept_through = you->has_effect( effect_slept_through_alarm );
        // See if we need to wake someone up
        if( you->in_sleep_state() ) {
            if( ( ( !( you->has_trait( trait_HEAVYSLEEPER ) ||
                       you->has_trait( trait_HEAVYSLEEPER2 ) ) &&
                    dice( ( you != nullptr ? you->world() : nullptr ),  2, 15 ) < heard_volume ) ||
                  ( you->has_trait( trait_HEAVYSLEEPER ) &&
                    dice( ( you != nullptr ? you->world() : nullptr ),  3, 15 ) < heard_volume ) ||
                  ( you->has_trait( trait_HEAVYSLEEPER2 ) &&
                    dice( ( you != nullptr ? you->world() : nullptr ),  6, 15 ) < heard_volume ) ) &&
                !you->has_effect( effect_narcosis ) &&
                !you->has_bionic( bio_sleep_shutdown ) ) {
                //Not kidding about sleep-through-firefight
                you->wake_up();
                you->add_msg_if_player( m_warning, _( "Something is making noise." ) );
            } else {
                continue;
            }
        }
        const std::string &description = sound.description.empty() ? _( "a noise" ) : sound.description;
        if( npc *guy = you->as_npc() ) {
            if( !sound.ambient ) {
                guy->handle_sound( sound.category, description, heard_volume, pos );
            }
            continue;
        }

        report_heard_sound_to_player( you, here, pos, sound, description, distance_to_sound,
                                      client_view, slept_through );
        place_sound_marker( *state, you, here, pos, sound, heard_volume, distance_to_sound );
    }
    if( you == wr->primary_character() ) {
        state->sounds_since_last_turn.clear();
    }
}

void sounds::reset_sounds( const ccb::sim::WorldRuntime *const world )
{
    if( world != nullptr ) {
        if( SoundWorldState *const state = find_sound_state( *world ) ) {
            state->recent_sounds.clear();
            state->sounds_since_last_turn.clear();
            state->sound_markers.clear();
        }
    }
#if defined(SDL_SOUND)
    ccb::sim::session::clear_queued_sounds();
#endif
}

void sounds::reset_sounds( const ccb::sim::WorldRuntime &world )
{
    reset_sounds( &world );
}

void sounds::reset_markers( const ccb::sim::WorldRuntime *const world )
{
    if( world == nullptr ) {
        return;
    }
    if( SoundWorldState *const state = find_sound_state( *world ) ) {
        state->sound_markers.clear();
    }
}

void sounds::reset_markers( const ccb::sim::WorldRuntime &world )
{
    reset_markers( &world );
}

std::vector<tripoint_bub_ms> sounds::get_footstep_markers( const ccb::sim::WorldRuntime *const
        world )
{
    if( world == nullptr ) {
        return {};
    }
    const SoundWorldState *const state = find_sound_state( *world );
    if( state == nullptr ) {
        return {};
    }
    std::vector<tripoint_bub_ms> footsteps;
    footsteps.reserve( state->sound_markers.size() );
    for( const auto &mark : state->sound_markers ) {
        footsteps.push_back( mark.first );
    }
    return footsteps;
}

std::vector<tripoint_bub_ms> sounds::get_footstep_markers( const ccb::sim::WorldRuntime &world )
{
    return get_footstep_markers( &world );
}

std::pair<std::vector<tripoint_bub_ms>, std::vector<tripoint_bub_ms>> sounds::get_monster_sounds(
            const ccb::sim::WorldRuntime &rt )
{
    if( rt.active_map_context() == nullptr ) {
        return {};
    }
    const SoundWorldState *const state = find_sound_state( rt );
    if( state == nullptr || state->recent_sounds.empty() ) {
        return {};
    }
    const map &here = rt.current_map();
    std::vector<std::pair<tripoint_bub_ms, monster_sound_event>> local;
    local.reserve( state->recent_sounds.size() );
    std::vector<tripoint_bub_ms> sound_locations;
    sound_locations.reserve( state->recent_sounds.size() );
    for( const auto &sound : state->recent_sounds ) {
        const tripoint_bub_ms pos = here.get_bub( sound.first );
        sound_locations.push_back( pos );
        local.emplace_back( pos, sound.second );
    }
    const auto sound_clusters = cluster_sounds( std::move( local ), true, &rt );
    std::vector<tripoint_bub_ms> cluster_centroids;
    cluster_centroids.reserve( sound_clusters.size() );
    for( const centroid &sound : sound_clusters ) {
        cluster_centroids.emplace_back( static_cast<int>( sound.x ), static_cast<int>( sound.y ),
                                        static_cast<int>( sound.z ) );
    }
    return { sound_locations, cluster_centroids };
}

std::string sounds::sound_at( const ccb::sim::WorldRuntime *const world,
                              const tripoint_bub_ms &location )
{
    if( world == nullptr ) {
        return std::string();
    }
    const SoundWorldState *const state = find_sound_state( *world );
    if( state == nullptr ) {
        return std::string();
    }
    auto this_sound = state->sound_markers.find( location );
    if( this_sound == state->sound_markers.end() ) {
        return std::string();
    }
    if( !this_sound->second.description.empty() ) {
        return this_sound->second.description;
    }
    return _( "a sound" );
}

std::string sounds::sound_at( const ccb::sim::WorldRuntime &world,
                              const tripoint_bub_ms &location )
{
    return sound_at( &world, location );
}

#if defined(SDL_SOUND)

void sfx::play_activity_sound( const ccb::sim::WorldRuntime *const world, std::string_view id,
                               std::string_view variant, const int volume )
{
    play_activity_sound( world, id, variant, "", volume );
}

void sfx::play_activity_sound( const ccb::sim::WorldRuntime *const world, std::string_view id,
                               std::string_view variant, std::string_view season, const int volume )
{
    if( test_mode || world == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    Character &player_character = rt.player();
    const bool indoors = !is_creature_outside( player_character );
    const time_point now = calendar::now( rt );
    const bool night = is_night( rt, now );
    const std::string seas_str = season.empty() ? season_str( season_of_year( rt, now ) ) :
                                 std::string( season );
    ccb::internal::sounds_split::SoundWorldState &state =
        ccb::internal::sounds_split::ensure_sound_state( rt );
    const activity_id cur_act = player_character.mind().activity.id();
    const std::uint64_t cur_identity = player_character.mind().activity.identity_generation();
    if( state.act != cur_act || state.act_identity != cur_identity ) {
        state.act = cur_act;
        state.act_identity = cur_identity;
        ccb::sim::session::play_ambient_variant_sound(
            id, variant, seas_str, indoors, night,
            volume, static_cast<int>( channel::player_activities ), 0 );
    }
}

void sfx::end_activity_sounds( const ccb::sim::WorldRuntime *const world )
{
    if( test_mode ) {
        return;
    }
    if( world != nullptr ) {
        ccb::internal::sounds_split::SoundWorldState &state =
            ccb::internal::sounds_split::ensure_sound_state( *world );
        state.act = activity_id::NULL_ID();
        state.act_identity = 0;
    }
    fade_audio_channel( channel::player_activities, 2000 );
}

void sfx::play_variant_sound( const ccb::sim::WorldRuntime *const world, std::string_view id,
                              std::string_view variant, const int volume )
{
    if( world == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( rt.player() );
    const bool night = is_night( rt, now );
    ccb::sim::session::play_variant_sound( id, variant, seas_str, indoors, night, volume );
}

void sfx::play_variant_sound( const ccb::sim::WorldRuntime *const world, std::string_view id,
                              std::string_view variant, const int volume,
                              units::angle angle, double pitch_min, double pitch_max )
{
    if( world == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( rt.player() );
    const bool night = is_night( rt, now );
    ccb::sim::session::play_positional_variant_sound(
        id, variant, seas_str, indoors, night, volume, to_degrees( angle ), pitch_min, pitch_max );
}

void sfx::play_ambient_variant_sound( const ccb::sim::WorldRuntime *const world,
                                      std::string_view id,
                                      std::string_view variant, const int volume,
                                      channel channel, int fade_in_duration, double pitch, int loops )
{
    if( world == nullptr ) {
        return;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( rt.player() );
    const bool night = is_night( rt, now );
    ccb::sim::session::play_ambient_variant_sound(
        id, variant, seas_str, indoors, night, volume,
        static_cast<int>( channel ), fade_in_duration, pitch, loops );
}

bool sfx::has_variant_sound( const ccb::sim::WorldRuntime *const world, std::string_view id,
                             std::string_view variant )
{
    if( world == nullptr ) {
        return false;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( rt.player() );
    const bool night = is_night( rt, now );
    return ccb::sim::session::has_variant_sound( id, variant, seas_str, indoors, night );
}

bool sfx::has_exact_variant_sound( const ccb::sim::WorldRuntime *const world, std::string_view id,
                                   std::string_view variant )
{
    if( world == nullptr ) {
        return false;
    }
    const ccb::sim::WorldRuntime &rt = *world;
    const time_point now = calendar::now( rt );
    const season_type seas = season_of_year( rt, now );
    const std::string seas_str = season_str( seas );
    const bool indoors = !is_creature_outside( rt.player() );
    const bool night = is_night( rt, now );
    return ccb::sim::session::has_exact_variant_sound( id, variant, seas_str, indoors, night );
}



#endif // defined(SDL_SOUND)
