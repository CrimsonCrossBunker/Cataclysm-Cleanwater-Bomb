#pragma once
#ifndef CATA_SRC_MAPDATA_H
#define CATA_SRC_MAPDATA_H

#include <array>
#include <bitset>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/color.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/map/coords_fwd.h"
#include "domains/systems/enum_bitset.h"
#include "domains/systems/game_constants.h"
#include "domains/iexamine/iexamine.h"
#include "domains/map/lightmap.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"

class Character;
class JsonObject;
class JsonValue;
struct connect_group;
struct furn_t;
struct itype;
struct ter_t;

namespace ccb::sim
{
class WorldRuntime;
} // namespace ccb::sim

namespace cata::lua_platform
{
class content_transaction;
} // namespace cata::lua_platform

// size of connect groups bitset; increase if needed
const int NUM_TERCONN = 256;
connect_group get_connect_group( const std::string &name );

template <typename E> struct enum_traits;
struct map_data_common_t;

#include "domains/map/mapdata_info.h" // IWYU pragma: export
#include "domains/map/mapdata_flags.h" // IWYU pragma: export

struct connect_group {
    public:
        connect_group_id id;
        int index;
        std::set<ter_furn_flag> group_flags;
        std::set<ter_furn_flag> connects_to_flags;
        std::set<ter_furn_flag> rotates_to_flags;

        static void load( const JsonObject &jo );
        static void reset();
};

struct activity_byproduct {
    itype_id item;
    int count      = 0;
    int random_min = 0;
    int random_max = 0;

    int roll( const ccb::sim::WorldRuntime *world = nullptr ) const;

    bool was_loaded = false;
    void load( const JsonObject &jo );
    void deserialize( const JsonObject &jo );
};

struct pry_data {
    bool prying_nails = false;

    int difficulty = 0;
    int prying_level = 0;

    bool noisy = false;
    bool alarm = false;
    bool breakable = false;

    translation failure;

    bool was_loaded = false;
    void load( const JsonObject &jo );
    void deserialize( const JsonObject &jo );
};

class activity_data_common
{
    public:
        activity_data_common() = default;

        bool valid() const {
            return valid_;
        }

        const time_duration &duration() const {
            return duration_;
        }

        const translation &message() const {
            return message_;
        }

        const translation &sound() const {
            return sound_;
        }

        const pry_data &prying_data() const {
            return prying_data_;
        }

        const std::vector<activity_byproduct> &byproducts() const {
            return byproducts_;
        }

        bool was_loaded = false;
        void load( const JsonObject &jo );

    protected:
        bool valid_ = false;
        time_duration duration_;
        translation message_;
        translation sound_;
        struct pry_data prying_data_;
        std::vector<activity_byproduct> byproducts_;
};

class activity_data_ter : public activity_data_common
{
    public:
        activity_data_ter() = default;

        const ter_str_id &result() const {
            return result_;
        }

        void load( const JsonObject &jo );

    private:
        ter_str_id result_;
};

class activity_data_furn : public activity_data_common
{
    public:
        activity_data_furn() = default;

        const furn_str_id &result() const {
            return result_;
        }

        void load( const JsonObject &jo );

    private:
        furn_str_id result_;
};

void init_mapdata();

//handles data common between terrain and furniture
struct map_data_common_t {
        friend class cata::lua_platform::content_transaction;
        std::set<emit_id> emissions;
        translation lockpick_message; // Lockpick action: message when successfully lockpicked
        cata::value_ptr<map_shoot_info> shoot;

    public:
        virtual ~map_data_common_t() = default;
        virtual std::optional<map_common_bash_info> bash_info() const = 0;
        virtual std::optional<map_common_deconstruct_info> deconstruct_info() const = 0;
    protected:
        friend furn_t null_furniture_t();
        friend ter_t null_terrain_t();
        // The (untranslated) plaintext name of the terrain/furniture type the user would see (i.e. dirt)
        translation name_;

        // Hardcoded examination function; what happens when the terrain/furniture is examined
        std::vector<iexamine_functions> examine_func;

        // Data-driven examine actor
        std::vector<cata::clone_ptr<iexamine_actor>> examine_actor;

    private:
        std::set<std::string> flags; // string flags which possibly refer to what's documented above.
        enum_bitset<ter_furn_flag> bitflags; // bitfield of -certain- string flags which are heavily checked

