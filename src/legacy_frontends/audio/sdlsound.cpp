#if defined(SDL_SOUND)

#include "legacy_frontends/audio/sdlsound.h"
#include "legacy_frontends/audio/sdlsound_internal.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/init.h"
#include "domains/systems/messages.h"
#include "legacy_frontends/audio/music.h"
#include "domains/systems/profiling.h"
#include "domains/systems/options.h"
#include "domains/systems/path_info.h"
#include "domains/systems/rng.h"
#include "legacy_frontends/sdl/sdl_wrappers.h"
#include "legacy_frontends/audio/sound_backend.h"
#include "legacy_frontends/audio/sound_effect_queue.h"
#include "domains/systems/sounds.h"
#include "domains/systems/units.h"
#include "avatar.h"
#include "game.h"
#include "domains/game/sim_world.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "session/multiplayer/mp_gamestate.h"

#define dbg(x) DebugLog((x),D_SDL) << __FILE__ << ":" << __LINE__ << ": "

namespace
{
struct sfx_args {
    std::string id;
    std::string variant;
    std::string season;
    std::optional<bool> indoors;
    std::optional<bool> night;

    bool operator<( const sfx_args &rhs ) const {
        int r_ind = rhs.indoors.value_or( -1 );
        int r_nit = rhs.night.value_or( -1 );
        int l_ind = indoors.value_or( -1 );
        int l_nit = night.value_or( -1 );
        return std::tie( id, variant, season, l_ind, l_nit ) <
               std::tie( rhs.id, rhs.variant, rhs.season, r_ind, r_nit );
    }
};
struct sound_effect_resource {
    std::string path;
    bool absolute_path = false;
    struct deleter {
        void operator()( sound_backend::sfx_audio *const a ) const {
            sound_backend::free_sfx( a );
        }
    };
    std::unique_ptr<sound_backend::sfx_audio, deleter> chunk;
};
} // namespace

static int add_sfx_path( const std::string &path, bool absolute_path = false );

namespace
{
struct sound_effect {
    const int volume = 0;
    const int resource_id = 0;

    sound_effect() = default;
    sound_effect( int volume, const std::string &path )
        : volume( volume ), resource_id( add_sfx_path( path ) ) {}
};
} // namespace

