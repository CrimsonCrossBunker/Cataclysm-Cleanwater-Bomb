#pragma once
#ifndef CATA_SRC_SOUNDS_H
#define CATA_SRC_SOUNDS_H

#include <chrono>
#include <optional>
#include <string> // IWYU pragma: keep
#include <string_view>
#include <utility>
#include <vector>

#include "coords_fwd.h"
#include "units_fwd.h"

class Character;
class Creature;
class JsonObject;
class item;
class monster;
class translation;
template <typename E> struct enum_traits;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace sounds
{
enum class sound_t : int {
    background = 0,
    weather,
    sensory, // Sonar etc. Ensures this sound will usually get a visual marker so the player can see it.
    music,
    movement,
    speech,
    electronic_speech, // Any electronic sound that's not music/alarm: Robot speech, radio, etc.
    activity,
    destructive_activity,
    alarm,
    combat, // any violent sounding activity
    alert, // louder than speech to get attention
    order,  // loudest to get attention
    LAST // must always be last
};

inline auto format_as( sound_t st )
{
    return static_cast<std::underlying_type_t<sound_t>>( st );
}

// Methods for recording sound events.
/**
 * Sound at (p) of intensity (vol)
 *
 * If the description parameter is a non-empty string, then a string message about the
 * sound is generated for the player.
 *
 * @param p position of sound.
 * @param vol Volume of sound.
 * @param category general type of sound for faster parsing
 * @param description Description of the sound for the player
 * @param ambient Sound does not interrupt player activity if this is true
 * @param id Id of sound effect
 * @param variant Variant of sound effect given in id
 * @returns true if the player could hear the sound.
 */
void sound( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &p, int vol,
            sound_t category, const std::string &description, bool ambient = false,
            const std::string &id = "", const std::string &variant = "default" );
void sound( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &p, int vol,
            sound_t category, const translation &description, bool ambient = false,
            const std::string &id = "", const std::string &variant = "default" );
// WAVE2-CROSS-SHARD
void sound( const tripoint_bub_ms &p, int vol, sound_t category, const std::string &description,
            bool ambient = false, const std::string &id = "",
            const std::string &variant = "default" );
// WAVE2-CROSS-SHARD
void sound( const tripoint_bub_ms &p, int vol, sound_t category, const translation &description,
            bool ambient = false, const std::string &id = "",
            const std::string &variant = "default" );
/** Functions identical to sound(..., true). */
void ambient_sound( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &p, int vol,
                    sound_t category, const std::string &description );
// WAVE2-CROSS-SHARD
void ambient_sound( const tripoint_bub_ms &p, int vol, sound_t category,
                    const std::string &description );
/** Creates a list of coordinates at which to draw footsteps. */
void add_footstep( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &p, int volume,
                   int distance, monster *source, const std::string &footstep );
// WAVE2-CROSS-SHARD
void add_footstep( const tripoint_bub_ms &p, int volume, int distance, monster *source,
                   const std::string &footstep );

/* Make sure the sounds are all reset when we start a new game. */
void reset_sounds();
void reset_markers();

// Methods for processing sound events, these
// process_sounds() applies the sounds since the last turn to monster AI,
void process_sounds( const ccb::sim::WorldRuntime &world );
// WAVE2-CROSS-SHARD
void process_sounds();
// process_sound_markers applies sound events to the player and records them for display.
void process_sound_markers( Character *you );

// Return list of points that have sound events the player can hear.
std::vector<tripoint_bub_ms> get_footstep_markers();
// Return list of all sounds and the list of sound cluster centroids.
std::pair<std::vector<tripoint_bub_ms>, std::vector<tripoint_bub_ms>> get_monster_sounds(
    const ccb::sim::WorldRuntime &world );
// STEP3-LEGACY-WRAPPER
std::pair<std::vector<tripoint_bub_ms>, std::vector<tripoint_bub_ms>> get_monster_sounds();
// retrieve the sound event(s?) at a location.
std::string sound_at( const tripoint_bub_ms &location );
/** Tells us if sound has been enabled in options */
extern bool sound_enabled;
} // namespace sounds

template<>
struct enum_traits<sounds::sound_t> {
    static constexpr sounds::sound_t last = sounds::sound_t::LAST;
};

