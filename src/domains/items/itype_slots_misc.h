#pragma once
#ifndef CATA_SRC_ITYPE_SLOTS_MISC_H
#define CATA_SRC_ITYPE_SLOTS_MISC_H

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

template <typename E> struct enum_traits;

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

#endif // CATA_SRC_ITYPE_SLOTS_MISC_H
