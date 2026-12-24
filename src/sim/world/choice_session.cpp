#include "sim/world/choice_session.h"

#include <utility>

#include "sim/world/world_runtime.h"

namespace ccb::sim
{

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

const protocol::ChoiceAnswer *ChoiceSession::take_next_matching_answer(
    const std::string_view choice_id ) const
{
    if( answers_ == nullptr ) {
        return nullptr;
    }
    for( size_t i = 0; i < answers_->size(); ++i ) {
        if( ( *answers_ )[i].choice_id == choice_id &&
            ( i >= used_.size() || !used_[i] ) ) {
            if( used_.size() < answers_->size() ) {
                used_.resize( answers_->size(), false );
            }
            used_[i] = true;
            return &( *answers_ )[i];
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
    for( size_t i = 0; i < mutable_answers_->size(); ++i ) {
        if( ( *mutable_answers_ )[i].choice_id == choice_id ) {
            mutable_answers_->erase( mutable_answers_->begin() + static_cast<std::ptrdiff_t>( i ) );
            used_.clear();
            return;
        }
    }
}

void ChoiceSession::clear() noexcept
{
    pending_choice_.reset();
    used_.clear();
    if( mutable_answers_ != nullptr ) {
        mutable_answers_->clear();
    }
}

void ChoiceSession::reset_pass() noexcept
{
    used_.clear();
}

std::optional<protocol::ChoiceSpec> ChoiceSession::take_pending_choice() noexcept
{
    std::optional<protocol::ChoiceSpec> out = std::move( pending_choice_ );
    pending_choice_.reset();
    return out;
}

const protocol::ChoiceAnswer *ChoiceSession::query_active( WorldRuntime *const rt,
        protocol::ChoiceSpec spec )
{
    if( rt == nullptr ) {
        return nullptr;
    }
    ChoiceSession *const session = rt->choice_session();
    if( session != nullptr ) {
        if( const protocol::ChoiceAnswer *const ans =
                session->take_next_matching_answer( spec.choice_id ) ) {
            return ans;
        }
    }
    if( rt->can_invoke_interactive_choice() ) {
        return rt->store_transient_choice_answer( rt->invoke_interactive_choice( spec ) );
    }
    if( session != nullptr ) {
        session->request_choice( std::move( spec ) );
    }
    return nullptr;
}

std::optional<protocol::ChoiceAnswer> ChoiceSession::consume_active( WorldRuntime *const rt,
        protocol::ChoiceSpec spec )
{
    if( rt == nullptr ) {
        return std::nullopt;
    }
    ChoiceSession *const session = rt->choice_session();
    if( session != nullptr ) {
        if( const protocol::ChoiceAnswer *const ans =
                session->take_next_matching_answer( spec.choice_id ) ) {
            protocol::ChoiceAnswer copy = *ans;
            session->erase_answer( spec.choice_id );
            return copy;
        }
    }
    if( rt->can_invoke_interactive_choice() ) {
        return rt->invoke_interactive_choice( spec );
    }
    if( session != nullptr ) {
        session->request_choice( std::move( spec ) );
    }
    return std::nullopt;
}

ScopedChoiceSession::ScopedChoiceSession( WorldRuntime &rt,
        ChoiceSession *const session ) noexcept :
    rt_( &rt ),
    prev_( rt.choice_session() )
{
    if( session != nullptr ) {
        session->reset_pass();
    }
    rt_->set_choice_session( session );
}

ScopedChoiceSession::~ScopedChoiceSession() noexcept
{
    if( rt_ != nullptr ) {
        rt_->set_choice_session( prev_ );
    }
}

ScopedInteractiveChoiceHandler::ScopedInteractiveChoiceHandler(
    WorldRuntime &rt, InteractiveChoiceHandler handler, const bool rich_ui ) noexcept :
    rt_( &rt ),
    prev_rich_ui_( rt.has_rich_interactive_ui() )
{
    prev_ = rt.swap_interactive_choice_handler( std::move( handler ), rich_ui );
}

ScopedInteractiveChoiceHandler::~ScopedInteractiveChoiceHandler() noexcept
{
    if( rt_ != nullptr ) {
        rt_->set_interactive_choice_handler( std::move( prev_ ), prev_rich_ui_ );
    }
}

ScopedNonBlockingChoices::ScopedNonBlockingChoices( WorldRuntime &rt ) noexcept :
    rt_( &rt )
{
    rt_->push_non_blocking_choices();
}

ScopedNonBlockingChoices::~ScopedNonBlockingChoices() noexcept
{
    if( rt_ != nullptr ) {
        rt_->pop_non_blocking_choices();
    }
}

ScopedChoiceContext::ScopedChoiceContext( WorldRuntime *const rt, void *const ctx ) noexcept :
    rt_( rt ),
    prev_( rt != nullptr ? rt->active_choice_context() : nullptr )
{
    if( rt_ != nullptr ) {
        rt_->set_active_choice_context( ctx );
    }
}

ScopedChoiceContext::~ScopedChoiceContext() noexcept
{
    if( rt_ != nullptr ) {
        rt_->set_active_choice_context( prev_ );
    }
}

ChoiceSession *active_choice_session( const WorldRuntime *const rt ) noexcept
{
    if( rt == nullptr ) {
        return nullptr;
    }
    if( ChoiceSession *const session = rt->choice_session() ) {
        return session;
    }
    return rt->can_invoke_interactive_choice() ? rt->interactive_fallback_session() : nullptr;
}

bool can_query_choices( const WorldRuntime *const rt ) noexcept
{
    return active_choice_session( rt ) != nullptr;
}

} // namespace ccb::sim
