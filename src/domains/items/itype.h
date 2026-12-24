#pragma once
#ifndef CATA_SRC_ITYPE_H
#define CATA_SRC_ITYPE_H

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/color.h" // nc_color
#include "domains/systems/color_grading_mask.h"
#include "domains/map/coords_fwd.h"
#include "domains/combat/damage.h"
#include "domains/systems/enums.h" // point
#include "domains/combat/explosion.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/global_vars.h"
#include "core/item_fwd.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_transformation.h"
#include "domains/iuse/iuse.h" // use_function
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/creatures/mounted_charge.h"
#include "domains/character/proficiency.h"
#include "domains/items/relic.h"
#include "domains/character/stomach.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/systems/weighted_list.h"

// IWYU pragma: no_forward_declare std::hash
struct item_activation_choices;

class Character;
class Item_factory;
class Trait_group;
class map;
template <typename E> struct enum_traits;

namespace cata::lua_platform
{
class content_transaction;
class items_content_transaction;
} // namespace cata::lua_platform
namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

#include "domains/items/itype_slots_base.h" // IWYU pragma: export
#include "domains/items/itype_slots_armor_book.h" // IWYU pragma: export
#include "domains/items/itype_slots_ranged.h" // IWYU pragma: export
#include "domains/items/itype_slots_misc.h" // IWYU pragma: export

struct itype {
        friend class Item_factory;
        friend struct mod_tracker;
        friend class cata::lua_platform::content_transaction;
        friend class cata::lua_platform::items_content_transaction;

        using FlagsSetType = cata::flat_set<flag_id>;

        /**
         * Slots for various item type properties. Each slot may contain a valid pointer or null, check
         * this before using it.
         */
        /*@{*/
        cata::value_ptr<islot_tool> tool;
        cata::value_ptr<islot_comestible> comestible;
        cata::value_ptr<islot_brewable> brewable;
        cata::value_ptr<islot_compostable> compostable;
        cata::value_ptr<islot_armor> armor;
        cata::value_ptr<islot_pet_armor> pet_armor;
        cata::value_ptr<islot_pet_equipment> pet_equipment;
        cata::value_ptr<islot_book> book;
        cata::value_ptr<islot_mod> mod;
        cata::value_ptr<islot_engine> engine;
        cata::value_ptr<islot_wheel> wheel;
        cata::value_ptr<islot_gun> gun;
        cata::value_ptr<islot_gunmod> gunmod;
        cata::value_ptr<islot_magazine> magazine;
        cata::value_ptr<islot_battery> battery;
        cata::value_ptr<islot_bionic> bionic;
        cata::value_ptr<islot_ammo> ammo;
        cata::value_ptr<islot_seed> seed;
        cata::value_ptr<relic> relic_data;
        cata::value_ptr<islot_milling> milling_data;
        /*@}*/

        /** Action to take BEFORE the item is placed on map. If it returns non-zero, item won't be placed. */
        use_function drop_action;

        /** Action to take when countdown expires */
        use_function countdown_action;

        /** Actions to take when item is processed */
        std::map<std::string, use_function> tick_action;

        /**
        * @name Non-negative properties
        * After loading from JSON these properties guaranteed to be zero or positive
        */
        /**@{*/

        /** Weight of item ( or each stack member ) */
        units::mass weight = 0_gram;
        /** Weight difference with the part it replaces for mods (defaults to weight) */
        units::mass integral_weight = -1_gram;
        /** Electronic memory size of item */
        units::ememory ememory_size = 0_KB;

        std::vector<std::pair<itype_id, mod_id>> src;

        // Potential variant items that exist of this type (same stats, different name and desc)
        std::vector<itype_variant_data> variants;

        // A list of conditional names, in order of ascending priority.
        std::vector<conditional_name> conditional_names;

        /** Base damage output when thrown */
        damage_instance thrown_damage;
        int thrown_recovery_chance = 100;

        /** Corrections applied to compatible items while this item is wielded. */
        std::optional<throw_correction_data> throw_correction;

        /** What recipes can make this item */
        std::vector<recipe_id> recipes;

        // information related to being able to store things inside the item.
        std::vector<pocket_data> pockets;

