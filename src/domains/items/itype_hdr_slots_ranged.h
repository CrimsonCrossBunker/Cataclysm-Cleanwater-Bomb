#pragma once
#ifndef CATA_SRC_ITYPE_HDR_SLOTS_RANGED_H
#define CATA_SRC_ITYPE_HDR_SLOTS_RANGED_H

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/combat/damage.h"
#include "domains/systems/flexbuffer_json.h"
#include "item.h"
#include "domains/items/itype_hdr_slots_armor_book.h" // IWYU pragma: export
#include "domains/items/itype_hdr_slots_base.h" // IWYU pragma: export
#include "domains/map/mapdata.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

// IWYU pragma: no_forward_declare std::hash
class item;
template <typename E> struct enum_traits;

// TODO: this shares a lot with the ammo item type, merge into a separate slot type?
struct islot_gun : common_ranged_data {
    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
    /**
     * What skill this gun uses.
     */
    skill_id skill_used = skill_id::NULL_ID();
    /**
     * What type of ammo this gun uses.
     */
    std::set<ammotype> ammo;
    /**
     * Gun durability, affects gun being damaged during shooting.
     */
    int durability = 0;
    /**
     * For guns with an integral magazine what is the capacity?
     */
    int clip = 0;
    /**
     * Reload time, in moves.
     */
    int reload_time = 100;
    /**
     * Noise displayed when reloading the weapon.
     */
    translation reload_noise = to_translation( "click." );
    /**
     * Volume of the noise made when reloading this weapon.
     */
    int reload_noise_volume = 0;

    /** Maximum aim achievable using base weapon sights */
    int sight_dispersion = 30;

    /** Modifies base loudness as provided by the currently loaded ammo */
    int loudness = 0;

    /**
     * If this uses electric energy, how much (per shot).
     */
    units::energy energy_drain = 0_kJ;
    /**
     * One in X chance for gun to require major cleanup after firing blackpowder shot.
     */
    int blackpowder_tolerance = 8;
    /**
     * Minimum ammo recoil for gun to be able to fire more than once per attack.
     */
    int min_cycle_recoil = 0;
    /**
     * Length of gun barrel, if positive allows sawing down of the barrel
     */
    units::volume barrel_volume = 0_ml;
    units::length barrel_length = 0_mm;
    /**
     * Effects that are applied to the ammo when fired.
     */
    std::set<ammo_effect_str_id> ammo_effects;
    /**
     * Location for gun mods.
     * Key is the location (untranslated!), value is the number of mods
     * that the location can have. The value should be > 0.
     */
    std::map<gunmod_location, int> valid_mod_locations;
    /**
    *Built in mods. string is id of mod. These mods will get the IRREMOVABLE flag set.
    */
    std::set<itype_id> built_in_mods;
    /**
    *Default mods, string is id of mod. These mods are removable but are default on the weapon.
    */
    std::set<itype_id> default_mods;

    /** Firing modes are supported by the gun. Always contains at least DEFAULT mode */
    std::map<gun_mode_id, gun_modifier_data> modes;

    /** How easy is control of recoil? If unset value automatically derived from weapon type */
    int handling = -1;

    /**
     *  Additional recoil applied per shot before effects of handling are considered
     *  @note useful for adding recoil effect to guns which otherwise consume no ammo
     */
    int recoil = 0;

    int ammo_to_fire = 1;

    /**
    * The amount by which the item's overheat value is reduced every turn. Used in
    * overheat-based guns.
    */
    double cooling_value = 100.0;

    /**
    *  Used only in overheat-based guns. No melting LMG barrels yet.
    */
    double heat_per_shot = 0.0;

    /**
    * Used in overheat-based guns.
    * Heat value at which critical overheat faults might occur.
    * A value beneath 0.0 means that the gun cannot overheat.
    */
    double overheat_threshold = -1.0;

    /**
    *  Multiplier of the chance for the gun to jam.
    */
    double gun_jam_mult = 1.0;

