#include "session/live_dialogue_session.h"

#include <limits>
#include <utility>
#include <vector>

#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/dialogue/dialogue.h"
#include "domains/map/line.h"
#include "domains/systems/memory_fast.h"
#include "domains/npc/npc.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/dialogue/talker.h"

namespace ccb::session
{
namespace
{

constexpr int max_nearest_npc_range = 20;

bool is_response_enabled( const dialogue &dlg, const std::size_t idx )
{
    if( idx >= dlg.responses.size() ) {
        return false;
    }
    if( dlg.responses[idx].ignore_conditionals ) {
        return false;
    }
    if( idx < dlg.response_condition_exists.size() &&
        idx < dlg.response_condition_eval.size() &&
        dlg.response_condition_exists[idx] &&
        !dlg.response_condition_eval[idx] ) {
        return false;
    }
    return true;
}

protocol::dialogue_view_model build_view_model( const std::uint64_t session_id,
        const dialogue &dlg )
{
    protocol::dialogue_view_model vm;
    vm.session_id = session_id;
    vm.speaker_name = dlg.speaker_name_headless();
    vm.body_text = dlg.prepared_challenge();
    vm.responses.reserve( dlg.responses.size() );
    for( std::size_t i = 0; i < dlg.responses.size(); ++i ) {
        vm.responses.push_back( protocol::dialogue_response_view{
            static_cast<int>( i ),
            dlg.responses[i].text,
            is_response_enabled( dlg, i )
        } );
    }
    return vm;
}

protocol::dialogue_view_model make_finished_view_model( std::string speaker_name )
{
    protocol::dialogue_view_model vm;
    vm.session_id = 0;
    vm.speaker_name = std::move( speaker_name );
    vm.body_text = "TALK_DONE";
    return vm;
}

} // namespace

live_dialogue_session_manager::live_dialogue_session_manager() = default;
live_dialogue_session_manager::~live_dialogue_session_manager() = default;

std::optional<protocol::dialogue_view_model> live_dialogue_session_manager::start_dialogue(
    Character &speaker_avatar, Character &target_npc, std::string &err )
{
    if( speaker_avatar.is_dead_state() ) {
        err = "Dialogue speaker is dead";
        return std::nullopt;
    }
    if( target_npc.is_dead_state() ) {
        err = "Dialogue target is dead";
        return std::nullopt;
    }
    if( &speaker_avatar == &target_npc ) {
        err = "Cannot start dialogue with self";
        return std::nullopt;
    }

    auto dlg = std::make_unique<dialogue>(
                   talker::create( speaker_avatar ),
                   talker::create( target_npc ) );
    dlg->enable_remote_prompts();

    const dialogue_start_result started = dlg->begin_conversation();
    if( started != dialogue_start_result::started ) {
        err = started == dialogue_start_result::rejected
              ? "Target refused conversation"
              : "Failed to start conversation";
        return std::nullopt;
    }

    if( !dlg->prepare_topic() ) {
        dlg->finish_conversation();
        err = "Failed to prepare initial dialogue topic";
        return std::nullopt;
    }

    const std::uint64_t sid = next_session_id_++;
    protocol::dialogue_view_model vm = build_view_model( sid, *dlg );
    sessions_.emplace( sid, std::move( dlg ) );
    return vm;
}

std::optional<protocol::dialogue_view_model> live_dialogue_session_manager::start_dialogue_nearest(
    sim::WorldRuntime *const runtime, Character &speaker_avatar,
    const std::int64_t preferred_npc_id, std::string &err )
{
    if( speaker_avatar.is_dead_state() ) {
        err = "Dialogue speaker is dead";
        return std::nullopt;
    }
    sim::WorldRuntime *const world =
        runtime != nullptr ? runtime : ( speaker_avatar.world() != nullptr ? speaker_avatar.world() : runtime_ );
    if( world == nullptr ) {
        err = "Game instance unavailable";
        return std::nullopt;
    }

    if( preferred_npc_id > 0 ) {
        if( preferred_npc_id > std::numeric_limits<int>::max() ) {
            err = "Invalid preferred npc_id";
            return std::nullopt;
        }
        const character_id cid( static_cast<int>( preferred_npc_id ) );
        const shared_ptr_fast<npc> guy = world->overmaps()->find_npc( cid );
        if( !guy || guy->is_dead_state() ) {
            err = "Target NPC not found or dead";
            return std::nullopt;
        }
        return start_dialogue( speaker_avatar, *guy, err );
    }

    npc *nearest = nullptr;
    int best_dist = max_nearest_npc_range + 1;
    const map &here = ( speaker_avatar.world() != nullptr &&
                        speaker_avatar.world()->active_map_context() != nullptr ) ?
                      speaker_avatar.world()->current_map() : world->current_map();
    const tripoint_bub_ms origin = speaker_avatar.pos_bub( here );
    for( npc &cand : ( *world->creatures() ).all_npcs() ) {
        if( &cand == &speaker_avatar || cand.is_dead_state() ) {
            continue;
        }
        const int dist = rl_dist( origin, cand.pos_bub( here ) );
        if( dist < best_dist ) {
            best_dist = dist;
            nearest = &cand;
        }
    }
    if( !nearest ) {
        err = "No living NPC within range";
        return std::nullopt;
    }
    return start_dialogue( speaker_avatar, *nearest, err );
}

std::optional<protocol::dialogue_view_model> live_dialogue_session_manager::start_dialogue_nearest(
    Character &speaker_avatar, const std::int64_t preferred_npc_id, std::string &err )
{
    return start_dialogue_nearest( runtime_, speaker_avatar, preferred_npc_id, err );
}

std::optional<protocol::dialogue_view_model> live_dialogue_session_manager::advance_dialogue(
    const std::uint64_t session_id, const int response_index, std::string &err )
{
    const auto it = sessions_.find( session_id );
    if( it == sessions_.end() || !it->second ) {
        err = "Dialogue session not found";
        return std::nullopt;
    }

    dialogue &dlg = *it->second;
    if( !dlg.conversation_active() ) {
        sessions_.erase( it );
        err = "Dialogue session is no longer active";
        return std::nullopt;
    }

    const std::string speaker = dlg.speaker_name_headless();
    if( dlg.responses.empty() ) {
        dlg.finish_conversation();
        sessions_.erase( it );
        return make_finished_view_model( speaker );
    }

    if( response_index < 0 || static_cast<std::size_t>( response_index ) >= dlg.responses.size() ) {
        err = "Dialogue response index out of range";
        return std::nullopt;
    }
    const std::size_t idx = static_cast<std::size_t>( response_index );
    if( !is_response_enabled( dlg, idx ) ) {
        err = "Selected dialogue response is disabled";
        return std::nullopt;
    }

    const std::optional<talk_topic> next = dlg.select_response( idx, dlg.response_revision(), false );
    if( !next ) {
        if( !dlg.conversation_active() || dlg.done || dlg.topic_stack.empty() ) {
            dlg.finish_conversation();
            sessions_.erase( it );
            return make_finished_view_model( speaker );
        }
        // select_response clears responses_pending_ before checking runtime conditions;
        // regenerate responses so the session remains usable on retry.
        dlg.gen_responses( dlg.topic_stack.back() );
        err = "Selected dialogue response is unavailable";
        return std::nullopt;
    }

    const bool ended = ( next->id == "TALK_DONE" )
                       ? ( dlg.advance_conversation( *next ), true )
                       : ( !dlg.advance_conversation( *next ) || dlg.done || !dlg.prepare_topic() );
    if( ended ) {
        dlg.finish_conversation();
        sessions_.erase( it );
        return make_finished_view_model( speaker );
    }

    return build_view_model( session_id, dlg );
}

void live_dialogue_session_manager::clear()
{
    for( auto &entry : sessions_ ) {
        if( entry.second && entry.second->conversation_active() ) {
            entry.second->finish_conversation();
        }
    }
    sessions_.clear();
}

std::size_t live_dialogue_session_manager::active_session_count() const noexcept
{
    return sessions_.size();
}

live_dialogue_session_manager &shared_live_dialogue_sessions()
{
    static live_dialogue_session_manager mgr;
    return mgr;
}

} // namespace ccb::session