// Sound effects are primarily keyed by id
// They support a variety of optional 'variations', such as:
// - arbitrary variant string
// - season
// - indoors/outdoors
// - nighttime/daytime
// Each of the variations is optional if unspecified. Certain lookup
// functions attempt to find a best matching sound effect and fall back
// to default values if a variant is not found. This can be modelled as
// a multi level lookup, in effect.
// Variants always fall back to their default value, never an opposing value.
// So if a nighttime sfx is requested, a daytime sfx cannot fulfill it.
namespace
{

enum class sfx_season : uint8_t {
    NONE = 0,
    SPRING,
    SUMMER,
    AUTUMN,
    WINTER,
    COUNT,
};

sfx_season season_from_string( const std::string &str )
{
    if( str.empty() ) {
        return sfx_season::NONE;
    }
    if( str == "spring" ) {
        return sfx_season::SPRING;
    }
    if( str == "summer" ) {
        return sfx_season::SUMMER;
    }
    if( str == "autumn" ) {
        return sfx_season::AUTUMN;
    }
    if( str == "winter" ) {
        return sfx_season::WINTER;
    }
    throw std::invalid_argument( std::string( "sfx specified unknown season " ) + str );
}

enum class sfx_in_or_out : uint8_t {
    EITHER = 0,
    OUTDOORS,
    INDOORS,
    COUNT,
};

// This is encoded as an optional bool in json, so we cheat a little and accept -1 for 'not set'
sfx_in_or_out in_or_out_from_int( int value )
{
    int adjusted = value + 1;
    if( adjusted >= static_cast<int>( sfx_in_or_out::COUNT ) || adjusted < 0 ) {
        throw std::invalid_argument( std::string( "sfx specified unknown inside/outside value " ) +
                                     std::to_string( value ) );
    }
    return static_cast<sfx_in_or_out>( adjusted );
}

enum class sfx_time_of_day : uint8_t {
    ANY = 0,
    DAYTIME,
    NIGHTTIME,
    COUNT,
};

// This is encoded as an optional bool in json, so we cheat a little and accept -1 for 'not set'
sfx_time_of_day tod_from_int( int value )
{
    int adjusted = value + 1;
    if( adjusted >= static_cast<int>( sfx_time_of_day::COUNT ) || adjusted < 0 ) {
        throw std::invalid_argument( std::string( "sfx specified unknown day/night value " ) +
                                     std::to_string( value ) );
    }
    return static_cast<sfx_time_of_day>( adjusted );
}

// Fun but ugly template time.
template<typename Map, typename Key>
const std::vector<sound_effect> *find_sfx( const Map &c, Key &&k )
{
    auto it = c.find( std::forward<Key>( k ) );
    if( it == c.end() ) {
        return nullptr;
    }
    return &it->second;
}

template<typename Map, typename Key1, typename Key2, typename ...Keys>
const std::vector<sound_effect> *find_sfx( const Map &c, Key1 &&k, Key2 &&k2, Keys &&...keys )
{
    auto it = c.find( std::forward<Key1>( k ) );
    if( it == c.end() ) {
        return nullptr;
    }
    return find_sfx( it->second, std::forward<Key2>( k2 ),
                     std::forward<Keys>( keys )... );
}

template<typename Map, typename Key, typename Default>
const std::vector<sound_effect> *find_closest_sfx( const Map &c, Key &&k, Default &&d )
{
    auto it = c.find( std::forward<Key>( k ) );
    if( it == c.end() ) {
        it = c.find( std::forward<Default>( d ) );
    }
    if( it == c.end() ) {
        return nullptr;
    }
    return &it->second;
}

template<typename Map, typename Key1, typename Default1, typename Key2, typename Default2, typename ...KDs>
const std::vector<sound_effect> *find_closest_sfx( const Map &c, Key1 &&k, Default1 &&d1, Key2 &&k2,
        Default2 &&d2, KDs &&...kds )
{
    auto it = c.find( std::forward<Key1>( k ) );
    if( it == c.end() ) {
        it = c.find( std::forward<Default1>( d1 ) );
    }
    if( it == c.end() ) {
        return nullptr;
    }
    return find_closest_sfx( it->second, std::forward<Key2>( k2 ),
                             std::forward<Default2>( d2 ),
                             std::forward<KDs>( kds )... );

}

template<typename Map, typename Key>
std::vector<sound_effect> &emplace_sfx( Map &c, Key &&k )
{
    return c[std::forward<Key>( k )];
}

template<typename Map, typename Key1, typename Key2, typename ...Keys>
std::vector<sound_effect> &emplace_sfx( Map &c, Key1 &&k, Key2 &&k2, Keys &&...keys )
{
    auto &nested_container = c[std::forward<Key1>( k )];
    return emplace_sfx( nested_container, std::forward<Key2>( k2 ),
                        std::forward<Keys>( keys )... );
}

int bool_or( const std::optional<bool> &opt, int defl )
{
    return opt.has_value() ? opt.value() : defl;
}

} // namespace

namespace
{
struct sfx_map {
        void clear() {
            effects.clear();
        }

        std::vector<sound_effect> &operator[]( const sfx_args &key ) {
            return emplace_sfx( effects, key.id, key.variant, season_from_string( key.season ),
                                in_or_out_from_int( bool_or( key.indoors, -1 ) ), tod_from_int( bool_or( key.night, -1 ) ) );
        }

        const std::vector<sound_effect> *find( const sfx_args &key ) const {
            return find_sfx( effects, key.id, key.variant, season_from_string( key.season ),
                             in_or_out_from_int( bool_or( key.indoors, -1 ) ), tod_from_int( bool_or( key.night, -1 ) ) );
        }

        std::vector<sound_effect> *end() const {
            return nullptr;
        }

        const std::vector<sound_effect> *find( const std::string &id, const std::string &variant,
                                               const std::string &season, const std::optional<bool> &is_indoors,
                                               const std::optional<bool> &is_night ) const {
            return find_closest_sfx( effects, id, "", variant, "default", season_from_string( season ),
                                     sfx_season::NONE, in_or_out_from_int( bool_or( is_indoors, -1 ) ), sfx_in_or_out::EITHER,
                                     tod_from_int( bool_or( is_night, -1 ) ), sfx_time_of_day::ANY );
        }

