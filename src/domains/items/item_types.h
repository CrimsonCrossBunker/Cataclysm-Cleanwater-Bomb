#pragma once
#ifndef CATA_SRC_DOMAINS_ITEMS_ITEM_TYPES_H
#define CATA_SRC_DOMAINS_ITEMS_ITEM_TYPES_H

// Domain value types, lightweight extension records, and internal state containers for items.

#include <climits>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_result_state.h"
#include "domains/systems/enums.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_uid.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"

class Character;
class JsonObject;
class JsonOut;
class item;
class recipe;
class vehicle;
struct itype_variant_data;
struct mtype;
template <typename T> struct enum_traits;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

struct light_emission {
    unsigned short luminance;
    short width;
    short direction;
};
extern light_emission nolight;

/**
 *  Value and metadata for one property of an item
 */
struct iteminfo {
    public:
        /** Category of item that owns this iteminfo.  See @ref item_category. */
        std::string sType;
        std::string sName;
        std::string sFmt;
        std::string sValue;
        double dValue;
        double dUnitAdjustedVal;
        bool is_int;
        bool bNewLine;
        bool bLowerIsBetter;
        bool bDrawName;
        bool bShowPlus;
        bool three_decimal;
        bool bIsArt;
        bool isTable;

        enum flags {
            no_flags = 0,
            is_decimal = 1 << 0,
            is_three_decimal = 1 << 1,
            no_newline = 1 << 2,
            lower_is_better = 1 << 3,
            no_name = 1 << 4,
            show_plus = 1 << 5,
            is_art = 1 << 6,
            is_table = 1 << 7,
        };

        iteminfo( const std::string &Type, const std::string &Name, const std::string &Fmt = "",
                  flags Flags = no_flags, double Value = -999, double UnitVal = 0 );
        iteminfo( const std::string &Type, const std::string &Name, flags Flags );
        iteminfo( const std::string &Type, const std::string &Name, double Value, double UnitVal = 0 );
};

template<>
struct enum_traits<iteminfo::flags> {
    static constexpr bool is_flag_enum = true;
};

iteminfo vol_to_info( const std::string &type, const std::string &left,
                      const units::volume &vol, int decimal_places = 2, bool lower_is_better = true );
iteminfo weight_to_info( const std::string &type, const std::string &left,
                         const units::mass &weight, int decimal_places = 2, bool lower_is_better = true );

struct stacking_info {
    tname::segment_bitset bits;
    // NOLINTNEXTLINE(google-explicit-constructor)
    operator bool() const {
        return bits.all();
    }
};

enum class hint_rating {
    good,
    iffy,
    cant
};

struct disp_mod_by_barrel {
    units::length barrel_length;
    int dispersion_modifier;

    disp_mod_by_barrel();
    disp_mod_by_barrel( units::length bl, int disp ) : barrel_length( bl ),
        dispersion_modifier( disp ) {}
    void deserialize( const JsonObject &jo );
};

namespace ccb::domains::items
{

using ItemFlagsSet = cata::flat_set<flag_id>;

class ItemReloadOption
{
    public:
        ItemReloadOption() = default;

        ItemReloadOption( const ItemReloadOption & );
        ItemReloadOption &operator=( const ItemReloadOption & );

        ItemReloadOption( const Character *who, const item_location &target,
                          const item_location &ammo, int pocket_index );

        // pocket_index sentinel: defer well choice to reload runtime.
        static constexpr int POCKET_FALLBACK = -1;

        const Character *who = nullptr;
        item_location target;
        item_location ammo;
        bool is_reload_one = false;
        // MAGAZINE_WELL index in target->contents, or POCKET_FALLBACK.
        int pocket_index = POCKET_FALLBACK;

        int qty() const {
            return qty_;
        }
        void qty( int val );

        int moves() const;

        explicit operator bool() const {
            return who && target && ammo && qty_ > 0;
        }
    private:
        int qty_ = 0;
        int max_qty = INT_MAX;
};

enum class ItemArmorStatus {
    UNDAMAGED,
    DAMAGED,
    DESTROYED,
    TRANSFORMED
};

struct ItemLinkData {
    link_state source = link_state::no_link;
    link_state target = link_state::no_link;
    safe_reference<vehicle> t_veh; // NOLINT(cata-serialize)
    tripoint_abs_ms t_abs_pos = tripoint_abs_ms::invalid;
    tripoint_rel_ms t_mount = tripoint_rel_ms::zero;
    int64_t t_part_uid = 0;
    int64_t s_item_uid = 0;
    tripoint_bub_ms s_bub_pos = tripoint_bub_ms::invalid; // NOLINT(cata-serialize)
    time_point last_processed = calendar::turn_zero;
    int length = 0;
    int max_length = 2;
    int charge_rate = 0;
    float efficiency = 0.0f;
    int charge_interval = 0;

