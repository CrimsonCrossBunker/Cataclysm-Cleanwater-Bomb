#pragma once
#ifndef CATA_SRC_SIM_STATS_MODIFIER_STACK_H
#define CATA_SRC_SIM_STATS_MODIFIER_STACK_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace ccb::sim
{

enum class StatId : std::uint16_t {
    speed = 0,
    dodge,
    hit,
    str,
    dex,
    intel,
    per,
    carry_weight,
    melee_damage,
    count
};

enum class ModifierOp : std::uint8_t {
    flat_add = 0,
    post_flat_multiply,
    post_flat_divide,
    post_mult_flat_add,
    min_clamp,
    max_clamp,
    override_zero
};

struct ModifierEntry {
    std::string source_id;
    std::string label;
    StatId stat = StatId::speed;
    ModifierOp op = ModifierOp::flat_add;
    double value = 0.0;
    int priority = 0;

    bool operator==( const ModifierEntry &other ) const noexcept;
    bool operator!=( const ModifierEntry &other ) const noexcept;
};

struct EvaluatedStat {
    double base_value = 0.0;
    double final_value = 0.0;
    std::vector<ModifierEntry> applied;
};

/**
 * Deterministic ordered stat evaluation stack with per-stat dirty tracking.
 * Pipeline per StatId: override_zero -> flat_add -> sorted (multiply/divide) ->
 * post_mult_flat_add -> min_clamp -> max_clamp.
 */
class ModifierStack
{
    public:
        ModifierStack();
        ModifierStack( const ModifierStack & ) = default;
        ModifierStack( ModifierStack && ) noexcept = default;
        ModifierStack &operator=( const ModifierStack & ) = default;
        ModifierStack &operator=( ModifierStack && ) noexcept = default;

        void set_base( StatId stat, double value );
        double base( StatId stat ) const noexcept;

        void add_source( ModifierEntry entry );
        void set_source( ModifierEntry entry );
        void add_or_accumulate_flat( StatId stat, std::string_view source_id,
                                     std::string_view label, double delta, int priority = 0 );
        bool remove_source( StatId stat, const std::string &source_id );
        void remove_sources_by_prefix( StatId stat, std::string_view prefix );
        void keep_only_sources_by_prefix( StatId stat, std::string_view prefix );
        void clear_stat( StatId stat );
        void clear_all();

        bool is_dirty( StatId stat ) const noexcept;

        double evaluate( StatId stat ) const;
        EvaluatedStat evaluate_detailed( StatId stat ) const;

    private:
        struct StoredEntry {
            ModifierEntry entry;
            std::uint64_t insertion_order = 0;
        };

        static constexpr std::size_t stat_count = static_cast<std::size_t>( StatId::count );

        struct StatSlot {
            double base_value = 0.0;
            std::vector<StoredEntry> entries;
            mutable bool dirty = true;
            mutable double cached_value = 0.0;
        };

        std::array<StatSlot, stat_count> slots_{};
        std::uint64_t next_order_ = 1;

        static std::size_t index_of( StatId stat ) noexcept;
        double evaluate_slot( const StatSlot &slot, std::vector<ModifierEntry> *out_applied ) const;
};

} // namespace ccb::sim

#endif // CATA_SRC_SIM_STATS_MODIFIER_STACK_H