        const std::vector<sound_effect> *find_no_fallback( const std::string &id,
                const std::string &variant,
                const std::string &season, const std::optional<bool> &is_indoors,
                const std::optional<bool> &is_night ) const {
            return find_closest_sfx( effects, id, "", variant, "", season_from_string( season ),
                                     sfx_season::NONE, in_or_out_from_int( bool_or( is_indoors, -1 ) ), sfx_in_or_out::EITHER,
                                     tod_from_int( bool_or( is_night, -1 ) ), sfx_time_of_day::ANY );
        }

        void erase( const sfx_args &key ) {
            auto it1 = effects.find( key.id );
            if( it1 == effects.end() ) {
                return;
            }
            auto it2 = it1->second.find( key.variant );
            if( it2 == it1->second.end() ) {
                return;
            }
            auto it3 = it2->second.find( season_from_string( key.season ) );
            if( it3 == it2->second.end() ) {
                return;
            }
            auto it4 = it3->second.find( in_or_out_from_int( bool_or( key.indoors, -1 ) ) );
            if( it4 == it3->second.end() ) {
                return;
            }
            it4->second.erase( tod_from_int( bool_or( key.night, -1 ) ) );
        }

    private:
        std::map<std::string, std::map<std::string, std::map<sfx_season, std::map<sfx_in_or_out, std::map<sfx_time_of_day, std::vector<sound_effect>>>>>>
        effects;

};

struct sfx_resources_t {
    std::vector<sound_effect_resource> resource;
    sfx_map sound_effects;
};
} // namespace
using music_playlist = ccb::legacy_frontends::audio_internal::music_playlist_data;

bool sound_init_success = false;
static std::atomic<bool> g_sound_init_atomic{ false };
static std::atomic<bool> g_sound_enabled_atomic{ false };
static std::map<std::string, music_playlist> playlists;
static cata_path current_soundpack_path;

static std::unordered_map<std::string, int> unique_paths;
static std::unordered_map<std::string, int> direct_sfx_paths;
static sfx_resources_t sfx_resources;
static std::vector<sfx_args> sfx_preload;

bool sounds::sound_enabled = false;

static bool check_sound( const int volume = 1 )
{
    return sound_init_success && sounds::sound_enabled && volume > 0;
}

static const int audio_rate = 44100; // samples per second

namespace ccb::legacy_frontends::audio
{
void register_legacy_sound_frontend_port() noexcept;
} // namespace ccb::legacy_frontends::audio

/**
 * Attempt to initialize an audio device.  Returns false if initialization fails.
 */
bool init_sound()
{
    ccb::legacy_frontends::audio::register_legacy_sound_frontend_port();
    if( sound_init_success ) {
        return true;
    }

    constexpr int audio_channels = 2;
    constexpr int audio_buffers = 2048;

    if( !sound_backend::init( audio_rate, audio_channels, audio_buffers,
                              sound_backend::init_options{} ) ) {
        return false;
    }

    ccb::legacy_frontends::audio_internal::tag_reserved_groups();

    sound_backend::set_slow_time_predicate(
        &ccb::legacy_frontends::audio_internal::is_time_slowed );

    sound_init_success = true;
    g_sound_init_atomic.store( true, std::memory_order_release );
    g_sound_enabled_atomic.store( sounds::sound_enabled, std::memory_order_release );
    return true;
}
void shutdown_sound()
{
    g_sound_init_atomic.store( false, std::memory_order_release );
    g_sound_enabled_atomic.store( false, std::memory_order_release );
    sound_init_success = false;
    ccb::legacy_frontends::audio_internal::clear_ambient_and_music_on_shutdown();
    sfx_resources.resource.clear();
    sfx_resources.sound_effects.clear();
    direct_sfx_paths.clear();
    playlists.clear();
    sound_backend::shutdown();
}

// Resolve the cached SFX handle for a resource id, loading on first use.
// Backend::load_sfx returns a silent-fallback handle on failure, so the
// return is always non-null once the slot is initialized.
static sound_backend::sfx_audio *get_sfx_resource( int resource_id )
{
    sound_effect_resource &resource = sfx_resources.resource[ resource_id ];
    if( !resource.chunk ) {
        const std::filesystem::path path = resource.absolute_path ?
                                           std::filesystem::u8path( resource.path ) :
                                           ( current_soundpack_path / resource.path ).get_unrelative_path();
        resource.chunk.reset( sound_backend::load_sfx( path.generic_u8string() ) );
    }
    return resource.chunk.get();
}