    void serialize( JsonOut &jsout ) const;
    void deserialize( const JsonObject &data );
};

struct ItemExtendedPhotoDef {
    int quality = 0;
    std::string name;
    std::string description;

    void deserialize( const JsonObject &obj );
    void serialize( JsonOut &jsout ) const;
};

enum class ItemCoverType {
    COVER_DEFAULT,
    COVER_MELEE,
    COVER_RANGED,
    COVER_VITALS
};

enum class ItemEncumberFlags : int {
    none = 0,
    assume_full = 1,
    assume_empty = 2
};

struct ItemSoundData {
    int volume;
    std::string sound;
};

struct ItemAggregate {
    stacking_info info;
    item const *header{};
    unsigned int count{};

    ItemAggregate() = default;
    explicit ItemAggregate( item const *i )
        : header( i ), count( 1 ) {
        info.bits.set();
    }

    explicit operator bool() const noexcept {
        return header != nullptr;
    }
};

enum class ItemSizing : int {
    human_sized_human_char = 0,
    big_sized_human_char,
    small_sized_human_char,
    big_sized_big_char,
    human_sized_big_char,
    small_sized_big_char,
    small_sized_small_char,
    human_sized_small_char,
    big_sized_small_char,
    ignore
};

class ItemCraftData
{
    public:
        const recipe *making = nullptr;
        int next_failure_point = -1;
        std::vector<item_comp> comps_used;
        bool tools_to_continue = false;
        int batch_size = -1;
        std::vector<std::vector<step_tool_alloc>> step_tool_allocs;
        craft_result_state completion;
        std::optional<units::mass> cached_weight; // NOLINT(cata-serialize)
        std::optional<units::volume> cached_volume; // NOLINT(cata-serialize)

        int current_step = 0;
        double step_progress = 0.0;

        std::vector<attention_plan> step_plans;

        time_point passive_started_at = calendar::before_time_starts;
        time_point ready_at  = calendar::before_time_starts;
        time_point alarm_at  = calendar::before_time_starts;
        time_point fail_at   = calendar::before_time_starts;
        time_point pause_started_at = calendar::before_time_starts;
        time_point saved_ready_at = calendar::before_time_starts;
        time_point saved_alarm_at = calendar::before_time_starts;
        time_point saved_fail_at  = calendar::before_time_starts;
        time_point env_check_at = calendar::before_time_starts;

        int passive_start_counter = 0;
        int passive_end_counter = 0;

        bool awaiting_collection = false;

        std::vector<craft_reservation::binding> reservations;
        std::optional<tripoint_abs_ms> reserved_tile;
        int64_t reservation_owner = 0;
        time_point reservation_expires_at = calendar::before_time_starts;
        uint8_t reservation_search_attempts = 0;
        uint64_t reservation_pool_fingerprint = 0;
        uint8_t reservation_pause_reason = 0;

        character_id crafter_id;

        bool disassembly = false;
        void serialize( JsonOut &jsout ) const;
        void deserialize( const JsonObject &obj );
};

struct ItemCatCache {
    item_category_id id;
    time_point timestamp = calendar::turn_max;
};

struct ItemCorpseData {
    const mtype *corpse = nullptr;
    std::string corpse_name;
    harvest_drop_type_id dropped_from = harvest_drop_type_id::NULL_ID();
};

struct ItemTagsState {
    bool requires_tags_processing = true;
    uint64_t hot_flags_own = 0;
    uint64_t hot_flags_inherited = 0;
    cata::heap<ItemFlagsSet> item_tags;
    cata::heap<ItemFlagsSet> inherited_tags_cache;
    cata::heap<ItemFlagsSet> prefix_tags_cache;
    cata::heap<ItemFlagsSet> suffix_tags_cache;
    cata::heap<global_variables::impl_t> item_vars;
    bool has_item_vars_ = false;
    cata::heap<std::set<matec_id>> techniques;
};

struct ItemRuntimeState {
    const itype_variant_data *_itype_variant = nullptr;
    std::optional<color_grading_mask> color_grading_override;
    cata::value_ptr<ItemCraftData> craft_data_;
    cata::value_ptr<ItemCorpseData> corpse_data_;
    mutable cata::value_ptr<ItemLinkData> link_;
    time_duration rot = 0_turns;
    time_point last_temp_check = calendar::turn_zero;
    time_point bday = calendar::turn_zero;
    phase_id current_phase = static_cast<phase_id>( 0 );
    mutable faction_id owner = faction_id::NULL_ID();
    mutable faction_id old_owner = faction_id::NULL_ID();
    int damage_ = 0;
    int degradation_ = 0;
    light_emission light = nolight;
    mutable std::optional<float> cached_relative_encumbrance;
    mutable ItemCatCache cached_category;
    bool browsed = false;
    units::volume additional_encumbrance = 0_ml;
    item_uid uid_;
    const ccb::sim::WorldRuntime *world = nullptr;

