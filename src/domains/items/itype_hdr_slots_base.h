#pragma once
#ifndef CATA_SRC_ITYPE_HDR_SLOTS_BASE_H
#define CATA_SRC_ITYPE_HDR_SLOTS_BASE_H

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/character/stomach.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"

class Item_factory;
class item;
template <typename E> struct enum_traits;

class gun_modifier_data
{
    private:
        translation name_;
        int qty_ = 0;
        int rpm_ = 0;
        std::set<std::string> flags_;

    public:
        gun_modifier_data() = default;
        gun_modifier_data( const translation &n, int q, const std::set<std::string> &f,
                           int rpm = 0 ) : name_( n ), qty_( q ), rpm_( rpm ), flags_( f ) { }
        const translation &name() const {
            return name_;
        }
        /// @returns The translated name of the gun mode.
        std::string tname() const {
            return name_.translated();
        }
        int qty() const {
            return qty_;
        }
        int rpm() const {
            return rpm_;
        }
        const std::set<std::string> &flags() const {
            return flags_;
        }
        void deserialize( const JsonObject &jo );
};

class gunmod_location
{
    private:
        std::string _id;

    public:
        gunmod_location() = default;
        explicit gunmod_location( const std::string &id ) : _id( id ) { }

        /// Returns the translated name.
        std::string name() const;
        /// Returns the location id.
        std::string str() const {
            return _id;
        }

        bool operator==( const gunmod_location &rhs ) const {
            return _id == rhs._id;
        }
        bool operator<( const gunmod_location &rhs ) const {
            return _id < rhs._id;
        }

        void deserialize( const JsonValue &jo ) {
            _id = jo.get_string();
        }
};

struct pocket_consumption_entry {
    std::string pocket;
    int qty = 0;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

// A mod's adjustment to one host pocket's per-use consumption, targeted by id.
// `set` overrides the resolved qty; `multiply` scales it.
struct pocket_consumption_mod {
    std::string pocket;
    std::optional<int> set;
    float multiply = 1.0f;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

// A mod's scaling of one host pocket's ammo capacity, targeted by id. Applies to
// integral MAGAZINE pockets only; multiple mods on one pocket combine by product.
struct pocket_capacity_mod {
    std::string pocket;
    float multiply = 1.0f;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

// Tools lower consumption_per_use into per_mode[DEFAULT]; guns use the
// firing_requirements map directly.
struct firing_requirement_set {
    std::map<gun_mode_id, std::vector<pocket_consumption_entry>> per_mode;

    bool empty() const {
        return per_mode.empty();
    }
    const std::vector<pocket_consumption_entry> *for_mode( const gun_mode_id &m ) const {
        const auto it = per_mode.find( m );
        return it == per_mode.end() ? nullptr : &it->second;
    }

    bool was_loaded = false;
    void deserialize_firing_requirements( const JsonObject &jo, std::string_view member );
    void deserialize_consumption_per_use( const JsonObject &jo, std::string_view member );
};

struct islot_tool {
    std::set<ammotype> ammo_id;

    translation revert_msg;

    itype_id subtype;

    int max_charges = 0;
    int def_charges = 0;
    int charge_factor = 1;
    int charges_per_use = 0;
    int turns_per_charge = 0;
    units::power power_draw = 0_W;

    float fuel_efficiency = -1.0f;

    //ememory transferred per second
    units::ememory etransfer_rate = 0_KB;

    //type of edevice connection
    std::string e_port;
    //list of edevice types NOT supported for high speed file transfer
    std::vector<std::string> e_ports_banned;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

constexpr float base_metabolic_rate =
    2500.0f;  // kcal / day, standard average for human male, but game does not differentiate genders here.

struct rot_spawn_data {
    /** The monster (or monster group, mutually exclusive) that is drawn from when the item rots away */
    mtype_id rot_spawn_monster = mtype_id::NULL_ID();
    mongroup_id rot_spawn_group = mongroup_id::NULL_ID();
    /** Chance the above monster spawns*/
    float rot_spawn_chance;
    /** Range of monsters spawned */
    std::pair<int, int> rot_spawn_monster_amount;

    // supports was_loaded
    void load( const JsonObject &jo, bool was_loaded );
    bool handle_extend( const JsonValue &jv );
    void deserialize( const JsonObject &jo );
};

struct islot_comestible {
    public:
        friend Item_factory;
        friend item;

        bool was_loaded = false;
        void deserialize( const JsonObject &jo, std::string_view source );

        /** subtype, e.g. FOOD, DRINK, MED */
        std::string comesttype;

        /** tool needed to consume (e.g. lighter for cigarettes) */
        itype_id tool = itype_id::NULL_ID();

        /** Defaults # of charges (drugs, loaf of bread? etc) */
        int def_charges = 0;

        /** # of uses in the given volume; defaults to charge count if not provided */
        int stack_size = 0;

        /** effect on character thirst (may be negative) */
        int quench = 0;

        /** Time until becomes rotten at standard temperature, or zero if never spoils */
        time_duration spoils = 0_turns;

        /** list of addictions and their potential */
        std::map<addiction_id, int> addictions;

        /** stimulant effect */
        int stim = 0;

        /** immediate sensitivity change */
        int sensitive = 0;

