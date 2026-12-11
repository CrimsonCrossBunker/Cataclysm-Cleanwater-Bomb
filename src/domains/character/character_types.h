#pragma once
#ifndef CATA_SRC_DOMAINS_CHARACTER_CHARACTER_TYPES_H
#define CATA_SRC_DOMAINS_CHARACTER_CHARACTER_TYPES_H

#include <cstdint>
#include <map>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/enums.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/systems/ret_val.h"
#include "domains/character/stomach.h"
#include "domains/systems/type_id.h"

class JsonObject;
class JsonOut;
class inventory;
class item;
class item_pocket;
class pocket_constraint;
template <typename E> struct enum_traits;

using bionic_uid = unsigned int;

const int CHARACTER_STAT_MIN = 4;
const int CHARACTER_STAT_MAX = 20;

const int CHARACTER_AGE_MIN = 16;
const int CHARACTER_AGE_MAX = 100;

const int NAME_CHARACTER_LIMIT = 50;

extern int character_max_str;
extern int character_max_dex;
extern int character_max_per;
extern int character_max_int;

constexpr int MAX_CLAIRVOYANCE = 40;
// kcal in a kilogram of fat, used to convert stored kcal into body weight. 3500kcal/lb * 2.20462lb/kg = 7716.17
constexpr float KCAL_PER_KG = 3500 * 2.20462;

/// @brief type of conditions that affect vision
/// @note vision modes do not necessarily match json ids or flags
enum vision_modes {
    DEBUG_NIGHTVISION,
    NV_GOGGLES,
    NIGHTVISION_1,
    NIGHTVISION_2,
    NIGHTVISION_3,
    CEPH_VISION,
    /// Bird mutation named "Avian Eyes": Perception +4
    BIRD_EYE,
    /// mutate w/ id "URSINE_EYE" & name "Ursine Vision" see better in dark, nearsight in light
    URSINE_VISION,
    BOOMERED,
    DARKNESS,
    IR_VISION,
    VISION_CLAIRVOYANCE,
    VISION_CLAIRVOYANCE_PLUS,
    VISION_CLAIRVOYANCE_SUPER,
    NUM_VISION_MODES
};

enum class sleepiness_levels : int {
    TIRED = 191,
    DEAD_TIRED = 383,
    EXHAUSTED = 575,
    MASSIVE_SLEEPINESS = 1000
};
const std::unordered_map<std::string, sleepiness_levels> sleepiness_level_strs = { {
        { "TIRED", sleepiness_levels::TIRED },
        { "DEAD_TIRED", sleepiness_levels::DEAD_TIRED },
        { "EXHAUSTED", sleepiness_levels::EXHAUSTED },
        { "MASSIVE_SLEEPINESS", sleepiness_levels::MASSIVE_SLEEPINESS }
    }
};

constexpr inline bool operator>=( const sleepiness_levels &lhs, const sleepiness_levels &rhs )
{
    return static_cast<int>( lhs ) >= static_cast<int>( rhs );
}

constexpr inline bool operator<( const sleepiness_levels &lhs, const sleepiness_levels &rhs )
{
    return static_cast<int>( lhs ) < static_cast<int>( rhs );
}

template<typename T>
constexpr inline bool operator>=( const T &lhs, const sleepiness_levels &rhs )
{
    return lhs >= static_cast<T>( rhs );
}

template<typename T>
constexpr inline bool operator>( const T &lhs, const sleepiness_levels &rhs )
{
    return lhs > static_cast<T>( rhs );
}

template<typename T>
constexpr inline bool operator<=( const T &lhs, const sleepiness_levels &rhs )
{
    return lhs <= static_cast<T>( rhs );
}

template<typename T>
constexpr inline bool operator<( const T &lhs, const sleepiness_levels &rhs )
{
    return lhs < static_cast<T>( rhs );
}

template<typename T>
constexpr inline int operator/( const sleepiness_levels &lhs, const T &rhs )
{
    return static_cast<T>( lhs ) / rhs;
}

template<typename T>
constexpr inline int operator+( const sleepiness_levels &lhs, const T &rhs )
{
    return static_cast<T>( lhs ) + rhs;
}

template<typename T>
constexpr inline int operator-( const sleepiness_levels &lhs, const T &rhs )
{
    return static_cast<T>( lhs ) - rhs;
}

template<typename T>
constexpr inline int operator-( const T &lhs, const sleepiness_levels &rhs )
{
    return lhs - static_cast<T>( rhs );
}