    ItemRuntimeState() = default;
    ItemRuntimeState( const ItemRuntimeState &other )
        : _itype_variant( other._itype_variant ),
          color_grading_override( other.color_grading_override ),
          craft_data_( other.craft_data_ ),
          corpse_data_( other.corpse_data_ ),
          link_( other.link_ ),
          rot( other.rot ),
          last_temp_check( other.last_temp_check ),
          bday( other.bday ),
          current_phase( other.current_phase ),
          owner( other.owner ),
          old_owner( other.old_owner ),
          damage_( other.damage_ ),
          degradation_( other.degradation_ ),
          light( other.light ),
          cached_relative_encumbrance( other.cached_relative_encumbrance ),
          cached_category( other.cached_category ),
          browsed( other.browsed ),
          additional_encumbrance( other.additional_encumbrance ),
          uid_( generate_next_item_uid( other.world ) ),
          world( other.world ) {}

    ItemRuntimeState &operator=( const ItemRuntimeState &other ) {
        if( this == &other ) {
            return *this;
        }
        _itype_variant = other._itype_variant;
        color_grading_override = other.color_grading_override;
        craft_data_ = other.craft_data_;
        corpse_data_ = other.corpse_data_;
        link_ = other.link_;
        rot = other.rot;
        last_temp_check = other.last_temp_check;
        bday = other.bday;
        current_phase = other.current_phase;
        owner = other.owner;
        old_owner = other.old_owner;
        damage_ = other.damage_;
        degradation_ = other.degradation_;
        light = other.light;
        cached_relative_encumbrance = other.cached_relative_encumbrance;
        cached_category = other.cached_category;
        browsed = other.browsed;
        additional_encumbrance = other.additional_encumbrance;
        if( other.world != nullptr ) {
            world = other.world;
        }
        uid_.deserialize( generate_next_item_uid( world ) );
        return *this;
    }

    ItemRuntimeState( ItemRuntimeState &&other ) noexcept = default;
    ItemRuntimeState &operator=( ItemRuntimeState &&other ) noexcept {
        if( this == &other ) {
            return *this;
        }
        _itype_variant = other._itype_variant;
        color_grading_override = std::move( other.color_grading_override );
        craft_data_ = std::move( other.craft_data_ );
        corpse_data_ = std::move( other.corpse_data_ );
        link_ = std::move( other.link_ );
        rot = other.rot;
        last_temp_check = other.last_temp_check;
        bday = other.bday;
        current_phase = other.current_phase;
        owner = other.owner;
        old_owner = other.old_owner;
        damage_ = other.damage_;
        degradation_ = other.degradation_;
        light = other.light;
        cached_relative_encumbrance = std::move( other.cached_relative_encumbrance );
        cached_category = std::move( other.cached_category );
        browsed = other.browsed;
        additional_encumbrance = other.additional_encumbrance;
        uid_ = std::move( other.uid_ );
        if( other.world != nullptr ) {
            world = other.world;
        }
        return *this;
    }

    const mtype *corpse_ptr() const noexcept {
        return corpse_data_ ? corpse_data_->corpse : nullptr;
    }

    const std::string &corpse_name_ref() const {
        static const std::string empty;
        return corpse_data_ ? corpse_data_->corpse_name : empty;
    }

    harvest_drop_type_id dropped_from_id() const {
        return corpse_data_ ? corpse_data_->dropped_from : harvest_drop_type_id::NULL_ID();
    }

    ItemCorpseData &ensure_corpse_data() {
        if( !corpse_data_ ) {
            corpse_data_ = cata::make_value<ItemCorpseData>();
        }
        return *corpse_data_;
    }
};

} // namespace ccb::domains::items

template<>
struct enum_traits<ccb::domains::items::ItemEncumberFlags> {
    static constexpr bool is_flag_enum = true;
};

#endif // CATA_SRC_DOMAINS_ITEMS_ITEM_TYPES_H