        // Empty for legacy items. Tools use DEFAULT mode; guns use per-mode
        // entries from the JSON map.
        firing_requirement_set firing_requirements;
        // Set on multimag tools converted from legacy charges_per_use > 1
        // so existing recipes that pass raw charge counts get translated to
        // uses without re-baselining recipe data.
        int legacy_charges_per_use_factor = 1;

        // What it has to say.
        std::vector<std::string> chat_topics;

        // a hint for tilesets: if it doesn't have a tile, what does it look like?
        itype_id looks_like;

        // Rather than use its own materials to determine repair difficulty, the item uses this item's materials
        itype_id repairs_like;

        std::string snippet_category;

        ascii_art_id picture_id;

        /** If set via JSON forces item category to this (preventing automatic assignment) */
        item_category_id category_force;

        std::string sym;

        requirement_id template_requirements;

    public:
        itype_id id = itype_id::NULL_ID(); /** unique string identifier for this type */

        // The container it comes in
        std::optional<itype_id> default_container;
        std::optional<std::string> default_container_variant;

        std::set<weapon_category_id> weapon_category;

        // Per-quality data on an item type: level and optional speed modifier.
        struct item_quality {
            int level = 0;
            float speed = 1.0f; // <1.0 = faster, 1.0 = default, >1.0 = slower

            // Supports "relative" in copy-from: adds to level, leaves speed unchanged.
            item_quality &operator+=( const item_quality &rhs ) {
                level += rhs.level;
                return *this;
            }
        };

        // Tool qualities and levels for those that work even when tool is not charged
        std::map<quality_id, item_quality> qualities;
        // Tool qualities that work only when the tool has charges_to_use charges remaining
        std::map<quality_id, item_quality> charged_qualities;

        // True if this has given quality or charged_quality (regardless of current charge).
        bool has_any_quality( std::string_view quality ) const;

        // Properties are assigned to the type (belong to the item definition)
        std::map<std::string, std::string> properties;

        // Multiplier applied to the growth-time reduction when this item is used as fertilizer.
        double fertilizer_quality = 1.0;

        // Item vars are loaded from the type, but assigned and de/serialized with the item itself
        global_variables::impl_t item_variables;

        // What we're made of (material names). .size() == made of nothing.
        // First -> the material
        // Second -> the portion of item covered by the material (portion / total portions)
        // MATERIALS WORK IN PROGRESS.
        std::map<material_id, int> materials;
        std::set<material_id> repairs_with;

        // This stores the first inserted material so that it can be used if all materials
        // are equivalent in proportion as a default
        // TODO: This is really legacy behavior and should maybe be removed
        material_id default_mat;

        /** Actions an instance can perform (if any) indexed by action type */
        std::map<std::string, use_function> use_methods;

        // @return returns itype_id of first ammo_id or itype_id::NULL_ID if not tool or no ammo defined
        const itype_id &tool_slot_first_ammo() const;

        /** The factor of ammo consumption indexed by action type*/
        std::map<std::string, int> ammo_scale;

        /** Fields to emit when item is in active state */
        std::set<emit_id> emits;

        std::set<matec_id> techniques;

        // Minimum stat(s) or skill(s) to use the item
        std::map<skill_id, int> min_skills;

        /** What items can be used to repair this item? @see Item_factory::finalize */
        std::set<itype_id> repair;

        /** What faults (if any) can occur */
        weighted_int_list<fault_id> faults;

        /** used to store fault types on load, when we cannot populate `faults` just yet
        `faults` is populated with values from this in finalize_post() down the road, and then this var is never used again
        first int is weight if overriden
        second int is weight added to original weight
        third float is multiplier of original weight
        fourth string is the fault group id
        */
        std::vector<std::tuple<int, int, float, std::string>> fault_groups;

        /** Magazine types (if any) for each ammo type that can be used to reload this item */
        std::map< ammotype, std::set<itype_id> > magazines;

        /** Default magazine for each ammo type that can be used to reload this item */
        std::map< ammotype, itype_id > magazine_default;

        // itemgroup used to generate the recipes within nanofabricator templates.
        item_group_id nanofab_template_group;

        // list of traits.
        string_id<Trait_group> trait_group;

        // used for corpses placed by mapgen
        mtype_id source_monster = mtype_id::NULL_ID();
    private:
        FlagsSetType item_tags;
        uint64_t hot_flag_bits = 0;
        friend class item;

