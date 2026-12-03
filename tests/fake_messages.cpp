#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "calendar.h"
#include "coords_fwd.h"
#include "game.h"
#include "message_routing.h"
#include "messages.h"
#include "sim/world/message_sink.h"
#include "sim/world/world_runtime.h"

class Creature;
class JsonObject;
class JsonOut;
namespace debugmode
{
enum debug_filter : int;
}  // namespace debugmode
struct game_message_params;

/**
 * For unit testing we just store all messages so they can be dumped in the
 * event of a test failure.
 */

namespace
{

class FakeWorldMessageBackend final : public ccb::sim::IWorldMessageBackend
{
    public:
        const ccb::sim::WorldRuntime *world = nullptr;
        std::vector<std::pair<std::string, std::string>> messages;
        std::vector<std::optional<player_id>> excluded_owners;

        void push( std::string text, const int /*type*/, const int /*flags*/,
                   const std::string *const exclude_player_id ) override {
            if( text.empty() ) {
                return;
            }
            messages.emplace_back( to_string_time_of_day( calendar::now( world ) ),
                                   std::move( text ) );
            if( exclude_player_id != nullptr && !exclude_player_id->empty() ) {
                excluded_owners.emplace_back( player_id( *exclude_player_id ) );
            } else {
                excluded_owners.emplace_back();
            }
        }

        void clear() override {
            messages.clear();
            excluded_owners.clear();
        }

        void deactivate() override {}

        std::size_t size() const override {
            return messages.size();
        }

        std::vector<std::pair<std::string, std::string>> recent(
                    std::size_t count, const bool /*formatted*/,
        const std::string *const recipient_player_id ) const override {
            count = std::min( count, messages.size() );
            if( recipient_player_id == nullptr || recipient_player_id->empty() ) {
                return { messages.end() - static_cast<std::ptrdiff_t>( count ), messages.end() };
            }
            const player_id recipient( *recipient_player_id );
            std::vector<std::pair<std::string, std::string>> result;
            for( size_t i = messages.size() - count; i < messages.size(); ++i ) {
                if( !excluded_owners[i] || !( *excluded_owners[i] == recipient ) ) {
                    result.push_back( messages[i] );
                }
            }
            return result;
        }
};

FakeWorldMessageBackend *resolve_fake_backend( const ccb::sim::WorldRuntime *world )
{
    if( world == nullptr && g != nullptr ) {
        world = &g->runtime();
    }
    if( world == nullptr ) {
        static FakeWorldMessageBackend pre_game_fallback;
        return &pre_game_fallback;
    }
    const std::shared_ptr<ccb::sim::IWorldMessageBackend> &existing = world->messages().backend();
    if( existing ) {
        return static_cast<FakeWorldMessageBackend *>( existing.get() );
    }
    std::shared_ptr<FakeWorldMessageBackend> created =
        std::make_shared<FakeWorldMessageBackend>();
    created->world = world;
    world->messages().set_backend( created );
    return created.get();
}

} // namespace

namespace ccb::sim::messages
{

std::vector<std::pair<std::string, std::string>> recent(
            const WorldRuntime *const world, const size_t count, const bool /*formatted*/ )
{
    return resolve_fake_backend( world )->recent( count, false, nullptr );
}

bool filter( debugmode::debug_filter )
{
    return true;
}

void push( const WorldRuntime *const world, std::string msg )
{
    resolve_fake_backend( world )->push( std::move( msg ), 0, 0, nullptr );
}

void push( const WorldRuntime *const world, const game_message_params &, std::string msg )
{
    resolve_fake_backend( world )->push( std::move( msg ), 0, 0, nullptr );
}

void emit_debug( const WorldRuntime *const world, const debugmode::debug_filter,
                 const std::string &msg )
{
    resolve_fake_backend( world )->push( msg, m_debug, gmf_none, nullptr );
}

void observer( const WorldRuntime *const world, const game_message_params &, std::string message,
               const std::optional<player_id> &owner )
{
    if( !message.empty() ) {
        const std::string *const exclude = owner && owner->valid() ? &owner->str() : nullptr;
        resolve_fake_backend( world )->push( std::move( message ), 0, 0, exclude );
    }
}

std::vector<std::pair<std::string, std::string>> recent_for_player(
            const WorldRuntime *const world, const size_t count, const player_id &recipient )
{
    return resolve_fake_backend( world )->recent( count, false, &recipient.str() );
}

void clear( const WorldRuntime *const world )
{
    resolve_fake_backend( world )->clear();
}

void deactivate( const WorldRuntime * ) {}

size_t size( const WorldRuntime *const world )
{
    return resolve_fake_backend( world )->size();
}

bool has_undisplayed( const WorldRuntime * )
{
    return false;
}

void display( const WorldRuntime * ) {}

std::vector<display_message_snapshot> snapshot( const WorldRuntime *, bool & )
{
    return {};
}

void serialize( const WorldRuntime *, JsonOut & ) {}
void deserialize( const WorldRuntime *, const JsonObject & ) {}

void bind_world( const WorldRuntime *const world ) noexcept
{
    if( world != nullptr ) {
        resolve_fake_backend( world )->world = world;
    }
}

} // namespace ccb::sim::messages

void add_msg_if_player_sees( const ccb::sim::WorldRuntime *const world,
                             const tripoint_bub_ms &, std::string m )
{
    ccb::sim::messages::push( world, std::move( m ) );
}

void add_msg_if_player_sees( const tripoint_bub_ms &, std::string m )
{
    ccb::sim::messages::push( g != nullptr ? &g->runtime() : nullptr, std::move( m ) );
}

void add_msg_if_player_sees( const Creature &, std::string m )
{
    ccb::sim::messages::push( g != nullptr ? &g->runtime() : nullptr, std::move( m ) );
}

void add_msg_if_player_sees( const ccb::sim::WorldRuntime *const world,
                             const tripoint_bub_ms &, const game_message_params &, std::string m )
{
    ccb::sim::messages::push( world, std::move( m ) );
}

void add_msg_if_player_sees( const tripoint_bub_ms &, const game_message_params &, std::string m )
{
    ccb::sim::messages::push( g != nullptr ? &g->runtime() : nullptr, std::move( m ) );
}

void add_msg_if_player_sees( const Creature &, const game_message_params &, std::string m )
{
    ccb::sim::messages::push( g != nullptr ? &g->runtime() : nullptr, std::move( m ) );
}