    std::map<ammotype, std::set<itype_id>> cached_ammos; // NOLINT(cata-serialize)

    /**
     * Used for the skullgun cbm. Hurts the bodypart by that much when fired
     */
    std::map<bodypart_str_id, int> hurt_part_when_fired;
};

/// The type of gun. The second "_type" suffix is only to distinguish it from `item::gun_type`.
class gun_type_type
{
    private:
        std::string name_;

    public:
        gun_type_type() = default;
        /// @param name The untranslated name of the gun type. Must have been extracted
        /// for translation with the context "gun_type_type".
        explicit gun_type_type( const std::string &name ) : name_( name ) {}
        /// Translated name.
        std::string name() const;

        void deserialize( const JsonValue &jo ) {
            name_ = jo.get_string();
        }

        friend bool operator==( const gun_type_type &l, const gun_type_type &r ) {
            return l.name_ == r.name_;
        }

        friend struct std::hash<gun_type_type>;
};

namespace std
{

template<>
struct hash<gun_type_type> {
    size_t operator()( const gun_type_type &t ) const noexcept {
        return hash<std::string>()( t.name_ );
    }
};

} // namespace std

struct throw_correction_data {
    bool was_loaded = false;

    /** Required item flags in disjunctive normal form (OR of AND clauses). */
    std::vector<std::vector<flag_id>> required_flags;
    std::set<ammotype> allowed_ammo;
    std::optional<units::mass> min_weight;
    std::optional<units::mass> max_weight;
    std::optional<units::volume> max_volume;
    std::optional<units::length> max_length;
    std::optional<int> full_bonus_skill;

    float damage_multiplier = 1.0f;
    float range_multiplier = 1.0f;
    float stamina_multiplier = 1.0f;
    float dispersion_multiplier = 1.0f;
    float speed_multiplier = 1.0f;
    float weight_multiplier = 1.0f;

    void deserialize( const JsonObject &jo );
    bool applies_to( const item &thrown ) const;
    float skill_adjusted_bonus( float value, float throwing_skill, bool lower_is_better,
                                float neutral = 1.0f ) const;
};

struct islot_gunmod : common_ranged_data {
    bool was_loaded = false;
    void deserialize( const JsonObject &jo );

    /** Where is this gunmod installed (e.g. "stock", "rail")? */
    gunmod_location location;

    /** What kind of weapons can this gunmod be used with (e.g. "rifle", "crossbow")? */
    std::unordered_set<gun_type_type> usable;

    /** If this value is set (non-negative), this gunmod functions as a sight. A sight is only usable to aim by a character whose current @ref Character::recoil is at or below this value. */
    int sight_dispersion = -1;

    /**
    * If the target has not appeared in the scope, the aiming speed is relatively low.
    * When the target appears in the scope, the aiming speed will be greatly accelerated.
    * FoV uses a more realistic method to reflect the aiming speed of the sight instead of the original abstract aim_speed
    */
    int field_of_view = -1;

    /**
     *  Its position has been replaced by FoV.
     *  But it is still retained due to compatibility considerations.
     */
    int aim_speed = -1;

    /**
    * This value is used to reflect other factors affecting aiming speed except Fov
    */
    double aim_speed_modifier = 0.0;

    /** Modifies base loudness as provided by the currently loaded ammo */
    int loudness = 0;

    /** Multiplies base loudness as provided by the currently loaded ammo */
    float loudness_multiplier = 1;

    /** Alters the gun to_hit */
    int to_hit_mod = 0;

    /** How much time does this gunmod take to install? */
    time_duration install_time = 0_seconds;

    /** Increases base gun energy consumption by this many times per shot */
    float energy_drain_multiplier = 1.0f;

    /** Increases base gun energy consumption by this value per shot */
    units::energy energy_drain_modifier = 0_kJ;

    /** Increases base gun ammo to fire by this many times per shot */
    float ammo_to_fire_multiplier = 1.0f;