    public:
        // memory card related per-type static data
        cata::value_ptr<memory_card_info> memory_card_data;
        // How should the item explode
        explosion_data explosion;

        translation description; // Flavor text

    protected:
        // private because is should only be accessed through itype::nname!
        // nname() is used for display purposes
        translation name = no_translation( "none" );

    public:
        // Total of item's material portions (materials->second)
        int mat_portion_total = 0;

        int min_str = 0;
        int min_dex = 0;
        int min_int = 0;
        int min_per = 0;

        // Type of the variant - so people can turn off certain types of variants
        itype_variant_kind variant_kind = itype_variant_kind::last;

        // return translated names of all variants this itype can have, if it's weight is > 0
        std::set<std::string> all_variant_names() const;

        phase_id phase = phase_id::SOLID; // e.g. solid, liquid, gas

        /** If positive starts countdown to countdown_action at item creation */
        time_duration countdown_interval = 0_seconds;

        /**
        * If set the item will transform to this after countdown. If not set the item is deleted.
        * Tools revert to this when they run out of charges
        */
        std::optional<item_transformation> transform_into;

        /**
        * Space occupied by items of this type
        * CAUTION: value given is for a default-sized stack. Avoid using where @ref count_by_charges items may be encountered; see @ref item::volume instead.
        * To determine how many of an item can fit in a given space, use @ref charges_per_volume.
        */
        units::volume volume = 0_ml;

        /**
        * Space consumed when integrated as part of another item (defaults to volume)
        * CAUTION: value given is for a default-sized stack. Avoid using this. In general, see @ref item::volume instead.
        */
        units::volume integral_volume = -1_ml;

        /**
        * How long the longest side of this item is. If undefined, calculated from volume instead.
        */
        units::length longest_side = -1_mm;

        /**
        * length added when integrated as part of another item (defaults to 0)
        */
        units::length integral_longest_side = -1_mm;

        /** Number of items per above volume for @ref count_by_charges items */
        int stack_size = 0;

        /** Value before the Cataclysm. Price given is for a default-sized stack. */
        units::money price = 0_cent;

        /** Value after the Cataclysm, dependent upon practical usages. Price given is for a default-sized stack. */
        units::money price_post = -1_cent;

        /** How should this display? */
        item_display_type display_type = item_display_type::DEFAULT;

        // TODO: Add some very basic unwieldiness calc for non specified to_hit?
        int m_to_hit = -2;  // To-hit bonus for melee combat, see GAME_BALANCE.md#to-hit-value
        // itype specifies a legacy raw int to_hit, for use with for item_new_to_hit_enforcement TEST_CASE
        bool using_legacy_to_hit = false;

        unsigned light_emission = 0;   // Exactly the same as item_tags LIGHT_*, this is for lightmap.

        nc_color color = c_white; // Color on the map (color.h)
        std::optional<color_grading_mask> color_grading;

        /**
        * How much insulation this item provides, as a vehicle base part.
        * Larger means more insulation, less than 1 but greater than zero,
        * transfers faster, cannot be less than zero.
        */
        float insulation_factor = 1.0f;

        /** Flat damage reduction (increase if negative) on fall (some logic may apply). */
        int fall_damage_reduction = 0;

        /**
        * Efficiency of solar energy conversion for solarpacks.
        */
        float solar_efficiency = 0.0f;

        // Max amount of this type that can be worn.
        int max_worn = MAX_WORN_PER_TYPE;

    private:
        /** maximum amount of damage to a non- count_by_charges item */
        static constexpr int damage_max_ = 4000;
        int degrade_increments_ = 50;

    public:
        /** Damage output in melee for zero or more damage types */
        item_melee_damage melee;

        /** Optional typed profile for the mounted directional charge action. */
        std::optional<mounted_charge_profile> mounted_charge;

        bool default_container_sealed = true;

        // Should the item explode when lit on fire
        bool explode_in_fire = false;

        // Expand snippets in the description and save the description on the object
        bool expand_snippets = false;

    private:
        /** Can item be combined with other identical items? */
        bool stackable_ = false;

    public:
        static constexpr int damage_scale = 1000; /** Damage scale compared to the old float damage value */


