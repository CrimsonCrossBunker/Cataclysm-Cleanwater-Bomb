#pragma once
#ifndef CATA_SRC_ITEM_H
#define CATA_SRC_ITEM_H

#include <algorithm>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_lazy.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_result_state.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/items/item_types.h"
#include "domains/systems/enums.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/global_vars.h"
#include "domains/items/gun_mode.h"
#include "domains/systems/io_tags.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_load_context.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_uid.h"
#include "domains/items/material.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/map/point.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"

class Character;
class Creature;
class JsonObject;
class JsonOut;
class item;
bool stackable_container_contents_need_split( const item &it );
bool split_stackable_container_contents_from_stack( item &it, item &empty_stack );
class map;
class monster;
class nc_color;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim
class recipe;
class relic;
enum class pocket_type;
struct islot_comestible;
struct itype;
struct mtype;
struct use_function;
enum clothing_mod_type : int;
enum class side : int;
namespace enchant_vals
{
enum class mod : int;
} // namespace enchant_vals
using bodytype_id = std::string;
template <typename T> struct enum_traits;

class item : public visitable
{
        friend bool split_stackable_container_contents_from_stack( item &it, item &empty_stack );

    public:
        using FlagsSetType = ccb::domains::items::ItemFlagsSet;
        using reload_option = ccb::domains::items::ItemReloadOption;
        using armor_status = ccb::domains::items::ItemArmorStatus;
        using link_data = ccb::domains::items::ItemLinkData;
        using extended_photo_def = ccb::domains::items::ItemExtendedPhotoDef;
        using cover_type = ccb::domains::items::ItemCoverType;
        using encumber_flags = ccb::domains::items::ItemEncumberFlags;
        using sound_data = ccb::domains::items::ItemSoundData;
        using aggregate_t = ccb::domains::items::ItemAggregate;
        using sizing = ccb::domains::items::ItemSizing;
        using craft_data = ccb::domains::items::ItemCraftData;
        using cat_cache = ccb::domains::items::ItemCatCache;
        using archive_type_tag = io::object_archive_tag;
        struct default_charges_tag {};
        struct solitary_tag {};

        ccb::domains::items::ItemTagsState &tags_state() { return tags_state_; }
        const ccb::domains::items::ItemTagsState &tags_state() const { return tags_state_; }
        ccb::domains::items::ItemRuntimeState &runtime_state() { return runtime_state_; }
        const ccb::domains::items::ItemRuntimeState &runtime_state() const { return runtime_state_; }