    public:
        ter_str_id curtain_transform;

        bool has_curtains() const {
            return !( curtain_transform.is_empty() || curtain_transform.is_null() );
        }

        bool has_disassembly() const;

        std::string name() const;

        /*
        * The symbol drawn on the screen for the terrain/furniture. Please note that
        * there are extensive rules as to which possible object/field/entity in
        * a single square gets drawn and that some symbols are "reserved" such
        * as * and % to do programmatic behavior.
        */
        std::array<int, NUM_SEASONS> symbol_;

        bool can_examine( const map &here, const tripoint_bub_ms &examp ) const;
        // checks if it has corresponding examine_func
        bool has_examine( iexamine_examine_function func ) const;
        // checks if it has corresponding examine_actor
        bool has_examine( const std::string &action ) const;
        const iexamine_actor *find_examine_actor( const std::string &action ) const;
        void set_examine( const iexamine_functions &func );
        void examine( Character &, const tripoint_bub_ms & ) const;

        int light_emitted = 0;
        light_color_rgb light_color{};
        // The amount of movement points required to pass this terrain by default.
        int movecost = 0;
        int heat_radiation = 0;
        // The coverage percentage of furniture/terrain. coverage < 30 won't cover from sight.
        int coverage = 0;
        // Warmth provided by the furniture/terrain (for sleeping, etc.)
        units::temperature_delta floor_bedding_warmth = 0_C_delta;
        int comfort = 0;
        //flat damage reduction (increase if negative) on fall (some logic may apply)
        int fall_damage_reduction = 0;

        // Maximal volume of items that can be stored in/on this furniture/terrain
        units::volume max_volume;

        itype_id liquid_source_item_id = itype_id::NULL_ID(); // id of a liquid this tile provides
        double liquid_source_min_temp = 4; // in centigrades, cold water as default value
        std::pair<int, int> liquid_source_count = { 0, 0 }; // charges of liquid, if it's finite source
        // Terrain this tile turns into when the last of its finite liquid is taken.
        // Only meaningful for finite sources (liquid_source_count != {0,0}).
        ter_str_id dries_to = ter_str_id::NULL_ID();

        translation description;

        // The color the sym will draw in on the GUI.
        std::array<nc_color, NUM_SEASONS> color_;
        std::optional<color_grading_mask> color_grading;
        /**
        * If "copy-from" doesn't exist, loads ASCII symbol and color
        * NOTE: completely independent of "looks_like"
        */
        void load_symbol_color( const JsonObject &jo, const std::string &context );

        std::string looks_like;

        /**
         * When will this furniture/terrain get harvested and what will drop?
         * Note: This excludes items that take extra tools to harvest.
         */
        std::array<harvest_id, NUM_SEASONS> harvest_by_season = {{
                harvest_id::NULL_ID(), harvest_id::NULL_ID(), harvest_id::NULL_ID(), harvest_id::NULL_ID()
            }
        };

        // underlying item of this furniture. Underlying item of a freezer is freezer
        // todo: use it as substitute as crafting pseudo item
        itype_id base_item = itype_id::NULL_ID();

        bool transparent = false;

        const std::set<std::string> &get_flags() const {
            return flags;
        }

        bool has_flag( const std::string &flag ) const {
            return flags.count( flag ) > 0;
        }

        bool has_flag( const ter_furn_flag flag ) const {
            return bitflags[flag];
        }

        void set_flag( const std::string &flag );
        void set_flag( ter_furn_flag flag );
        void unset_flag( const std::string &flag );
        void unset_flags();

        // Terrain groups of this type, for others to connect or rotate to; not symmetric, passive part
        std::bitset<NUM_TERCONN> connect_groups;
        // Terrain groups to connect to; not symmetric, target of active part
        std::bitset<NUM_TERCONN> connect_to_groups;
        // Terrain groups rotate towards; not symmetric, target of active part
        std::bitset<NUM_TERCONN> rotate_to_groups;

        // Set to be member of a connection target group
        void set_connect_groups( const std::vector<std::string> &connect_groups_vec );
        void unset_connect_groups( const std::vector<std::string> &connect_groups_vec );
        // Set target connection group
        void set_connects_to( const std::vector<std::string> &connect_groups_vec );
        void unset_connects_to( const std::vector<std::string> &connect_groups_vec );
        // Set target group to rotate towards
        void set_rotates_to( const std::vector<std::string> &connect_groups_vec );
        void unset_rotates_to( const std::vector<std::string> &connect_groups_vec );