namespace sfx
{

struct playlist_entry_definition {
    std::string file;
    int volume = 100;
    // Platform-owned playlists may use a validated absolute mod asset path.
    bool absolute_path = false;
};

struct playlist_definition {
    std::string id;
    bool shuffle = false;
    std::vector<playlist_entry_definition> entries;
};

std::optional<playlist_definition> playlist_registry_get( std::string_view id );
void playlist_registry_set( const playlist_definition &value );
void playlist_registry_erase( std::string_view id );

/** Play a local one-shot effect.  Absolute paths are reserved for validated internal assets. */
void play_sound_file( std::string_view file, int volume, bool absolute_path = false );

struct sound_effect_key {
    std::string id;
    std::string variant;
    std::string season;
    std::optional<bool> indoors;
    std::optional<bool> night;
};

void register_sound_effect( const sound_effect_key &key, int volume,
                            const std::vector<std::string> &files );
void register_sound_effect_preload( const sound_effect_key &key );
void erase_sound_effect( const sound_effect_key &key );
void erase_sound_effect_preload( const sound_effect_key &key );
//Channel assignments:
enum class channel : int {
    any = -1,                   //Finds the first available channel
    daytime_outdoors_env = 0,
    nighttime_outdoors_env,
    underground_env,
    indoors_env,
    indoors_rain_env,
    outdoors_snow_env,
    outdoors_flurry_env,
    outdoors_thunderstorm_env,
    outdoors_rainstorm_env,
    outdoors_rain_env,
    outdoors_drizzle_env,
    outdoor_blizzard,
    deafness_tone,
    danger_extreme_theme,
    danger_high_theme,
    danger_medium_theme,
    danger_low_theme,
    stamina_75,
    stamina_50,
    stamina_35,
    idle_chainsaw,
    chainsaw_theme,
    player_activities,
    exterior_engine_sound,
    interior_engine_sound,
    radio,
    outdoors_portal_storm_env,
    outdoors_clear_env,
    outdoors_cloudy_env,
    outdoors_sunny_env,
    MAX_CHANNEL                 //the last reserved channel
};

//Group Assignments:
enum class group : int {
    none = 0,       //unassigned slot
    weather,        //SFX related to weather
    time_of_day,    //SFX related to time of day
    context_themes, //SFX related to context themes
    low_stamina    //SFX related to low_stamina
};

void load_sound_effects( const JsonObject &jsobj );
void load_sound_effect_preload( const JsonObject &jsobj );
void load_playlist( const JsonObject &jsobj );
void play_variant_sound( const ccb::sim::WorldRuntime *world, std::string_view id,
                         std::string_view variant, int volume,
                         units::angle angle, double pitch_min = -1.0, double pitch_max = -1.0 );
// WAVE2-CROSS-SHARD
void play_variant_sound( std::string_view id, std::string_view variant, int volume,
                         units::angle angle, double pitch_min = -1.0, double pitch_max = -1.0 );
void play_variant_sound( std::string_view id, std::string_view variant,
                         std::string_view season, const std::optional<bool> &is_indoors,
                         const std::optional<bool> &is_night, int volume, units::angle angle,
                         double pitch_min = -1.0, double pitch_max = -1.0 );
void play_variant_sound( const ccb::sim::WorldRuntime *world, std::string_view id,
                         std::string_view variant, int volume );
// WAVE2-CROSS-SHARD
void play_variant_sound( std::string_view id, std::string_view variant, int volume );
void play_variant_sound( std::string_view id, std::string_view variant,
                         std::string_view season, const std::optional<bool> &is_indoors,
                         const std::optional<bool> &is_night, int volume );
void play_ambient_variant_sound( const ccb::sim::WorldRuntime *world, std::string_view id,
                                 std::string_view variant, int volume,
                                 channel channel, int fade_in_duration, double pitch = -1.0, int loops = -1 );
// WAVE2-CROSS-SHARD
void play_ambient_variant_sound( std::string_view id, std::string_view variant, int volume,
                                 channel channel, int fade_in_duration, double pitch = -1.0, int loops = -1 );
void play_ambient_variant_sound( std::string_view id, std::string_view variant,
                                 std::string_view season, const std::optional<bool> &is_indoors,
                                 const std::optional<bool> &is_night, int volume,
                                 channel channel, int fade_in_duration, double pitch = -1.0, int loops = -1 );
void play_activity_sound( const ccb::sim::WorldRuntime *world, std::string_view id,
                          std::string_view variant, int volume );
void play_activity_sound( const ccb::sim::WorldRuntime *world, std::string_view id,
                          std::string_view variant, std::string_view season, int volume );
// WAVE2-CROSS-SHARD
void play_activity_sound( std::string_view id, std::string_view variant, int volume );
// WAVE2-CROSS-SHARD
void play_activity_sound( std::string_view id, std::string_view variant,
                          std::string_view season, int volume );
void end_activity_sounds();
void generate_gun_sound( const ccb::sim::WorldRuntime *world, const Character &source_arg,
                         const item &firing, int rpm,
                         int shot_index, std::chrono::steady_clock::time_point burst_start );
// WAVE2-CROSS-SHARD
void generate_gun_sound( const Character &source_arg, const item &firing, int rpm,
                         int shot_index, std::chrono::steady_clock::time_point burst_start );
void generate_melee_sound( const ccb::sim::WorldRuntime *world, const item &weapon,
                           const tripoint_bub_ms &source, const tripoint_bub_ms &target, bool hit,
                           bool targ_mon = false, std::string_view material = "flesh" );
// WAVE2-CROSS-SHARD
void generate_melee_sound( const item &weapon, const tripoint_bub_ms &source,
                           const tripoint_bub_ms &target, bool hit,
                           bool targ_mon = false, std::string_view material = "flesh" );
// STEP3-LEGACY-WRAPPER
void do_hearing_loss( int turns = -1 );
void do_hearing_loss( int turns, const ccb::sim::WorldRuntime *world );
// STEP3-LEGACY-WRAPPER
void remove_hearing_loss();
void remove_hearing_loss( const ccb::sim::WorldRuntime *world );
void do_projectile_hit( const Creature &target );
// STEP3-LEGACY-WRAPPER
int get_heard_volume( const tripoint_bub_ms &source );
int get_heard_volume( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &source );
// STEP3-LEGACY-WRAPPER
units::angle get_heard_angle( const tripoint_bub_ms &source );
units::angle get_heard_angle( const ccb::sim::WorldRuntime *world, const tripoint_bub_ms &source );
void do_footstep( const Character &ch );
void do_danger_music( const ccb::sim::WorldRuntime *world );
// WAVE2-CROSS-SHARD
void do_danger_music();
void do_ambient( const ccb::sim::WorldRuntime *world );
// WAVE2-CROSS-SHARD
void do_ambient();
void do_vehicle_engine_sfx( const ccb::sim::WorldRuntime *world );
// WAVE2-CROSS-SHARD
void do_vehicle_engine_sfx();
void do_vehicle_exterior_engine_sfx( const ccb::sim::WorldRuntime *world );
// WAVE2-CROSS-SHARD
void do_vehicle_exterior_engine_sfx();
void fade_audio_group( group group, int duration );
void fade_audio_channel( channel channel, int duration );
bool is_channel_playing( channel channel );
bool has_variant_sound( const ccb::sim::WorldRuntime *world, std::string_view id,
                        std::string_view variant );
// WAVE2-CROSS-SHARD
bool has_variant_sound( std::string_view id, std::string_view variant );
bool has_variant_sound( std::string_view id, std::string_view variant,
                        std::string_view season, const std::optional<bool> &is_indoors,
                        const std::optional<bool> &is_night );
bool has_exact_variant_sound( const ccb::sim::WorldRuntime *world, std::string_view id,
                              std::string_view variant );
// STEP3-LEGACY-WRAPPER
bool has_exact_variant_sound( std::string_view id, std::string_view variant );
bool has_exact_variant_sound( std::string_view id, std::string_view variant,
                              std::string_view season, const std::optional<bool> &is_indoors,
                              const std::optional<bool> &is_night );
void stop_sound_effect_fade( channel channel, int duration );
void stop_sound_effect_timed( channel channel, int time );
int set_channel_volume( channel channel, int volume );
void do_player_death_hurt( const Character &target, bool death );
void do_low_stamina_sfx( const ccb::sim::WorldRuntime *world );
// WAVE2-CROSS-SHARD
void do_low_stamina_sfx();
// @param obst should be string id of obstacle terrain or vehicle part
void do_obstacle( const ccb::sim::WorldRuntime *world, std::string_view obst = "" );
// WAVE2-CROSS-SHARD
void do_obstacle( std::string_view obst = "" );
} // namespace sfx

#endif // CATA_SRC_SOUNDS_H