        /**sleepiness altering effect*/
        int sleepiness_mod = 0;

        /** Reference to other item that replaces this one as a component in recipe results */
        itype_id cooks_like;

        /** Reference to another comestible for monotony and consumption counting grouping */
        itype_id eats_like;

        /** Reference to item that will be received after smoking current item */
        itype_id smoking_result;

        /** Reference to item that will be received after cooking current item in an electric cooker */
        itype_id cook_result;
        /** Energy required to cook the item in an electric cooker */
        units::energy cook_cost_energy = 0_J;

        /*
        * For the few rare cases where default nutrition needs to be accessible. Prefer using
        * default_character_compute_effective_nutrients unless absolutely necessary.
        */
        nutrients default_nutrition_read_only() const {
            return default_nutrition;
        }

        /** For the one case where default nutrition needs to be overridden. */
        void set_default_nutrition( nutrients new_nutrition ) {
            default_nutrition = std::move( new_nutrition );
        };

        /** TODO: add documentation */
        int healthy = 0;

        /** chance (odds) of becoming parasitised when eating (zero if never occurs) */
        int parasites = 0;

        /** freezing point in degrees celsius, below this temperature item can freeze */
        float freeze_point = 0;

        /** pet food category */
        std::set<std::string> petfood;

        /**effect on conditions to apply on consumption*/
        std::vector<effect_on_condition_id> consumption_eocs;
        std::string lua_platform_mod; // NOLINT(cata-serialize)
        std::string lua_platform_consume_handler; // NOLINT(cata-serialize)

        /**List of diseases carried by this comestible and their associated probability*/
        std::map<diseasetype_id, float> contamination;

        //** specific heats in J/(g K) and latent heat in J/g */
        float specific_heat_liquid = 4.186f; // NOLINT(cata-serialize)
        float specific_heat_solid = 2.108f; // NOLINT(cata-serialize)
        float latent_heat = 333.0f; // NOLINT(cata-serialize)

        /** A penalty applied to fun for every time this food has been eaten in the last 48 hours */
        int monotony_penalty = -1;

        /** 1 nutr ~= 8.7kcal (1 nutr/5min = 288 nutr/day at 2500kcal/day) */
        static constexpr float kcal_per_nutr = base_metabolic_rate / ( 12 * 24 );

        bool has_calories() const {
            return default_nutrition.calories > 0;
        }

        int get_default_nutr() const {
            return default_nutrition.kcal() / kcal_per_nutr;
        }

        int get_fun() const {
            return fun;
        }

        /** Set the fixed base enjoyment used by typed runtime content builders. */
        void set_fun( const int value ) {
            fun = value;
        }

        /** The monster that is drawn from when the item rots away */
        rot_spawn_data rot_spawn;

    private:
        /** Nutrition values to use for this type when they aren't calculated from
         * components */
        nutrients default_nutrition;

        /** effect on morale when consuming */
        int fun = 0;

        /** addiction potential to use when an addiction was given without one */
        int default_addict_potential = 0;
};

struct islot_brewable {
    /** What are the results of fermenting this item? */
    std::map<std::pair<itype_id, std::string>, int> results;

    /** How long for this brew to ferment. */
    time_duration time = 0_turns;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

struct islot_compostable {
    /** What are the results of fermenting this item? */
    std::map<std::pair<itype_id, std::string>, int> results;

    /** How long for this compost to ferment. */
    time_duration time = 0_turns;

    bool was_loaded = false;
    void deserialize( const JsonObject &jo );
};

/** Material data for individual armor body parts */
struct part_material {
    material_id id; //material type
    int cover; //portion coverage % of this material
    float thickness; //portion thickness of this material
    bool ignore_sheet_thickness = false; //if the def should ignore thickness of materials sheets

    bool operator ==( const part_material &comp ) const {
        return id == comp.id && cover == comp.cover && thickness == comp.thickness;
    }
    part_material() : id( material_id::NULL_ID() ), cover( 100 ), thickness( 0.0f ) {}
    part_material( material_id id, int cover, float thickness ) :
        id( id ), cover( cover ), thickness( thickness ) {}
    part_material( const std::string &id, int cover, float thickness ) :
        id( material_id( id ) ), cover( cover ), thickness( thickness ) {}

    void deserialize( const JsonObject &jo );
};

// values for attributes related to encumbrance
enum class encumbrance_modifier : int {
    IMBALANCED = 0,
    RESTRICTS_NECK,
    WELL_SUPPORTED,
    NONE,
    last
};

template<>
struct enum_traits<encumbrance_modifier> {
    static constexpr encumbrance_modifier last = encumbrance_modifier::last;
};

// if it is a multiplier or flat modifier
enum class encumbrance_modifier_type : int {
    MULT = 0,
    FLAT,
    last
};

enum class item_display_type {
    DEFAULT, // count, charges, etc.
    BY_WEIGHT, // e.g. "12lbs of salt"
    BY_VOLUME, // e.g. "4 liters of water"
    BY_LENGTH, // e.g. "12ft of duct tape"
    LAST
};

template<>
struct enum_traits<item_display_type> {
    static constexpr item_display_type last = item_display_type::LAST;
};

#endif // CATA_SRC_ITYPE_HDR_SLOTS_BASE_H
