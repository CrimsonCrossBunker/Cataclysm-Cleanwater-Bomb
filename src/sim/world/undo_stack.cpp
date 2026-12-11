#include "sim/world/undo_stack.h"

#include <utility>

namespace ccb::sim
{

undo_stack::undo_stack( const std::size_t max_depth )
    : max_depth_( max_depth )
{
}

void undo_stack::push( undo_entry entry )
{
    redo_.clear();
    if( max_depth_ == 0 ) {
        return;
    }
    undo_.push_back( std::move( entry ) );
    while( undo_.size() > max_depth_ ) {
        undo_.pop_front();
    }
}

core::status undo_stack::undo()
{
    if( undo_.empty() ) {
        return core::status::failure( core::status_code::precondition_failed,
                                      "Undo stack is empty" );
    }
    undo_entry entry = std::move( undo_.back() );
    undo_.pop_back();

    if( !entry.undo ) {
        undo_.push_back( std::move( entry ) );
        return core::status::failure( core::status_code::precondition_failed,
                                      "Undo entry has no undo callback" );
    }

    const core::status st = entry.undo();
    if( !st.ok() ) {
        undo_.push_back( std::move( entry ) );
        return st;
    }

    redo_.push_back( std::move( entry ) );
    return st;
}

core::status undo_stack::redo()
{
    if( redo_.empty() ) {
        return core::status::failure( core::status_code::precondition_failed,
                                      "Redo stack is empty" );
    }
    undo_entry entry = std::move( redo_.back() );
    redo_.pop_back();

    if( !entry.redo ) {
        redo_.push_back( std::move( entry ) );
        return core::status::failure( core::status_code::precondition_failed,
                                      "Redo entry has no redo callback" );
    }

    const core::status st = entry.redo();
    if( !st.ok() ) {
        redo_.push_back( std::move( entry ) );
        return st;
    }

    if( max_depth_ > 0 ) {
        undo_.push_back( std::move( entry ) );
        while( undo_.size() > max_depth_ ) {
            undo_.pop_front();
        }
    }
    return st;
}

void undo_stack::clear()
{
    undo_.clear();
    redo_.clear();
}

} // namespace ccb::sim