    /** Increases base gun ammo to fire by this value per shot */
    int ammo_to_fire_modifier = 0;

    /** Increases gun weight by this many times */
    float weight_multiplier = 1.0f;

    /** Firing modes added to or replacing those of the base gun */
    std::map<gun_mode_id, gun_modifier_data> mode_modifier;

    /** Per-pocket cost a gunmod imposes on its host for the modes it adds via
     *  mode_modifier. Loaded from key "mode_firing_requirements". */
    firing_requirement_set firing_requirements;

    /** Modes removed from the final merged mode set when this mod is installed. */
    std::set<gun_mode_id> hide_modes;

    std::set<std::string> ammo_effects;

    /** Relative adjustment to base gun handling */
    int handling = 0;

    /** Percentage value change to the gun's loading time. Higher is slower */
    int reload_modifier = 0;

    /** Percentage value change to the gun's loading time. Higher is less likely */
    int consume_chance = 10000;

    /** Divsor to scale back gunmod consumption damage. lower is more damaging. Affected by ammo loudness and recoil, see ranged.cpp for how much. */
    int consume_divisor = 1;

    /** Enlarge or reduce shot spread */
    float shot_spread_multiplier_modifier = 0.0f;

    /** Modifies base strength required */
    int min_str_required_mod = 0;

    /** Modifies base strength required if user is prone */
    int min_str_required_mod_if_prone = 0;

    /** Additional gunmod slots to add to the gun */
    std::map<gunmod_location, int> add_mod;

    // whether the item is supposed to work as a bayonet when attached
    bool is_bayonet = false;

    /** if the item is visible and selectable in the inventory menu
    used by mounted flashlights and similar
    */
    bool is_visible_when_installed = false;

    /** Not compatible on weapons that have this mod slot */
    std::set<gunmod_location> blacklist_slot;

    /** Not compatible on weapons that have these mods */
    std::set<itype_id> blacklist_mod;
    // hard coded barrel length from this mod
    units::length barrel_length = 0_mm;

    // minimum recoil to cycle while this is installed
    int overwrite_min_cycle_recoil = -1;

    //Manipulate overheat thresholds with fixed values and percentages
    double overheat_threshold_modifier = 0;
    float overheat_threshold_multiplier = 1.0f;

    //Manipulate cooling capacity with fixed values and percentages
    double cooling_value_modifier = 0;
    float cooling_value_multiplier = 1.0f;

    //Manipulation of generated heat by fixed values and percentages
    double heat_per_shot_modifier = 0;
    float heat_per_shot_multiplier = 1.0f;

    /** Throw corrections applied while this mod is installed on a wielded ranged weapon. */
    std::optional<throw_correction_data> throw_correction;

    //Throw-related additive bonuses, applied after all multipliers
    float throw_damage_add = 0.0f;
    float throw_range_add = 0.0f;
    float throw_stamina_add = 0.0f;
    float throw_dispersion_add = 0.0f;
    float throw_speed_add = 0.0f;
    float throw_weight_add = 0.0f;
};

struct islot_magazine {
    bool was_loaded = false;
    void deserialize( const JsonObject &jo );

    /** What type of ammo this magazine can be loaded with */
    std::set<ammotype> type;

    /** Capacity of magazine (in equivalent units to ammo charges) */
    int capacity = 0;

    /** Default amount of ammo contained by a magazine (often set for ammo belts) */
    int count = 0;

    /** Default type of ammo contained by a magazine (often set for ammo belts) */
    itype_id default_ammo = itype_id::NULL_ID();

    /** How long it takes to load each unit of ammo into the magazine */
    int reload_time = 100;

    /** Multiplier for the gun jamming from physical damage */
    double mag_jam_mult = 1.0 ;

    /** For ammo belts one linkage (of given type) is dropped for each unit of ammo consumed */
    std::optional<itype_id> linkage;

