#include "legacy_frontends/audio/music.h"

#include <array>
#include <atomic>
#include <cstdint>

#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"

namespace io
{
template<>
std::string enum_to_string<music::music_id>( music::music_id data )
{
    switch( data ) {
        case music::music_id::mp3:
            return "mp3";
        case music::music_id::instrument:
            return "instrument";
        case music::music_id::sound:
            return "sound";
        case music::music_id::title:
            return "title";
        case music::music_id::LAST:
            break;
    }

    cata_fatal( "Invalid music_id in enum_to_string" );
}
}  // namespace io

namespace music
{
namespace
{
constexpr std::uint8_t kMusicNonEmpty = 0x1;
constexpr std::uint8_t kMusicActive = 0x2;
constexpr std::uint8_t kMusicBoth = kMusicNonEmpty | kMusicActive;

// Lock-free atomic state per music_id slot so sim-thread queries never wait on the UI thread.
std::array<std::atomic<std::uint8_t>, static_cast<std::size_t>( music_id::LAST )> music_id_flags = {
    std::atomic<std::uint8_t>{ 0 },
    std::atomic<std::uint8_t>{ 0 },
    std::atomic<std::uint8_t>{ 0 },
    std::atomic<std::uint8_t>{ kMusicBoth }
};

std::size_t slot_index( const music_id data ) noexcept
{
    const std::size_t idx = static_cast<std::size_t>( data );
    return idx < music_id_flags.size() ? idx : static_cast<std::size_t>( music_id::title );
}
} // namespace

bool is_active_music_id( music_id data )
{
    if( data == music_id::LAST ) {
        return false;
    }
    return ( music_id_flags[slot_index( data )].load( std::memory_order_acquire ) & kMusicBoth ) ==
           kMusicBoth;
}

music_id get_music_id()
{
    for( std::size_t i = 0; i < music_id_flags.size(); ++i ) {
        if( ( music_id_flags[i].load( std::memory_order_acquire ) & kMusicBoth ) == kMusicBoth ) {
            return static_cast<music_id>( i );
        }
    }

    cata_fatal( "At least one music_id must remain activated in music::get_music_id" );
}

std::string get_music_id_string()
{
    return io::enum_to_string<music_id>( get_music_id() );
}

void activate_music_id( music_id data )
{
    if( data != music_id::LAST ) {
        music_id_flags[slot_index( data )].fetch_or( kMusicActive, std::memory_order_acq_rel );
    }
}

void activate_music_id( const std::string &data )
{
    activate_music_id( io::string_to_enum<music_id>( data ) );
}

void deactivate_music_id( music_id data )
{
    if( data != music_id::LAST ) {
        music_id_flags[slot_index( data )].fetch_and(
            static_cast<std::uint8_t>( ~kMusicActive ), std::memory_order_acq_rel );
    }
}

void deactivate_music_id( const std::string &data )
{
    deactivate_music_id( io::string_to_enum<music_id>( data ) );
}

void deactivate_music_id_all()
{
    for( std::atomic<std::uint8_t> &slot : music_id_flags ) {
        slot.fetch_and( static_cast<std::uint8_t>( ~kMusicActive ), std::memory_order_acq_rel );
    }

    activate_music_id( music_id::title );
}

void update_music_id_is_empty_flag( music_id data, bool update )
{
    if( data == music_id::LAST ) {
        return;
    }
    if( update ) {
        music_id_flags[slot_index( data )].fetch_or( kMusicNonEmpty, std::memory_order_acq_rel );
    } else {
        music_id_flags[slot_index( data )].fetch_and(
            static_cast<std::uint8_t>( ~kMusicNonEmpty ), std::memory_order_acq_rel );
    }
}

void update_music_id_is_empty_flag( const std::string &data, bool update )
{
    update_music_id_is_empty_flag( io::string_to_enum<music_id>( data ), update );
}
} // namespace music