/** @brief five levels of consequences for days without sleep
    @details Sleep deprivation, distinct from sleepiness, is defined in minutes. Although most
    calculations scale linearly, malus is bestowed only upon reaching the tiers defined below.
    @note Sleep deprivation increases sleepiness. Sleepiness increase scales with the severity of sleep
    deprivation.
    @note Sleep deprivation kicks in if lack of sleep is avoided with stimulants or otherwise for
    long periods of time
    @see https://github.com/CleverRaven/Cataclysm-DDA/blob/master/src/character.cpp#L5566
*/
enum sleep_deprivation_levels {
    /// 2 days
    SLEEP_DEPRIVATION_HARMLESS = 2 * 24 * 60,
    /// 4 days
    SLEEP_DEPRIVATION_MINOR = 4 * 24 * 60,
    /// 7 days
    SLEEP_DEPRIVATION_SERIOUS = 7 * 24 * 60,
    /// 10 days
    SLEEP_DEPRIVATION_MAJOR = 10 * 24 * 60,
    /// 14 days
    SLEEP_DEPRIVATION_MASSIVE = 14 * 24 * 60
};

enum class blood_type {
    blood_O,
    blood_A,
    blood_B,
    blood_AB,
    blood_acid,
    num_bt
};

template<>
struct enum_traits<blood_type> {
    static constexpr blood_type last = blood_type::num_bt;
};

/// @brief how digestible or palatable an item is
/// @details This tries to represent both rating and character's decision to respect said rating
/// (ie "they can eat it, though they are disgusted by it")
enum edible_rating {
    /// Edible or we pretend it is
    EDIBLE,
    /// Not food at all
    INEDIBLE,
    /// Not food because character has mutated mouth/system
    INEDIBLE_MUTATION,
    /// You can eat it, but it will hurt morale because of negative trait such as Hates Fruit
    ALLERGY,
    /// Smaller allergy penalty
    ALLERGY_WEAK,
    /// Penalty for eating human flesh (unless psycho/cannibal)
    CANNIBALISM,
    /// Comestible has parasites
    PARASITES,
    /// Rotten (or, for saprophages, not rotten enough)
    ROTTEN,
    /// Can provoke vomiting if you already feel nauseous.
    NAUSEA,
    /// We can eat this, but we'll suffer from overeat
    TOO_FULL,
    /// Some weird stuff that requires a tool we don't have
    NO_TOOL
};

enum crush_tool_type {
    CRUSH_EMPTY_HANDS,
    CRUSH_HAMMER,
    CRUSH_DRILL_OR_HAMMER_AND_SCREW,
    CRUSH_NO_TOOL
};

struct delayed_effect {
    std::string effect;
    time_point due;
    time_duration duration;
};

struct lua_turn_task {
    time_point due;
    std::string mod;
    std::string handler;
    global_variables::impl_t data;
};

struct aim_type {
    std::string name;
    std::string action;
    std::string help;
    bool has_threshold;
    int threshold;
    bool operator==( const aim_type &other ) const {
        return has_threshold == other.has_threshold &&
               threshold == other.threshold &&
               name == other.name &&
               action == other.action &&
               help == other.help;
    }
};

struct parallax_cache {
    int parallax_with_zoom;
    int parallax_without_zoom;
};

struct aim_mods_cache {
    float aim_speed_skill_mod;
    float aim_speed_dex_mod;
    float aim_speed_mod;
    int limit;
    double aim_factor_from_volume;
    double aim_factor_from_length;
    parallax_cache parallaxes;
};

struct special_attack {
    std::string text;
    damage_instance damage;
};

struct consumption_event {
    time_point time;
    itype_id type_id;
    uint64_t component_hash;

    consumption_event() = default;
    consumption_event( const item &food, const time_point &now );
    void serialize( JsonOut &json ) const;
    void deserialize( const JsonObject &jo );
};

//* Modifiers to stats and speed. Positive/negative values are contextual; expected penalties are stored as positive values */
struct stat_mod {
    int strength = 0;
    int dexterity = 0;
    int intelligence = 0;
    int perception = 0;

    int speed = 0;
};

inline social_modifiers operator+( social_modifiers lhs, const social_modifiers &rhs )
{
    lhs += rhs;
    return lhs;
}

/// @brief Four ability stats available on character creation
/// @details  Default is 8. Minimum value is 4 and 14 is considered to be max human value.
enum class character_stat : char {
    STRENGTH,
    DEXTERITY,
    INTELLIGENCE,
    PERCEPTION,
    DUMMY_STAT
};