        item();
        item( item && ) noexcept;
        item( const item & );
        item &operator=( item && ) noexcept;
        item &operator=( const item & );
        explicit item( const itype_id &id, time_point turn = calendar::turn_zero, int qty = -1,
                       const ccb::sim::WorldRuntime *world = nullptr );
        explicit item( const itype *type, time_point turn = calendar::turn_zero, int qty = -1,
                       const ccb::sim::WorldRuntime *world = nullptr );
        item( const itype_id &id, time_point turn, default_charges_tag,
              const ccb::sim::WorldRuntime *world = nullptr );
        item( const itype *type, time_point turn, default_charges_tag,
              const ccb::sim::WorldRuntime *world = nullptr );
        item( const itype_id &id, time_point turn, solitary_tag,
              const ccb::sim::WorldRuntime *world = nullptr );
        item( const itype *type, time_point turn, solitary_tag,
              const ccb::sim::WorldRuntime *world = nullptr );
        item( const recipe *rec, int qty, item_components items, std::vector<item_comp> selections,
              bool should_add_faults = false, time_point turn = calendar::turn_zero );
        item( const recipe *rec, int qty, item &component, time_point turn = calendar::turn_zero );
        ~item() override;
        safe_reference<item> get_safe_reference();
        const item_uid &uid() const { return runtime_state_.uid_; }
        item &convert( const itype_id &new_type, Character *carrier = nullptr );
        item &deactivate( Character *ch = nullptr, bool alert = true );
        item &activate();
        item &ammo_set( const itype_id &ammo, int qty = -1 );
        void set_damage( int qty );
        void set_degradation( int qty );
        item split( int qty );
        static item make_corpse( const mtype_id &mt = string_id<mtype>::NULL_ID(),
                                 time_point turn = calendar::turn_zero, const std::string &name = "", int upgrade_time = -1,
                                 const ccb::sim::WorldRuntime *world = nullptr );
        bool is_corpse() const;
        bool is_cash_card() const;
        nc_color color() const;
        std::optional<color_grading_mask> get_color_grading_mask() const;
        void set_color_grading_mask( const std::optional<color_grading_mask> &mask );
        std::string tname( unsigned int quantity = 1, tname::segment_bitset const &segments = tname::default_tname, bool color_faults = false ) const;
        std::string tname( unsigned int quantity, bool with_prefix, bool color_faults = false ) const;
        static std::string tname( const itype_id &id, unsigned int quantity = 1, tname::segment_bitset const &segments = tname::default_tname );
        std::string display_name( unsigned int quantity = 1, bool color_faults = false, bool show_stack_count = true ) const;
        template<typename Archive> void io( Archive &, item_load_context context = item_load_context::saved_game );
        void serialize( JsonOut &json ) const;
        void deserialize( const JsonObject &data, item_load_context context = item_load_context::saved_game );
        static item from_current_state( const JsonObject &data );
        void store_current_state( JsonOut &json ) const;
        void apply_current_state( item &&state, bool include_contents = true );
        static void reuse_current_nodes( std::list<item> &existing, std::list<item> &incoming );
        const std::string &symbol() const;
        stacking_info stacks_with( const item &rhs, bool check_components = false, bool combine_liquid = false, bool check_cat = false, int depth = 0, int maxdepth = 2, bool precise = false ) const;
        units::mass weight( bool include_contents = true, bool integral = false ) const;
        units::volume volume( bool integral = false, bool ignore_contents = false, int charges_in_vol = -1 ) const;
        units::length length() const;
        bool is_melee( const damage_type_id &dt ) const;
        bool is_melee() const;
        bool use_charges( const itype_id &what, int &qty, std::list<item> &used, const tripoint_bub_ms &pos, const std::function<bool( const item & )> &filter = return_true<item>, Character *carrier = nullptr, bool in_tools = false );
        bool use_amount( const itype_id &it, int &quantity, std::list<item> &used, const std::function<bool( const item & )> &filter = return_true<item> );
        bool is_container() const;
        ret_val<void> put_in( const item &payload, pocket_type pk_type, bool unseal_pockets = false, Character *carrier = nullptr, bool quiet = false );
        bool count_by_charges() const;
        int count() const;
        const std::map<material_id, int> &made_of() const;
        int made_of( const material_id &mat_ident ) const;
        bool made_of( phase_id phase ) const;
        bool made_of_from_type( phase_id phase ) const;
        int damage() const;
        int degradation() const;
        int damage_level( bool precise = false ) const;
        int max_damage() const;
        bool is_filthy() const;
        bool can_link_up() const;
        bool is_null() const;
        bool is_comestible() const;
        bool is_food() const;
        bool is_medication() const;
        bool is_magazine() const;
        bool is_ammo() const;
        bool is_armor() const;
        bool is_book() const;
        bool is_craft() const;
        bool is_tool() const;
        bool is_relic() const;
        bool is_brewable() const;
        bool is_compostable() const;
        bool is_broken() const;
        itype_id typeId() const;
        void on_contents_changed();
        std::string type_name( unsigned int quantity = 1, bool use_variant = true, bool use_cond_name = true, bool use_corpse = true ) const;
        double get_var( std::string_view key, double default_value ) const;
        std::string get_var( std::string_view key, std::string default_value = {} ) const;
        tripoint_abs_ms get_var( std::string_view key, tripoint_abs_ms default_value ) const;
        void set_var( const std::string &key, diag_value value );
        template <typename... Args> void set_var( const std::string &key, Args... args ) { set_var( key, diag_value{ std::forward<Args>( args )... } ); }
        diag_value const &get_value( std::string_view name ) const;
        diag_value const *maybe_get_value( std::string_view name ) const;
        bool has_var( std::string_view name ) const;
        void erase_var( const std::string &name );
        bool has_flag( const flag_id &flag ) const;
        template<typename Container, typename T = std::decay_t<decltype( *std::declval<const Container &>().begin() ) >> bool has_any_flag( const Container &flags ) const { return std::any_of( flags.begin(), flags.end(), [&]( const T & flag ) { return has_flag( flag ); } ); }
        bool has_own_flag( const flag_id &f ) const;
        const FlagsSetType &get_flags() const;
        item &set_flag( const flag_id &flag );
        item &unset_flag( const flag_id &flag );
        bool is_emissive() const;
        bool is_seed() const;
        bool is_gunmod() const;
        bool is_gun() const;
        int ammo_remaining( const Character *carrier ) const;
        int ammo_remaining() const;
        int ammo_remaining( const map &here, const std::set<ammotype> &ammo, const Character *carrier, bool include_linked ) const;
        int ammo_remaining( int well_idx ) const;
        itype_id ammo_current() const;
        ammotype ammo_type() const;
        std::set<ammotype> ammo_types( bool conversion = true ) const;
        itype_id ammo_default( bool conversion = true ) const;
        const use_function *get_use( const std::string &use_name ) const;
        static std::string nname( const itype_id &id, unsigned int quantity = 1 );
        static const itype *find_type( const itype_id &type );
        static bool count_by_charges( const itype_id &id );
        static bool type_is_defined( const itype_id &id );
        void set_owner( const faction_id &new_owner );
        void set_owner( const Character &c );
        faction_id get_owner() const;
        faction_id get_old_owner() const;
        bool is_owned_by( const Character &c, bool available_to_take = false ) const;
        bool is_owned_by( const monster &m, bool available_to_take = false ) const;
        const cata::value_ptr < islot_comestible > &get_comestible() const;
        VisitResponse visit_items( const std::function < VisitResponse( item *, item * ) > &func ) const override;
        std::list < item > remove_items_with( const std::function < bool( const item & ) > &filter, int count = INT_MAX ) override;
        std::list < const item * > all_items_top() const;
        std::list < item * > all_items_top();
        std::list < const item * > all_items_top( pocket_type pk_type ) const;
        std::list < item * > all_items_top( pocket_type pk_type, bool unloading = false );
        bool empty() const;
        item &only_item();
        const item &only_item() const;
        uint64_t combined_hot_flags() const;
        uint64_t own_hot_flags() const { return tags_state_.hot_flags_own; }
        item_contents &get_contents() { return contents; }
        const item_contents &get_contents() const { return contents; }
        bool is_active() const { return active; }

