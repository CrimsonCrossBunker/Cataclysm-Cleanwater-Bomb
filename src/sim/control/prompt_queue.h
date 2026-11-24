#pragma once
#ifndef CATA_SRC_SIM_CONTROL_PROMPT_QUEUE_H
#define CATA_SRC_SIM_CONTROL_PROMPT_QUEUE_H

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/arch_layer.h"
#include "protocol/ui_model.h"

namespace ccb::sim
{

class prompt_queue
{
    public:
        std::uint64_t enqueue( protocol::prompt_request req );
        core::status resolve( const protocol::prompt_response &resp );

        const std::vector<protocol::prompt_request> &pending() const noexcept {
            return pending_;
        }

        const std::optional<protocol::prompt_response> &last_resolved() const noexcept {
            return last_resolved_;
        }

        std::size_t size() const noexcept {
            return pending_.size();
        }

        bool empty() const noexcept {
            return pending_.empty();
        }

        void clear();

    private:
        std::uint64_t next_id_ = 1;
        std::vector<protocol::prompt_request> pending_;
        std::optional<protocol::prompt_response> last_resolved_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_CONTROL_PROMPT_QUEUE_H
