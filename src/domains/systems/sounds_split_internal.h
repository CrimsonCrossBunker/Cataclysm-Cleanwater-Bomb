#pragma once
#ifndef CATA_SRC_SOUNDS_SPLIT_INTERNAL_H
#define CATA_SRC_SOUNDS_SPLIT_INTERNAL_H

#include <array> // IWYU pragma: export
#include <chrono> // IWYU pragma: export
#include <cstdint> // IWYU pragma: export
#include <optional> // IWYU pragma: export
#include <string> // IWYU pragma: export
#include <unordered_map> // IWYU pragma: export
#include <utility> // IWYU pragma: export
#include <vector> // IWYU pragma: export

#include "domains/systems/calendar.h" // IWYU pragma: export
#include "domains/systems/coordinates.h" // IWYU pragma: export
#include "domains/systems/sounds.h" // IWYU pragma: export
#include "domains/systems/type_id.h" // IWYU pragma: export
#include "domains/map/map.h" // IWYU pragma: export
#include "domains/npc/npc.h" // IWYU pragma: export
#include "domains/vehicles/vehicle.h" // IWYU pragma: export

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace ccb::internal::sounds_split
{

struct monster_sound_event {
    int volume;
    bool provocative;
};

struct sound_event {
    int volume;
    sounds::sound_t category;
    std::string description;
    bool ambient;
    bool footstep;
    std::string id;
    std::string variant;
    std::string season;
};

struct centroid {
    // Values have to be floats to prevent rounding errors.
    float x;
    float y;
    float z;
    float volume;
    float weight;
    bool provocative;
};

struct engine_loop_voice {
    std::string key;
    std::int64_t vehicle_id = 0;
};

struct SoundWorldState {
    // The sound events since the last monster turn.
    std::vector<std::pair<tripoint_abs_ms, monster_sound_event>> recent_sounds;
    // The sound events since the last interactive player turn. (doesn't count sleep etc)
    std::vector<std::pair<tripoint_abs_ms, sound_event>> sounds_since_last_turn;
    // The sound events currently displayed to the player.
    std::unordered_map<tripoint_bub_ms, sound_event> sound_markers;
    int prev_hostiles = 0;
    activity_id act;
    std::uint64_t act_identity = 0;
    bool audio_muted = false;
    weather_type_id previous_weather;
    std::optional<bool> previous_is_night;
    std::optional<bool> previous_sheltered;
    std::chrono::high_resolution_clock::time_point start_sfx_timestamp =
        std::chrono::high_resolution_clock::now();
    std::array<engine_loop_voice, 4> engine_voices;
    std::int64_t previous_engine_vehicle = 0;
    time_point previous_transmission_shift = calendar::before_time_starts;
};

SoundWorldState &ensure_sound_state( const ccb::sim::WorldRuntime &world );
SoundWorldState *find_sound_state( const ccb::sim::WorldRuntime &world ) noexcept;
int sound_distance( const tripoint_bub_ms &source, const tripoint_bub_ms &sink );
std::string season_str( const season_type &season );
std::vector<centroid> cluster_sounds(
    std::vector<std::pair<tripoint_bub_ms, monster_sound_event>> input_sounds,
    bool preview = false, const ccb::sim::WorldRuntime *world = nullptr );

#if defined(SDL_SOUND)
bool &audio_muted_flag( const ccb::sim::WorldRuntime &world );
std::chrono::high_resolution_clock::duration sample_sfx_elapsed(
    const ccb::sim::WorldRuntime &world );
void mark_sfx_timestamp( const ccb::sim::WorldRuntime &world );
#endif

} // namespace ccb::internal::sounds_split

#endif // CATA_SRC_SOUNDS_SPLIT_INTERNAL_H