    std::map<ammotype, std::set<itype_id>> cached_ammos; // NOLINT(cata-serialize)
    /** Map of [magazine type id] -> [set of gun itype_ids that accept the mag type ] */
    static std::map<itype_id, std::set<itype_id>> compatible_guns;
};

struct islot_battery {
    /** Maximum energy the battery can store */
    units::energy max_capacity;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

struct islot_ammo : common_ranged_data {
    /**
     * Ammo type, basically the "form" of the ammo that fits into the gun/tool.
     */
    ammotype type;
    /**
     * Type id of casings, if any.
     */
    std::optional<itype_id> casing;

    /**
     * Control chance for and state of any items dropped at ranged target
     *@{*/
    itype_id drop = itype_id::NULL_ID();

    float drop_chance = 1.0f;

    bool drop_active = true;
    /*@}*/

    /**
     * Default charges.
     */
    int def_charges = 1;

    /**
    * Number of items per above volume for @ref count_by_charges items;
    * Overwrites generic item stack_size in finalize_pre()
    */
    int stack_size = 0;

    /**
     * Number of projectiles fired per round, e.g. shotgun shot.
     */
    int count = 1;
    /**
     * Spread/dispersion between projectiles fired from the same round.
     */
    int shot_spread = 0;
    /**
     * Damage for a single shot.
     */
    damage_instance shot_damage;

    /**
     * TODO: document me.
     */
    std::set<ammo_effect_str_id> ammo_effects;
    /**
     * Base loudness of ammo (possibly modified by gun/gunmods). If unspecified an
     * appropriate value is calculated based upon the other properties of the ammo
     */
    int loudness = -1;

    /** Recoil (per shot), roughly equivalent to kinetic energy (in Joules) */
    int recoil = 0;

    /** Percentage of chance to recover the ammo after a shot*/
    int recovery_chance = 0;

    /**
     * Should this ammo explode in fire?
     * This value is cached by item_factory based on ammo_effects and item material.
     * @warning It is not read from the json directly.
     */
    bool cookoff = false; // NOLINT(cata-serialize)

    /**
     * Should this ammo apply a special explosion effect when in fire?
     * This value is cached by item_factory based on ammo_effects and item material.
     * @warning It is not read from the json directly.
     * */
    bool special_cookoff = false; // NOLINT(cata-serialize)

    /**
     * The damage multiplier to apply after a critical hit.
     */
    float critical_multiplier = 2.0f;

    /**
     * Some combat ammo might not have a damage value
     * Set this to make it show as combat ammo anyway
     */
    bool force_stat_display;

    /**
    * Bullet dispersion affected by the length of the barrel
    */
    std::vector<disp_mod_by_barrel> disp_mod_by_barrels;

    bool was_loaded = false;

    int dispersion_considering_length( units::length barrel_length ) const;
    void deserialize( const JsonObject &jo );
};

struct islot_bionic {
    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
    /**
     * Arbitrary difficulty scale, see bionics.cpp for its usage.
     */
    int difficulty = 0;
    /**
     * Id of the bionic, see bionics.cpp for its usage.
     */
    bionic_id id; // NOLINT(cata-serialize)
    /**
     * Whether this CBM is an upgrade of another.
     */
    bool is_upgrade = false;

    /**
    * Item with installation data that can be used to provide almost guaranteed successful install of corresponding bionic.
    */
    itype_id installation_data;
};

struct islot_seed {
        // Generic factory stuff
        bool was_loaded = false;
        void deserialize( const JsonObject &jo, std::string_view src );

