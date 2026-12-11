#pragma once
#ifndef CATA_SRC_MAPDATA_HDR_INFO_H
#define CATA_SRC_MAPDATA_HDR_INFO_H

struct map_common_bash_info { //TODO: Half of this shouldn't be common
        // min str(*) required to bash
        int str_min = -1;
        // max str required: bash succeeds if str >= random # between str_min & str_max
        int str_max = -1;
        // same as above; alternate values for has_adjacent_furniture(...) == true
        int str_min_blocked = -1;
        int str_max_blocked = -1;
        // Alternative values for floor supported by something from below
        int str_min_supported = -1;
        int str_max_supported = -1;
        int explosive = -1;          // Explosion on destruction
        int sound_vol = -1;          // sound volume of breaking terrain/furniture
        int sound_fail_vol = -1;     // sound volume on fail
        int collapse_radius = 1;     // Radius of the tent supported by this tile
        bool destroy_only = false;   // Only used for destroying, not normally bashable
        // This terrain is the roof of the tile below it, try to destroy that too
        bool bash_below = false;
        bash_damage_profile_id damage_profile;
        item_group_id drop_group; // item group of items that are dropped when the object is bashed
        translation sound;      // sound made on success ('You hear a "smash!"')
        translation sound_fail; // sound made on fail
        std::vector<furn_str_id> tent_centers;
        std::pair<field_type_str_id, int> hit_field; // field spawned on any hit
        std::pair<field_type_str_id, int> destroyed_field; // field spawned on successful bash

        void load( const JsonObject &jo, bool was_loaded, const std::string &context );
        void check( const std::string &id ) const;
        // todo: move it to map_data_common_t
        std::string potential_bash_items( const map_data_common_t &ter_furn ) const;

        int damage_to( const std::map<damage_type_id, int> &str,
                       bool supported = false, bool blocked = false ) const;
        int hp( bool supported = false, bool blocked = false ) const;
    public:
        virtual ~map_common_bash_info() = default;
};
struct map_ter_bash_info : map_common_bash_info {
    ter_str_id ter_set = ter_str_id::NULL_ID();    // terrain to set
    // terrain to set if bashed from above (defaults to ter_set)
    ter_str_id ter_set_bashed_from_above = ter_str_id::NULL_ID();
    map_ter_bash_info() = default;
    void load( const JsonObject &jo, bool was_loaded, const std::string &context );
    void check( const std::string &id ) const;
};
struct map_furn_bash_info : map_common_bash_info {
    // furniture to set (only used by furniture, not terrain)
    furn_str_id furn_set = furn_str_id::NULL_ID();
    map_furn_bash_info() = default;
    void load( const JsonObject &jo, bool was_loaded, const std::string &context );
    void check( const std::string &id ) const;
};
struct map_fd_bash_info : map_common_bash_info {
    int fd_bash_move_cost = 100; // cost to bash a field
    translation field_bash_msg_success; // message upon successfully bashing a field
    map_fd_bash_info() = default;
    void load( const JsonObject &jo, bool was_loaded, const std::string &context );
    void check( const std::string &id ) const;
};
struct map_deconstruct_skill {
    skill_id id; // Id of skill to increase on successful deconstruction
    int min; // Minimum level to receive xp
    int max; // Level cap after which no xp is received but practise still occurs delaying rust
    double multiplier; // Multiplier of the base xp given that's calced using the mean of the min and max
};
struct map_common_deconstruct_info {
        // This terrain provided a roof, we need to tear it down now
        bool deconstruct_above = false;
        // items you get when deconstructing.
        item_group_id drop_group;
        std::optional<map_deconstruct_skill> skill;
        virtual void load( const JsonObject &jo, bool was_loaded, const std::string &context );
        virtual void check( const std::string &id ) const;
    public:
        virtual ~map_common_deconstruct_info() = default;
        // todo: move it to map_data_common_t
        std::string potential_deconstruct_items( const map_data_common_t &ter_furn,
                const Character *who ) const;
};
struct map_ter_deconstruct_info : map_common_deconstruct_info {
    ter_str_id ter_set = ter_str_id::NULL_ID();
    void load( const JsonObject &jo, bool was_loaded, const std::string &context ) override;
    void check( const std::string &id ) const override;
    map_ter_deconstruct_info() = default;
};
struct map_furn_deconstruct_info : map_common_deconstruct_info {
    furn_str_id furn_set = furn_str_id::NULL_ID();
    void load( const JsonObject &jo, bool was_loaded, const std::string &context ) override;
    void check( const std::string &id ) const override;
    map_furn_deconstruct_info() = default;
};
struct map_shoot_info {
    // Base chance to hit the object at all (defaults to 100%)
    int chance_to_hit = 100;
    // Minimum damage reduction to apply to shot when hit
    int reduce_dmg_min = 0;
    // Maximum damage reduction to apply to shot when hit
    int reduce_dmg_max = 0;
    // Minimum damage reduction to apply to laser shots when hit
    int reduce_dmg_min_laser = 0;
    // Maximum damage reduction to apply to laser shots when hit
    int reduce_dmg_max_laser = 0;
    // Damage required to have a chance to destroy
    int destroy_dmg_min = 0;
    // Damage required to guarantee destruction
    int destroy_dmg_max = 0;
    // Are lasers incapable of destroying the object (defaults to false)
    bool no_laser_destroy = false;
    bool load( const JsonObject &jsobj, std::string_view member, bool was_loaded );
};
struct furn_workbench_info {
    // Base multiplier applied for crafting here
    float multiplier;
    // Mass/volume allowed before a crafting speed penalty is applied
    units::mass allowed_mass;
    units::volume allowed_volume;
    furn_workbench_info();
    bool load( const JsonObject &jsobj, std::string_view member );
};
struct plant_data {
    // What the furniture turns into when it grows or you plant seeds in it
    furn_str_id transform;
    // What the 'base' furniture of the plant is, before you plant in it, and what it turns into when eaten
    furn_str_id base;
    // At what percent speed of a normal plant this plant furniture grows at
    float growth_multiplier;
    // What percent of the normal harvest this crop gives
    float harvest_multiplier;
    // Maximum water storage for irrigable planting furniture (e.g. planters).  0 means not irrigable.
    int max_water_storage = 0;
    std::string soil_source = "inherit";
    // Multiplier on daily water consumption for plants in this furniture.
    // Values > 1.0 make the plant thirstier; values < 1.0 make it more drought-tolerant.
    // Defaults to 1.0 (normal).
    float water_consumption_multiplier = 1.0f;
    // EOCs triggered during the plant lifecycle.
    std::vector<effect_on_condition_id> eoc_on_plant;
    std::vector<effect_on_condition_id> eoc_on_grow;
    std::vector<effect_on_condition_id> eoc_on_mature;
    std::vector<effect_on_condition_id> eoc_on_overgrow;
    std::vector<effect_on_condition_id> eoc_on_harvest;
    std::vector<effect_on_condition_id> eoc_on_fertilize;
    std::vector<effect_on_condition_id> eoc_on_water;
    plant_data();
    bool load( const JsonObject &jsobj, std::string_view member, std::string_view src );
};

struct terrain_growth_data {
    ter_str_id transform;
    time_duration growth_time = 0_seconds;
    float growth_multiplier = 1.0f;
    std::set<season_type> fertilize_seasons;

    terrain_growth_data();
    bool load( const JsonObject &jsobj, std::string_view member );
    void check( const std::string &context ) const;
};

#endif // CATA_SRC_MAPDATA_HDR_INFO_H
