#if CATA_ENABLE_LUA_PLATFORM

#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_state.h"

extern "C" {
#include <lua.h>
}
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

#include "domains/systems/calendar.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_serde.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/string_id.h"

class Item_spawn_data;
class Skill;
class SkillDisplayType;
class Trait_group;
class VehicleGroup;
class VehiclePalette;
class achievement;
class activity_type;
class ammunition_type;
class anatomy;
class ascii_art;
class bash_damage_profile;
class climbing_aid;
class dimension_region_layout;
class dimension_world;
class disease_type;
class effect_type;
class emit;
class enchantment;
class event_statistic;
class event_transformation;
class faction;
class faction_mission;
class fault;
class fault_fix;
class fault_group;
class harvest_drop_type;
class harvest_list;
class item_category;
class json_flag;
class ma_buff;
class ma_technique;
class magic_type;
class map_extra;
class mapgen_palette;
class martialart;
class material_type;
class monfaction;
class mood_face;
class morale_type_data;
class move_mode;
class nested_mapgen;
class npc_class;
class npc_template;
class oter_vision;
class overmap_connection;
class overmap_special;
class pp_generator;
class profession;
class proficiency;
class recipe;
class relic_procgen_data;
class scent_type;
class score;
class speed_description;
class spell_type;
class start_location;
class ter_furn_transform;
class translation;
class update_mapgen;
class vitamin;
class vpart_info;
class vpart_location;
class weapon_category;
class weather_generator;
class widget;
class wound_fix;
class wound_type;
class zone_type;
struct MonsterGroup;
struct add_type;
struct ammo_effect;
struct attack_vector;
struct bionic_data;
struct body_part_type;
struct bodygraph;
struct character_modifier;
struct clothing_mod;
struct connect_group;
struct construction;
struct construction_category;
struct construction_group;
struct crafting_category;
struct damage_info_order;
struct damage_type;
struct end_screen;
struct field_type;
struct forest_biome_component;
struct forest_biome_mapgen;
struct furn_t;
struct itype;
struct limb_score;
struct map_extra_collection;
struct mission_type;
struct mon_flag;
struct mtype;
struct mutation_branch;
struct mutation_category_trait;
struct option_slider;
struct oter_t;
struct oter_type_t;
struct overmap_location;
struct profession_group;
struct proficiency_category;
struct quality;
struct region_settings;
struct region_settings_city;
struct region_settings_forest;
struct region_settings_forest_mapgen;
struct region_settings_forest_trail;
struct region_settings_highway;
struct region_settings_lake;
struct region_settings_map_extras;
struct region_settings_ocean;
struct region_settings_ravine;
struct region_settings_river;
struct region_settings_terrain_furniture;
struct region_terrain_furniture;
struct requirement_data;
struct shopkeeper_blacklist;
struct shopkeeper_cons_rates;
struct shopkeeper_whitelist;
struct species_type;
struct sub_body_part_type;
struct ter_t;
struct trap;
struct vehicle_prototype;
struct weakpoints;
struct weather_type;

#include "scripting/lua_platform/bindings_values/values_internal.h"

