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

ChoiceSession::ChoiceSession( std::vector<protocol::ChoiceAnswer> &mutable_answers ) noexcept :
    answers_( &mutable_answers ),
    mutable_answers_( &mutable_answers )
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

void ChoiceSession::push_answer( protocol::ChoiceAnswer answer )
{
    if( mutable_answers_ != nullptr ) {
        mutable_answers_->push_back( std::move( answer ) );
    }
}

void ChoiceSession::erase_answer( const std::string_view choice_id )
{
    if( mutable_answers_ == nullptr ) {
        return;
    }
    for( auto it = mutable_answers_->rbegin(); it != mutable_answers_->rend(); ++it ) {
        if( it->choice_id == choice_id ) {
            mutable_answers_->erase( std::next( it ).base() );
            return;
        }
    }
}

void ChoiceSession::clear() noexcept
{
    pending_choice_.reset();
    if( mutable_answers_ != nullptr ) {
        mutable_answers_->clear();
    }
}

std::optional<protocol::ChoiceSpec> ChoiceSession::take_pending_choice() noexcept
{
    std::optional<protocol::ChoiceSpec> out = std::move( pending_choice_ );
    pending_choice_.reset();
    return out;
}

const protocol::ChoiceAnswer *ChoiceSession::query_active( protocol::ChoiceSpec spec )
{
    ChoiceSession *const session = g_active_choice_session;
    if( session == nullptr ) {
        return nullptr;
    }
    if( const protocol::ChoiceAnswer *const ans = session->find_answer( spec.choice_id ) ) {
        return ans;
    }
    session->request_choice( std::move( spec ) );
    return nullptr;
}

std::optional<protocol::ChoiceAnswer> ChoiceSession::consume_active( protocol::ChoiceSpec spec )
{
    ChoiceSession *const session = g_active_choice_session;
    if( session == nullptr ) {
        return std::nullopt;
    }
    if( const protocol::ChoiceAnswer *const ans = session->find_answer( spec.choice_id ) ) {
        protocol::ChoiceAnswer copy = *ans;
        session->erase_answer( spec.choice_id );
        return copy;
    }
    session->request_choice( std::move( spec ) );
    return std::nullopt;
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
