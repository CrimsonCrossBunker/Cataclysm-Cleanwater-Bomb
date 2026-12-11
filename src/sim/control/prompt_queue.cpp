#include "sim/control/prompt_queue.h"

#include <algorithm>
#include <utility>

namespace ccb::sim
{

std::uint64_t prompt_queue::enqueue( protocol::prompt_request req )
{
    const auto id_in_pending = [&]( const std::uint64_t id ) {
        return std::any_of( pending_.begin(), pending_.end(),
        [id]( const protocol::prompt_request & existing ) {
            return existing.prompt_id == id;
        } );
    };

    if( req.prompt_id == 0 || id_in_pending( req.prompt_id ) ) {
        while( id_in_pending( next_id_ ) ) {
            ++next_id_;
        }
        req.prompt_id = next_id_++;
    } else if( req.prompt_id >= next_id_ ) {
        next_id_ = req.prompt_id + 1;
    }

    const std::uint64_t assigned_id = req.prompt_id;
    pending_.push_back( std::move( req ) );
    return assigned_id;
}

core::status prompt_queue::resolve( const protocol::prompt_response &resp )
{
    if( resp.prompt_id == 0 ) {
        return core::status::failure( core::status_code::invalid_argument,
                                      "prompt_response requires a non-zero prompt_id" );
    }

    const auto it = std::find_if( pending_.begin(), pending_.end(),
    [&resp]( const protocol::prompt_request & req ) {
        return req.prompt_id == resp.prompt_id;
    } );
    if( it == pending_.end() ) {
        return core::status::failure( core::status_code::not_found,
                                      "Prompt id not found in pending queue" );
    }

    if( resp.accepted && it->kind == protocol::prompt_kind::choose_option &&
        !it->options.empty() ) {
        const auto opt_it = std::find_if( it->options.begin(), it->options.end(),
        [&resp]( const protocol::prompt_option & opt ) {
            return opt.id == resp.selected_id;
        } );
        if( opt_it == it->options.end() ) {
            return core::status::failure( core::status_code::invalid_argument,
                                          "Selected prompt option not found" );
        }
        if( !opt_it->enabled ) {
            return core::status::failure( core::status_code::precondition_failed,
                                          "Selected prompt option is disabled" );
        }
    }

    last_resolved_ = resp;
    pending_.erase( it );
    return core::status::success();
}

void prompt_queue::clear()
{
    pending_.clear();
    last_resolved_.reset();
}

} // namespace ccb::sim