        /**
         * Name of the plant.
         */
        translation plant_name;
        /**
         * Type id of the fruit item.
         */
        itype_id fruit_id;
        /**
         * Whether to spawn seed items additionally to the fruit items.
         */
        bool spawn_seeds = true;
        /**
         * Additionally items (a list of their item ids) that will spawn when harvesting the plant.
         */
        std::vector<itype_id> byproducts;
        /**
         * Terrain tag required to plant the seed.
         */
        ter_furn_flag required_terrain_flag = ter_furn_flag::TFLAG_PLANTABLE;
        /**
         * How much water the planted crop consumes per day.  Only used when planted in irrigable furniture.
         */
        int water_consumption = irrigation::DEFAULT_SEED_WATER_CONSUMPTION;
        std::optional<crop_climate_profile> climate;
        /**
         * EOCs triggered during the plant lifecycle.
         */
        std::vector<effect_on_condition_id> eoc_on_plant;
        std::vector<effect_on_condition_id> eoc_on_grow;
        std::vector<effect_on_condition_id> eoc_on_mature;
        std::vector<effect_on_condition_id> eoc_on_overgrow;
        std::vector<effect_on_condition_id> eoc_on_harvest;
        std::vector<effect_on_condition_id> eoc_on_fertilize;
        std::vector<effect_on_condition_id> eoc_on_water;
        islot_seed() = default;

        const std::vector<std::pair<flag_id, time_duration>> &get_growth_stages() const;
        const std::vector<time_duration> &get_cumulative_stage_thresholds() const;
        int get_mature_stage_idx() const;
        int get_harvest_stage_idx() const;
        int get_overgrown_stage_idx() const;
        units::temperature get_growth_temp() const;

        void finalize();
    private:
        /**
        * What stages of growth does this plant have? How long does each stage of growth last?
        */
        std::vector<std::pair<flag_id, time_duration>> growth_stages;
        // Cumulative thresholds computed from growth_stages for O(1) lookups.
        std::vector<time_duration> cumulative_stage_thresholds; // NOLINT(cata-serialize)
        // Cached indices of special lifecycle stages; -1 if absent.
        int mature_stage_idx = -1; // NOLINT(cata-serialize)
        int harvest_stage_idx = -1; // NOLINT(cata-serialize)
        int overgrown_stage_idx = -1; // NOLINT(cata-serialize)
        // Temperature needs to be at or above this temp for the plant to be planted/grow.
        units::temperature growth_temp;
};

enum condition_type {
    FLAG,
    VITAMIN,
    COMPONENT_ID,
    COMPONENT_ID_SUBSTRING,
    VAR,
    SNIPPET_ID,
    num_condition_types
};

template<>
struct enum_traits<condition_type> {
    static constexpr condition_type last = condition_type::num_condition_types;
};

// A name that is applied under certain conditions.
struct conditional_name {
    // Context type  (i.e. "FLAG"          or "COMPONENT_ID")
    condition_type type;
    // Context name  (i.e. "CANNIBALISM"   or "mutant")
    std::string condition;
    // Used for variables and snippets to identify the specific value
    std::string value;
    // Name to apply (i.e. "Luigi lasagne" or "smoked mutant"). Can use %s which will
    // be replaced by the item's normal name and/or preceding conditional names.
    translation name;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

class islot_milling
{
    public:
        itype_id into_;
        recipe_id recipe_;

        bool was_loaded = false;
        void deserialize( const JsonObject &jo );
};

struct memory_card_info {
    float data_chance;
    itype_id on_read_convert_to;  // NOLINT(cata-serialize)

    float photos_chance;  // NOLINT(cata-serialize)
    int photos_amount;  // NOLINT(cata-serialize)

    float songs_chance;  // NOLINT(cata-serialize)
    int songs_amount; // NOLINT(cata-serialize)

    float recipes_chance;
    int recipes_amount;
    int recipes_level_min;
    int recipes_level_max;
    std::set<crafting_category_id> recipes_categories;
    bool secret_recipes;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

struct item_melee_damage {
    std::unordered_map<damage_type_id, float> damage_map;
    float default_value = 0.0f;  // NOLINT(cata-serialize)
    bool handle_proportional( const JsonValue &jval );
    void scale( const item_melee_damage &factors );
    item_melee_damage &operator+=( const item_melee_damage &rhs );
    void finalize();
    void deserialize( const JsonObject &jo );
};

#endif // CATA_SRC_ITYPE_HDR_SLOTS_RANGED_H
