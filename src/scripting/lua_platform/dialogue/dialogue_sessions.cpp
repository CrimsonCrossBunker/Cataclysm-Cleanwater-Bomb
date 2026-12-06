#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
#include "scripting/lua_platform/lua_platform_dialogue.h"

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue.h"
#include "domains/character/effect.h"
#include "domains/items/flag.h"
#include "domains/items/item_uid.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_hooks.h"
#include "scripting/lua_platform/lua_platform_items.h"
#include "domains/npc/npctalk.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/creatures/creature.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "scripting/lua_platform/lua_platform_creatures.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/missions/mission_dialogue.h"
#include "domains/systems/translation_gendered.h"

#include "scripting/lua_platform/dialogue/dialogue_internal.h"

namespace cata::lua_platform::dialogue
{
namespace dialogue_detail
{
namespace
{
struct dialogue_session_registry {
    std::unordered_map<const ::dialogue *, std::shared_ptr<dialogue_lifetime>> lifetimes;
    std::uint64_t next_generation = 1;
};

dialogue_session_registry &session_registry()
{
    static dialogue_session_registry registry;
    return registry;
}

std::uint64_t next_session_generation()
{
    dialogue_session_registry &registry = session_registry();
    if( registry.next_generation == 0 ) {
        throw std::runtime_error( "dialogue session generation space is exhausted" );
    }
    return registry.next_generation++;
}

} // namespace

std::shared_ptr<dialogue_lifetime> active_lifetime_for( const ::dialogue &d )
{
    const dialogue_session_registry &registry = session_registry();
    const auto found = registry.lifetimes.find( &d );
    if( found == registry.lifetimes.end() || !found->second ||
        !found->second->active || found->second->native_dialogue != &d ) {
        return nullptr;
    }
    return found->second;
}

void retire_lifetime( const std::shared_ptr<dialogue_lifetime> &lifetime ) noexcept
{
    if( !lifetime ) {
        return;
    }
    lifetime->retire();
}

} // namespace dialogue_detail

using namespace dialogue_detail;


void dialogue_lifetime::retire() noexcept
{
    active = false;
    for( const std::weak_ptr<dialogue_session> &stored : sessions ) {
        if( const std::shared_ptr<dialogue_session> session = stored.lock() ) {
            session->deactivate();
        }
    }
    for( const std::weak_ptr<dialogue_context_lifetime> &stored : contexts ) {
        if( const std::shared_ptr<dialogue_context_lifetime> context = stored.lock() ) {
            context->retire();
        }
    }
    sessions.clear();
    contexts.clear();
    native_dialogue = nullptr;
}

dialogue_session::dialogue_session(
    const std::uint64_t generation, std::string topic,
    game_handle_runtime runtime_identity, const std::size_t world_generation,
    std::shared_ptr<dialogue_lifetime> native_lifetime ) :
    generation_( generation ), topic_( std::move( topic ) ),
    runtime_identity_( std::move( runtime_identity ) ),
    world_generation_( world_generation ),
    native_dialogue_( native_lifetime ? native_lifetime->native_dialogue : nullptr ),
    native_lifetime_( std::move( native_lifetime ) )
{
}

std::uint64_t dialogue_session::generation() const noexcept
{
    return generation_;
}

bool dialogue_session::active() const noexcept
{
    return active_ && native_lifetime_ && native_lifetime_->active &&
           runtime_identity_.has_live_owner();
}

bool dialogue_session::participants_live() const noexcept
{
    if( !active() || !native_dialogue_ ||
        !mission_dialogue::participants_live( *native_dialogue_ ) ) {
        return false;
    }

    const auto participant_live = []( const native_callback_talker & participant ) {
        if( !participant.present ) {
            return true;
        }
        if( !participant.entity || !participant.entity->valid() ) {
            return !participant.entity;
        }
        switch( participant.entity->kind() ) {
            case native_callback_entity_kind::creature: {
                Creature *creature = participant.entity->creature_reference().get();
                if( creature == nullptr || creature->is_dead_state() ) {
                    return false;
                }
                if( participant.kind == "avatar" && creature->script_actor_kind() != "avatar" ) {
                    return false;
                }
                if( participant.kind == "npc" && creature->script_actor_kind() != "npc" ) {
                    return false;
                }
                if( participant.kind == "monster" && !creature->monster_type_id().has_value() ) {
                    return false;
                }
                if( participant.stable_id ) {
                    const std::optional<int> stable_id = creature->character_stable_id();
                    if( !stable_id || *stable_id != *participant.stable_id ) {
                        return false;
                    }
                }
                return true;
            }
            case native_callback_entity_kind::item: {
                item *value = participant.entity->item_reference().get();
                return value != nullptr && !value->is_null() &&
                       ( !participant.stable_id ||
                         value->uid().get_value() == *participant.stable_id );
            }
            case native_callback_entity_kind::vehicle:
                return participant.entity->vehicle_reference().get() != nullptr;
            case native_callback_entity_kind::none:
                return false;
        }
        return false;
    };

    return participant_live( speaker_ ) && participant_live( interlocutor_ );
}

bool dialogue_session::active_for( const std::string_view topic ) const noexcept
{
    return active() && topic_ == topic && participants_live();
}

bool dialogue_session::active_for( const std::string_view topic,
                                   const ::dialogue *native_dialogue ) const noexcept
{
    return active() && topic_ == topic && native_dialogue_ == native_dialogue &&
           participants_live();
}

bool dialogue_session::active_for(
    const std::string_view topic, const game_handle_runtime &runtime_identity,
    const std::size_t world_generation, const ::dialogue *native_dialogue ) const noexcept
{
    return active_ && topic_ == topic && native_dialogue_ == native_dialogue &&
           native_lifetime_ && native_lifetime_->active &&
           runtime_identity_.is_active_match( runtime_identity ) &&
           world_generation_ == world_generation && participants_live();
}

std::optional<game_handle_error> dialogue_session::validation_error(
    const ::dialogue *native_dialogue, const game_handle_runtime &runtime_identity,
    const std::size_t world_generation ) const
{
    if( !runtime_identity_.has_live_owner() ) {
        return game_handle_error {
            "stale_runtime", "Dialogue session owner runtime is no longer alive"
        };
    }
    if( !runtime_identity.has_live_owner() ||
        !runtime_identity_.same_identity( runtime_identity ) ) {
        return game_handle_error {
            "stale_runtime", "Dialogue session belongs to a different Lua runtime owner"
        };
    }
    if( world_generation_ != world_generation ) {
        return game_handle_error {
            "stale_world", "Dialogue session belongs to a different world generation"
        };
    }
    if( !native_lifetime_ || !native_lifetime_->active ||
        native_dialogue_ != native_dialogue ) {
        return game_handle_error {
            "destroyed", "Dialogue session native dialogue lifetime is no longer valid"
        };
    }
    if( !active_ ) {
        return game_handle_error {
            "stale_identity", "Dialogue session is no longer active"
        };
    }
    if( !participants_live() ) {
        return game_handle_error {
            "stale_identity", "Dialogue session participant identity is no longer live"
        };
    }
    return std::nullopt;
}

const native_callback_talker &dialogue_session::speaker_snapshot() const noexcept
{
    return speaker_;
}

const native_callback_talker &dialogue_session::interlocutor_snapshot() const noexcept
{
    return interlocutor_;
}

void dialogue_session::set_participants( ::dialogue &d )
{
    speaker_ = d.has_actor( false ) ?
               snapshot_native_callback_talker( *d.const_actor( false ) ) :
               native_callback_talker{};
    interlocutor_ = d.has_actor( true ) ?
                    snapshot_native_callback_talker( *d.const_actor( true ) ) :
                    native_callback_talker{};
}

void dialogue_session::set_topic( std::string topic )
{
    topic_ = std::move( topic );
}

void dialogue_session::deactivate() noexcept
{
    active_ = false;
    clear_session_response_callbacks( *this );
    for( const std::weak_ptr<dialogue_context_lifetime> &stored : contexts_ ) {
        if( const std::shared_ptr<dialogue_context_lifetime> context = stored.lock() ) {
            context->retire();
        }
    }
    contexts_.clear();
}

bool has_active_dialogue( const ::dialogue &d ) noexcept
{
    return active_lifetime_for( d ) != nullptr;
}

void begin_dialogue( ::dialogue &d )
{
    dialogue_session_registry &registry = session_registry();
    if( const auto found = registry.lifetimes.find( &d );
        found != registry.lifetimes.end() ) {
        retire_lifetime( found->second );
    }
    const std::shared_ptr<dialogue_lifetime> lifetime =
        std::make_shared<dialogue_lifetime>();
    lifetime->native_dialogue = &d;
    registry.lifetimes[&d] = lifetime;
    d.set_session_retire_hook( []( ::dialogue &target ) noexcept {
        end_session( target );
    } );
}

dialogue_session_ptr begin_session(
    ::dialogue &d, const game_handle_runtime &runtime_identity,
    const std::size_t world_generation )
{
    if( !runtime_identity.has_live_owner() ) {
        return nullptr;
    }
    begin_dialogue( d );
    const std::shared_ptr<dialogue_lifetime> lifetime = active_lifetime_for( d );
    dialogue_session_ptr result( new dialogue_session(
                                     next_session_generation(), std::string(),
                                     runtime_identity, world_generation, lifetime ) );
    result->set_participants( d );
    lifetime->sessions.push_back( result );
    return result;
}

dialogue_session_ptr session_for(
    ::dialogue &d, const std::string_view topic,
    const game_handle_runtime &runtime_identity,
    const std::size_t world_generation )
{
    if( !runtime_identity.has_live_owner() ) {
        return nullptr;
    }
    const std::shared_ptr<dialogue_lifetime> lifetime = active_lifetime_for( d );
    if( !lifetime ) {
        return nullptr;
    }
    for( const std::weak_ptr<dialogue_session> &stored : lifetime->sessions ) {
        const dialogue_session_ptr result = stored.lock();
        if( !result || !result->runtime_identity_.same_identity( runtime_identity ) ) {
            continue;
        }
        if( result->validation_error( &d, runtime_identity, world_generation ) ||
            ( !result->topic_.empty() && result->topic_ != topic ) ) {
            result->deactivate();
            continue;
        }
        if( result->topic_.empty() ) {
            result->set_topic( std::string( topic ) );
        }
        return result;
    }

    dialogue_session_ptr result( new dialogue_session(
                                     next_session_generation(), std::string( topic ),
                                     runtime_identity, world_generation, lifetime ) );
    result->set_participants( d );
    lifetime->sessions.push_back( result );
    return result;
}

void end_session( ::dialogue &d ) noexcept
{
    dialogue_session_registry &registry = session_registry();
    const auto found = registry.lifetimes.find( &d );
    if( found == registry.lifetimes.end() ) {
        return;
    }
    retire_lifetime( found->second );
    registry.lifetimes.erase( found );
}

void retire_sessions_for_runtime(
    const game_handle_runtime &runtime_identity ) noexcept
{
    dialogue_session_registry &registry = session_registry();
    for( const auto &[native_dialogue, lifetime] : registry.lifetimes ) {
        ( void )native_dialogue;
        if( !lifetime ) {
            continue;
        }
        for( const std::weak_ptr<dialogue_session> &stored : lifetime->sessions ) {
            if( const dialogue_session_ptr session = stored.lock();
                session && session->runtime_identity_.same_identity( runtime_identity ) ) {
                session->deactivate();
            }
        }
    }
}

void retire_sessions_for_world( const std::size_t world_generation ) noexcept
{
    dialogue_session_registry &registry = session_registry();
    for( const auto &[native_dialogue, lifetime] : registry.lifetimes ) {
        ( void )native_dialogue;
        if( !lifetime ) {
            continue;
        }
        for( const std::weak_ptr<dialogue_session> &stored : lifetime->sessions ) {
            if( const dialogue_session_ptr session = stored.lock();
                session && session->world_generation_ == world_generation ) {
                session->deactivate();
            }
        }
    }
}

void retire_all_sessions() noexcept
{
    dialogue_session_registry &registry = session_registry();
    for( const auto &[native_dialogue, lifetime] : registry.lifetimes ) {
        ( void )native_dialogue;
        retire_lifetime( lifetime );
    }
    registry.lifetimes.clear();
}


} // namespace cata::lua_platform::dialogue
#endif