template<>
struct enum_traits<character_stat> {
    static constexpr character_stat last = character_stat::DUMMY_STAT;
};

namespace io
{
std::string enum_to_full_string( character_stat data );
} // namespace io

/// Get translated name of a stat
std::string get_stat_name( character_stat Stat );

enum class customize_appearance_choice : int {
    EYES, // customize eye color
    HAIR, // customize hair
    HAIR_F, // customize facial hair
    SKIN  // customize skin color
};

enum class book_mastery {
    CANT_DETERMINE, // book not yet identified, so you don't know yet
    CANT_UNDERSTAND, // does not have enough skill to read
    LEARNING,
    MASTERED // can no longer increase skill by reading
};

enum class read_condition_result {
    SUCCESS = 0,
    NOT_BOOK = 1 << 0,
    CANT_UNDERSTAND = 1 << 1,
    MASTERED = 1 << 2,
    DRIVING = 1 << 3,
    ILLITERATE = 1 << 4,
    NEED_GLASSES = 1 << 5,
    TOO_DARK = 1 << 6,
    MORALE_LOW = 1 << 7,
    BLIND = 1 << 8
};

template<>
struct enum_traits<read_condition_result> {
    static constexpr bool is_flag_enum = true;
};

/** @relates ret_val */
template<>
struct ret_val<edible_rating>::default_success : public
    std::integral_constant<edible_rating, EDIBLE> {};

/** @relates ret_val */
template<>
struct ret_val<edible_rating>::default_failure : public
    std::integral_constant<edible_rating, INEDIBLE> {};

/** @relates ret_val */
template<>
struct ret_val<crush_tool_type>::default_success : public
    std::integral_constant<crush_tool_type, CRUSH_EMPTY_HANDS> {};

/** @relates ret_val */
template<>
struct ret_val<crush_tool_type>::default_failure : public
    std::integral_constant<crush_tool_type, CRUSH_NO_TOOL> {};

struct needs_rates {
    float thirst = 0.0f;
    float hunger = 0.0f;
    float sleepiness = 0.0f;
    float recovery = 0.0f;
    float kcal = 0.0f;
};

struct pocket_data_with_parent {
    const item_pocket *pocket_ptr;
    item_location parent;
    int nested_level;
};

struct speed_bonus_effect {
    std::string description;
    int bonus = 0;
};

struct run_cost_effect {
    std::string description;
    float times = 1.0;
    float plus = 0;
};

nutrients default_character_compute_effective_nutrients( const item &comest );

// One innate provider of one quality.  Slots are structural, so toggling a bionic
// changes how an occurrence is found and never which occurrence it is.
struct intrinsic_quality_source {
    enum class owner_kind : uint8_t { bionic, mutation, body_part, last };
    // `trait_item` is the hard-coded digging pair, the only trait-derived item there is:
    // the mutation type carries provided_qualities and no item field, so every other
    // mutation occurrence is itemless.
    enum class slot_kind : uint8_t { pseudo, bionic_weapon, trait_item, itemless, last };

    owner_kind owner = owner_kind::last;
    bionic_uid bio_uid = 0;
    trait_id mut;
    bodypart_str_id bp;

    slot_kind slot = slot_kind::last;
    int slot_index = -1;
    int level = 0;
};

namespace ccb::domains::character
{

struct CharacterHasMissionItemFilter {
    int mission_id;
    bool operator()( const item &it ) const;
};

struct CharacterItemTweaks {
    CharacterItemTweaks() : without_items( nullptr ), replace_inv( nullptr ) {}
    explicit CharacterItemTweaks( const std::map<const item *, int> &w ) :
        without_items( &w ), replace_inv( nullptr ) {}
    explicit CharacterItemTweaks( const inventory &r ) :
        without_items( nullptr ), replace_inv( &r ) {}
    const std::map<const item *, int> *const without_items;
    const inventory *const replace_inv;
};

using CharacterPocketWithConstraints = std::pair<const item_pocket *, pocket_constraint>;

struct CharacterSmashResult {
    bool can_smash = false;
    bool did_smash = false;
    bool success = false;
};

struct CharacterCraftRollData {
    float center;
    float stddev;
    float final_difficulty;
};

struct zone_sort_viewport_t {
    bool active = false;
    tripoint_abs_ms center;
    int target_zoom = 0;
    int saved_zoom = 0;
    tripoint_abs_ms bbox_min;
    tripoint_abs_ms bbox_max;
};

} // namespace ccb::domains::character

#endif // CATA_SRC_DOMAINS_CHARACTER_CHARACTER_TYPES_H