        // grabs an item and return a default components from uncraft of this item
        std::vector<item_comp> get_uncraft_components() const;

        // Set groups helper function
        void set_groups( std::bitset<NUM_TERCONN> &bits, const std::vector<std::string> &connect_groups_vec,
                         bool unset = false );

        bool in_connect_groups( const std::bitset<NUM_TERCONN> &test_connect_group ) const {
            return ( connect_groups & test_connect_group ).any();
        }

        int symbol( const time_point &now,
                    const ccb::sim::WorldRuntime *world = nullptr ) const;
        int symbol( const season_type season ) const noexcept {
            return symbol_[season];
        }
        nc_color color( const time_point &now,
                        const ccb::sim::WorldRuntime *world = nullptr ) const;
        nc_color color( const season_type season ) const noexcept {
            return color_[season];
        }

        const harvest_id &get_harvest( const time_point &now,
                                       const ccb::sim::WorldRuntime *world = nullptr ) const;
        /**
         * Returns a set of names of the items that would be dropped.
         * Used for NPC whitelist checking.
         */
        const std::set<std::string> &get_harvest_names( const time_point &now,
                const ccb::sim::WorldRuntime *world = nullptr ) const;

        virtual std::vector<std::string> extended_description( const time_point &now,
                const Character *who ) const;

        bool was_loaded = false;
        virtual bool is_smashable() const {
            return false;
        }

        bool is_flammable() const {
            return has_flag( ter_furn_flag::TFLAG_FLAMMABLE ) ||
                   has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ||
                   has_flag( ter_furn_flag::TFLAG_FLAMMABLE_HARD );
        }

        virtual bool is_terrain() const;

        virtual void load( const JsonObject &jo, const std::string & );
        virtual void check() const;
};

/*
* Struct ter_t:
* Short for terrain type. This struct defines all of the metadata for a given terrain id (an enum below).
*/
struct ter_t : map_data_common_t {
    friend class cata::lua_platform::content_transaction;

    std::vector<std::pair<ter_str_id, mod_id>> src;

    ter_str_id id;    // The terrain's ID. Must be set, must be unique.
    ter_str_id open;  // Open action: transform into terrain with matching id
    ter_str_id close; // Close action: transform into terrain with matching id

    std::optional<map_ter_bash_info> bash;
    std::optional<map_ter_deconstruct_info> deconstruct;

    // Phase-change configuration
    // List of terrain ids that this terrain can transform into under a phase change
    // (e.g. ice/steam variants). One entry may be empty to indicate "itself".
    std::vector<ter_str_id> phase_targets;
    // Corresponding list of temperatures (interpreted as degrees Celsius in JSON)
    // at which the terrain will pick the corresponding phase target.
    std::vector<units::temperature> phase_temps;
    // Method describing how to apply the phase change (string identifier)
    // Example values: "thresholds", "closest", "gradient" etc.
    std::string phase_method;

    ter_str_id lockpick_result; // Lockpick action: transform when successfully lockpicked

    cata::value_ptr<activity_data_ter> boltcut; // Bolt cutting action data
    cata::value_ptr<activity_data_ter> hacksaw; // Hacksaw action data
    cata::value_ptr<activity_data_ter> oxytorch; // Oxytorch action data
    cata::value_ptr<activity_data_ter> prying;  // Prying action data

    cata::value_ptr<plant_data> plant;
    cata::value_ptr<terrain_growth_data> terrain_growth;
    std::optional<fruit_climate_profile> fruit_climate;

    std::string trap_id_str;     // String storing the id string of the trap.
    ter_str_id transforms_into; // Transform into what terrain?
    ter_str_id roof;            // What will be the floor above this terrain

    trap_id trap; // The id of the trap located at this terrain. Limit one trap per tile currently.

    std::set<itype_id> allowed_template_id;

    ter_t();

    std::uint16_t actualize_feature_mask = 0;

    std::optional<map_common_bash_info> bash_info() const override {
        return bash;
    }
    std::optional<map_common_deconstruct_info> deconstruct_info() const override {
        return deconstruct;
    }

    static size_t count();

    bool is_null() const;
    bool is_terrain() const override;

    std::vector<std::string> extended_description( const time_point &now,
            const Character *who ) const override;
    bool is_smashable() const override;