static int add_sfx_path( const std::string &path, const bool absolute_path )
{
    const std::string key = absolute_path ? "\x01" + path : path;
    auto find_result = unique_paths.find( key );
    if( find_result != unique_paths.end() ) {
        return find_result->second;
    } else {
        int result = sfx_resources.resource.size();
        sound_effect_resource new_resource;
        new_resource.path = path;
        new_resource.absolute_path = absolute_path;
        new_resource.chunk.reset();
        sfx_resources.resource.push_back( std::move( new_resource ) );
        unique_paths[ key ] = result;
        return result;
    }
}

void sfx::play_sound_file( const std::string_view file, const int volume,
                           const bool absolute_path )
{
    if( test_mode || !check_sound( volume ) ) {
        return;
    }
    const std::string path( file );
    const std::string key = absolute_path ? "\x01" + path : path;
    const auto found = direct_sfx_paths.find( key );
    const int resource_id = found == direct_sfx_paths.end() ?
                            add_sfx_path( path, absolute_path ) : found->second;
    direct_sfx_paths.emplace( key, resource_id );
    sound_backend::play_opts options;
    options.volume = get_option<int>( "SOUND_EFFECT_VOLUME" ) * volume / 100;
    sound_backend::play_oneshot( get_sfx_resource( resource_id ), options );
}

void sfx::load_sound_effects( const JsonObject &jsobj )
{
    if( !sound_init_success ) {
        return;
    }
    sfx_args key = {
        jsobj.get_string( "id" ),
        "", // actual variant string is filled in the variant loop
        jsobj.get_string( "season", "" ),
        std::nullopt,
        std::nullopt,
    };
    if( jsobj.has_bool( "is_indoors" ) ) {
        key.indoors = jsobj.get_bool( "is_indoors" );
    }
    if( jsobj.has_bool( "is_night" ) ) {
        key.night = jsobj.get_bool( "is_night" );
    }
    const int volume = jsobj.get_int( "volume", 100 );
    std::vector<std::string> variants;
    if( jsobj.has_array( "variant" ) ) {
        variants = jsobj.get_string_array( "variant" );
    } else if( jsobj.has_string( "variant" ) ) {
        variants = { jsobj.get_string( "variant" ) };
    } else {
        variants = { "default" };
    }
    for( const std::string &variant : variants ) {
        key.variant = variant;
        std::vector<sound_effect> &effects = sfx_resources.sound_effects[key];
        for( const std::string file : jsobj.get_array( "files" ) ) {
            effects.emplace_back( volume, file );
        }
    }
}

void sfx::register_sound_effect( const sound_effect_key &requested, const int volume,
                                 const std::vector<std::string> &files )
{
    if( !sound_init_success ) {
        return;
    }
    sfx_args key = {
        requested.id,
        requested.variant,
        requested.season,
        requested.indoors,
        requested.night,
    };
    std::vector<sound_effect> &effects = sfx_resources.sound_effects[key];
    for( const std::string &file : files ) {
        effects.emplace_back( volume, file );
    }
}

void sfx::load_sound_effect_preload( const JsonObject &jsobj )
{
    if( !sound_init_success ) {
        return;
    }

    for( JsonObject aobj : jsobj.get_array( "preload" ) ) {
        sfx_args preload_key = {
            aobj.get_string( "id" ),
            "", // actual variant string is filled in the variant loop
            aobj.get_string( "season", "" ),
            std::nullopt,
            std::nullopt,
        };
        if( aobj.has_bool( "is_indoors" ) ) {
            preload_key.indoors = aobj.get_bool( "is_indoors" );
        }
        if( aobj.has_bool( "is_night" ) ) {
            preload_key.night = aobj.get_bool( "is_night" );
        }
        std::vector<std::string> variants;
        if( aobj.has_array( "variant" ) ) {
            variants = aobj.get_string_array( "variant" );
        } else if( aobj.has_string( "variant" ) ) {
            variants = { aobj.get_string( "variant" ) };
        } else {
            variants = { "default" };
        }
        for( const std::string &variant : variants ) {
            preload_key.variant = variant;
            sfx_preload.push_back( preload_key );
        }
    }
}

