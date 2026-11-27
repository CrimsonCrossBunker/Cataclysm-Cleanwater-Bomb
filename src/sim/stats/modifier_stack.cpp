#include "sim/stats/modifier_stack.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace ccb::sim
{
namespace
{

template<typename StoredVec>
std::vector<std::size_t> collect_op_indices( const StoredVec &entries, const ModifierOp op )
{
    std::vector<std::size_t> idxs;
    for( std::size_t i = 0; i < entries.size(); ++i ) {
        if( entries[i].entry.op == op ) {
            idxs.push_back( i );
        }
    }
    std::sort( idxs.begin(), idxs.end(), [&entries]( const std::size_t a, const std::size_t b ) {
        return std::tie( entries[a].entry.priority, entries[a].insertion_order ) <
               std::tie( entries[b].entry.priority, entries[b].insertion_order );
    } );
    return idxs;
}

template<typename StoredVec>
std::vector<std::size_t> collect_scale_indices( const StoredVec &entries )
{
    std::vector<std::size_t> idxs;
    for( std::size_t i = 0; i < entries.size(); ++i ) {
        const ModifierOp op = entries[i].entry.op;
        if( op == ModifierOp::post_flat_multiply || op == ModifierOp::post_flat_divide ) {
            idxs.push_back( i );
        }
    }
    std::sort( idxs.begin(), idxs.end(), [&entries]( const std::size_t a, const std::size_t b ) {
        return std::tie( entries[a].entry.priority, entries[a].insertion_order ) <
               std::tie( entries[b].entry.priority, entries[b].insertion_order );
    } );
    return idxs;
}

} // namespace

bool ModifierEntry::operator==( const ModifierEntry &other ) const noexcept
{
    return std::tie( source_id, label, stat, op, value, priority ) ==
           std::tie( other.source_id, other.label, other.stat, other.op, other.value,
                     other.priority );
}

bool ModifierEntry::operator!=( const ModifierEntry &other ) const noexcept
{
    return !( *this == other );
}

ModifierStack::ModifierStack() = default;

std::size_t ModifierStack::index_of( const StatId stat ) noexcept
{
    const std::size_t idx = static_cast<std::size_t>( stat );
    return idx < stat_count ? idx : 0;
}

void ModifierStack::set_base( const StatId stat, const double value )
{
    StatSlot &slot = slots_[index_of( stat )];
    if( slot.base_value != value ) {
        slot.base_value = value;
        slot.dirty = true;
    }
}

double ModifierStack::base( const StatId stat ) const noexcept
{
    return slots_[index_of( stat )].base_value;
}

void ModifierStack::add_source( ModifierEntry entry )
{
    StatSlot &slot = slots_[index_of( entry.stat )];
    slot.entries.push_back( StoredEntry{ std::move( entry ), next_order_++ } );
    slot.dirty = true;
}

void ModifierStack::set_source( ModifierEntry entry )
{
    StatSlot &slot = slots_[index_of( entry.stat )];
    const auto it = std::find_if( slot.entries.begin(), slot.entries.end(),
    [&entry]( const StoredEntry & s ) {
        return s.entry.source_id == entry.source_id;
    } );
    if( it != slot.entries.end() ) {
        it->entry = std::move( entry );
    } else {
        slot.entries.push_back( StoredEntry{ std::move( entry ), next_order_++ } );
    }
    slot.dirty = true;
}

bool ModifierStack::remove_source( const StatId stat, const std::string &source_id )
{
    StatSlot &slot = slots_[index_of( stat )];
    const auto old_end = slot.entries.end();
    const auto new_end = std::remove_if( slot.entries.begin(), slot.entries.end(),
    [&source_id]( const StoredEntry & s ) {
        return s.entry.source_id == source_id;
    } );
    if( new_end == old_end ) {
        return false;
    }
    slot.entries.erase( new_end, old_end );
    slot.dirty = true;
    return true;
}

void ModifierStack::clear_stat( const StatId stat )
{
    StatSlot &slot = slots_[index_of( stat )];
    if( !slot.entries.empty() ) {
        slot.entries.clear();
        slot.dirty = true;
    }
}

void ModifierStack::clear_all()
{
    for( StatSlot &slot : slots_ ) {
        slot.base_value = 0.0;
        slot.entries.clear();
        slot.dirty = true;
        slot.cached_value = 0.0;
    }
}

bool ModifierStack::is_dirty( const StatId stat ) const noexcept
{
    return slots_[index_of( stat )].dirty;
}

double ModifierStack::evaluate( const StatId stat ) const
{
    const StatSlot &slot = slots_[index_of( stat )];
    if( !slot.dirty ) {
        return slot.cached_value;
    }
    slot.cached_value = evaluate_slot( slot, nullptr );
    slot.dirty = false;
    return slot.cached_value;
}

EvaluatedStat ModifierStack::evaluate_detailed( const StatId stat ) const
{
    const StatSlot &slot = slots_[index_of( stat )];
    EvaluatedStat res;
    res.base_value = slot.base_value;
    res.final_value = evaluate_slot( slot, &res.applied );
    slot.cached_value = res.final_value;
    slot.dirty = false;
    return res;
}

double ModifierStack::evaluate_slot( const StatSlot &slot,
                                     std::vector<ModifierEntry> *const out_applied ) const
{
    const auto zeros = collect_op_indices( slot.entries, ModifierOp::override_zero );
    if( !zeros.empty() ) {
        if( out_applied != nullptr ) {
            out_applied->push_back( slot.entries[zeros.front()].entry );
        }
        return 0.0;
    }
    double val = slot.base_value;
    for( const std::size_t i : collect_op_indices( slot.entries, ModifierOp::flat_add ) ) {
        val += slot.entries[i].entry.value;
        if( out_applied != nullptr ) {
            out_applied->push_back( slot.entries[i].entry );
        }
    }
    for( const std::size_t i : collect_scale_indices( slot.entries ) ) {
        const ModifierEntry &e = slot.entries[i].entry;
        if( e.op == ModifierOp::post_flat_multiply ) {
            val *= e.value;
        } else if( e.value != 0.0 ) {
            val /= e.value;
        }
        if( out_applied != nullptr ) {
            out_applied->push_back( e );
        }
    }
    for( const std::size_t i : collect_op_indices( slot.entries, ModifierOp::post_mult_flat_add ) ) {
        val += slot.entries[i].entry.value;
        if( out_applied != nullptr ) {
            out_applied->push_back( slot.entries[i].entry );
        }
    }
    for( const std::size_t i : collect_op_indices( slot.entries, ModifierOp::min_clamp ) ) {
        val = std::max( val, slot.entries[i].entry.value );
        if( out_applied != nullptr ) {
            out_applied->push_back( slot.entries[i].entry );
        }
    }
    for( const std::size_t i : collect_op_indices( slot.entries, ModifierOp::max_clamp ) ) {
        val = std::min( val, slot.entries[i].entry.value );
        if( out_applied != nullptr ) {
            out_applied->push_back( slot.entries[i].entry );
        }
    }
    return val;
}

} // namespace ccb::sim