    void load( const JsonObject &jo, const std::string &src ) override;
    void check() const override;
};

void set_ter_ids();
void set_furn_ids();
void reset_furn_ter();

/*
 * The terrain list contains the master list of information and metadata for a given type of terrain.
 */

struct furn_t : map_data_common_t {
    friend class cata::lua_platform::content_transaction;

    std::vector<std::pair<furn_str_id, mod_id>> src;

    furn_str_id id;
    furn_str_id open;  // Open action: transform into furniture with matching id
    furn_str_id close; // Close action: transform into furniture with matching id
    furn_str_id lockpick_result; // Lockpick action: transform when successfully lockpicked
    std::optional<map_furn_bash_info> bash;
    std::optional<map_furn_deconstruct_info> deconstruct;
    itype_id crafting_pseudo_item;
    units::volume keg_capacity = 0_ml;

    units::temperature_delta bonus_fire_warmth_feet = 0.6_C_delta;
    itype_id deployed_item; // item id string used to create furniture

    int move_str_req = 0; //The amount of strength required to move through this furniture easily.
    units::mass mass = 0_gram;

    cata::value_ptr<activity_data_furn> boltcut; // Bolt cutting action data
    cata::value_ptr<activity_data_furn> hacksaw; // Hacksaw action data
    cata::value_ptr<activity_data_furn> oxytorch; // Oxytorch action data
    cata::value_ptr<activity_data_furn> prying;  // Prying action data

    cata::value_ptr<furn_workbench_info> workbench;

    cata::value_ptr<plant_data> plant;

    cata::value_ptr<float> surgery_skill_multiplier;

    // May return NULL
    const itype *crafting_pseudo_item_type() const;
    // May return an empty container if no valid ammotype
    std::vector<const itype *> crafting_ammo_item_types() const;

    furn_t();

    std::uint16_t actualize_feature_mask = 0;

    std::optional<map_common_bash_info> bash_info() const override {
        return bash;
    }
    std::optional<map_common_deconstruct_info> deconstruct_info() const override {
        return deconstruct;
    }
    static size_t count();

    bool is_movable() const;

    std::vector<std::string> extended_description( const time_point &now,
            const Character *who ) const override;
    bool is_smashable() const override;

    void load( const JsonObject &jo, const std::string &src ) override;
    void check() const override;
};

//holds either a ter_id OR furn_id (not both!), for loading JSON
struct ter_furn_id {
    std::variant<ter_id, furn_id> ter_furn;
    void deserialize( const JsonValue &jo );
    ter_furn_id();
    explicit ter_furn_id( const std::string &name );
    bool operator==( const ter_furn_id &rhs ) const {
        return ter_furn == rhs.ter_furn;
    }
    bool resolve( const std::string &name );
};

void load_furniture( const JsonObject &jo, const std::string &src );
void finalize_furniture();
void load_terrain( const JsonObject &jo, const std::string &src );
void finalize_terrain();

class ter_furn_migrations
{
    public:
        /** Handler for loading "ter_furn_migration" type of json object */
        static void load( const JsonObject &jo );

        /** Clears migration list */
        static void reset();

        /** Checks migrations */
        static void check();
};

class trap_migrations
{
    public:
        /** Handler for loading "trap_migration" type of json object */
        static void load( const JsonObject &jo );

        /** Clears migration list */
        static void reset();

        /** Checks migrations */
        static void check();
};

class field_type_migrations
{
    public:
        /** Handler for loading "field_type_migration" type of json object */
        static void load( const JsonObject &jo );

        /** Clears migration list */
        static void reset();

        /** Checks migrations */
        static void check();
};

/*
runtime index: ter_id
ter_id refers to a position in the terlist[] where the ter_t struct is stored. These global
ints are a drop-in replacement to the old enum, however they are -not- required (save for areas in
the code that can use the performance boost and refer to core terrain types), and they are -not-
provided for terrains added by mods. A string equivalent is always present, i.e.;
t_basalt
"t_basalt"
*/
// NOLINTNEXTLINE(cata-static-int_id-constants)
extern ter_id t_null;

///////////////////////////////////////////////////////////////////////////////////////////////////////////////////
//// These are on their way OUT and only used in certain switch statements until they are rewritten.

// consistency checking of terlist & furnlist.
void check_furniture_and_terrain();

#endif // CATA_SRC_MAPDATA_H