void sfx::register_sound_effect_preload( const sound_effect_key &requested )
{
    if( !sound_init_success ) {
        return;
    }
    sfx_preload.push_back( sfx_args{
        requested.id,
        requested.variant,
        requested.season,
        requested.indoors,
        requested.night,
    } );
}

void sfx::erase_sound_effect( const sound_effect_key &requested )
{
    sfx_args key = {
        requested.id,
        requested.variant,
        requested.season,
        requested.indoors,
        requested.night,
    };
    sfx_resources.sound_effects.erase( key );
}

void sfx::erase_sound_effect_preload( const sound_effect_key &requested )
{
    sfx_args key = {
        requested.id,
        requested.variant,
        requested.season,
        requested.indoors,
        requested.night,
    };
    sfx_preload.erase(
        std::remove_if(
            sfx_preload.begin(), sfx_preload.end(),
    [&key]( const sfx_args & entry ) {
        return entry.id == key.id &&
               entry.variant == key.variant &&
               entry.season == key.season &&
               entry.indoors == key.indoors &&
               entry.night == key.night;
    } ),
    sfx_preload.end() );
}

void sfx::load_playlist( const JsonObject &jsobj )
{
    if( !sound_init_success ) {
        return;
    }

    for( JsonObject playlist : jsobj.get_array( "playlists" ) ) {
        playlist_definition definition;
        definition.id = playlist.get_string( "id" );
        definition.shuffle = playlist.get_bool( "shuffle", false );

        for( JsonObject entry : playlist.get_array( "files" ) ) {
            definition.entries.push_back( playlist_entry_definition{
                entry.get_string( "file" ), entry.get_int( "volume" )
            } );
        }
        playlist_registry_set( definition );
    }
}

std::optional<sfx::playlist_definition> sfx::playlist_registry_get(
    const std::string_view id )
{
    const auto found = playlists.find( std::string( id ) );
    if( found == playlists.end() ) {
        return std::nullopt;
    }
    playlist_definition result;
    result.id = std::string( id );
    result.shuffle = found->second.shuffle;
    for( const ccb::legacy_frontends::audio_internal::music_playlist_entry &entry :
         found->second.entries ) {
        result.entries.push_back( playlist_entry_definition{
            entry.file, entry.volume, entry.absolute_path
        } );
    }
    return result;
}

void sfx::playlist_registry_set( const playlist_definition &value )
{
    music_playlist native;
    native.shuffle = value.shuffle;
    for( const playlist_entry_definition &entry : value.entries ) {
        native.entries.push_back( ccb::legacy_frontends::audio_internal::music_playlist_entry{
            entry.file, entry.volume, entry.absolute_path
        } );
    }
    playlists[value.id] = std::move( native );
    if( value.id == "mp3" || value.id == "instrument" || value.id == "sound" ||
        value.id == "title" ) {
        music::update_music_id_is_empty_flag( value.id, true );
    }
}

void sfx::playlist_registry_erase( const std::string_view id )
{
    playlists.erase( std::string( id ) );
    if( id == "mp3" || id == "instrument" || id == "sound" || id == "title" ) {
        music::update_music_id_is_empty_flag( std::string( id ), false );
    }
}