namespace cata::lua_platform
{
namespace values_detail
{
std::int64_t checked_turn_count( const long double turns, const std::string_view operation )
{
    constexpr std::int64_t minimum = std::numeric_limits<int>::min();
    constexpr std::int64_t maximum = std::numeric_limits<int>::max();
    if( !std::isfinite( turns ) || turns < static_cast<long double>( minimum ) ||
        turns > static_cast<long double>( maximum ) ) {
        throw std::overflow_error(
            "services.time " + std::string( operation ) + " exceeds the engine time range" );
    }
    const long double rounded = std::round( turns );
    if( turns != rounded ) {
        throw std::invalid_argument(
            "services.time " + std::string( operation ) + " must resolve to whole turns" );
    }
    return static_cast<std::int64_t>( rounded );
}

} // namespace values_detail

using namespace values_detail;

namespace
{
struct time_unit_definition {
    std::string_view name;
    std::int64_t turns;
};

constexpr std::array<time_unit_definition, 6> time_units = {{
        { "day", 24LL * 60LL * 60LL },
        { "hour", 60LL * 60LL },
        { "minute", 60LL },
        { "second", 1LL },
        { "turn", 1LL },
        { "week", 7LL * 24LL * 60LL * 60LL }
    }
};

const time_unit_definition *find_time_unit( const std::string_view unit )
{
    const auto *const found = std::lower_bound(
                                  time_units.data(), time_units.data() + time_units.size(), unit,
    []( const time_unit_definition & entry, const std::string_view key ) {
        return entry.name < key;
    } );
    return found != time_units.data() + time_units.size() && found->name == unit ? &*found : nullptr;
}

int positive_mod( const std::int64_t value, const int divisor )
{
    const int remainder = static_cast<int>( value % divisor );
    return remainder < 0 ? remainder + divisor : remainder;
}

std::string moon_phase_id( const enum moon_phase phase )
{
    static constexpr std::array<std::string_view, MOON_PHASE_MAX> names = {
        "new",
        "waxing_crescent",
        "waxing_half",
        "waxing_gibbous",
        "full",
        "waning_gibbous",
        "waning_half",
        "waning_crescent"
    };
    const int index = static_cast<int>( phase );
    return index >= 0 && index < static_cast<int>( names.size() ) ?
           std::string( names[static_cast<std::size_t>( index )] ) : "unknown";
}

std::string season_id( const enum season_type season )
{
    static constexpr std::array<std::string_view, NUM_SEASONS> names = {
        "spring", "summer", "autumn", "winter"
    };
    const int index = static_cast<int>( season );
    return index >= 0 && index < static_cast<int>( names.size() ) ?
           std::string( names[static_cast<std::size_t>( index )] ) : "unknown";
}

} // namespace
script_time_duration::script_time_duration( const std::int64_t turns )
    : turns_( checked_turn_count( static_cast<long double>( turns ), "duration" ) )
{
}

script_time_duration script_time_duration::from(
    const std::int64_t value, const std::string_view unit )
{
    const time_unit_definition *definition = find_time_unit( unit );
    if( definition == nullptr ) {
        throw std::invalid_argument(
            "services.time.duration received an unknown unit: " + std::string( unit ) );
    }
    return script_time_duration( checked_turn_count(
                                     static_cast<long double>( value ) * definition->turns,
                                     "duration" ) );
}

script_time_duration script_time_duration::from_native( const ::time_duration &value )
{
    return script_time_duration( to_turns<std::int64_t>( value ) );
}

std::int64_t script_time_duration::turns() const noexcept
{
    return turns_;
}

double script_time_duration::value_as( const std::string_view unit ) const
{
    const time_unit_definition *definition = find_time_unit( unit );
    if( definition == nullptr ) {
        throw std::invalid_argument(
            "TimeDuration:value received an unknown unit: " + std::string( unit ) );
    }
    return static_cast<double>( turns_ ) / static_cast<double>( definition->turns );
}

script_time_duration script_time_duration::add( const script_time_duration &rhs ) const
{
    return script_time_duration( checked_turn_count(
                                     static_cast<long double>( turns_ ) + rhs.turns_, "addition" ) );
}

script_time_duration script_time_duration::subtract( const script_time_duration &rhs ) const
{
    return script_time_duration( checked_turn_count(
                                     static_cast<long double>( turns_ ) - rhs.turns_, "subtraction" ) );
}

script_time_duration script_time_duration::scale( const std::int64_t factor ) const
{
    return script_time_duration( checked_turn_count(
                                     static_cast<long double>( turns_ ) * factor, "scaling" ) );
}

script_time_duration script_time_duration::divide( const std::int64_t divisor ) const
{
    if( divisor == 0 ) {
        throw std::invalid_argument( "TimeDuration division by zero" );
    }
    if( turns_ % divisor != 0 ) {
        throw std::invalid_argument(
            "TimeDuration division must resolve to whole turns" );
    }
    return script_time_duration( turns_ / divisor );
}

script_time_duration script_time_duration::negate() const
{
    return script_time_duration( checked_turn_count(
                                     -static_cast<long double>( turns_ ), "negation" ) );
}

int script_time_duration::compare( const script_time_duration &rhs ) const noexcept
{
    return turns_ == rhs.turns_ ? 0 : ( turns_ < rhs.turns_ ? -1 : 1 );
}

::time_duration script_time_duration::to_native() const
{
    return ::time_duration::from_turns( static_cast<int>( turns_ ) );
}

std::string script_time_duration::display() const
{
    return ::to_string( nullptr, to_native() );
}

std::string script_time_duration::to_string() const
{
    return "TimeDuration(" + std::to_string( turns_ ) + " turns)";
}

script_time_point::script_time_point( const std::int64_t turn,
                                      const ccb::sim::WorldRuntime *const world )
    : turn_( checked_turn_count( static_cast<long double>( turn ), "point" ) ),
      world_( world )
{
}

script_time_point script_time_point::from_turn( const std::int64_t turn,
        const ccb::sim::WorldRuntime *const world )
{
    return script_time_point( turn, world );
}

script_time_point script_time_point::from_native( const ::time_point &value,
        const ccb::sim::WorldRuntime *const world )
{
    return script_time_point( to_turn<std::int64_t>( value ), world );
}

std::int64_t script_time_point::turn() const noexcept
{
    return turn_;
}

script_time_point script_time_point::add( const script_time_duration &duration ) const
{
    return script_time_point( checked_turn_count(
                                  static_cast<long double>( turn_ ) + duration.turns(), "point addition" ),
                              world_ );
}

script_time_point script_time_point::subtract( const script_time_duration &duration ) const
{
    return script_time_point( checked_turn_count(
                                  static_cast<long double>( turn_ ) - duration.turns(), "point subtraction" ),
                              world_ );
}

script_time_duration script_time_point::difference( const script_time_point &rhs ) const
{
    return script_time_duration::from(
               checked_turn_count(
                   static_cast<long double>( turn_ ) - rhs.turn_, "point difference" ),
               "turn" );
}

int script_time_point::compare( const script_time_point &rhs ) const noexcept
{
    return turn_ == rhs.turn_ ? 0 : ( turn_ < rhs.turn_ ? -1 : 1 );
}

::time_point script_time_point::to_native() const
{
    return ::time_point::from_turn( static_cast<int>( turn_ ) );
}

int script_time_point::second_of_minute() const
{
    return positive_mod( turn_, 60 );
}

int script_time_point::minute_of_hour() const
{
    return ::minute_of_hour<int>( to_native() );
}

int script_time_point::hour_of_day() const
{
    return ::hour_of_day<int>( to_native() );
}

bool script_time_point::is_day() const
{
    return ::is_day( world_, to_native() );
}

bool script_time_point::is_night() const
{
    return ::is_night( world_, to_native() );
}

bool script_time_point::is_dawn() const
{
    return ::is_dawn( world_, to_native() );
}

bool script_time_point::is_dusk() const
{
    return ::is_dusk( world_, to_native() );
}

script_time_point script_time_point::sunrise() const
{
    return from_native( ::sunrise( world_, to_native() ), world_ );
}

script_time_point script_time_point::sunset() const
{
    return from_native( ::sunset( world_, to_native() ), world_ );
}

std::string script_time_point::moon_phase() const
{
    return moon_phase_id( get_moon_phase( world_, to_native() ) );
}

std::string script_time_point::season() const
{
    return season_id( season_of_year( world_, to_native() ) );
}

std::string script_time_point::display() const
{
    return ::to_string( world_, to_native() );
}

std::string script_time_point::to_string() const
{
    return "TimePoint(" + std::to_string( turn_ ) + ")";
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
