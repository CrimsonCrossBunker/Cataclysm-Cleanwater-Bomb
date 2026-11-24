#include "sim/activities/activity_policy.h"

#include <string>
#include <utility>

#include "protocol/ui_model.h"

namespace ccb::sim::activities
{

namespace
{

std::string format_interrupt_message( const interrupt_reason reason )
{
    switch( reason ) {
        case interrupt_reason::hostile_spotted:
            return "Hostile spotted nearby. Continue activity?";
        case interrupt_reason::danger_tile:
            return "Dangerous tile detected. Continue activity?";
        case interrupt_reason::low_stamina:
            return "Stamina is critically low. Continue activity?";
        case interrupt_reason::pain:
            return "Pain is interfering with focus. Continue activity?";
        case interrupt_reason::none:
            return "Continue activity?";
    }
    return "Activity interrupted. Continue activity?";
}

} // namespace

activity_step_decision evaluate_activity_tick( const int moves_left,
        const interrupt_reason reason,
        const bool auto_ignore_interrupts,
        prompt_queue &prompts )
{
    if( moves_left <= 0 ) {
        return activity_step_decision{ false, true, 0 };
    }

    if( reason != interrupt_reason::none && !auto_ignore_interrupts ) {
        protocol::prompt_request req;
        req.kind = protocol::prompt_kind::confirm_yn;
        req.title = "Activity interrupted";
        req.message = format_interrupt_message( reason );
        const std::uint64_t prompt_id = prompts.enqueue( std::move( req ) );
        return activity_step_decision{ false, false, prompt_id };
    }

    return activity_step_decision{ true, false, 0 };
}

} // namespace ccb::sim::activities
