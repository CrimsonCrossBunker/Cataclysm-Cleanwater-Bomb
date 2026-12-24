#pragma once
#ifndef CATA_SRC_SIM_WORLD_CHOICE_SESSION_H
#define CATA_SRC_SIM_WORLD_CHOICE_SESSION_H

#include <functional>
#include <optional>
#include <string_view>
#include <vector>

#include "protocol/command.h"

namespace ccb::sim
{

class WorldRuntime;

using InteractiveChoiceHandler =
    std::function<protocol::ChoiceAnswer( const protocol::ChoiceSpec & )>;

/**
 * Pure L1 non-blocking choice exchange used during CommandDispatcher::dispatch.
 *
 * Simulation rules never block or call into any frontend UI. Instead, a rule
 * looks up a pre-supplied ChoiceAnswer in the active ChoiceSession; if missing,
 * it records a ChoiceSpec as pending and returns early without mutating state.
 * CommandDispatcher converts a pending ChoiceSpec into CommandResult::need_choice.
 */
class ChoiceSession
{
    public:
        ChoiceSession() noexcept = default;
        explicit ChoiceSession( const std::vector<protocol::ChoiceAnswer> &answers ) noexcept;
        explicit ChoiceSession( std::vector<protocol::ChoiceAnswer> &mutable_answers ) noexcept;

        const protocol::ChoiceAnswer *find_answer( std::string_view choice_id ) const noexcept;

        void request_choice( protocol::ChoiceSpec spec );
        void push_answer( protocol::ChoiceAnswer answer );
        void erase_answer( std::string_view choice_id );
        void clear() noexcept;
        void reset_pass() noexcept;

        bool has_pending_choice() const noexcept {
            return pending_choice_.has_value();
        }
        bool empty() const noexcept {
            return answers_ == nullptr || answers_->empty();
        }
        const std::optional<protocol::ChoiceSpec> &pending_choice() const noexcept {
            return pending_choice_;
        }
        std::optional<protocol::ChoiceSpec> take_pending_choice() noexcept;

        /**
         * Pure non-blocking query against the active ChoiceSession.
         * If an answer for `spec.choice_id` is already supplied, returns it.
         * Otherwise records `spec` as pending (when a session is active) and returns nullptr.
         * Never blocks and never calls into any frontend.
         */
        static const protocol::ChoiceAnswer *query_active( WorldRuntime *rt, protocol::ChoiceSpec spec );

        /**
         * Same as query_active, but returns a copy and removes the answer from a
         * mutable persistent session (such as multi-turn activity choices) so later
         * turns can request fresh decisions.
         */
        static std::optional<protocol::ChoiceAnswer> consume_active( WorldRuntime *rt,
                protocol::ChoiceSpec spec );

    private:
        const protocol::ChoiceAnswer *take_next_matching_answer( std::string_view choice_id ) const;

        const std::vector<protocol::ChoiceAnswer> *answers_ = nullptr;
        std::vector<protocol::ChoiceAnswer> *mutable_answers_ = nullptr;
        mutable std::vector<bool> used_;
        std::optional<protocol::ChoiceSpec> pending_choice_;
};

class ScopedChoiceSession
{
    public:
        explicit ScopedChoiceSession( WorldRuntime &rt, ChoiceSession *session ) noexcept;
        ~ScopedChoiceSession() noexcept;

        ScopedChoiceSession( const ScopedChoiceSession & ) = delete;
        ScopedChoiceSession &operator=( const ScopedChoiceSession & ) = delete;

    private:
        WorldRuntime *rt_ = nullptr;
        ChoiceSession *prev_ = nullptr;
};

class ScopedInteractiveChoiceHandler
{
    public:
        ScopedInteractiveChoiceHandler( WorldRuntime &rt,
                                        InteractiveChoiceHandler handler,
                                        bool rich_ui = false ) noexcept;
        ~ScopedInteractiveChoiceHandler() noexcept;

        ScopedInteractiveChoiceHandler( const ScopedInteractiveChoiceHandler & ) = delete;
        ScopedInteractiveChoiceHandler &operator=( const ScopedInteractiveChoiceHandler & ) = delete;

    private:
        WorldRuntime *rt_ = nullptr;
        InteractiveChoiceHandler prev_;
        bool prev_rich_ui_ = false;
};

class ScopedNonBlockingChoices
{
    public:
        explicit ScopedNonBlockingChoices( WorldRuntime &rt ) noexcept;
        ~ScopedNonBlockingChoices() noexcept;

        ScopedNonBlockingChoices( const ScopedNonBlockingChoices & ) = delete;
        ScopedNonBlockingChoices &operator=( const ScopedNonBlockingChoices & ) = delete;

    private:
        WorldRuntime *rt_ = nullptr;
};

class ScopedChoiceContext
{
    public:
        ScopedChoiceContext( WorldRuntime *rt, void *ctx ) noexcept;
        ~ScopedChoiceContext() noexcept;

        ScopedChoiceContext( const ScopedChoiceContext & ) = delete;
        ScopedChoiceContext &operator=( const ScopedChoiceContext & ) = delete;

    private:
        WorldRuntime *rt_ = nullptr;
        void *prev_ = nullptr;
};

ChoiceSession *active_choice_session( const WorldRuntime *rt ) noexcept;
bool can_query_choices( const WorldRuntime *rt ) noexcept;

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_CHOICE_SESSION_H