        static const int INFINITE_CHARGES;
        static const int LINK_RESPOOL_THRESHOLD = 6;
        static constexpr int NO_PROCESSING = 10000;
        std::vector<trait_id> template_traits;
        const itype *type;
        item_components components;
        cata::heap<std::set<fault_id>> faults;
        cata::value_ptr<relic> relic_data;
        int charges = 0;
        units::energy energy = 0_mJ;
        int recipe_charges = 1;
        int burnt = 0;
        int poison = 0;
        int frequency = 0;
        snippet_id snip_id = snippet_id::NULL_ID();
        int irradiation = 0;
        int item_counter = 0;
        time_point countdown_point = calendar::turn_max;
        units::specific_energy specific_energy = units::from_joule_per_gram( -10 );
        units::temperature temperature = units::from_kelvin( 0 );
        int mission_id = -1;
        int player_id = -1;
        bool ethereal = false;
        int wetness = 0;
        int seed = rng_visual( 0, INT_MAX );
        bool encumbrance_update_ = false;
        char invlet = 0;
        bool active = false;
        bool is_favorite = false;

    private:
        item_contents contents;
        lazy<safe_reference_anchor> anchor;
        ccb::domains::items::ItemTagsState tags_state_;
        ccb::domains::items::ItemRuntimeState runtime_state_;
};

bool operator<( const item &lhs, const item &rhs );
bool item_compare_by_charges( const item &left, const item &right );
bool item_ptr_compare_by_charges( const item *left, const item *right );
constexpr units::mass TOOL_LIFT_FACTOR = 500_kilogram;
inline units::mass lifting_quality_to_mass( int quality_level )
{
    return TOOL_LIFT_FACTOR * quality_level;
}
item &null_item_reference();
bool is_crafting_component( const item &component );
bool is_preferred_component( const item &component, const Character &crafter );
std::vector<std::pair<const item *, int>> get_item_duplicate_counts( const std::list<const item *> &items );

#endif // CATA_SRC_ITEM_H
