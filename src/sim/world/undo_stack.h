#pragma once
#ifndef CATA_SRC_SIM_WORLD_UNDO_STACK_H
#define CATA_SRC_SIM_WORLD_UNDO_STACK_H

#include <cstddef>
#include <deque>
#include <functional>
#include <string>

#include "core/arch_layer.h"

namespace ccb::sim
{

struct undo_entry {
    std::string label;
    std::function<core::status()> undo;
    std::function<core::status()> redo;
};

class undo_stack
{
    public:
        explicit undo_stack( std::size_t max_depth = 64 );

        void push( undo_entry entry );

        core::status undo();
        core::status redo();

        bool can_undo() const noexcept {
            return !undo_.empty();
        }
        bool can_redo() const noexcept {
            return !redo_.empty();
        }
        std::size_t undo_depth() const noexcept {
            return undo_.size();
        }
        std::size_t redo_depth() const noexcept {
            return redo_.size();
        }
        void clear();

    private:
        std::size_t max_depth_ = 64;
        std::deque<undo_entry> undo_;
        std::deque<undo_entry> redo_;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_WORLD_UNDO_STACK_H
