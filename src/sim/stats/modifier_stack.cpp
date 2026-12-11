#include "sim/stats/modifier_stack.h"

#include <algorithm>
#include <array>
#include <tuple>
#include <utility>

namespace ccb::sim
{
namespace
{

constexpr int op_eval_bucket( const ModifierOp op ) noexcept
{
    switch( op ) {
        case ModifierOp::override_zero:
            return 0;
        case ModifierOp::flat_add:
            return 1;
        case ModifierOp::post_flat_multiply:
        case ModifierOp::post_flat_divide:
            return 2;
        case ModifierOp::post_mult_flat_add:
            return 3;
        case ModifierOp::min_clamp:
            return 4;
        case ModifierOp::max_clamp:
            return 5;
    }
    return 6;
}

template<typename SlotT, typename StoredVec>
double apply_ordered_indices( const SlotT &slot, const StoredVec &entries,
                              const std::size_t *const idxs, const std::size_t count,
                              std::vector<ModifierEntry> *const out_applied )
{
    if( count > 0 && entries[idxs[0]].entry.op == ModifierOp::override_zero ) {
        if( out_applied != nullptr ) {
            out_applied->push_back( entries[idxs[0]].entry );
        }
        return 0.0;
    }
    double val = slot.base_value;
    for( std::size_t k = 0; k < count; ++k ) {
        const ModifierEntry &e = entries[idxs[k]].entry;
        switch( e.op ) {
            case ModifierOp::override_zero:
                break;
            case ModifierOp::flat_add:
            case ModifierOp::post_mult_flat_add:
                val += e.value;
                break;
            case ModifierOp::post_flat_multiply:
                val *= e.value;
                break;
            case ModifierOp::post_flat_divide:
                if( e.value != 0.0 ) {
                    val /= e.value;
                }
                break;
            case ModifierOp::min_clamp:
                val = std::max( val, e.value );
                break;
            case ModifierOp::max_clamp:
                val = std::min( val, e.value );
                break;
        }
        if( out_applied != nullptr ) {
            out_applied->push_back( e );
        }
    }
    return val;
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

void ModifierStack::add_or_accumulate_flat( const StatId stat, const std::string_view source_id,
        const std::string_view label, const double delta, const int priority )
{
    if( delta == 0.0 ) {
        return;
    }
    StatSlot &slot = slots_[index_of( stat )];
    const auto it = std::find_if( slot.entries.begin(), slot.entries.end(),
    [source_id, priority]( const StoredEntry & s ) {
        return s.entry.op == ModifierOp::flat_add && s.entry.priority == priority &&
               s.entry.source_id == source_id;
    } );
    if( it != slot.entries.end() ) {
        it->entry.value += delta;
        if( it->entry.value == 0.0 ) {
            slot.entries.erase( it );
        }
    } else {
        slot.entries.push_back( StoredEntry{
            ModifierEntry{
                std::string( source_id ), std::string( label ), stat,
                ModifierOp::flat_add, delta, priority
            },
            next_order_++
        } );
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

void ModifierStack::remove_sources_by_prefix( const StatId stat, const std::string_view prefix )
{
    StatSlot &slot = slots_[index_of( stat )];
    const auto old_end = slot.entries.end();
    const auto new_end = std::remove_if( slot.entries.begin(), slot.entries.end(),
    [prefix]( const StoredEntry & s ) {
        return s.entry.source_id.size() >= prefix.size() &&
               s.entry.source_id.compare( 0, prefix.size(), prefix ) == 0;
    } );
    if( new_end != old_end ) {
        slot.entries.erase( new_end, old_end );
        slot.dirty = true;
    }
}

void ModifierStack::keep_only_sources_by_prefix( const StatId stat, const std::string_view prefix )
{
    StatSlot &slot = slots_[index_of( stat )];
    const auto old_end = slot.entries.end();
    const auto new_end = std::remove_if( slot.entries.begin(), slot.entries.end(),
    [prefix]( const StoredEntry & s ) {
        return s.entry.source_id.size() < prefix.size() ||
               s.entry.source_id.compare( 0, prefix.size(), prefix ) != 0;
    } );
    if( new_end != old_end ) {
        slot.entries.erase( new_end, old_end );
        slot.dirty = true;
    }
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
    const std::size_t n = slot.entries.size();
    if( n == 0 ) {
        return slot.base_value;
    }
    if( n == 1 ) {
        const std::size_t idx0 = 0;
        return apply_ordered_indices( slot, slot.entries, &idx0, 1, out_applied );
    }

    auto cmp = [&entries = slot.entries]( const std::size_t a, const std::size_t b ) {
        return std::make_tuple( op_eval_bucket( entries[a].entry.op ), entries[a].entry.priority,
                                entries[a].insertion_order ) <
               std::make_tuple( op_eval_bucket( entries[b].entry.op ), entries[b].entry.priority,
                                entries[b].insertion_order );
    };

    constexpr std::size_t kStackCap = 64;
    if( n <= kStackCap ) {
        std::array<std::size_t, kStackCap> stack_idxs{};
        for( std::size_t i = 0; i < n; ++i ) {
            if( out_applied == nullptr && slot.entries[i].entry.op == ModifierOp::override_zero ) {
                return 0.0;
            }
            stack_idxs[i] = i;
        }
        std::sort( stack_idxs.begin(), stack_idxs.begin() + static_cast<std::ptrdiff_t>( n ), cmp );
        return apply_ordered_indices( slot, slot.entries, stack_idxs.data(), n, out_applied );
    }

    std::vector<std::size_t> heap_idxs( n );
    for( std::size_t i = 0; i < n; ++i ) {
        heap_idxs[i] = i;
    }
    std::sort( heap_idxs.begin(), heap_idxs.end(), cmp );
    return apply_ordered_indices( slot, slot.entries, heap_idxs.data(), n, out_applied );
}

} // namespace ccb::sim
