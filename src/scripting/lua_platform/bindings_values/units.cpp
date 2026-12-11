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

namespace cata::lua_platform
{
namespace
{
struct unit_conversion {
    std::string_view name;
    long double factor;
    long double offset;
};

struct unit_kind_definition {
    std::string_view name;
    std::string_view canonical_unit;
    bool integral;
    const unit_conversion *conversions;
    std::size_t conversion_count;
};

constexpr std::array<unit_conversion, 2> angle_conversions = {{
        { "degree", 0.017453292519943295769L, 0.0L },
        { "radian", 1.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 3> energy_conversions = {{
        { "joule", 1000.0L, 0.0L },
        { "kilojoule", 1000000.0L, 0.0L },
        { "millijoule", 1.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 3> length_conversions = {{
        { "centimeter", 10.0L, 0.0L },
        { "meter", 1000.0L, 0.0L },
        { "millimeter", 1.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 3> mass_conversions = {{
        { "gram", 1000.0L, 0.0L },
        { "kilogram", 1000000.0L, 0.0L },
        { "milligram", 1.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 2> memory_conversions = {{
        { "kilobyte", 1.0L, 0.0L },
        { "megabyte", 1000.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 2> money_conversions = {{
        { "cent", 1.0L, 0.0L },
        { "dollar", 100.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 3> power_conversions = {{
        { "kilowatt", 1000000.0L, 0.0L },
        { "milliwatt", 1.0L, 0.0L },
        { "watt", 1000.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 1> sound_conversions = {{
        { "decibel", 1.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 1> specific_energy_conversions = {{
        { "joule_per_gram", 1.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 3> temperature_conversions = {{
        { "celsius", 1.0L, 273.15L },
        { "fahrenheit", 0.555555555555555555556L, 255.372222222222222222L },
        { "kelvin", 1.0L, 0.0L }
    }
};
constexpr std::array<unit_conversion, 2> volume_conversions = {{
        { "liter", 1000.0L, 0.0L },
        { "milliliter", 1.0L, 0.0L }
    }
};

const std::array<unit_kind_definition, 11> &unit_kind_definitions()
{
    static const std::array<unit_kind_definition, 11> definitions = {{
            {
                "angle", "radian", false,
                angle_conversions.data(), angle_conversions.size()
            },
            {
                "energy", "millijoule", true,
                energy_conversions.data(), energy_conversions.size()
            },
            {
                "length", "millimeter", true,
                length_conversions.data(), length_conversions.size()
            },
            {
                "mass", "milligram", true,
                mass_conversions.data(), mass_conversions.size()
            },
            {
                "memory", "kilobyte", true,
                memory_conversions.data(), memory_conversions.size()
            },
            {
                "money", "cent", true,
                money_conversions.data(), money_conversions.size()
            },
            {
                "power", "milliwatt", true,
                power_conversions.data(), power_conversions.size()
            },
            {
                "sound", "decibel", false,
                sound_conversions.data(), sound_conversions.size()
            },
            {
                "specific_energy", "joule_per_gram", false,
                specific_energy_conversions.data(), specific_energy_conversions.size()
            },
            {
                "temperature", "kelvin", false,
                temperature_conversions.data(), temperature_conversions.size()
            },
            {
                "volume", "milliliter", true,
                volume_conversions.data(), volume_conversions.size()
            }
        }
    };
    return definitions;
}

const unit_kind_definition *find_unit_kind( const std::string_view kind )
{
    const auto &definitions = unit_kind_definitions();
    const auto *const found = std::lower_bound(
                                  definitions.data(), definitions.data() + definitions.size(), kind,
    []( const unit_kind_definition & entry, const std::string_view key ) {
        return entry.name < key;
    } );
    return found != definitions.data() + definitions.size() && found->name == kind ? &*found : nullptr;
}

const unit_conversion *find_unit_conversion(
    const unit_kind_definition &kind, const std::string_view unit )
{
    const unit_conversion *begin = kind.conversions;
    const unit_conversion *end = begin + kind.conversion_count;
    const auto *const found = std::lower_bound(
                                  begin, end, unit,
    []( const unit_conversion & entry, const std::string_view key ) {
        return entry.name < key;
    } );
    return found != end && found->name == unit ? &*found : nullptr;
}

std::variant<std::int64_t, double> checked_canonical_value(
    const unit_kind_definition &kind, const long double value,
    const std::optional<std::pair<long double, long double>> &floating_error_bounds =
        std::nullopt )
{
    if( !std::isfinite( value ) ) {
        throw std::invalid_argument( "services.units values must be finite" );
    }
    if( kind.integral ) {
        const long double rounded = std::round( value );
        bool exactly_representable = value == rounded;
        if( floating_error_bounds ) {
            const long double lower =
                std::min( floating_error_bounds->first,
                          floating_error_bounds->second );
            const long double upper =
                std::max( floating_error_bounds->first,
                          floating_error_bounds->second );
            const long double first_integer = std::ceil( lower );
            const long double last_integer = std::floor( upper );
            exactly_representable =
                first_integer == last_integer && first_integer == rounded;
        }
        if( !exactly_representable ) {
            throw std::invalid_argument(
                "services.units value is not exactly representable in " +
                std::string( kind.canonical_unit ) );
        }
        if( rounded < static_cast<long double>( std::numeric_limits<std::int64_t>::min() ) ||
            rounded > static_cast<long double>( std::numeric_limits<std::int64_t>::max() ) ) {
            throw std::overflow_error( "services.units integral value is out of range" );
        }
        return static_cast<std::int64_t>( rounded );
    }
    const double result = static_cast<double>( value );
    if( !std::isfinite( result ) ) {
        throw std::overflow_error( "services.units floating-point value is out of range" );
    }
    return result;
}

std::int64_t checked_integral_conversion(
    const unit_conversion &conversion, const std::int64_t value )
{
    const std::int64_t factor =
        static_cast<std::int64_t>( conversion.factor );
    const std::int64_t offset =
        static_cast<std::int64_t>( conversion.offset );
    if( factor <= 0 ||
        static_cast<long double>( factor ) != conversion.factor ||
        static_cast<long double>( offset ) != conversion.offset ) {
        throw std::logic_error(
            "services.units integral conversion is not an integer transform" );
    }
    if( value > std::numeric_limits<std::int64_t>::max() / factor ||
        value < std::numeric_limits<std::int64_t>::min() / factor ) {
        throw std::overflow_error( "services.units integral value is out of range" );
    }
    const std::int64_t product = value * factor;
    if( ( offset > 0 &&
          product > std::numeric_limits<std::int64_t>::max() - offset ) ||
        ( offset < 0 &&
          product < std::numeric_limits<std::int64_t>::min() - offset ) ) {
        throw std::overflow_error( "services.units integral value is out of range" );
    }
    return product + offset;
}

const unit_kind_definition &require_same_unit_kind(
    const script_unit_value &lhs, const script_unit_value &rhs,
    const std::string_view operation )
{
    if( lhs.kind() != rhs.kind() ) {
        throw std::invalid_argument(
            "services.units cannot " + std::string( operation ) + " '" + lhs.kind() +
            "' and '" + rhs.kind() + "'" );
    }
    const unit_kind_definition *kind = find_unit_kind( lhs.kind() );
    if( kind == nullptr ) {
        throw std::runtime_error( "services.units value has an unknown kind" );
    }
    return *kind;
}

} // namespace

script_unit_value::script_unit_value(
    std::string kind, std::string canonical_unit,
    std::variant<std::int64_t, double> canonical )
    : kind_( std::move( kind ) ), canonical_unit_( std::move( canonical_unit ) ),
      canonical_( canonical )
{
}

script_unit_value script_unit_value::from(
    const std::string_view kind_name, const double value,
    const std::string_view unit_name )
{
    const unit_kind_definition *kind = find_unit_kind( kind_name );
    if( kind == nullptr ) {
        throw std::invalid_argument(
            "services.units.new received an unknown unit kind: " + std::string( kind_name ) );
    }
    const unit_conversion *conversion = find_unit_conversion( *kind, unit_name );
    if( conversion == nullptr ) {
        throw std::invalid_argument(
            "services.units.new received an unknown " + std::string( kind_name ) +
            " unit: " + std::string( unit_name ) );
    }
    const auto convert = [conversion]( const double input ) {
        return static_cast<long double>( input ) * conversion->factor +
               conversion->offset;
    };
    const long double canonical = convert( value );
    const std::pair<long double, long double> floating_error_bounds = {
        convert( std::nextafter(
        value, -std::numeric_limits<double>::infinity() ) ),
        convert( std::nextafter(
        value, std::numeric_limits<double>::infinity() ) )
    };
    return script_unit_value(
               std::string( kind->name ), std::string( kind->canonical_unit ),
               checked_canonical_value(
                   *kind, canonical, floating_error_bounds ) );
}

script_unit_value script_unit_value::from_integer(
    const std::string_view kind_name, const std::int64_t value,
    const std::string_view unit_name )
{
    const unit_kind_definition *kind = find_unit_kind( kind_name );
    if( kind == nullptr ) {
        throw std::invalid_argument(
            "services.units.new received an unknown unit kind: " +
            std::string( kind_name ) );
    }
    const unit_conversion *conversion =
        find_unit_conversion( *kind, unit_name );
    if( conversion == nullptr ) {
        throw std::invalid_argument(
            "services.units.new received an unknown " +
            std::string( kind_name ) + " unit: " +
            std::string( unit_name ) );
    }
    if( kind->integral ) {
        return script_unit_value(
                   std::string( kind->name ),
                   std::string( kind->canonical_unit ),
                   checked_integral_conversion( *conversion, value ) );
    }
    const long double canonical =
        static_cast<long double>( value ) * conversion->factor +
        conversion->offset;
    return script_unit_value(
               std::string( kind->name ),
               std::string( kind->canonical_unit ),
               checked_canonical_value( *kind, canonical ) );
}

script_unit_value script_unit_value::from_canonical_integer(
    const std::string_view kind_name, const std::string_view unit_name,
    const std::int64_t value )
{
    const unit_kind_definition *kind = find_unit_kind( kind_name );
    if( kind == nullptr || !kind->integral ||
        kind->canonical_unit != unit_name ) {
        throw std::invalid_argument(
            "services.serde received an invalid integral unit descriptor" );
    }
    return script_unit_value(
               std::string( kind->name ), std::string( kind->canonical_unit ),
               value );
}

script_unit_value script_unit_value::from_canonical_number(
    const std::string_view kind_name, const std::string_view unit_name,
    const double value )
{
    const unit_kind_definition *kind = find_unit_kind( kind_name );
    if( kind == nullptr || kind->integral ||
        kind->canonical_unit != unit_name ) {
        throw std::invalid_argument(
            "services.serde received an invalid floating-point unit descriptor" );
    }
    return script_unit_value(
               std::string( kind->name ), std::string( kind->canonical_unit ),
               checked_canonical_value( *kind, value ) );
}

const std::string &script_unit_value::kind() const noexcept
{
    return kind_;
}

const std::string &script_unit_value::canonical_unit() const noexcept
{
    return canonical_unit_;
}

bool script_unit_value::is_integral() const noexcept
{
    return std::holds_alternative<std::int64_t>( canonical_ );
}

std::int64_t script_unit_value::canonical_integer() const
{
    if( !is_integral() ) {
        throw std::logic_error( "services.units value does not use an integral canonical unit" );
    }
    return std::get<std::int64_t>( canonical_ );
}

double script_unit_value::canonical_number() const
{
    return static_cast<double>( canonical_wide() );
}

long double script_unit_value::canonical_wide() const
{
    return std::visit( []( const auto value ) {
        return static_cast<long double>( value );
    }, canonical_ );
}

double script_unit_value::value_as( const std::string_view unit_name ) const
{
    const unit_kind_definition *kind = find_unit_kind( kind_ );
    if( kind == nullptr ) {
        throw std::runtime_error( "services.units value has an unknown kind" );
    }
    const unit_conversion *conversion = find_unit_conversion( *kind, unit_name );
    if( conversion == nullptr ) {
        throw std::invalid_argument(
            "services.units.value received an unknown " + kind_ +
            " unit: " + std::string( unit_name ) );
    }
    return static_cast<double>(
               ( canonical_wide() - conversion->offset ) /
               conversion->factor );
}

script_unit_value script_unit_value::add( const script_unit_value &rhs ) const
{
    const unit_kind_definition &kind = require_same_unit_kind( *this, rhs, "add" );
    const long double sum =
        canonical_wide() + rhs.canonical_wide();
    return script_unit_value(
               kind_, canonical_unit_, checked_canonical_value( kind, sum ) );
}

script_unit_value script_unit_value::subtract( const script_unit_value &rhs ) const
{
    const unit_kind_definition &kind = require_same_unit_kind( *this, rhs, "subtract" );
    const long double difference =
        canonical_wide() - rhs.canonical_wide();
    return script_unit_value(
               kind_, canonical_unit_, checked_canonical_value( kind, difference ) );
}

script_unit_value script_unit_value::scale( const double factor ) const
{
    const unit_kind_definition *kind = find_unit_kind( kind_ );
    if( kind == nullptr ) {
        throw std::runtime_error( "services.units value has an unknown kind" );
    }
    if( !std::isfinite( factor ) ) {
        throw std::invalid_argument( "services.units scale factor must be finite" );
    }
    const long double product =
        canonical_wide() * factor;
    return script_unit_value(
               kind_, canonical_unit_, checked_canonical_value( *kind, product ) );
}

int script_unit_value::compare( const script_unit_value &rhs ) const
{
    require_same_unit_kind( *this, rhs, "compare" );
    if( canonical_ == rhs.canonical_ ) {
        return 0;
    }
    return canonical_wide() < rhs.canonical_wide() ? -1 : 1;
}

std::string script_unit_value::to_string() const
{
    std::ostringstream output;
    output << "Unit<" << kind_ << ">(";
    if( is_integral() ) {
        output << canonical_integer();
    } else {
        output << std::setprecision( 12 ) << canonical_number();
    }
    output << ' ' << canonical_unit_ << ')';
    return output.str();
}

const std::vector<std::string> &supported_script_unit_kinds()
{
    static const std::vector<std::string> result = [] {
        std::vector<std::string> values;
        values.reserve( unit_kind_definitions().size() );
        for( const unit_kind_definition &definition : unit_kind_definitions() )
        {
            values.emplace_back( definition.name );
        }
        return values;
    }();
    return result;
}

std::vector<std::string> supported_units_for_kind( const std::string_view kind_name )
{
    const unit_kind_definition *kind = find_unit_kind( kind_name );
    if( kind == nullptr ) {
        throw std::invalid_argument(
            "services.units.units received an unknown unit kind: " + std::string( kind_name ) );
    }
    std::vector<std::string> result;
    result.reserve( kind->conversion_count );
    for( std::size_t index = 0; index < kind->conversion_count; ++index ) {
        result.emplace_back( kind->conversions[index].name );
    }
    return result;
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
