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
#include "domains/npc/faction.h"
#include "scripting/lua_platform/lua_platform_bindings_coords.h"
#include "scripting/lua_platform/lua_platform_bindings_enums.h"
#include "scripting/lua_platform/lua_platform_bindings_serde.h"
#include "domains/systems/mod_manager.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_id.h"
#include "domains/game/worldfactory.h"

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
using namespace values_detail;


namespace
{

using id_validator = bool ( * )( std::string_view );

template<typename T>
bool valid_id( const std::string_view value )
{
    return string_id<T>( std::string( value ) ).is_valid();
}

template<>
bool valid_id<faction>( const std::string_view value )
{
    return npc_factions::is_valid( faction_id( std::string( value ) ) );
}

template<>
bool valid_id<MOD_INFORMATION>( const std::string_view )
{
    return false;
}

bool invalid_eoc_id( const std::string_view )
{
    return false;
}

struct id_kind_definition {
    std::string_view name;
    id_validator validate;
};

constexpr std::array<id_kind_definition, 132> k_id_kind_definitions = {{
        { "achievement", &valid_id<achievement> },
        { "activity", &valid_id<activity_type> },
        { "addiction", &valid_id<add_type> },
        { "ammo_effect", &valid_id<ammo_effect> },
        { "ammunition", &valid_id<ammunition_type> },
        { "anatomy", &valid_id<anatomy> },
        { "ascii_art", &valid_id<ascii_art> },
        { "attack_vector", &valid_id<attack_vector> },
        { "bash_damage_profile", &valid_id<bash_damage_profile> },
        { "bionic", &valid_id<bionic_data> },
        { "body_part", &valid_id<body_part_type> },
        { "bodygraph", &valid_id<bodygraph> },
        { "character_modifier", &valid_id<character_modifier> },
        { "climbing_aid", &valid_id<climbing_aid> },
        { "clothing_mod", &valid_id<clothing_mod> },
        { "connect_group", &valid_id<connect_group> },
        { "construction", &valid_id<construction> },
        { "construction_category", &valid_id<construction_category> },
        { "construction_group", &valid_id<construction_group> },
        { "crafting_category", &valid_id<crafting_category> },
        { "damage_info_order", &valid_id<damage_info_order> },
        { "damage_type", &valid_id<damage_type> },
        { "dimension", &valid_id<dimension_world> },
        { "dimension_region_layout", &valid_id<dimension_region_layout> },
        { "disease", &valid_id<disease_type> },
        { "effect", &valid_id<effect_type> },
        { "effect_on_condition", &invalid_eoc_id },
        { "emit", &valid_id<emit> },
        { "enchantment", &valid_id<enchantment> },
        { "end_screen", &valid_id<end_screen> },
        { "event_statistic", &valid_id<event_statistic> },
        { "event_transformation", &valid_id<event_transformation> },
        { "faction", &valid_id<faction> },
        { "faction_mission", &valid_id<faction_mission> },
        { "fault", &valid_id<fault> },
        { "fault_fix", &valid_id<fault_fix> },
        { "fault_group", &valid_id<fault_group> },
        { "field", &valid_id<field_type> },
        { "forest_biome_component", &valid_id<forest_biome_component> },
        { "forest_biome_mapgen", &valid_id<forest_biome_mapgen> },
        { "furniture", &valid_id<furn_t> },
        { "harvest", &valid_id<harvest_list> },
        { "harvest_drop_type", &valid_id<harvest_drop_type> },
        { "item", &valid_id<itype> },
        { "item_category", &valid_id<item_category> },
        { "item_group", &valid_id<Item_spawn_data> },
        { "json_flag", &valid_id<json_flag> },
        { "limb_score", &valid_id<limb_score> },
        { "magic_type", &valid_id<magic_type> },
        { "map_extra", &valid_id<map_extra> },
        { "map_extra_collection", &valid_id<map_extra_collection> },
        { "mapgen_palette", &valid_id<mapgen_palette> },
        { "martial_art", &valid_id<martialart> },
        { "martial_art_buff", &valid_id<ma_buff> },
        { "martial_art_technique", &valid_id<ma_technique> },
        { "material", &valid_id<material_type> },
        { "mission", &valid_id<mission_type> },
        { "mod", &valid_id<MOD_INFORMATION> },
        { "monster", &valid_id<mtype> },
        { "monster_faction", &valid_id<monfaction> },
        { "monster_flag", &valid_id<mon_flag> },
        { "monster_group", &valid_id<MonsterGroup> },
        { "mood_face", &valid_id<mood_face> },
        { "morale", &valid_id<morale_type_data> },
        { "move_mode", &valid_id<move_mode> },
        { "mutation", &valid_id<mutation_branch> },
        { "mutation_category", &valid_id<mutation_category_trait> },
        { "nested_mapgen", &valid_id<nested_mapgen> },
        { "npc_class", &valid_id<npc_class> },
        { "npc_template", &valid_id<npc_template> },
        { "option_slider", &valid_id<option_slider> },
        { "overmap_connection", &valid_id<overmap_connection> },
        { "overmap_location", &valid_id<overmap_location> },
        { "overmap_special", &valid_id<overmap_special> },
        { "overmap_terrain", &valid_id<oter_t> },
        { "overmap_terrain_type", &valid_id<oter_type_t> },
        { "overmap_vision", &valid_id<oter_vision> },
        { "postprocess_generator", &valid_id<pp_generator> },
        { "profession", &valid_id<profession> },
        { "profession_group", &valid_id<profession_group> },
        { "proficiency", &valid_id<proficiency> },
        { "proficiency_category", &valid_id<proficiency_category> },
        { "quality", &valid_id<quality> },
        { "recipe", &valid_id<recipe> },
        { "region_settings", &valid_id<region_settings> },
        { "region_settings_city", &valid_id<region_settings_city> },
        { "region_settings_forest", &valid_id<region_settings_forest> },
        { "region_settings_forest_mapgen", &valid_id<region_settings_forest_mapgen> },
        { "region_settings_forest_trail", &valid_id<region_settings_forest_trail> },
        { "region_settings_highway", &valid_id<region_settings_highway> },
        { "region_settings_lake", &valid_id<region_settings_lake> },
        { "region_settings_map_extras", &valid_id<region_settings_map_extras> },
        { "region_settings_ocean", &valid_id<region_settings_ocean> },
        { "region_settings_ravine", &valid_id<region_settings_ravine> },
        { "region_settings_river", &valid_id<region_settings_river> },
        { "region_settings_terrain_furniture", &valid_id<region_settings_terrain_furniture> },
        { "region_terrain_furniture", &valid_id<region_terrain_furniture> },
        { "relic_procgen", &valid_id<relic_procgen_data> },
        { "requirement", &valid_id<requirement_data> },
        { "scent", &valid_id<scent_type> },
        { "score", &valid_id<score> },
        { "shopkeeper_blacklist", &valid_id<shopkeeper_blacklist> },
        { "shopkeeper_consumption_rates", &valid_id<shopkeeper_cons_rates> },
        { "shopkeeper_whitelist", &valid_id<shopkeeper_whitelist> },
        { "skill", &valid_id<Skill> },
        { "skill_display_type", &valid_id<SkillDisplayType> },
        { "snippet", &valid_id<translation> },
        { "species", &valid_id<species_type> },
        { "speed_description", &valid_id<speed_description> },
        { "spell", &valid_id<spell_type> },
        { "start_location", &valid_id<start_location> },
        { "sub_body_part", &valid_id<sub_body_part_type> },
        { "terrain", &valid_id<ter_t> },
        { "terrain_furniture_transform", &valid_id<ter_furn_transform> },
        // CCB intentionally aliases character trait flags to json_flag.
        { "trait_flag", &valid_id<json_flag> },
        { "trait_group", &valid_id<Trait_group> },
        { "trap", &valid_id<trap> },
        { "update_mapgen", &valid_id<update_mapgen> },
        { "vehicle_group", &valid_id<VehicleGroup> },
        { "vehicle_palette", &valid_id<VehiclePalette> },
        { "vehicle_part", &valid_id<vpart_info> },
        { "vehicle_part_location", &valid_id<vpart_location> },
        { "vehicle_prototype", &valid_id<vehicle_prototype> },
        { "vitamin", &valid_id<vitamin> },
        { "weakpoint_set", &valid_id<weakpoints> },
        { "weapon_category", &valid_id<weapon_category> },
        { "weather_generator", &valid_id<weather_generator> },
        { "weather_type", &valid_id<weather_type> },
        { "widget", &valid_id<widget> },
        { "wound", &valid_id<wound_type> },
        { "wound_fix", &valid_id<wound_fix> },
        { "zone", &valid_id<zone_type> }
    }
};

const std::array<id_kind_definition, 132> &id_kind_definitions()
{
    return k_id_kind_definitions;
}

std::string null_value_to_string( const script_null_value & )
{
    return std::string{};
}

bool null_value_equal_to( const script_null_value &, const script_null_value & )
{
    return true;
}

bool game_id_equal_to( const script_game_id &lhs, const script_game_id &rhs )
{
    return lhs == rhs;
}

bool unit_value_equal_to( const script_unit_value &lhs, const script_unit_value &rhs )
{
    return lhs == rhs;
}

bool unit_value_less_than( const script_unit_value &lhs, const script_unit_value &rhs )
{
    return lhs.compare( rhs ) < 0;
}

bool unit_value_less_than_or_equal( const script_unit_value &lhs, const script_unit_value &rhs )
{
    return lhs.compare( rhs ) <= 0;
}

bool time_duration_equal_to( const script_time_duration &lhs, const script_time_duration &rhs )
{
    return lhs == rhs;
}

bool time_duration_less_than( const script_time_duration &lhs, const script_time_duration &rhs )
{
    return lhs.compare( rhs ) < 0;
}

bool time_duration_less_than_or_equal( const script_time_duration &lhs,
                                       const script_time_duration &rhs )
{
    return lhs.compare( rhs ) <= 0;
}

bool time_point_equal_to( const script_time_point &lhs, const script_time_point &rhs )
{
    return lhs == rhs;
}

bool time_point_less_than( const script_time_point &lhs, const script_time_point &rhs )
{
    return lhs.compare( rhs ) < 0;
}

bool time_point_less_than_or_equal( const script_time_point &lhs, const script_time_point &rhs )
{
    return lhs.compare( rhs ) <= 0;
}

script_time_duration time_point_difference( const script_time_point &lhs,
        const script_time_point &rhs )
{
    return lhs.difference( rhs );
}

script_time_point time_point_subtract( const script_time_point &lhs,
                                       const script_time_duration &rhs )
{
    return lhs.subtract( rhs );
}

void register_types_service_table(
    sol::state &lua, sol::table &services, const std::function<void()> &require_values )
{
    sol::table types = lua.create_table();
    types["null"] = script_null_value{};
    types.set_function(
        "id",
    [require_values]( const std::string & kind, const std::string & value ) {
        require_values();
        return script_game_id( kind, value );
    } );
    types.set_function( "id_kinds", [require_values]( sol::this_state lua_state ) {
        require_values();
        sol::state_view state( lua_state );
        sol::table result = state.create_table();
        const std::vector<std::string> &kinds = supported_game_id_kinds();
        for( std::size_t index = 0; index < kinds.size(); ++index ) {
            result[index + 1] = kinds[index];
        }
        return result;
    } );
    services["types"] = std::move( types );
}

void register_units_service_table(
    sol::state &lua, sol::table &services, const std::function<void()> &require_values )
{
    sol::table units = lua.create_table();
    units.set_function(
        "new",
        [require_values]( const std::string_view kind, const sol::object & value,
    const std::string_view unit ) {
        require_values();
        if( value.get_type() != sol::type::number ) {
            throw std::invalid_argument(
                "services.units.new value must be a number" );
        }
        if( value.is<lua_Integer>() ) {
            return script_unit_value::from_integer(
                       kind,
                       static_cast<std::int64_t>(
                           value.as<lua_Integer>() ),
                       unit );
        }
        return script_unit_value::from(
                   kind, value.as<double>(), unit );
    } );
    units.set_function( "kinds", [require_values]( sol::this_state lua_state ) {
        require_values();
        sol::state_view state( lua_state );
        sol::table result = state.create_table();
        const std::vector<std::string> &kinds = supported_script_unit_kinds();
        for( std::size_t index = 0; index < kinds.size(); ++index ) {
            result[index + 1] = kinds[index];
        }
        return result;
    } );
    units.set_function(
        "units",
    [require_values]( sol::this_state lua_state, const std::string_view kind ) {
        require_values();
        sol::state_view state( lua_state );
        sol::table result = state.create_table();
        const std::vector<std::string> names = supported_units_for_kind( kind );
        for( std::size_t index = 0; index < names.size(); ++index ) {
            result[index + 1] = names[index];
        }
        return result;
    } );
    services["units"] = std::move( units );
}

void register_time_service_table(
    sol::state &lua, sol::table &services, const std::function<void()> &require_values,
    const std::function<::time_point()> &current_time )
{
    sol::table time = lua.create_table();
    time.set_function(
        "duration",
    [require_values]( const std::int64_t value, const std::string_view unit ) {
        require_values();
        return script_time_duration::from( value, unit );
    } );
    time.set_function(
        "duration_from_turns",
    [require_values]( const double turns ) {
        require_values();
        // Match native time_duration::from_turns(double) for representable
        // results, without invoking undefined float-to-int conversion.
        const std::int64_t whole_turns = checked_turn_count(
                                             std::trunc( turns ), "duration_from_turns" );
        return script_time_duration::from( whole_turns, "turn" );
    } );
    time.set_function( "point", [require_values]( const std::int64_t turn ) {
        require_values();
        return script_time_point::from_turn( turn );
    } );
    time.set_function( "now", [require_values, current_time]() {
        require_values();
        return script_time_point::from_native(
                   current_time ? current_time() : calendar::turn_zero );
    } );
    time.set_function( "turn_zero", [require_values]() {
        require_values();
        return script_time_point::from_native( calendar::turn_zero );
    } );
    time.set_function( "infinite_duration", [require_values]() {
        require_values();
        return script_time_duration::from_native( calendar::INDEFINITELY_LONG_DURATION );
    } );
    time.set_function( "before_time_starts", [require_values]() {
        require_values();
        return script_time_point::from_native(
                   calendar::before_time_starts );
    } );
    services["time"] = std::move( time );
}

const id_kind_definition *find_id_kind( const std::string_view kind )
{
    const auto &definitions = id_kind_definitions();
    const auto *const found = std::lower_bound(
                                  definitions.data(), definitions.data() + definitions.size(), kind,
    []( const id_kind_definition & entry, const std::string_view key ) {
        return entry.name < key;
    } );
    return found != definitions.data() + definitions.size() && found->name == kind ? &*found : nullptr;
}

void validate_id_text( const std::string_view value )
{
    if( value.size() > 256 ) {
        throw std::invalid_argument( "services.types.id value exceeds 256 bytes" );
    }
    if( std::any_of( value.begin(), value.end(), []( const unsigned char ch ) {
    return ch < 0x20U || ch == 0x7fU;
} ) ) {
        throw std::invalid_argument(
            "services.types.id value cannot contain control characters" );
    }
}

} // namespace

