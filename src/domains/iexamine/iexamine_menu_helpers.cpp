#include "domains/iexamine/iexamine_internal.h"

#include <cstddef>

#include "domains/character/character.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace ccb::internal::iexamine_split
{

bool has_choice_answer( const ccb::sim::WorldRuntime *rt, std::string_view choice_id ) noexcept
{
    const ccb::sim::ChoiceSession *const session = ccb::sim::active_choice_session( rt );
    return session != nullptr && session->find_answer( choice_id ) != nullptr;
}

std::optional<bool> query_confirm( ccb::sim::WorldRuntime *rt, std::string choice_id,
                                   std::string prompt, bool cancelable )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            rt, ccb::protocol::ChoiceSpec::confirm(
                std::move( choice_id ), std::move( prompt ), cancelable ) );
    if( ans == nullptr || ans->cancelled ) {
        return std::nullopt;
    }
    return ans->confirmed;
}

std::optional<bool> query_actor_confirm( const Character &actor, std::string choice_id,
        std::string prompt, bool cancelable )
{
    ccb::sim::WorldRuntime *const rt = actor.world();
    if( rt == nullptr || rt->primary_character() != &actor ) {
        return false;
    }
    return query_confirm( rt, std::move( choice_id ), std::move( prompt ), cancelable );
}

int query_menu_index( ccb::sim::WorldRuntime *rt, std::string choice_id,
                      std::string prompt, std::vector<ccb::protocol::ChoiceOption> options,
                      bool cancelable )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
            rt, ccb::protocol::ChoiceSpec::select_one(
                std::move( choice_id ), std::move( prompt ), options, cancelable ) );
    if( ans == nullptr || ans->cancelled ) {
        return -1;
    }
    if( ans->selected_index.has_value() ) {
        const int idx = *ans->selected_index;
        if( idx >= 0 && static_cast<size_t>( idx ) < options.size() && options[idx].enabled ) {
            return idx;
        }
    }
    if( !ans->selected_id.empty() ) {
        for( size_t i = 0; i < options.size(); ++i ) {
            if( options[i].id == ans->selected_id && options[i].enabled ) {
                return static_cast<int>( i );
            }
        }
    }
    return -1;
}

std::string query_menu_id( ccb::sim::WorldRuntime *rt, std::string choice_id,
                           std::string prompt, std::vector<ccb::protocol::ChoiceOption> options,
                           bool cancelable )
{
    const int idx = query_menu_index( rt, std::move( choice_id ), std::move( prompt ),
                                      options, cancelable );
    return idx >= 0 && static_cast<size_t>( idx ) < options.size()
           ? options[idx].id
           : std::string();
}

} // namespace ccb::internal::iexamine_split
