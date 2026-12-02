#include "sim/world/choice_session.h"

#include <utility>

namespace ccb::sim
{
namespace
{

ChoiceSession *g_active_choice_session = nullptr;

} // namespace

ChoiceSession::ChoiceSession( const std::vector<protocol::ChoiceAnswer> &answers ) noexcept :
    answers_( &answers )
{
}

const protocol::ChoiceAnswer *ChoiceSession::find_answer(
    const std::string_view choice_id ) const noexcept
{
    if( answers_ == nullptr ) {
        return nullptr;
    }
    for( auto it = answers_->rbegin(); it != answers_->rend(); ++it ) {
        if( it->choice_id == choice_id ) {
            return &*it;
        }
    }
    return nullptr;
}

void ChoiceSession::request_choice( protocol::ChoiceSpec spec )
{
    if( !pending_choice_ ) {
        pending_choice_ = std::move( spec );
    }
}

std::optional<protocol::ChoiceSpec> ChoiceSession::take_pending_choice() noexcept
{
    std::optional<protocol::ChoiceSpec> out = std::move( pending_choice_ );
    pending_choice_.reset();
    return out;
}

ScopedChoiceSession::ScopedChoiceSession( ChoiceSession *const session ) noexcept :
    prev_( g_active_choice_session )
{
    g_active_choice_session = session;
}

ScopedChoiceSession::~ScopedChoiceSession() noexcept
{
    g_active_choice_session = prev_;
}

ChoiceSession *active_choice_session() noexcept
{
    return g_active_choice_session;
}

} // namespace ccb::sim
