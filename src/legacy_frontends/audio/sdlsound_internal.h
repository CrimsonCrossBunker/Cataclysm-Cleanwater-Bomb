#pragma once
#ifndef CATA_SRC_LEGACY_FRONTENDS_AUDIO_SDLSOUND_INTERNAL_H
#define CATA_SRC_LEGACY_FRONTENDS_AUDIO_SDLSOUND_INTERNAL_H

#if defined(SDL_SOUND)

#include <optional>
#include <random>
#include <string>
#include <vector>

class cata_path;

namespace sound_backend
{
struct sfx_audio;
} // namespace sound_backend

namespace ccb::legacy_frontends::audio_internal
{

struct music_playlist_entry {
    std::string file;
    int volume = 0;
    bool absolute_path = false;
};

struct music_playlist_data {
    std::vector<music_playlist_entry> entries;
    bool shuffle = false;
};

bool check_sound( int volume = 1 );
bool is_sound_initialized_atomic() noexcept;
bool is_sound_enabled_atomic() noexcept;
const cata_path &current_soundpack_path();
sound_backend::sfx_audio *get_sfx_resource( int resource_id );
bool has_effect( const std::string &id, const std::string &variant,
                 const std::string &season, const std::optional<bool> &is_indoors,
                 const std::optional<bool> &is_night, bool no_fallback );
bool find_random_effect( const std::string &id, const std::string &variant,
                         const std::string &season, const std::optional<bool> &is_indoors,
                         const std::optional<bool> &is_night, std::minstd_rand0 *presentation_rng,
                         bool no_fallback, int &out_volume, int &out_resource_id );
const music_playlist_data *find_playlist( const std::string &name );

void tag_reserved_groups();
void clear_ambient_and_music_on_shutdown();
void set_time_slowed_hint( bool slowed ) noexcept;
bool is_time_slowed();

} // namespace ccb::legacy_frontends::audio_internal

#endif // SDL_SOUND

#endif // CATA_SRC_LEGACY_FRONTENDS_AUDIO_SDLSOUND_INTERNAL_H