namespace ccb::legacy_frontends::audio_internal
{

bool check_sound( const int volume )
{
    return ::check_sound( volume );
}

bool is_sound_initialized_atomic() noexcept
{
    return g_sound_init_atomic.load( std::memory_order_acquire );
}

bool is_sound_enabled_atomic() noexcept
{
    return g_sound_init_atomic.load( std::memory_order_acquire ) &&
           g_sound_enabled_atomic.load( std::memory_order_acquire );
}

const cata_path &current_soundpack_path()
{
    return ::current_soundpack_path;
}

sound_backend::sfx_audio *get_sfx_resource( const int resource_id )
{
    return ::get_sfx_resource( resource_id );
}

bool has_effect( const std::string &id, const std::string &variant,
                 const std::string &season, const std::optional<bool> &is_indoors,
                 const std::optional<bool> &is_night, const bool no_fallback )
{
    const std::vector<sound_effect> *iter = no_fallback ?
                                            sfx_resources.sound_effects.find_no_fallback( id, variant, season, is_indoors, is_night ) :
                                            sfx_resources.sound_effects.find( id, variant, season, is_indoors, is_night );
    return iter != nullptr && !iter->empty();
}

bool find_random_effect( const std::string &id, const std::string &variant,
                         const std::string &season, const std::optional<bool> &is_indoors,
                         const std::optional<bool> &is_night, std::minstd_rand0 *presentation_rng,
                         const bool no_fallback, int &out_volume, int &out_resource_id )
{
    const std::vector<sound_effect> *iter = no_fallback ?
                                            sfx_resources.sound_effects.find_no_fallback( id, variant, season, is_indoors, is_night ) :
                                            sfx_resources.sound_effects.find( id, variant, season, is_indoors, is_night );
    if( !iter || iter->empty() ) {
        return false;
    }
    // Presentation-only sound variant choice: never mutate gameplay WorldRuntime RNG.
    // NOLINTNEXTLINE(cata-determinism)
    static std::minstd_rand0 fallback_audio_rng( 0xA0D105EEDu );
    std::minstd_rand0 &eng = presentation_rng != nullptr ? *presentation_rng : fallback_audio_rng;
    const size_t index = std::uniform_int_distribution<size_t>( 0, iter->size() - 1 )( eng );
    const sound_effect *selected = &( *iter )[index];
    out_volume = selected->volume;
    out_resource_id = selected->resource_id;
    return true;
}

const music_playlist_data *find_playlist( const std::string &name )
{
    const auto iter = playlists.find( name );
    return iter != playlists.end() ? &iter->second : nullptr;
}

} // namespace ccb::legacy_frontends::audio_internal

void sync_sound_enabled_state( const bool enabled ) noexcept
{
    sounds::sound_enabled = enabled;
    g_sound_enabled_atomic.store( enabled, std::memory_order_release );
}

void load_soundset()
{
    const cata_path default_path = PATH_INFO::defaultsounddir();
    const std::string default_soundpack = "basic";
    std::string current_soundpack = get_option<std::string>( "SOUNDPACKS" );
    cata_path soundpack_path;

    // Get current soundpack and its directory path.
    if( current_soundpack.empty() ) {
        dbg( D_ERROR ) << "Soundpack not set in options or empty.";
        soundpack_path = default_path;
        current_soundpack = default_soundpack;
    } else {
        dbg( D_INFO ) << "Current soundpack is: " << current_soundpack;
        soundpack_path = SOUNDPACKS[current_soundpack];
    }

    if( soundpack_path.empty() ) {
        dbg( D_ERROR ) << "Soundpack with name " << current_soundpack << " can't be found or empty string";
        soundpack_path = default_path;
        current_soundpack = default_soundpack;
    } else {
        dbg( D_INFO ) << '"' << current_soundpack << '"' << " soundpack: found path: " << soundpack_path;
    }

    current_soundpack_path = soundpack_path;
    try {
        DynamicDataLoader::get_instance().load_data_from_path( soundpack_path, "core" );
    } catch( const std::exception &err ) {
        debugmsg( "failed to load sounds: %s", err.what() );
    }

    // Preload sound effects
    for( const sfx_args &preload : sfx_preload ) {
        const std::vector<sound_effect> *find_result = sfx_resources.sound_effects.find( preload );
        if( find_result != sfx_resources.sound_effects.end() ) {
            for( const sound_effect &sfx : *find_result ) {
                get_sfx_resource( sfx.resource_id );
            }
        }
    }

    // Memory of unique_paths no longer required, swap with locally scoped unordered_map
    // to force deallocation of resources.
    {
        unique_paths.clear();
        std::unordered_map<std::string, int> t_swap;
        unique_paths.swap( t_swap );
    }
    // Memory of sfx_preload no longer required, swap with locally scoped vector
    // to force deallocation of resources.
    {
        sfx_preload.clear();
        std::vector<sfx_args> t_swap;
        sfx_preload.swap( t_swap );
    }
}

// capitalized to mirror cata_tiles::InitSDL()
void initSDLAudioOnly()
{
    const int ret = SDL_Init( SDL_INIT_AUDIO );
    throwErrorIf( ret != 0, "SDL_Init failed" );
    if( atexit( SDL_Quit ) ) {
        debugmsg( "atexit failed to register SDL_Quit" );
    }
}

#endif // SDL_SOUND