        int damage_max() const {
            // count_by_charges items (ammo, liquid/gas comestibles) have no
            // individual damage state. Stackable resources are the exception:
            // they are count_by_charges for stacking purposes but still carry a
            // real damage range (so they work as vehicle part bases, etc.).
            return ( count_by_charges() && !stackable_ ) ? 0 : damage_max_;
        }
        /** Number of degradation increments before the item is destroyed */
        int degrade_increments() const {
            return degrade_increments_;
        }
        void set_degradation_multiplier( float multiplier );

        /**
        * Quantizes item damage numbers into levels (for example for display).
        * item damage [    0 -    0 ] returns 0
        * item damage [    1 -  999 ] returns 1
        * item damage [ 1000 - 1999 ] returns 2
        * item damage [ 2000 - 2999 ] returns 3
        * item damage [ 3000 - 3999 ] returns 4
        * item damage [ 4000 - 4000 ] returns 5
        */
        int damage_level( int damage ) const;

        /**
         * Get the basic (main) material of this item. May return the null-material.
         * This is the material with the highest "portion" value.
         */
        const material_type &get_base_material() const;

        // Ways in which this itype does or does not explode.
        fuel_explosion_data get_explosion_data() const;

        std::string get_item_type_string() const;

        std::string item_measure_prefix( unsigned int quantity ) const;

        // Returns the name of the item type in the correct language and with respect to its grammatical number,
        // based on quantity (example: item type "anvil", nname(4) would return "anvils" (as in "4 anvils").
        std::string nname( unsigned int quantity ) const;

        // Allow direct access to the type id for the few cases that need it.
        const itype_id &get_id() const {
            return id;
        }

        bool count_by_charges() const {
            return stackable_ || ammo || ( comestible && phase != phase_id::SOLID );
        }

        bool is_stackable() const {
            return stackable_;
        }

        int charges_default() const;

        int charges_to_use() const;

        // for tools that sub another tool, but use a different ratio of charges
        int charge_factor() const {
            return tool ? tool->charge_factor : 1;
        }

        int maximum_charges() const {
            if( tool ) {
                return tool->max_charges;
            }
            return 1;
        }
        bool can_have_charges() const;

        /**
         * Number of (charges of) this type of item that fit into the given volume.
         * May return 0 if not even one charge fits into the volume.
         */
        int charges_per_volume( const units::volume &vol ) const;

        bool has_use() const;

        bool has_flag( const flag_id &flag ) const;

        // returns read-only set of all item tags/flags
        const FlagsSetType &get_flags() const;

        bool can_use( const std::string &iuse_name ) const;
        const use_function *get_use( const std::string &iuse_name ) const;
        const use_function *get_default_use() const;
        // can use/get_use, but for tick actions
        bool has_tick( const std::string &iuse_name ) const;
        const use_function *get_tick( const std::string &iuse_name ) const;

        // Here "invoke" means "actively use". "Tick" means "active item working"
        // TODO: Replace usage of map less overload.
        std::optional<int> invoke( Character *p, item &it,
                                   const tripoint_bub_ms &pos ) const; // Picks first method or returns 0
        std::optional<int> invoke( Character *p, item &it,
                                   map *here, const tripoint_bub_ms &pos ) const; // Picks first method or returns 0
        // TODO: Replace usage of map less overload.
        std::optional<int> invoke( Character *p, item &it, const tripoint_bub_ms &pos,
                                   const std::string &iuse_name ) const;
        std::optional<int> invoke( Character *p, item &it, map *here, const tripoint_bub_ms &pos,
                                   const std::string &iuse_name,
                                   const item_activation_choices *choices = nullptr ) const;
        int tick( Character *p, item &it, map *here, const tripoint_bub_ms &pos ) const;

        virtual ~itype() = default;

        // returns true if it is one of the outcomes of cutting
        bool is_basic_component() const;

        // used for generic_factory for copy-from
        bool was_loaded = false;
        void load( const JsonObject &jo, std::string_view src );
        void load_slots( const JsonObject &jo, bool was_loaded, std::string_view src );
        void replace_material( const material_id &original, const material_id &replacement );
};

void load_charge_removal_blacklist( const JsonObject &jo, std::string_view src );
void load_temperature_removal_blacklist( const JsonObject &jo, std::string_view src );

#endif // CATA_SRC_ITYPE_H