script_game_id::script_game_id( std::string kind, std::string value )
    : kind_( std::move( kind ) ), value_( std::move( value ) )
{
    if( !is_supported_game_id_kind( kind_ ) ) {
        throw std::invalid_argument( "services.types.id received an unknown id kind: " + kind_ );
    }
    validate_id_text( value_ );
}

const std::string &script_game_id::kind() const noexcept
{
    return kind_;
}

const std::string &script_game_id::value() const noexcept
{
    return value_;
}

bool script_game_id::is_null() const noexcept
{
    return value_.empty();
}

bool script_game_id::is_valid() const
{
    const id_kind_definition *definition = find_id_kind( kind_ );
    return definition != nullptr && !value_.empty() && definition->validate( value_ );
}

bool script_game_id::is_valid( const ccb::sim::WorldRuntime *const world ) const
{
    if( kind_ == "mod" ) {
        return world != nullptr && world->worlds() != nullptr && !value_.empty() &&
               world->worlds()->get_mod_manager().has_mod( mod_id( value_ ) );
    }
    if( kind_ == "faction" ) {
        if( value_.empty() ) {
            return false;
        }
        if( world != nullptr && world->factions() != nullptr ) {
            return world->factions()->is_valid( faction_id( value_ ) ) ||
                   npc_factions::is_valid( faction_id( value_ ) );
        }
        return is_valid();
    }
    return is_valid();
}

