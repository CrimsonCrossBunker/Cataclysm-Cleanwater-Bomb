#include "domains/character/player_identity.h"

#include <algorithm>
#include <stdexcept>

#include "domains/systems/identity_random.h"



namespace
{
bool hex_string( const std::string &value, size_t length )
{
    return value.size() == length && std::all_of( value.begin(), value.end(), []( char c ) {
        return ( c >= '0' && c <= '9' ) || ( c >= 'a' && c <= 'f' );
    } );
}

ccb::domains::character::ReplayProfileIdentityFn &replay_profile_identity_fn_slot() noexcept
{
    static ccb::domains::character::ReplayProfileIdentityFn fn = nullptr;
    return fn;
}

} // namespace

player_id::player_id( const std::string &value ) : value_( value )
{
    if( !hex_string( value_, 32 ) ) {
        throw std::invalid_argument( "Invalid persistent player ID" );
    }
}

player_id create_player_id()
{
    return player_id( random_identity_hex( 48 ).substr( 0, 32 ) );
}

namespace ccb::domains::character
{

void register_replay_profile_identity_provider( const ReplayProfileIdentityFn fn ) noexcept
{
    replay_profile_identity_fn_slot() = fn;
}

std::optional<std::string> next_replay_profile_identity( const std::string &legacy_save_slot )
{
    if( const ReplayProfileIdentityFn fn = replay_profile_identity_fn_slot() ) {
        return fn( legacy_save_slot );
    }
    return std::nullopt;
}

} // namespace ccb::domains::character
