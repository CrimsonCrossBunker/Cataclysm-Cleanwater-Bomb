#pragma once
#ifndef CATA_SRC_SIM_WORLD_UNDO_STACK_H
#define CATA_SRC_SIM_WORLD_UNDO_STACK_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "core/arch_layer.h"

namespace ccb::sim
{

struct undo_entry {
    undo_entry() = default;
    undo_entry( std::string label_in,
                std::function<core::status()> undo_in,
                std::function<core::status()> redo_in,
                std::uint32_t schema_version_in = 1,
                std::vector<std::uint8_t> before_blob_in = {},
                std::vector<std::uint8_t> after_blob_in = {} )
        : label( std::move( label_in ) )
        , undo( std::move( undo_in ) )
        , redo( std::move( redo_in ) )
        , schema_version( schema_version_in )
        , before_blob( std::move( before_blob_in ) )
        , after_blob( std::move( after_blob_in ) ) {}

    std::string label;
    std::function<core::status()> undo;
    std::function<core::status()> redo;
    std::uint32_t schema_version = 1;
    std::vector<std::uint8_t> before_blob;
    std::vector<std::uint8_t> after_blob;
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