std::string script_game_id::to_string() const
{
    return "GameId<" + kind_ + ">(" + value_ + ")";
}

const std::vector<std::string> &supported_game_id_kinds()
{
    static const std::vector<std::string> result = [] {
        std::vector<std::string> values;
        values.reserve( id_kind_definitions().size() );
        for( const id_kind_definition &definition : id_kind_definitions() )
        {
            values.emplace_back( definition.name );
        }
        return values;
    }();
    return result;
}

bool is_supported_game_id_kind( const std::string_view kind )
{
    return find_id_kind( kind ) != nullptr;
}

void install_value_type_api(
    sol::state &lua, sol::table &services, std::function<void()> require_values,
    std::function<::time_point()> current_time,
    std::function<ccb::sim::WorldRuntime *()> world_runtime )
{
    lua.new_usertype<script_null_value>(
        "NullValue", sol::no_constructor,
        sol::meta_function::to_string, &null_value_to_string,
        sol::meta_function::equal_to, &null_value_equal_to );
    lua.new_usertype<script_game_id>(
        "GameId", sol::no_constructor,
        "kind", sol::property( &script_game_id::kind ),
        "value", sol::property( &script_game_id::value ),
        "is_null", &script_game_id::is_null,
        "is_valid", [world_runtime = std::move( world_runtime )]( const script_game_id & self ) {
            return self.is_valid( world_runtime ? world_runtime() : nullptr );
        },
        sol::meta_function::to_string, &script_game_id::to_string,
        sol::meta_function::equal_to, &game_id_equal_to );

    lua.new_usertype<script_unit_value>(
        "UnitValue", sol::no_constructor,
        "kind", sol::property( &script_unit_value::kind ),
        "canonical_unit", sol::property( &script_unit_value::canonical_unit ),
        "is_integral", &script_unit_value::is_integral,
        "value", &script_unit_value::value_as,
        "add", &script_unit_value::add,
        "subtract", &script_unit_value::subtract,
        "scale", &script_unit_value::scale,
        "compare", &script_unit_value::compare,
        sol::meta_function::to_string, &script_unit_value::to_string,
        sol::meta_function::equal_to, &unit_value_equal_to,
        sol::meta_function::addition, &script_unit_value::add,
        sol::meta_function::subtraction, &script_unit_value::subtract,
        sol::meta_function::less_than, &unit_value_less_than,
        sol::meta_function::less_than_or_equal_to, &unit_value_less_than_or_equal );

    register_types_service_table( lua, services, require_values );
    register_units_service_table( lua, services, require_values );

    lua.new_usertype<script_time_duration>(
        "TimeDuration", sol::no_constructor,
        "turns", sol::property( &script_time_duration::turns ),
        "value", &script_time_duration::value_as,
        "display", &script_time_duration::display,
        "compare", &script_time_duration::compare,
        "scale", &script_time_duration::scale,
        "divide", &script_time_duration::divide,
        sol::meta_function::to_string, &script_time_duration::to_string,
        sol::meta_function::equal_to, &time_duration_equal_to,
        sol::meta_function::less_than, &time_duration_less_than,
        sol::meta_function::less_than_or_equal_to, &time_duration_less_than_or_equal,
        sol::meta_function::addition, &script_time_duration::add,
        sol::meta_function::subtraction, &script_time_duration::subtract,
        sol::meta_function::multiplication, &script_time_duration::scale,
        sol::meta_function::division, &script_time_duration::divide,
        sol::meta_function::unary_minus, &script_time_duration::negate );

    lua.new_usertype<script_time_point>(
        "TimePoint", sol::no_constructor,
        "turn", sol::property( &script_time_point::turn ),
        "second_of_minute", &script_time_point::second_of_minute,
        "minute_of_hour", &script_time_point::minute_of_hour,
        "hour_of_day", &script_time_point::hour_of_day,
        "is_day", &script_time_point::is_day,
        "is_night", &script_time_point::is_night,
        "is_dawn", &script_time_point::is_dawn,
        "is_dusk", &script_time_point::is_dusk,
        "sunrise", &script_time_point::sunrise,
        "sunset", &script_time_point::sunset,
        "moon_phase", &script_time_point::moon_phase,
        "season", &script_time_point::season,
        "display", &script_time_point::display,
        "compare", &script_time_point::compare,
        sol::meta_function::to_string, &script_time_point::to_string,
        sol::meta_function::equal_to, &time_point_equal_to,
        sol::meta_function::less_than, &time_point_less_than,
        sol::meta_function::less_than_or_equal_to, &time_point_less_than_or_equal,
        sol::meta_function::addition, &script_time_point::add,
        sol::meta_function::subtraction,
        sol::overload( &time_point_difference, &time_point_subtract ) );

    register_time_service_table( lua, services, require_values, current_time );

    install_enum_value_api( lua, services, require_values );
    install_coordinate_value_api( lua, services, require_values );
    install_serde_api( lua, services, std::move( require_values ) );
}

} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
