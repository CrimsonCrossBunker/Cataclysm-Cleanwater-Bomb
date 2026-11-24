#include "lua_platform_runtime.h"
#include "lua_platform_runtime_internal.h"
#include "lua_platform_content_text.h"
#include "scripting/lua_platform/runtime/transaction_impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <character_id.h>
#include <clone_ptr.h>
#include <common_types.h>
#include <damage.h>
#include <enums.h>
#include <flat_set.h>
#include <iexamine.h>
#include <item_uid.h>
#include <mapgen_primitives.h>
#include <math_parser_diag_value.h>
#include <monster_uid.h>
#include <overmap_ui.h>
#include <vehicle_uid.h>
#include <weighted_list.h>
#include <exception>
#include <initializer_list>
#include <list>

class event_transformation;
enum class cata_variant_type : int;
struct const_dialogue;

namespace cata::lua_platform::detail
{
struct event_statistic_snapshot;
struct event_transformation_snapshot;
}  // namespace cata::lua_platform::detail

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
extern "C" {
#include <lua.h>
}
#include <limits>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>

#include "achievement.h"
#include "addiction.h"
#include "ascii_art.h"
#include "bodypart.h"
#include "cached_options.h"
#include "calendar.h"
#include "catacharset.h"
#include "character_modifier.h"
#include "climbing.h"
#include "clothing_mod.h"
#include "color.h"
#include "construction.h"
#include "construction_category.h"
#include "construction_group.h"
#include "coordinates.h"
#include "creature.h"
#include "enum_conversions.h"
#include "event.h"
#include "event_field_transformations.h"
#include "explosion_light.h"
#include "fault.h"
#include "field_type.h"
#include "gates.h"
#include "generic_factory.h"
#include "harvest.h"
#include "hsv_color.h"
#include "iexamine_actors.h"
#include "init.h"
#include "item.h"
#include "item_group.h"
#include "json.h"
#include "lua_platform_bindings_values.h"
#include "lua_platform_content.h"
#include "lua_platform_content_character.h"
#include "lua_platform_content_creatures.h"
#include "lua_platform_content_items.h"
#include "lua_platform_content_presentation.h"
#include "lua_platform_content_worldgen.h"
#include "lua_platform_handle.h"
#include "lua_platform_state.h"
#include "lua_platform_world_content.h"
#include "magic_enchantment.h"
#include "magic_ter_furn_transform.h"
#include "map_accessories.h"
#include "map_extras.h"
#include "map_scale_constants.h"
#include "mapdata.h"
#include "mapgen_post_process.h"
#include "martialarts.h"
#include "mod_tileset.h"
#include "mod_tracker.h"
#include "mongroup.h"
#include "mood_face.h"
#include "mutation.h"
#include "omdata.h"
#include "output.h"
#include "overmap_connection.h"
#include "overmap_location.h"
#include "profession.h"
#include "regional_settings.h"
#include "relic.h"
#include "requirements.h"
#include "scenario.h"
#include "shop_cons_rate.h"
#include "speed_description.h"
#include "start_location.h"
#include "translation.h"
#include "trap.h"
#include "type_id.h"
#include "units.h"
#include "veh_type.h"
#include "vehicle_group.h"
#include "vehicle_palette.h"
#include "vehicle_part_location.h"
#include "weather_gen.h"
#include "weather_type.h"

namespace cata::lua_platform
{

using detail::callback_scope;
using detail::dispatch_lifecycle;
using detail::invoke_enchantment_condition_handler;
using detail::invoke_enchantment_number_handler;
using detail::invoke_mission_condition_handler;
using detail::invoke_mission_deadline_handler;
using detail::invoke_mission_phase_handler;
using detail::invoke_mission_place_handler;
using detail::invoke_mutation_condition_handler;
using detail::invoke_spell_condition_handler;
using detail::invoke_spell_effect_handler;
using detail::invoke_spell_stat_handler;
using detail::invoke_widget_condition_handler;
using detail::invoke_widget_custom_handler;
using detail::platform_callback_payload;
using detail::platform_callback_talker_to_lua;
using detail::platform_event_dispatch_scope;
using detail::platform_talker_to_lua;
using detail::report_callback_error;
using detail::require_live_runtime;
using detail::runtime_callback_is_active;
using detail::widget_custom_handler_result;

namespace
{

using persistent_state = cata::lua_platform::script_persistent_state;
using persistent_value = cata::lua_platform::script_persistent_value;


using namespace runtime_detail;

struct terrain_transform_definition_handle {
    std::shared_ptr<terrain_transform_definition_data> definition;
    std::shared_ptr<owner_token> token;

    static std::vector<std::string> string_array( const sol::table &options,
            const std::string &key ) {
        const sol::optional<sol::table> values =
            options.get<sol::optional<sol::table>>( key );
        if( !values ) {
            return {};
        }
        const std::size_t count = require_dense_array(
                                      *values, "terrain transform " + key, 0, 1024 );
        std::vector<std::string> result;
        result.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const sol::object value = values->raw_get<sol::object>( index );
            if( !value.is<std::string>() ) {
                throw std::runtime_error( "terrain transform " + key +
                                          " must contain strings" );
            }
            result.push_back( value.as<std::string>() );
        }
        return result;
    }

    terrain_transform_definition_handle &rule( const std::string &kind,
            const sol::table &options ) {
        require_building_handle( token, *definition, "terrain transform" );
        if( definition->rules.size() >= 4096 ) {
            throw std::runtime_error( "terrain transform exceeds the Platform rule limit" );
        }
        terrain_transform_rule_definition_data value;
        value.kind = kind;
        value.inputs = string_array( options, "inputs" );
        value.flags = string_array( options, "flags" );
        const std::vector<std::string> optional_ids = string_array( options, "optional_ids" );
        value.optional_ids.insert( optional_ids.begin(), optional_ids.end() );
        value.message = detail::read_singular_text( options["message"], {}, "terrain transform message" );
        value.message_good = options.get_or( "message_good", true );
        const sol::optional<sol::table> results =
            options.get<sol::optional<sol::table>>( "results" );
        if( !results ) {
            throw std::runtime_error( "terrain transform rule requires results" );
        }
        parse_weighted_table_entries(
            *results, "terrain transform results", value.results );
        definition->rules.push_back( std::move( value ) );
        return *this;
    }

    terrain_transform_definition_handle &terrain( const sol::table &options ) {
        return rule( "terrain", options );
    }

    terrain_transform_definition_handle &furniture( const sol::table &options ) {
        return rule( "furniture", options );
    }

    terrain_transform_definition_handle &field( const sol::table &options ) {
        return rule( "field", options );
    }

    terrain_transform_definition_handle &trap( const sol::table &options ) {
        return rule( "trap", options );
    }

    std::string id() const {
        require_readable_handle( token, *definition, "terrain transform" );
        return definition->id;
    }
};

struct post_process_generator_definition_handle {
    std::shared_ptr<post_process_generator_definition_data> definition;
    std::shared_ptr<owner_token> token;

    post_process_generator_definition_handle &stage( const std::string &kind,
            const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "post-process generator" );
        if( definition->stages.size() >= 1024 ) {
            throw std::runtime_error(
                "post-process generator exceeds the Platform stage limit" );
        }
        post_process_stage_definition_data value;
        value.kind = kind;
        if( options ) {
            value.attempts = options->get_or<std::int64_t>( "attempts", 0 );
            value.chance = options->get_or<std::int64_t>( "chance", 0 );
            value.min_intensity = options->get_or<std::int64_t>( "min_intensity", 0 );
            value.max_intensity = options->get_or<std::int64_t>( "max_intensity", 0 );
            value.scaling_days_start =
                options->get_or<std::int64_t>( "scaling_days_start", 0 );
            value.scaling_days_end =
                options->get_or<std::int64_t>( "scaling_days_end", 0 );
            value.scope = options->get_or( "scope", std::string( "omt" ) );
        }
        definition->stages.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "post-process generator" );
        return definition->id;
    }
};

struct scenario_definition_handle {
    std::shared_ptr<scenario_definition_data> definition;
    std::shared_ptr<owner_token> token;

    scenario_definition_handle &location( const std::string &id ) {
        require_building_handle( token, *definition, "scenario" );
        if( id.empty() ) {
            throw std::runtime_error( "scenario location id cannot be empty" );
        }
        definition->locations.push_back( id );
        definition->has_locations = true;
        return *this;
    }

    scenario_definition_handle &profession( const std::string &id ) {
        require_building_handle( token, *definition, "scenario" );
        if( id.empty() ) {
            throw std::runtime_error( "scenario profession id cannot be empty" );
        }
        definition->professions.push_back( id );
        definition->has_professions = true;
        return *this;
    }

    scenario_definition_handle &allowed_trait( const std::string &id ) {
        require_building_handle( token, *definition, "scenario" );
        if( id.empty() ) {
            throw std::runtime_error( "scenario trait id cannot be empty" );
        }
        definition->allowed_traits.push_back( id );
        definition->has_allowed_traits = true;
        return *this;
    }

    scenario_definition_handle &forced_trait( const std::string &id ) {
        require_building_handle( token, *definition, "scenario" );
        if( id.empty() ) {
            throw std::runtime_error( "scenario trait id cannot be empty" );
        }
        definition->forced_traits.push_back( id );
        definition->has_forced_traits = true;
        return *this;
    }

    scenario_definition_handle &forbidden_trait( const std::string &id ) {
        require_building_handle( token, *definition, "scenario" );
        if( id.empty() ) {
            throw std::runtime_error( "scenario trait id cannot be empty" );
        }
        definition->forbidden_traits.push_back( id );
        definition->has_forbidden_traits = true;
        return *this;
    }

    scenario_definition_handle &flag( const std::string &name ) {
        require_building_handle( token, *definition, "scenario" );
        if( name.empty() ) {
            throw std::runtime_error( "scenario flag cannot be empty" );
        }
        definition->flags.push_back( name );
        definition->has_flags = true;
        return *this;
    }

    scenario_definition_handle &requirement( const std::string &id ) {
        require_building_handle( token, *definition, "scenario" );
        if( id.empty() ) {
            throw std::runtime_error( "scenario requirement id cannot be empty" );
        }
        definition->requirement = id;
        return *this;
    }

    scenario_definition_handle &on_start( const std::string &handler_id ) {
        require_building_handle( token, *definition, "scenario" );
        if( handler_id.empty() ) {
            throw std::runtime_error(
                "scenario start handler id cannot be empty" );
        }
        definition->start_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "scenario" );
        return definition->id;
    }
};

struct vehicle_color_palette_definition_handle {
    std::shared_ptr<vehicle_color_palette_definition_data> definition;
    std::shared_ptr<owner_token> token;

    vehicle_color_palette_definition_handle &group( const sol::table &fuzzy_ids,
            const sol::table &colors ) {
        require_building_handle( token, *definition, "vehicle color palette" );
        const std::size_t fuzzy_count = require_dense_array(
                                            fuzzy_ids, "vehicle color palette fuzzy ids", 1, 4096 );
        const std::size_t color_count = require_dense_array(
                                            colors, "vehicle color palette colors", 1, 4096 );
        if( color_count == 0 ) {
            throw std::runtime_error(
                "vehicle color palette groups require at least one color" );
        }
        vehicle_color_palette_group_data group;
        for( std::size_t index = 1; index <= fuzzy_count; ++index ) {
            const std::string fuzzy = fuzzy_ids.raw_get<std::string>( index );
            if( fuzzy.empty() ) {
                throw std::runtime_error(
                    "vehicle color palette fuzzy ids cannot be empty" );
            }
            group.fuzzy_ids.push_back( fuzzy );
        }
        for( std::size_t index = 1; index <= color_count; ++index ) {
            const sol::table entry = colors.raw_get<sol::table>( index );
            require_dense_array( entry, "vehicle color palette color entry", 2, 2 );
            const std::string name = entry.raw_get<std::string>( 1 );
            const std::int64_t weight = entry.raw_get<std::int64_t>( 2 );
            if( name.empty() || weight <= 0 ) {
                throw std::runtime_error(
                    "vehicle color palette colors require a name and a positive weight" );
            }
            group.colors.emplace_back( name, weight );
        }
        definition->groups.push_back( std::move( group ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "vehicle color palette" );
        return definition->id;
    }
};

struct monster_group_definition_handle {
    std::shared_ptr<monster_group_definition_data> definition;
    std::shared_ptr<owner_token> token;

    void entry( monster_group_entry_definition_data value, const sol::optional<sol::table> &options ) {
        if( options ) {
            if( const auto starts = options->get<sol::optional<script_time_duration>>( "starts" ) ) {
                value.starts = starts->to_native();
            }
            if( const auto ends = options->get<sol::optional<script_time_duration>>( "ends" ) ) {
                value.ends = ends->to_native();
            }
            if( const auto event = options->get<sol::optional<std::string>>( "event" ) ) {
                const auto parsed = io::string_to_enum_optional<holiday>( *event );
                if( !parsed ) {
                    throw std::runtime_error( "unknown monster group holiday '" + *event + "'" );
                }
                value.event = *parsed;
            }
            if( const auto conditions = options->get<sol::optional<sol::table>>( "conditions" ) ) {
                const std::size_t count = require_dense_array(
                                              *conditions, "monster group spawn conditions", 0, 1024 );
                for( std::size_t i = 1; i <= count; ++i ) {
                    value.conditions.push_back( conditions->raw_get<std::string>( i ) );
                }
            }
            if( const auto ammo = options->get<sol::optional<sol::table>>( "ammo" ) ) {
                const std::size_t count = require_dense_array( *ammo, "monster group spawn ammo", 0, 1024 );
                for( std::size_t i = 1; i <= count; ++i ) {
                    const sol::table item = ammo->raw_get<sol::table>( i );
                    const std::string id = item.get<std::string>( "id" );
                    const std::int64_t minimum = item.get<std::int64_t>( "minimum" );
                    const std::int64_t maximum = item.get_or( "maximum", minimum );
                    if( id.empty() || minimum < 0 || maximum < minimum ||
                        maximum > std::numeric_limits<int16_t>::max() ) {
                        throw std::runtime_error( "invalid monster group spawn ammo range" );
                    }
                    value.data.ammo.emplace( itype_id( id ), jmapgen_int( static_cast<int>( minimum ),
                            static_cast<int>( maximum ) ) );
                }
            }
            value.resolve_after_finalization = options->get_or( "resolve_after_finalization", false );
        }
        definition->entries.push_back( std::move( value ) );
    }

    monster_group_definition_handle &monster( const std::string &id,
            std::int64_t weight, std::int64_t cost,
            std::int64_t pack_minimum, std::int64_t pack_maximum,
            const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "monster group" );
        validate_monster_group_entry( id, weight, cost, pack_minimum, pack_maximum );
        entry( monster_group_entry_definition_data{
            id, std::string(), weight, cost, pack_minimum, pack_maximum
        }, options );
        return *this;
    }

    monster_group_definition_handle &group( const std::string &id,
                                            std::int64_t weight, std::int64_t cost,
                                            std::int64_t pack_minimum, std::int64_t pack_maximum,
                                            const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "monster group" );
        validate_monster_group_entry( id, weight, cost, pack_minimum, pack_maximum );
        entry( monster_group_entry_definition_data{
            std::string(), id, weight, cost, pack_minimum, pack_maximum
        }, options );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "monster group" );
        return definition->id;
    }
};

struct overmap_connection_definition_handle {
    std::shared_ptr<overmap_connection_definition_data> definition;
    std::shared_ptr<owner_token> token;

    overmap_connection_definition_handle &subtype( const std::string &terrain,
            std::int64_t basic_cost, const sol::table &locations,
            bool orthogonal, bool perpendicular_crossing ) {
        require_building_handle( token, *definition, "overmap connection" );
        if( terrain.empty() || basic_cost < 0 ) {
            throw std::runtime_error(
                "overmap connection subtypes require a terrain and a "
                "non-negative basic cost" );
        }
        const std::size_t location_count = require_dense_array(
                                               locations, "overmap connection subtype locations", 0, 4096 );
        overmap_connection_subtype_definition_data subtype;
        subtype.terrain = terrain;
        subtype.basic_cost = basic_cost;
        subtype.orthogonal = orthogonal;
        subtype.perpendicular_crossing = perpendicular_crossing;
        for( std::size_t index = 1; index <= location_count; ++index ) {
            const std::string location = locations.raw_get<std::string>( index );
            if( location.empty() ) {
                throw std::runtime_error(
                    "overmap connection subtype locations cannot be empty" );
            }
            subtype.locations.push_back( location );
        }
        definition->subtypes.push_back( std::move( subtype ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "overmap connection" );
        return definition->id;
    }
};

struct speed_description_definition_handle {
    std::shared_ptr<speed_description_definition_data> definition;
    std::shared_ptr<owner_token> token;

    speed_description_definition_handle &value( const double threshold,
            const sol::table &descriptions ) {
        require_building_handle( token, *definition, "speed description" );
        if( !std::isfinite( threshold ) || threshold < 0.0 ) {
            throw std::runtime_error(
                "speed-description threshold must be finite and non-negative" );
        }
        speed_description_value_data entry;
        entry.threshold = threshold;
        const std::size_t count = require_dense_array(
                                      descriptions, "speed descriptions", 1, 128 );
        entry.descriptions.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const std::string description = descriptions.raw_get<std::string>( index );
            if( description.empty() ) {
                throw std::runtime_error( "speed description text cannot be empty" );
            }
            entry.descriptions.push_back( description );
        }
        definition->values.push_back( std::move( entry ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "speed description" );
        return definition->id;
    }
};

struct harvest_drop_type_definition_handle {
    std::shared_ptr<harvest_drop_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    harvest_drop_type_definition_handle &skill( const std::string &id ) {
        require_building_handle( token, *definition, "harvest drop type" );
        if( id.empty() ) {
            throw std::runtime_error( "harvest-drop skill id cannot be empty" );
        }
        definition->skills.push_back( id );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "harvest drop type" );
        return definition->id;
    }
};

struct harvest_definition_handle {
        std::shared_ptr<harvest_definition_data> definition;
        std::shared_ptr<owner_token> token;

        harvest_definition_handle &drop( const sol::table &options ) {
            require_building_handle( token, *definition, "harvest" );
            harvest_entry_definition_data entry;
            entry.output = options.get_or( "output", std::string() );
            entry.category = options.get_or( "category", std::string() );
            entry.base_minimum = options.get_or( "base_minimum", 1.0 );
            entry.base_maximum = options.get_or( "base_maximum", entry.base_minimum );
            entry.skill_minimum = options.get_or( "skill_minimum", 0.0 );
            entry.skill_maximum = options.get_or( "skill_maximum", entry.skill_minimum );
            entry.maximum = options.get_or<std::int64_t>( "maximum", 1000 );
            entry.mass_ratio = options.get_or( "mass_ratio", 0.0 );
            if( entry.output.empty() || std::any_of(
                    definition->entries.begin(), definition->entries.end(),
            [&entry]( const harvest_entry_definition_data & existing ) {
            return existing.output == entry.output;
        } ) ) {
                throw std::runtime_error( "harvest drop needs a unique non-empty output id" );
            }
            definition->entries.push_back( std::move( entry ) );
            return *this;
        }

        harvest_definition_handle &item_flag( const std::string &output,
                                              const std::string &flag ) {
            require_building_handle( token, *definition, "harvest" );
            harvest_entry_definition_data &entry = require_drop( output );
            if( flag.empty() ) {
                throw std::runtime_error( "harvest item flag cannot be empty" );
            }
            entry.flags.insert( flag );
            return *this;
        }

        harvest_definition_handle &item_fault( const std::string &output,
                                               const std::string &fault ) {
            require_building_handle( token, *definition, "harvest" );
            harvest_entry_definition_data &entry = require_drop( output );
            if( fault.empty() ) {
                throw std::runtime_error( "harvest item fault cannot be empty" );
            }
            entry.faults.insert( fault );
            return *this;
        }

        std::string id() const {
            require_readable_handle( token, *definition, "harvest" );
            return definition->id;
        }

    private:
        harvest_entry_definition_data &require_drop( const std::string &output ) {
            const auto found = std::find_if(
                                   definition->entries.rbegin(), definition->entries.rend(),
            [&output]( const harvest_entry_definition_data & entry ) {
                return entry.output == output;
            } );
            if( found == definition->entries.rend() ) {
                throw std::runtime_error(
                    "harvest item metadata requires an output staged earlier on this definition" );
            }
            return *found;
        }
};

struct construction_category_definition_handle {
    std::shared_ptr<construction_category_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "construction category" );
        return definition->id;
    }
};

struct construction_group_definition_handle {
    std::shared_ptr<construction_group_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "construction group" );
        return definition->id;
    }
};

struct vehicle_part_location_definition_handle {
    std::shared_ptr<vehicle_part_location_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "vehicle part location" );
        return definition->id;
    }
};

struct mood_face_definition_handle {
    std::shared_ptr<mood_face_definition_data> definition;
    std::shared_ptr<owner_token> token;

    mood_face_definition_handle &value( const std::int64_t score,
                                        const std::string &face ) {
        require_building_handle( token, *definition, "mood face" );
        if( score < std::numeric_limits<int>::min() ||
            score > std::numeric_limits<int>::max() || face.empty() ) {
            throw std::runtime_error( "mood-face value is outside the native range" );
        }
        definition->values.push_back( { score, face } );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "mood face" );
        return definition->id;
    }
};

struct damage_info_order_definition_handle {
    std::shared_ptr<damage_info_order_definition_data> definition;
    std::shared_ptr<owner_token> token;

    damage_info_order_definition_handle &section( const std::string &section,
            const std::int64_t order, const bool show_type ) {
        require_building_handle( token, *definition, "damage info order" );
        static const std::set<std::string> supported = {
            "bionic", "protection", "pet_protection", "melee", "ablative"
        };
        if( supported.count( section ) == 0 ||
            order < std::numeric_limits<int>::min() ||
            order > std::numeric_limits<int>::max() ) {
            throw std::runtime_error( "damage-info section is unknown or outside the native range" );
        }
        const auto duplicate = std::find_if(
                                   definition->sections.begin(), definition->sections.end(),
        [&section]( const damage_info_order_section_definition_data & value ) {
            return value.section == section;
        } );
        if( duplicate != definition->sections.end() ) {
            throw std::runtime_error( "damage-info section is already defined" );
        }
        definition->sections.push_back( { section, order, show_type } );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "damage info order" );
        return definition->id;
    }
};

struct vehicle_part_category_definition_handle {
    std::shared_ptr<vehicle_part_category_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "vehicle part category" );
        return definition->id;
    }
};

struct named_color_definition_handle {
    std::shared_ptr<named_color_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string name() const {
        require_readable_handle( token, *definition, "named color" );
        return definition->name;
    }
};

struct rotatable_symbol_definition_handle {
    std::shared_ptr<rotatable_symbol_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string key() const {
        require_readable_handle( token, *definition, "rotatable symbol" );
        return definition->key;
    }
};

struct ascii_art_definition_handle {
    std::shared_ptr<ascii_art_definition_data> definition;
    std::shared_ptr<owner_token> token;

    ascii_art_definition_handle &line( const std::string &text ) {
        require_building_handle( token, *definition, "ASCII art" );
        if( utf8_width( remove_color_tags( text ) ) > 41 ) {
            throw std::runtime_error( "ASCII-art line exceeds the native display width" );
        }
        definition->lines.push_back( text );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "ASCII art" );
        return definition->id;
    }
};

struct limb_score_definition_handle {
    std::shared_ptr<limb_score_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "limb score" );
        return definition->id;
    }
};

struct hit_range_definition_handle {
    std::shared_ptr<hit_range_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "hit range" );
        return definition->id;
    }
};

struct bash_damage_profile_definition_handle {
    std::shared_ptr<bash_damage_profile_definition_data> definition;
    std::shared_ptr<owner_token> token;

    bash_damage_profile_definition_handle &factor( const std::string &damage_type,
            const double multiplier ) {
        require_building_handle( token, *definition, "bash damage profile" );
        if( damage_type.empty() || !std::isfinite( multiplier ) || multiplier < 0.0 ) {
            throw std::runtime_error( "bash damage factor requires a damage type and non-negative multiplier" );
        }
        definition->factors[damage_type] = multiplier;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "bash damage profile" );
        return definition->id;
    }
};

struct clothing_mod_definition_handle {
    std::shared_ptr<clothing_mod_definition_data> definition;
    std::shared_ptr<owner_token> token;

    clothing_mod_definition_handle &modifier( const sol::table &options ) {
        require_building_handle( token, *definition, "clothing modification" );
        clothing_modifier_definition_data value;
        value.stat = options.get_or( "stat", std::string() );
        value.amount = options.get_or( "amount", 0.0 );
        value.round_up = options.get_or( "round_up", false );
        if( value.stat.empty() || !std::isfinite( value.amount ) ) {
            throw std::runtime_error( "clothing modifier requires a stat and finite amount" );
        }
        const sol::optional<sol::table> scaling =
            options.get<sol::optional<sol::table>>( "scale" );
        if( scaling ) {
            const std::size_t count = require_dense_array(
                                          *scaling, "clothing modifier scale", 0, 2 );
            for( std::size_t index = 1; index <= count; ++index ) {
                const std::string dimension = scaling->raw_get<std::string>( index );
                if( dimension == "thickness" ) {
                    value.per_thickness = true;
                } else if( dimension == "coverage" ) {
                    value.per_coverage = true;
                } else {
                    throw std::runtime_error( "clothing modifier scale must use thickness or coverage" );
                }
            }
        }
        definition->modifiers.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "clothing modification" );
        return definition->id;
    }
};

struct overmap_land_use_code_definition_handle {
    std::shared_ptr<overmap_land_use_code_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "overmap land-use code" );
        return definition->id;
    }
};

struct overmap_vision_definition_handle {
    std::shared_ptr<overmap_vision_definition_data> definition;
    std::shared_ptr<owner_token> token;

    overmap_vision_definition_handle &appearance( const sol::table &options ) {
        require_building_handle( token, *definition, "overmap vision" );
        overmap_vision_level_definition_data level;
        level.name = options.get_or( "name", std::string() );
        level.color = options.get_or( "color", std::string( "black" ) );
        level.looks_like = options.get_or( "looks_like", std::string() );
        const std::string symbol = options.get_or( "symbol", std::string() );
        const utf8_wrapper wrapped( symbol );
        if( level.name.empty() || wrapped.size() != 1 ) {
            throw std::runtime_error(
                "overmap-vision appearance needs a name and one Unicode symbol" );
        }
        level.symbol = wrapped.at( 0 );
        definition->levels.push_back( std::move( level ) );
        return *this;
    }

    overmap_vision_definition_handle &blend_adjacent() {
        require_building_handle( token, *definition, "overmap vision" );
        overmap_vision_level_definition_data level;
        level.blends_adjacent = true;
        definition->levels.push_back( std::move( level ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "overmap vision" );
        return definition->id;
    }
};

struct overmap_location_definition_handle {
    std::shared_ptr<overmap_location_definition_data> definition;
    std::shared_ptr<owner_token> token;

    overmap_location_definition_handle &terrain( const std::string &terrain_id ) {
        require_building_handle( token, *definition, "overmap location" );
        if( terrain_id.empty() ) {
            throw std::runtime_error( "overmap-location terrain id cannot be empty" );
        }
        definition->terrains.push_back( terrain_id );
        return *this;
    }

    overmap_location_definition_handle &terrain_flag( const std::string &flag ) {
        require_building_handle( token, *definition, "overmap location" );
        if( flag.empty() ) {
            throw std::runtime_error( "overmap-location terrain flag cannot be empty" );
        }
        definition->terrain_flags.push_back( flag );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "overmap location" );
        return definition->id;
    }
};

struct map_extra_collection_definition_handle {
    std::shared_ptr<map_extra_collection_definition_data> definition;
    std::shared_ptr<owner_token> token;

    map_extra_collection_definition_handle &extra( const std::string &extra_id,
            const std::int64_t weight ) {
        require_building_handle( token, *definition, "map-extra collection" );
        if( extra_id.empty() || weight <= 0 ) {
            throw std::runtime_error( "map-extra collection entries need an id and positive weight" );
        }
        definition->entries.emplace_back( extra_id, weight );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "map-extra collection" );
        return definition->id;
    }
};

struct vehicle_group_definition_handle {
    std::shared_ptr<vehicle_group_definition_data> definition;
    std::shared_ptr<owner_token> token;

    vehicle_group_definition_handle &vehicle( const std::string &vehicle_id,
            const std::int64_t weight ) {
        require_building_handle( token, *definition, "vehicle group" );
        if( vehicle_id.empty() || weight <= 0 ) {
            throw std::runtime_error( "vehicle-group entries need an id and positive weight" );
        }
        definition->entries.emplace_back( vehicle_id, weight );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "vehicle group" );
        return definition->id;
    }
};

struct vehicle_placement_definition_handle {
    std::shared_ptr<vehicle_placement_definition_data> definition;
    std::shared_ptr<owner_token> token;

    static std::pair<std::int64_t, std::int64_t> coordinate_range(
        const sol::object &value, const std::string_view axis ) {
        if( value.is<std::int64_t>() ) {
            const std::int64_t coordinate = value.as<std::int64_t>();
            return { coordinate, coordinate };
        }
        if( value.is<sol::table>() ) {
            const sol::table range = value.as<sol::table>();
            require_dense_array( range, "vehicle placement " + std::string( axis ) + " range",
                                 2, 2 );
            return { range.raw_get<std::int64_t>( 1 ), range.raw_get<std::int64_t>( 2 ) };
        }
        throw std::runtime_error( "vehicle placement " + std::string( axis ) +
                                  " must be an integer or two-value range" );
    }

    static std::vector<std::int64_t> facing_values( const sol::object &facing ) {
        std::vector<std::int64_t> result;
        if( facing.is<std::int64_t>() ) {
            result.push_back( facing.as<std::int64_t>() );
            return result;
        }
        if( facing.is<sol::table>() ) {
            const sol::table facings = facing.as<sol::table>();
            const std::size_t count = require_dense_array(
                                          facings, "vehicle facings", 1, 64 );
            result.reserve( count );
            for( std::size_t index = 1; index <= count; ++index ) {
                result.push_back( facings.raw_get<std::int64_t>( index ) );
            }
            return result;
        }
        throw std::runtime_error( "vehicle facings must be an integer or dense array" );
    }

    vehicle_placement_definition_handle &location( const sol::table &options ) {
        require_building_handle( token, *definition, "vehicle placement" );
        if( definition->locations.size() >= 1024 ) {
            throw std::runtime_error( "vehicle placement exceeds the Platform location limit" );
        }
        const auto [x_min, x_max] = coordinate_range(
                                        options.raw_get<sol::object>( "x" ), "x" );
        const auto [y_min, y_max] = coordinate_range(
                                        options.raw_get<sol::object>( "y" ), "y" );
        vehicle_placement_location_definition_data value;
        value.x_min = x_min;
        value.x_max = x_max;
        value.y_min = y_min;
        value.y_max = y_max;
        value.facings = facing_values( options.raw_get<sol::object>( "facings" ) );
        definition->locations.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "vehicle placement" );
        return definition->id;
    }
};

struct vehicle_spawn_definition_handle {
    std::shared_ptr<vehicle_spawn_definition_data> definition;
    std::shared_ptr<owner_token> token;

    vehicle_spawn_definition_handle &builtin( const std::string &function_id,
            const double weight ) {
        require_building_handle( token, *definition, "vehicle spawn" );
        vehicle_spawn_entry_definition_data value;
        value.builtin = true;
        value.weight = weight;
        value.builtin_id = function_id;
        definition->entries.push_back( std::move( value ) );
        return *this;
    }

    vehicle_spawn_definition_handle &vehicle( const std::string &group_id,
            const double weight, const sol::table &options ) {
        require_building_handle( token, *definition, "vehicle spawn" );
        vehicle_spawn_entry_definition_data value;
        value.weight = weight;
        value.vehicle_group = group_id;
        const sol::object number = options.raw_get<sol::object>( "number" );
        if( number.valid() && number.get_type() != sol::type::lua_nil &&
            number.get_type() != sol::type::none ) {
            const auto [minimum, maximum] =
                vehicle_placement_definition_handle::coordinate_range( number, "number" );
            value.number_min = minimum;
            value.number_max = maximum;
        }
        value.fuel = options.get_or<std::int64_t>( "fuel", -1 );
        value.status = options.get_or<std::int64_t>( "status", -1 );
        value.placement = options.get_or( "placement", std::string() );
        if( const sol::optional<sol::table> location =
                options.get<sol::optional<sol::table>>( "location" ) ) {
            vehicle_placement_location_definition_data position;
            const auto [x_min, x_max] =
                vehicle_placement_definition_handle::coordinate_range(
                    location->raw_get<sol::object>( "x" ), "x" );
            const auto [y_min, y_max] =
                vehicle_placement_definition_handle::coordinate_range(
                    location->raw_get<sol::object>( "y" ), "y" );
            position.x_min = x_min;
            position.x_max = x_max;
            position.y_min = y_min;
            position.y_max = y_max;
            position.facings = vehicle_placement_definition_handle::facing_values(
                                   location->raw_get<sol::object>( "facings" ) );
            value.location = std::move( position );
        }
        definition->entries.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "vehicle spawn" );
        return definition->id;
    }
};

struct fault_group_definition_handle {
    std::shared_ptr<fault_group_definition_data> definition;
    std::shared_ptr<owner_token> token;

    fault_group_definition_handle &fault( const std::string &fault_id,
                                          const std::int64_t weight ) {
        require_building_handle( token, *definition, "fault group" );
        if( fault_id.empty() || weight <= 0 ) {
            throw std::runtime_error( "fault-group entries need an id and positive weight" );
        }
        definition->entries.emplace_back( fault_id, weight );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "fault group" );
        return definition->id;
    }
};

struct explosion_light_definition_handle {
    std::shared_ptr<explosion_light_definition_data> definition;
    std::shared_ptr<owner_token> token;

    explosion_light_definition_handle &stop( const std::int64_t red,
            const std::int64_t green, const std::int64_t blue,
            const std::int64_t alpha ) {
        require_building_handle( token, *definition, "explosion light" );
        const auto component = []( const std::int64_t value, const char *name ) {
            if( value < 0 || value > 255 ) {
                throw std::runtime_error( std::string( "explosion-light " ) + name +
                                          " must be from zero through 255" );
            }
            return static_cast<std::uint8_t>( value );
        };
        light_stop value;
        value.color = { {
                component( red, "red" ), component( green, "green" ),
                component( blue, "blue" )
            }
        };
        value.alpha = component( alpha, "alpha" );
        definition->stops.push_back( value );
        return *this;
    }

    explosion_light_definition_handle &waves( const sol::table &options ) {
        require_building_handle( token, *definition, "explosion light" );
        definition->wave_travel = options.get_or( "travel", definition->wave_travel );
        definition->wave_gap = options.get_or( "gap", definition->wave_gap );
        definition->rise = options.get_or( "rise", definition->rise );
        definition->fade = options.get_or( "fade", definition->fade );
        definition->blend = options.get_or( "blend", definition->blend );
        definition->spread_jitter = options.get_or(
                                        "spread_jitter", definition->spread_jitter );
        definition->color_jitter = options.get_or(
                                       "color_jitter", definition->color_jitter );
        definition->flicker = options.get_or( "flicker", definition->flicker );
        definition->easing = options.get_or( "easing", definition->easing );
        return *this;
    }

    explosion_light_definition_handle &duration( const sol::table &options ) {
        require_building_handle( token, *definition, "explosion light" );
        definition->duration_base_ms = options.get_or(
                                           "base_ms", definition->duration_base_ms );
        definition->duration_per_tile_ms = options.get_or(
                                               "per_tile_ms", definition->duration_per_tile_ms );
        definition->duration_min_ms = options.get_or(
                                          "minimum_ms", definition->duration_min_ms );
        definition->duration_max_ms = options.get_or(
                                          "maximum_ms", definition->duration_max_ms );
        return *this;
    }

    explosion_light_definition_handle &screen_shake( const double magnitude,
            const double duration_ms ) {
        require_building_handle( token, *definition, "explosion light" );
        definition->screen_shake_magnitude = magnitude;
        definition->screen_shake_duration_ms = duration_ms;
        return *this;
    }

    explosion_light_definition_handle &shockwave( const sol::table &options ) {
        require_building_handle( token, *definition, "explosion light" );
        definition->shockwave = options.get_or( "enabled", true );
        definition->shockwave_strength = options.get_or(
                                             "strength", definition->shockwave_strength );
        definition->shockwave_speed = options.get_or(
                                          "speed", definition->shockwave_speed );
        definition->shockwave_thickness = options.get_or(
                                              "thickness", definition->shockwave_thickness );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "explosion light" );
        return definition->id;
    }
};

struct addiction_type_definition_handle {
    std::shared_ptr<addiction_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    addiction_type_definition_handle &tick_policy( const std::string &handler_id ) {
        require_building_handle( token, *definition, "addiction type" );
        definition->tick_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "addiction type" );
        return definition->id;
    }
};

struct character_modifier_definition_handle {
    std::shared_ptr<character_modifier_definition_data> definition;
    std::shared_ptr<owner_token> token;

    character_modifier_definition_handle &evaluate_with( const std::string &handler_id ) {
        require_building_handle( token, *definition, "character modifier" );
        definition->evaluator_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "character modifier" );
        return definition->id;
    }
};

struct start_location_definition_handle {
    std::shared_ptr<start_location_definition_data> definition;
    std::shared_ptr<owner_token> token;

    start_location_definition_handle &terrain( const std::string &terrain_id,
            const sol::optional<sol::table> &options ) {
        require_building_handle( token, *definition, "start location" );
        start_location_target_definition_data value;
        value.terrain = terrain_id;
        if( options ) {
            value.match = options->get_or( "match", std::string( "type" ) );
            const sol::object raw_parameters = options->raw_get<sol::object>( "parameters" );
            if( raw_parameters.valid() && raw_parameters.get_type() != sol::type::nil ) {
                if( raw_parameters.get_type() != sol::type::table ) {
                    throw std::runtime_error( "start-location parameters must be a string table" );
                }
                for( const auto &entry : raw_parameters.as<sol::table>() ) {
                    if( !entry.first.is<std::string>() || !entry.second.is<std::string>() ) {
                        throw std::runtime_error(
                            "start-location parameter keys and values must be strings" );
                    }
                    value.parameters.emplace( entry.first.as<std::string>(),
                                              entry.second.as<std::string>() );
                }
            }
        }
        definition->targets.push_back( std::move( value ) );
        return *this;
    }

    start_location_definition_handle &flag( const std::string &flag_id ) {
        require_building_handle( token, *definition, "start location" );
        if( flag_id.empty() || !definition->flags.insert( flag_id ).second ) {
            throw std::runtime_error( "start-location flags must be non-empty and unique" );
        }
        return *this;
    }

    start_location_definition_handle &city_size( const std::int64_t minimum,
            const std::int64_t maximum ) {
        require_building_handle( token, *definition, "start location" );
        definition->city_size_min = minimum;
        definition->city_size_max = maximum;
        return *this;
    }

    start_location_definition_handle &city_distance( const std::int64_t minimum,
            const std::int64_t maximum ) {
        require_building_handle( token, *definition, "start location" );
        definition->city_distance_min = minimum;
        definition->city_distance_max = maximum;
        return *this;
    }

    start_location_definition_handle &z_levels( const std::int64_t minimum,
            const std::int64_t maximum ) {
        require_building_handle( token, *definition, "start location" );
        definition->z_min = minimum;
        definition->z_max = maximum;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "start location" );
        return definition->id;
    }
};

struct climbing_aid_definition_handle {
    std::shared_ptr<climbing_aid_definition_data> definition;
    std::shared_ptr<owner_token> token;

    climbing_aid_definition_handle &available_when( const sol::table &options ) {
        require_building_handle( token, *definition, "climbing aid" );
        definition->category = options.get_or( "category", std::string() );
        definition->flag = options.get_or( "flag", std::string() );
        definition->uses = options.get_or<std::int64_t>( "uses", 0 );
        definition->range = options.get_or<std::int64_t>( "range", 1 );
        return *this;
    }

    climbing_aid_definition_handle &descent( const sol::table &options ) {
        require_building_handle( token, *definition, "climbing aid" );
        definition->max_height = options.get_or<std::int64_t>( "max_height", 1 );
        definition->easy_climb_back_up = options.get_or<std::int64_t>(
                                             "easy_climb_back_up", 0 );
        definition->allow_remaining_height = options.get_or(
                "allow_remaining_height", true );
        definition->menu_text = detail::read_singular_text(
                                    options["menu_text"], {}, "ClimbingAid.menu_text" );
        definition->unavailable_text = detail::read_singular_text(
                                           options["unavailable_text"], {}, "ClimbingAid.unavailable_text" );
        definition->hotkey = options.get_or( "hotkey", std::string() );
        definition->confirm_text = detail::read_singular_text(
                                       options["confirm_text"], {}, "ClimbingAid.confirm_text" );
        definition->before_message = detail::read_singular_text(
                                         options["before_message"], {}, "ClimbingAid.before_message" );
        definition->after_message = detail::read_singular_text(
                                        options["after_message"], {}, "ClimbingAid.after_message" );
        return *this;
    }

    climbing_aid_definition_handle &cost( const sol::table &options ) {
        require_building_handle( token, *definition, "climbing aid" );
        definition->pain = options.get_or<std::int64_t>( "pain", 0 );
        definition->damage = options.get_or<std::int64_t>( "damage", 0 );
        definition->kilocalories = options.get_or<std::int64_t>( "kilocalories", 0 );
        definition->thirst = options.get_or<std::int64_t>( "thirst", 0 );
        return *this;
    }

    climbing_aid_definition_handle &deploy( const std::string &furniture_id ) {
        require_building_handle( token, *definition, "climbing aid" );
        definition->deploy_furniture = furniture_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "climbing aid" );
        return definition->id;
    }
};

struct weather_type_definition_handle {
    std::shared_ptr<weather_type_definition_data> definition;
    std::shared_ptr<owner_token> token;

    weather_type_definition_handle &duration( const std::int64_t minimum_turns,
            const std::int64_t maximum_turns ) {
        require_building_handle( token, *definition, "weather type" );
        definition->minimum_duration_turns = minimum_turns;
        definition->maximum_duration_turns = maximum_turns;
        return *this;
    }

    weather_type_definition_handle &animation( const sol::table &options ) {
        require_building_handle( token, *definition, "weather type" );
        definition->has_animation = true;
        definition->animation_factor = options.get_or( "factor", 0.0 );
        definition->animation_color = options.get_or( "color", std::string( "white" ) );
        definition->animation_symbol = options.get_or( "symbol", std::string() );
        return *this;
    }

    weather_type_definition_handle &requires( const std::string &weather_id ) {
        require_building_handle( token, *definition, "weather type" );
        definition->required_weathers.push_back( weather_id );
        return *this;
    }

    weather_type_definition_handle &tint( const sol::table &options ) {
        require_building_handle( token, *definition, "weather type" );
        definition->tint_color = { options.get_or<std::int64_t>( "red", 0 ),
                                   options.get_or<std::int64_t>( "green", 0 ),
                                   options.get_or<std::int64_t>( "blue", 0 )
                                 };
        definition->tint_strength = options.get_or( "strength", 1.0 );
        return *this;
    }

    weather_type_definition_handle &passive_effect( const sol::table &options ) {
        require_building_handle( token, *definition, "weather type" );
        weather_passive_effect_definition_data value;
        value.effect = options.get_or( "effect", std::string() );
        value.minimum_duration_turns = options.get_or<std::int64_t>(
                                           "minimum_duration_turns", 1 );
        value.maximum_duration_turns = options.get_or<std::int64_t>(
                                           "maximum_duration_turns", value.minimum_duration_turns );
        value.intensity = options.get_or<std::int64_t>( "intensity", 1 );
        value.body_part = options.get_or( "body_part", std::string() );
        value.environmental = options.get_or( "environmental", true );
        value.immune_in_vehicle = options.get_or( "immune_in_vehicle", false );
        value.immune_inside_vehicle = options.get_or( "immune_inside_vehicle", false );
        value.immune_outside_vehicle = options.get_or( "immune_outside_vehicle", false );
        value.chance_in_vehicle = options.get_or<std::int64_t>( "chance_in_vehicle", 0 );
        value.chance_inside_vehicle = options.get_or<std::int64_t>(
                                          "chance_inside_vehicle", 0 );
        value.chance_outside_vehicle = options.get_or<std::int64_t>(
                                           "chance_outside_vehicle", 0 );
        value.message = detail::read_singular_text( options["message"], {},
            "WeatherType.passive_effect.message" );
        value.npc_message = detail::read_singular_text( options["npc_message"], {},
            "WeatherType.passive_effect.npc_message" );
        const sol::optional<sol::table> resistance =
            options.get<sol::optional<sol::table>>( "environmental_resistance" );
        if( resistance ) {
            for( const auto &entry : *resistance ) {
                const bp_type part = io::string_to_enum<bp_type>( entry.first.as<std::string>() );
                const std::int64_t threshold = entry.second.as<std::int64_t>();
                if( threshold < std::numeric_limits<int>::min() ||
                    threshold > std::numeric_limits<int>::max() ) {
                    throw std::runtime_error( "weather protection threshold is outside the native integer range" );
                }
                value.environmental_resistance.emplace_back( part, static_cast<int>( threshold ) );
            }
            std::sort( value.environmental_resistance.begin(), value.environmental_resistance.end() );
        }
        definition->passive_effects.push_back( std::move( value ) );
        return *this;
    }

    weather_type_definition_handle &condition( const std::string &handler_id ) {
        require_building_handle( token, *definition, "weather type" );
        definition->condition_handler = handler_id;
        return *this;
    }

    weather_type_definition_handle &debug_actions( const sol::table &options ) {
        require_building_handle( token, *definition, "weather type" );
        definition->debug_enter_handler = options.get_or( "enter_handler", std::string() );
        definition->debug_leave_handler = options.get_or( "leave_handler", std::string() );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "weather type" );
        return definition->id;
    }
};

struct event_transformation_definition_handle {
    std::shared_ptr<event_transformation_definition_data> definition;
    std::shared_ptr<owner_token> token;

    static detail::event_source_native_definition source( const sol::table &options ) {
        const std::string event = options.get_or( "event_type", std::string() );
        const std::string transformation = options.get_or(
                                               "event_transformation", std::string() );
        if( event.empty() == transformation.empty() ) {
            throw std::runtime_error(
                "event content requires exactly one event_type or event_transformation source" );
        }
        return event.empty() ?
               detail::event_source_native_definition{ "event_transformation", transformation } :
               detail::event_source_native_definition{ "event_type", event };
    }

    static std::string scalar_string( const sol::object &value ) {
        if( value.is<std::string>() ) {
            return value.as<std::string>();
        }
        if( value.is<std::int64_t>() ) {
            return std::to_string( value.as<std::int64_t>() );
        }
        if( value.is<bool>() ) {
            return value.as<bool>() ? "1" : "0";
        }
        throw std::runtime_error( "event constraint values must be strings, integers, or booleans" );
    }

    event_transformation_definition_handle &derive( const std::string &field,
            const std::string &transformation, const std::string &input_field ) {
        require_building_handle( token, *definition, "event transformation" );
        if( definition->new_fields.size() >= 128 ) {
            throw std::runtime_error( "event transformation exceeds the derived-field limit" );
        }
        definition->new_fields.push_back( { field, transformation, input_field } );
        return *this;
    }

    event_transformation_definition_handle &drop( const std::string &field ) {
        require_building_handle( token, *definition, "event transformation" );
        if( definition->drop_fields.size() >= 128 ) {
            throw std::runtime_error( "event transformation exceeds the dropped-field limit" );
        }
        definition->drop_fields.push_back( field );
        return *this;
    }

    event_transformation_definition_handle &add_constraint(
        detail::event_value_constraint_native_definition value ) {
        require_building_handle( token, *definition, "event transformation" );
        if( definition->constraints.size() >= 256 ) {
            throw std::runtime_error( "event transformation exceeds the constraint limit" );
        }
        definition->constraints.push_back( std::move( value ) );
        return *this;
    }

    event_transformation_definition_handle &where_equals( const std::string &field,
            const std::string &value_type, const sol::object &value ) {
        return add_constraint( {
            field, "equals", value_type, { scalar_string( value ) }, {}
        } );
    }

    event_transformation_definition_handle &where_any( const std::string &field,
            const std::string &value_type, const sol::table &values ) {
        require_building_handle( token, *definition, "event transformation" );
        const std::size_t count = require_dense_array(
                                      values, "event transformation constraint values", 1, 256 );
        detail::event_value_constraint_native_definition constraint;
        constraint.field = field;
        constraint.kind = "equals_any";
        constraint.value_type = value_type;
        constraint.values.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            constraint.values.push_back( scalar_string(
                                             values.raw_get<sol::object>( index ) ) );
        }
        return add_constraint( std::move( constraint ) );
    }

    event_transformation_definition_handle &where_statistic( const std::string &field,
            const std::string &statistic ) {
        return add_constraint( {
            field, "equals_statistic", {}, {}, statistic
        } );
    }

    event_transformation_definition_handle &ordered_constraint( const std::string &kind,
            const std::string &field, const std::int64_t value ) {
        return add_constraint( {
            field, kind, "int", { std::to_string( value ) }, {}
        } );
    }

    event_transformation_definition_handle &where_lt( const std::string &field,
            const std::int64_t value ) {
        return ordered_constraint( "lt", field, value );
    }

    event_transformation_definition_handle &where_lte( const std::string &field,
            const std::int64_t value ) {
        return ordered_constraint( "lteq", field, value );
    }

    event_transformation_definition_handle &where_gte( const std::string &field,
            const std::int64_t value ) {
        return ordered_constraint( "gteq", field, value );
    }

    event_transformation_definition_handle &where_gt( const std::string &field,
            const std::int64_t value ) {
        return ordered_constraint( "gt", field, value );
    }

    std::string id() const {
        require_readable_handle( token, *definition, "event transformation" );
        return definition->id;
    }
};

struct event_statistic_definition_handle {
    std::shared_ptr<event_statistic_definition_data> definition;
    std::shared_ptr<owner_token> token;

    std::string id() const {
        require_readable_handle( token, *definition, "event statistic" );
        return definition->id;
    }
};

struct relic_procgen_definition_handle {
    std::shared_ptr<relic_procgen_definition_data> definition;
    std::shared_ptr<owner_token> token;

    static std::pair<std::int64_t, std::int64_t> integer_range(
        const sol::object &value, const std::string &kind ) {
        if( value.is<std::int64_t>() ) {
            const std::int64_t number = value.as<std::int64_t>();
            return { number, number };
        }
        if( value.is<sol::table>() ) {
            const sol::table range = value.as<sol::table>();
            require_dense_array( range, "relic procgen " + kind + " range", 2, 2 );
            return { range.raw_get<std::int64_t>( 1 ),
                     range.raw_get<std::int64_t>( 2 ) };
        }
        throw std::runtime_error( "relic procgen " + kind +
                                  " requires an integer or two-value range" );
    }

    relic_procgen_definition_handle &passive( const std::string &kind,
            const sol::table &options ) {
        require_building_handle( token, *definition, "relic procgen" );
        if( definition->passive_values.size() >= 2048 ) {
            throw std::runtime_error( "relic procgen exceeds the passive-value limit" );
        }
        relic_procgen_passive_definition_data value;
        value.kind = kind;
        value.type = options.get_or( "type", std::string() );
        value.weight = options.get_or<std::int64_t>( "weight", 0 );
        value.power_per_increment = options.get_or<std::int64_t>(
                                        "power_per_increment", 1 );
        value.increment = options.get_or( "increment", 1.0 );
        value.minimum = options.get_or( "min_value", 0.0 );
        value.maximum = options.get_or( "max_value", 0.0 );
        value.has = options.get_or( "has", options.get_or(
                                        "ench_has", std::string( "HELD" ) ) );
        definition->passive_values.push_back( std::move( value ) );
        return *this;
    }

    relic_procgen_definition_handle &passive_add( const sol::table &options ) {
        return passive( "passive_enchantment_add", options );
    }

    relic_procgen_definition_handle &passive_multiplier( const sol::table &options ) {
        return passive( "passive_enchantment_mult", options );
    }

    relic_procgen_definition_handle &active( const std::string &kind,
            const sol::table &options ) {
        require_building_handle( token, *definition, "relic procgen" );
        if( definition->active_values.size() >= 2048 ) {
            throw std::runtime_error( "relic procgen exceeds the active-value limit" );
        }
        relic_procgen_active_definition_data value;
        value.kind = kind;
        value.spell = options.get_or( "spell", options.get_or(
                                          "spell_id", std::string() ) );
        value.weight = options.get_or<std::int64_t>( "weight", 0 );
        value.base_power = options.get_or<std::int64_t>( "base_power", 0 );
        value.power_per_increment = options.get_or<std::int64_t>(
                                        "power_per_increment", 1 );
        value.increment = options.get_or<std::int64_t>( "increment", 1 );
        value.minimum_level = options.get_or<std::int64_t>( "min_level", 0 );
        value.maximum_level = options.get_or<std::int64_t>( "max_level", 0 );
        value.has = options.get_or( "has", options.get_or(
                                        "ench_has", std::string( "HELD" ) ) );
        definition->active_values.push_back( std::move( value ) );
        return *this;
    }

    relic_procgen_definition_handle &activated_spell( const sol::table &options ) {
        return active( "active_enchantment", options );
    }

    relic_procgen_definition_handle &on_hit_you( const sol::table &options ) {
        return active( "hit_you", options );
    }

    relic_procgen_definition_handle &on_hit_me( const sol::table &options ) {
        return active( "hit_me", options );
    }

    relic_procgen_definition_handle &type( const std::string &kind,
                                           const std::int64_t weight ) {
        require_building_handle( token, *definition, "relic procgen" );
        if( definition->type_weights.size() >= 64 ) {
            throw std::runtime_error( "relic procgen exceeds the type-weight limit" );
        }
        definition->type_weights.emplace_back( kind, weight );
        return *this;
    }

    relic_procgen_definition_handle &item( const std::string &item_id,
                                           const std::int64_t weight ) {
        require_building_handle( token, *definition, "relic procgen" );
        if( definition->item_weights.size() >= 2048 ) {
            throw std::runtime_error( "relic procgen exceeds the item-weight limit" );
        }
        definition->item_weights.emplace_back( item_id, weight );
        return *this;
    }

    relic_procgen_definition_handle &charge( const sol::table &options ) {
        require_building_handle( token, *definition, "relic procgen" );
        if( definition->charges.size() >= 128 ) {
            throw std::runtime_error( "relic procgen exceeds the charge-template limit" );
        }
        relic_procgen_charge_definition_data value;
        value.weight = options.get_or<std::int64_t>( "weight", 0 );
        const auto [initial_minimum, initial_maximum] = integer_range(
                options.raw_get<sol::object>( "charges" ), "initial charges" );
        value.initial_minimum = initial_minimum;
        value.initial_maximum = initial_maximum;
        const auto [use_minimum, use_maximum] = integer_range(
                options.raw_get<sol::object>( "charges_per_use" ), "charges per use" );
        value.use_minimum = use_minimum;
        value.use_maximum = use_maximum;
        const auto [maximum_minimum, maximum_maximum] = integer_range(
                options.raw_get<sol::object>( "max_charges" ), "maximum charges" );
        value.maximum_minimum = maximum_minimum;
        value.maximum_maximum = maximum_maximum;
        const sol::object recharge_time = options.raw_get<sol::object>( "time_turns" );
        if( recharge_time.valid() && recharge_time.get_type() != sol::type::lua_nil &&
            recharge_time.get_type() != sol::type::none ) {
            const auto [time_minimum, time_maximum] = integer_range(
                    recharge_time, "recharge time" );
            value.time_minimum_turns = time_minimum;
            value.time_maximum_turns = time_maximum;
        }
        value.power = options.get_or<std::int64_t>( "power", 0 );
        value.recharge_type = options.get_or(
                                  "recharge_type", std::string( "none" ) );
        definition->charges.push_back( std::move( value ) );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "relic procgen" );
        return definition->id;
    }
};


struct trap_definition_handle {
    std::shared_ptr<trap_definition_data> definition;
    std::shared_ptr<owner_token> token;

    trap_definition_handle &flag( const std::string &value ) {
        require_building_handle( token, *definition, "trap" );
        if( value.empty() ) {
            throw std::runtime_error( "trap flag id cannot be empty" );
        }
        definition->flags.insert( value );
        return *this;
    }

    trap_definition_handle &drop( const std::string &item,
                                  const sol::optional<std::int64_t> &quantity,
                                  const sol::optional<std::int64_t> &charges ) {
        require_building_handle( token, *definition, "trap" );
        if( item.empty() ) {
            throw std::runtime_error( "trap drop item id cannot be empty" );
        }
        definition->drops.emplace_back( item, quantity.value_or( 1 ),
                                        charges.value_or( 1 ) );
        return *this;
    }

    trap_definition_handle &on_trigger( const std::string &handler_id ) {
        require_building_handle( token, *definition, "trap" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "trap trigger handler id cannot be empty" );
        }
        definition->trigger_handler = handler_id;
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "trap" );
        return definition->id;
    }
};

struct construction_definition_handle {
    std::shared_ptr<construction_definition_data> definition;
    std::shared_ptr<owner_token> token;

    construction_definition_handle &requires_skill( const std::string &skill,
            const std::int64_t level ) {
        require_building_handle( token, *definition, "construction" );
        if( skill.empty() || level < 0 ) {
            throw std::runtime_error( "construction skill requirement must be non-negative" );
        }
        definition->required_skills.emplace_back( skill, level );
        return *this;
    }

    construction_definition_handle &using_requirement( const std::string &requirement,
            const std::int64_t multiplier ) {
        require_building_handle( token, *definition, "construction" );
        if( requirement.empty() || multiplier <= 0 ) {
            throw std::runtime_error( "construction requirement multiplier must be positive" );
        }
        definition->reqs_using.emplace_back( requirement, multiplier );
        return *this;
    }

    construction_definition_handle &precheck( const std::string &name ) {
        require_building_handle( token, *definition, "construction" );
        if( name.empty() ) {
            throw std::runtime_error( "construction precondition cannot be empty" );
        }
        definition->preconditions.push_back( name );
        return *this;
    }

    construction_definition_handle &pre_terrain( const std::string &value ) {
        require_building_handle( token, *definition, "construction" );
        if( value.empty() ) {
            throw std::runtime_error( "construction pre-terrain id cannot be empty" );
        }
        definition->pre_terrain.push_back( value );
        return *this;
    }

    construction_definition_handle &pre_flag( const std::string &flag,
            const sol::optional<bool> &force_terrain ) {
        require_building_handle( token, *definition, "construction" );
        if( flag.empty() ) {
            throw std::runtime_error( "construction pre-flag id cannot be empty" );
        }
        definition->pre_flags.emplace_back( flag, force_terrain.value_or( false ) );
        return *this;
    }

    construction_definition_handle &post_flag( const std::string &flag ) {
        require_building_handle( token, *definition, "construction" );
        if( flag.empty() ) {
            throw std::runtime_error( "construction post-flag id cannot be empty" );
        }
        definition->post_flags.push_back( flag );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "construction" );
        return definition->id;
    }
};

struct furniture_definition_handle {
    std::shared_ptr<furniture_definition_data> definition;
    std::shared_ptr<owner_token> token;

    furniture_definition_handle &flag( const std::string &value ) {
        require_building_handle( token, *definition, "furniture" );
        if( value.empty() ) {
            throw std::runtime_error( "furniture flag id cannot be empty" );
        }
        definition->flags.insert( value );
        return *this;
    }

    furniture_definition_handle &on_examine(
        const std::string &handler_id, const sol::optional<std::string> &name ) {
        require_building_handle( token, *definition, "furniture" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "furniture examine handler id cannot be empty" );
        }
        definition->examine_handler = handler_id;
        definition->examine_name = name.value_or( std::string() );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "furniture" );
        return definition->id;
    }
};

struct terrain_definition_handle {
    std::shared_ptr<terrain_definition_data> definition;
    std::shared_ptr<owner_token> token;

    terrain_definition_handle &flag( const std::string &value ) {
        require_building_handle( token, *definition, "terrain" );
        if( value.empty() ) {
            throw std::runtime_error( "terrain flag id cannot be empty" );
        }
        definition->flags.insert( value );
        return *this;
    }

    terrain_definition_handle &on_examine(
        const std::string &handler_id, const sol::optional<std::string> &name ) {
        require_building_handle( token, *definition, "terrain" );
        if( handler_id.empty() ) {
            throw std::runtime_error( "terrain examine handler id cannot be empty" );
        }
        definition->examine_handler = handler_id;
        definition->examine_name = name.value_or( std::string() );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "terrain" );
        return definition->id;
    }
};

struct gate_definition_handle {
    std::shared_ptr<gate_definition_data> definition;
    std::shared_ptr<owner_token> token;

    gate_definition_handle &wall( const std::string &value ) {
        require_building_handle( token, *definition, "gate" );
        if( value.empty() ) {
            throw std::runtime_error( "gate wall id cannot be empty" );
        }
        definition->walls.push_back( value );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "gate" );
        return definition->id;
    }
};

struct fault_definition_handle {
    std::shared_ptr<fault_definition_data> definition;
    std::shared_ptr<owner_token> token;

    fault_definition_handle &flag( const std::string &value ) {
        require_building_handle( token, *definition, "fault" );
        if( value.empty() ) {
            throw std::runtime_error( "fault flag id cannot be empty" );
        }
        definition->flags.insert( value );
        return *this;
    }

    fault_definition_handle &block_fault( const std::string &value ) {
        require_building_handle( token, *definition, "fault" );
        if( value.empty() ) {
            throw std::runtime_error( "fault block id cannot be empty" );
        }
        definition->block_faults.push_back( value );
        return *this;
    }

    fault_definition_handle &fix( const std::string &value ) {
        require_building_handle( token, *definition, "fault" );
        if( value.empty() ) {
            throw std::runtime_error( "fault fix id cannot be empty" );
        }
        definition->fixes.push_back( value );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "fault" );
        return definition->id;
    }
};

struct fault_fix_definition_handle {
    std::shared_ptr<fault_fix_definition_data> definition;
    std::shared_ptr<owner_token> token;

    fault_fix_definition_handle &requires_skill( const std::string &skill,
            const std::int64_t level ) {
        require_building_handle( token, *definition, "fault fix" );
        if( skill.empty() || level < 0 ) {
            throw std::runtime_error( "fault-fix skill requirement must be non-negative" );
        }
        definition->skills.emplace_back( skill, level );
        return *this;
    }

    fault_fix_definition_handle &removes_fault( const std::string &value ) {
        require_building_handle( token, *definition, "fault fix" );
        if( value.empty() ) {
            throw std::runtime_error( "fault-fix removed fault id cannot be empty" );
        }
        definition->faults_removed.push_back( value );
        return *this;
    }

    fault_fix_definition_handle &adds_fault( const std::string &value ) {
        require_building_handle( token, *definition, "fault fix" );
        if( value.empty() ) {
            throw std::runtime_error( "fault-fix added fault id cannot be empty" );
        }
        definition->faults_added.push_back( value );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "fault fix" );
        return definition->id;
    }
};

struct dream_definition_handle {
    std::shared_ptr<dream_definition_data> definition;
    std::shared_ptr<owner_token> token;

    dream_definition_handle &message( const std::string &text ) {
        require_building_handle( token, *definition, "dream" );
        if( text.empty() ) {
            throw std::runtime_error( "dream message cannot be empty" );
        }
        definition->messages.push_back( text );
        return *this;
    }
};

struct blacklist_definition_handle {
    std::shared_ptr<detail::platform_blacklist_data> definition;
    std::shared_ptr<owner_token> token;

    blacklist_definition_handle &entry( const std::string &value ) {
        require_building_handle( token, *definition, "blacklist" );
        if( value.empty() ) {
            throw std::runtime_error( "blacklist entry id cannot be empty" );
        }
        definition->entries.push_back( value );
        return *this;
    }

    blacklist_definition_handle &category( const std::string &value ) {
        require_building_handle( token, *definition, "blacklist" );
        if( definition->kind != "monster" || value.empty() ) {
            throw std::runtime_error( "category requires a monster list and a non-empty id" );
        }
        definition->categories.push_back( value );
        return *this;
    }

    blacklist_definition_handle &species( const std::string &value ) {
        require_building_handle( token, *definition, "blacklist" );
        if( definition->kind != "monster" || value.empty() ) {
            throw std::runtime_error( "species requires a monster list and a non-empty id" );
        }
        definition->species.push_back( value );
        return *this;
    }
};


struct map_extra_definition_handle {
    std::shared_ptr<map_extra_definition_data> definition;
    std::shared_ptr<owner_token> token;

    map_extra_definition_handle &flag( const std::string &value ) {
        require_building_handle( token, *definition, "map extra" );
        if( value.empty() ) {
            throw std::runtime_error( "map-extra flag id cannot be empty" );
        }
        definition->flags.insert( value );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "map extra" );
        return definition->id;
    }
};

struct weather_generator_definition_handle {
    std::shared_ptr<weather_generator_definition_data> definition;
    std::shared_ptr<owner_token> token;

    weather_generator_definition_handle &blacklisted_weather(
        const std::string &value ) {
        require_building_handle( token, *definition, "weather generator" );
        if( value.empty() ) {
            throw std::runtime_error( "weather blacklist id cannot be empty" );
        }
        definition->has_blacklist = true;
        definition->weather_black_list.push_back( value );
        return *this;
    }

    weather_generator_definition_handle &whitelisted_weather(
        const std::string &value ) {
        require_building_handle( token, *definition, "weather generator" );
        if( value.empty() ) {
            throw std::runtime_error( "weather whitelist id cannot be empty" );
        }
        definition->has_whitelist = true;
        definition->weather_white_list.push_back( value );
        return *this;
    }

    weather_generator_definition_handle &clear_blacklist() {
        require_building_handle( token, *definition, "weather generator" );
        definition->has_blacklist = true;
        definition->weather_black_list.clear();
        return *this;
    }

    weather_generator_definition_handle &clear_whitelist() {
        require_building_handle( token, *definition, "weather generator" );
        definition->has_whitelist = true;
        definition->weather_white_list.clear();
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "weather generator" );
        return definition->id;
    }
};

struct migration_definition_handle {
    std::shared_ptr<detail::platform_migration_data> definition;
    std::shared_ptr<owner_token> token;
};

struct monster_adjustment_definition_handle {
    std::shared_ptr<monster_adjustment_definition_data> definition;
    std::shared_ptr<owner_token> token;
};

struct trait_group_definition_handle {
    std::shared_ptr<trait_group_definition_data> definition;
    std::shared_ptr<owner_token> token;

    trait_group_definition_handle &trait( const std::string &trait,
                                          const std::int64_t weight,
                                          const sol::optional<std::string> &variant ) {
        require_building_handle( token, *definition, "trait group" );
        if( trait.empty() || weight <= 0 ) {
            throw std::runtime_error( "trait-group entry must be positive" );
        }
        definition->entries.push_back( {
            trait, weight, false, variant.value_or( std::string() )
        } );
        return *this;
    }

    trait_group_definition_handle &group( const std::string &group,
                                          const std::int64_t weight ) {
        require_building_handle( token, *definition, "trait group" );
        if( group.empty() || weight <= 0 ) {
            throw std::runtime_error( "trait-group subgroup must be positive" );
        }
        definition->entries.push_back( { group, weight, true, std::string() } );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "trait group" );
        return definition->id;
    }
};

struct shopkeeper_definition_handle {
    std::shared_ptr<shopkeeper_blacklist_definition_data> definition;
    std::shared_ptr<owner_token> token;

    shopkeeper_definition_handle &entry(
        const std::string &item, const std::string &category,
        const std::string &item_group, const sol::object &message,
        const sol::optional<std::int64_t> &rate ) {
        require_building_handle( token, *definition, "shopkeeper entry" );
        definition->entries.push_back( shopkeeper_entry_definition_data{
            item, category, item_group,
            detail::read_singular_text( message, {}, "shopkeeper entry message" ),
            rate.value_or( 0 )
        } );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "shopkeeper rule" );
        return definition->id;
    }
};

struct achievement_definition_handle {
    std::shared_ptr<achievement_definition_data> definition;
    std::shared_ptr<owner_token> token;

    achievement_definition_handle &hidden_by( const std::string &value ) {
        require_building_handle( token, *definition, "achievement" );
        if( value.empty() ) {
            throw std::runtime_error( "achievement hidden-by id cannot be empty" );
        }
        definition->hidden_by.push_back( value );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "achievement" );
        return definition->id;
    }
};

struct attack_vector_definition_handle {
    std::shared_ptr<attack_vector_definition_data> definition;
    std::shared_ptr<owner_token> token;

    attack_vector_definition_handle &limb( const std::string &body_part ) {
        require_building_handle( token, *definition, "attack vector" );
        if( body_part.empty() ) {
            throw std::runtime_error( "attack-vector limb id cannot be empty" );
        }
        definition->limbs.push_back( body_part );
        return *this;
    }

    attack_vector_definition_handle &contact( const std::string &sub_body_part ) {
        require_building_handle( token, *definition, "attack vector" );
        if( sub_body_part.empty() ) {
            throw std::runtime_error( "attack-vector contact id cannot be empty" );
        }
        definition->contacts.push_back( sub_body_part );
        return *this;
    }

    attack_vector_definition_handle &requires_limb( const std::string &kind,
            const std::int64_t count ) {
        require_building_handle( token, *definition, "attack vector" );
        if( kind.empty() || count <= 0 ) {
            throw std::runtime_error( "attack-vector limb requirement must be positive" );
        }
        definition->limb_requirements.emplace_back( kind, count );
        return *this;
    }

    attack_vector_definition_handle &requires_flag( const std::string &flag ) {
        require_building_handle( token, *definition, "attack vector" );
        if( flag.empty() ) {
            throw std::runtime_error( "attack-vector required flag cannot be empty" );
        }
        definition->required_flags.insert( flag );
        return *this;
    }

    attack_vector_definition_handle &forbids_flag( const std::string &flag ) {
        require_building_handle( token, *definition, "attack vector" );
        if( flag.empty() ) {
            throw std::runtime_error( "attack-vector forbidden flag cannot be empty" );
        }
        definition->forbidden_flags.insert( flag );
        return *this;
    }

    std::string id() const {
        require_readable_handle( token, *definition, "attack vector" );
        return definition->id;
    }
};



} // namespace

void content_transaction::install_lua_api( sol::state &lua, sol::table &ccb,
        const std::shared_ptr<runtime> &owner_runtime )
{
    ccb.new_usertype<terrain_transform_definition_handle>(
        "TerrainTransformDefinition", sol::no_constructor,
        "id", sol::property( &terrain_transform_definition_handle::id ),
        "terrain", &terrain_transform_definition_handle::terrain,
        "furniture", &terrain_transform_definition_handle::furniture,
        "field", &terrain_transform_definition_handle::field,
        "trap", &terrain_transform_definition_handle::trap );
    ccb.new_usertype<post_process_generator_definition_handle>(
        "PostProcessGeneratorDefinition", sol::no_constructor,
        "id", sol::property( &post_process_generator_definition_handle::id ),
        "stage", &post_process_generator_definition_handle::stage );
    ccb.new_usertype<scenario_definition_handle>(
        "ScenarioDefinition", sol::no_constructor,
        "id", sol::property( &scenario_definition_handle::id ),
        "location", &scenario_definition_handle::location,
        "profession", &scenario_definition_handle::profession,
        "allowed_trait", &scenario_definition_handle::allowed_trait,
        "forced_trait", &scenario_definition_handle::forced_trait,
        "forbidden_trait", &scenario_definition_handle::forbidden_trait,
        "flag", &scenario_definition_handle::flag,
        "requirement", &scenario_definition_handle::requirement,
        "on_start", &scenario_definition_handle::on_start );
    ccb.new_usertype<vehicle_color_palette_definition_handle>(
        "VehicleColorPaletteDefinition", sol::no_constructor,
        "id", sol::property( &vehicle_color_palette_definition_handle::id ),
        "group", &vehicle_color_palette_definition_handle::group );
    ccb.new_usertype<monster_group_definition_handle>(
        "MonsterGroupDefinition", sol::no_constructor,
        "id", sol::property( &monster_group_definition_handle::id ),
        "monster", &monster_group_definition_handle::monster,
        "group", &monster_group_definition_handle::group );
    ccb.new_usertype<overmap_connection_definition_handle>(
        "OvermapConnectionDefinition", sol::no_constructor,
        "id", sol::property( &overmap_connection_definition_handle::id ),
        "subtype", &overmap_connection_definition_handle::subtype );
    ccb.new_usertype<speed_description_definition_handle>(
        "SpeedDescriptionDefinition", sol::no_constructor,
        "id", sol::property( &speed_description_definition_handle::id ),
        "value", &speed_description_definition_handle::value );
    ccb.new_usertype<harvest_drop_type_definition_handle>(
        "HarvestDropTypeDefinition", sol::no_constructor,
        "id", sol::property( &harvest_drop_type_definition_handle::id ),
        "skill", &harvest_drop_type_definition_handle::skill );
    ccb.new_usertype<harvest_definition_handle>(
        "HarvestDefinition", sol::no_constructor,
        "id", sol::property( &harvest_definition_handle::id ),
        "drop", &harvest_definition_handle::drop,
        "item_flag", &harvest_definition_handle::item_flag,
        "item_fault", &harvest_definition_handle::item_fault );
    ccb.new_usertype<construction_category_definition_handle>(
        "ConstructionCategoryDefinition", sol::no_constructor,
        "id", sol::property( &construction_category_definition_handle::id ) );
    ccb.new_usertype<construction_group_definition_handle>(
        "ConstructionGroupDefinition", sol::no_constructor,
        "id", sol::property( &construction_group_definition_handle::id ) );
    ccb.new_usertype<vehicle_part_location_definition_handle>(
        "VehiclePartLocationDefinition", sol::no_constructor,
        "id", sol::property( &vehicle_part_location_definition_handle::id ) );
    ccb.new_usertype<mood_face_definition_handle>(
        "MoodFaceDefinition", sol::no_constructor,
        "id", sol::property( &mood_face_definition_handle::id ),
        "value", &mood_face_definition_handle::value );
    ccb.new_usertype<damage_info_order_definition_handle>(
        "DamageInfoOrderDefinition", sol::no_constructor,
        "id", sol::property( &damage_info_order_definition_handle::id ),
        "section", &damage_info_order_definition_handle::section );
    ccb.new_usertype<vehicle_part_category_definition_handle>(
        "VehiclePartCategoryDefinition", sol::no_constructor,
        "id", sol::property( &vehicle_part_category_definition_handle::id ) );
    ccb.new_usertype<named_color_definition_handle>(
        "NamedColorDefinition", sol::no_constructor,
        "name", sol::property( &named_color_definition_handle::name ) );
    ccb.new_usertype<rotatable_symbol_definition_handle>(
        "RotatableSymbolDefinition", sol::no_constructor,
        "key", sol::property( &rotatable_symbol_definition_handle::key ) );
    ccb.new_usertype<ascii_art_definition_handle>(
        "AsciiArtDefinition", sol::no_constructor,
        "id", sol::property( &ascii_art_definition_handle::id ),
        "line", &ascii_art_definition_handle::line );
    ccb.new_usertype<limb_score_definition_handle>(
        "LimbScoreDefinition", sol::no_constructor,
        "id", sol::property( &limb_score_definition_handle::id ) );
    ccb.new_usertype<hit_range_definition_handle>(
        "HitRangeDefinition", sol::no_constructor,
        "id", sol::property( &hit_range_definition_handle::id ) );
    ccb.new_usertype<bash_damage_profile_definition_handle>(
        "BashDamageProfileDefinition", sol::no_constructor,
        "id", sol::property( &bash_damage_profile_definition_handle::id ),
        "factor", &bash_damage_profile_definition_handle::factor );
    ccb.new_usertype<clothing_mod_definition_handle>(
        "ClothingModDefinition", sol::no_constructor,
        "id", sol::property( &clothing_mod_definition_handle::id ),
        "modifier", &clothing_mod_definition_handle::modifier );
    ccb.new_usertype<overmap_land_use_code_definition_handle>(
        "OvermapLandUseCodeDefinition", sol::no_constructor,
        "id", sol::property( &overmap_land_use_code_definition_handle::id ) );
    ccb.new_usertype<overmap_vision_definition_handle>(
        "OvermapVisionDefinition", sol::no_constructor,
        "id", sol::property( &overmap_vision_definition_handle::id ),
        "appearance", &overmap_vision_definition_handle::appearance,
        "blend_adjacent", &overmap_vision_definition_handle::blend_adjacent );
    ccb.new_usertype<overmap_location_definition_handle>(
        "OvermapLocationDefinition", sol::no_constructor,
        "id", sol::property( &overmap_location_definition_handle::id ),
        "terrain", &overmap_location_definition_handle::terrain,
        "terrain_flag", &overmap_location_definition_handle::terrain_flag );
    ccb.new_usertype<map_extra_collection_definition_handle>(
        "MapExtraCollectionDefinition", sol::no_constructor,
        "id", sol::property( &map_extra_collection_definition_handle::id ),
        "extra", &map_extra_collection_definition_handle::extra );
    ccb.new_usertype<vehicle_group_definition_handle>(
        "VehicleGroupDefinition", sol::no_constructor,
        "id", sol::property( &vehicle_group_definition_handle::id ),
        "vehicle", &vehicle_group_definition_handle::vehicle );
    ccb.new_usertype<vehicle_placement_definition_handle>(
        "VehiclePlacementDefinition", sol::no_constructor,
        "id", sol::property( &vehicle_placement_definition_handle::id ),
        "location", &vehicle_placement_definition_handle::location );
    ccb.new_usertype<vehicle_spawn_definition_handle>(
        "VehicleSpawnDefinition", sol::no_constructor,
        "id", sol::property( &vehicle_spawn_definition_handle::id ),
        "builtin", &vehicle_spawn_definition_handle::builtin,
        "vehicle", &vehicle_spawn_definition_handle::vehicle );
    ccb.new_usertype<fault_group_definition_handle>(
        "FaultGroupDefinition", sol::no_constructor,
        "id", sol::property( &fault_group_definition_handle::id ),
        "fault", &fault_group_definition_handle::fault );
    ccb.new_usertype<explosion_light_definition_handle>(
        "ExplosionLightDefinition", sol::no_constructor,
        "id", sol::property( &explosion_light_definition_handle::id ),
        "stop", &explosion_light_definition_handle::stop,
        "waves", &explosion_light_definition_handle::waves,
        "duration", &explosion_light_definition_handle::duration,
        "screen_shake", &explosion_light_definition_handle::screen_shake,
        "shockwave", &explosion_light_definition_handle::shockwave );
    ccb.new_usertype<addiction_type_definition_handle>(
        "AddictionTypeDefinition", sol::no_constructor,
        "id", sol::property( &addiction_type_definition_handle::id ),
        "tick_policy", &addiction_type_definition_handle::tick_policy );
    ccb.new_usertype<character_modifier_definition_handle>(
        "CharacterModifierDefinition", sol::no_constructor,
        "id", sol::property( &character_modifier_definition_handle::id ),
        "evaluate_with", &character_modifier_definition_handle::evaluate_with );
    ccb.new_usertype<start_location_definition_handle>(
        "StartLocationDefinition", sol::no_constructor,
        "id", sol::property( &start_location_definition_handle::id ),
        "terrain", &start_location_definition_handle::terrain,
        "flag", &start_location_definition_handle::flag,
        "city_size", &start_location_definition_handle::city_size,
        "city_distance", &start_location_definition_handle::city_distance,
        "z_levels", &start_location_definition_handle::z_levels );
    ccb.new_usertype<climbing_aid_definition_handle>(
        "ClimbingAidDefinition", sol::no_constructor,
        "id", sol::property( &climbing_aid_definition_handle::id ),
        "available_when", &climbing_aid_definition_handle::available_when,
        "descent", &climbing_aid_definition_handle::descent,
        "cost", &climbing_aid_definition_handle::cost,
        "deploy", &climbing_aid_definition_handle::deploy );
    ccb.new_usertype<weather_type_definition_handle>(
        "WeatherTypeDefinition", sol::no_constructor,
        "id", sol::property( &weather_type_definition_handle::id ),
        "duration", &weather_type_definition_handle::duration,
        "animation", &weather_type_definition_handle::animation,
        "tint", &weather_type_definition_handle::tint,
        "requires", &weather_type_definition_handle::requires,
        "passive_effect", &weather_type_definition_handle::passive_effect,
        "condition", &weather_type_definition_handle::condition,
        "debug_actions", &weather_type_definition_handle::debug_actions );
    ccb.new_usertype<event_transformation_definition_handle>(
        "EventTransformationDefinition", sol::no_constructor,
        "id", sol::property( &event_transformation_definition_handle::id ),
        "derive", &event_transformation_definition_handle::derive,
        "drop", &event_transformation_definition_handle::drop,
        "where_equals", &event_transformation_definition_handle::where_equals,
        "where_any", &event_transformation_definition_handle::where_any,
        "where_statistic", &event_transformation_definition_handle::where_statistic,
        "where_lt", &event_transformation_definition_handle::where_lt,
        "where_lte", &event_transformation_definition_handle::where_lte,
        "where_gte", &event_transformation_definition_handle::where_gte,
        "where_gt", &event_transformation_definition_handle::where_gt );
    ccb.new_usertype<event_statistic_definition_handle>(
        "EventStatisticDefinition", sol::no_constructor,
        "id", sol::property( &event_statistic_definition_handle::id ) );
    ccb.new_usertype<relic_procgen_definition_handle>(
        "RelicProcgenDefinition", sol::no_constructor,
        "id", sol::property( &relic_procgen_definition_handle::id ),
        "passive_add", &relic_procgen_definition_handle::passive_add,
        "passive_multiplier", &relic_procgen_definition_handle::passive_multiplier,
        "activated_spell", &relic_procgen_definition_handle::activated_spell,
        "on_hit_you", &relic_procgen_definition_handle::on_hit_you,
        "on_hit_me", &relic_procgen_definition_handle::on_hit_me,
        "type", &relic_procgen_definition_handle::type,
        "item", &relic_procgen_definition_handle::item,
        "charge", &relic_procgen_definition_handle::charge );
    ccb.new_usertype<attack_vector_definition_handle>(
        "AttackVectorDefinition", sol::no_constructor,
        "id", sol::property( &attack_vector_definition_handle::id ),
        "limb", &attack_vector_definition_handle::limb,
        "contact", &attack_vector_definition_handle::contact,
        "requires_limb", &attack_vector_definition_handle::requires_limb,
        "requires_flag", &attack_vector_definition_handle::requires_flag,
        "forbids_flag", &attack_vector_definition_handle::forbids_flag );
    ccb.new_usertype<trap_definition_handle>(
        "TrapDefinition", sol::no_constructor,
        "id", sol::property( &trap_definition_handle::id ),
        "flag", &trap_definition_handle::flag,
        "drop", &trap_definition_handle::drop,
        "on_trigger", &trap_definition_handle::on_trigger );
    ccb.new_usertype<construction_definition_handle>(
        "ConstructionDefinition", sol::no_constructor,
        "id", sol::property( &construction_definition_handle::id ),
        "requires_skill", &construction_definition_handle::requires_skill,
        "using_requirement", &construction_definition_handle::using_requirement,
        "precheck", &construction_definition_handle::precheck,
        "pre_terrain", &construction_definition_handle::pre_terrain,
        "pre_flag", &construction_definition_handle::pre_flag,
        "post_flag", &construction_definition_handle::post_flag );
    ccb.new_usertype<furniture_definition_handle>(
        "FurnitureDefinition", sol::no_constructor,
        "id", sol::property( &furniture_definition_handle::id ),
        "flag", &furniture_definition_handle::flag,
        "on_examine", &furniture_definition_handle::on_examine );
    ccb.new_usertype<terrain_definition_handle>(
        "TerrainDefinition", sol::no_constructor,
        "id", sol::property( &terrain_definition_handle::id ),
        "flag", &terrain_definition_handle::flag,
        "on_examine", &terrain_definition_handle::on_examine );
    ccb.new_usertype<gate_definition_handle>(
        "GateDefinition", sol::no_constructor,
        "id", sol::property( &gate_definition_handle::id ),
        "wall", &gate_definition_handle::wall );
    ccb.new_usertype<fault_definition_handle>(
        "FaultDefinition", sol::no_constructor,
        "id", sol::property( &fault_definition_handle::id ),
        "flag", &fault_definition_handle::flag,
        "block_fault", &fault_definition_handle::block_fault,
        "fix", &fault_definition_handle::fix );
    ccb.new_usertype<fault_fix_definition_handle>(
        "FaultFixDefinition", sol::no_constructor,
        "id", sol::property( &fault_fix_definition_handle::id ),
        "requires_skill", &fault_fix_definition_handle::requires_skill,
        "removes_fault", &fault_fix_definition_handle::removes_fault,
        "adds_fault", &fault_fix_definition_handle::adds_fault );
    ccb.new_usertype<dream_definition_handle>(
        "DreamDefinition", sol::no_constructor,
        "message", &dream_definition_handle::message );
    ccb.new_usertype<achievement_definition_handle>(
        "AchievementDefinition", sol::no_constructor,
        "id", sol::property( &achievement_definition_handle::id ),
        "hidden_by", &achievement_definition_handle::hidden_by );
    ccb.new_usertype<blacklist_definition_handle>(
        "BlacklistDefinition", sol::no_constructor,
        "entry", &blacklist_definition_handle::entry,
        "category", &blacklist_definition_handle::category,
        "species", &blacklist_definition_handle::species );
    ccb.new_usertype<map_extra_definition_handle>(
        "MapExtraDefinition", sol::no_constructor,
        "id", sol::property( &map_extra_definition_handle::id ),
        "flag", &map_extra_definition_handle::flag );
    ccb.new_usertype<weather_generator_definition_handle>(
        "WeatherGeneratorDefinition", sol::no_constructor,
        "id", sol::property( &weather_generator_definition_handle::id ),
        "blacklisted_weather",
        &weather_generator_definition_handle::blacklisted_weather,
        "whitelisted_weather",
        &weather_generator_definition_handle::whitelisted_weather,
        "clear_blacklist", &weather_generator_definition_handle::clear_blacklist,
        "clear_whitelist", &weather_generator_definition_handle::clear_whitelist );
    ccb.new_usertype<migration_definition_handle>(
        "MigrationDefinition", sol::no_constructor );
    ccb.new_usertype<shopkeeper_definition_handle>(
        "ShopkeeperDefinition", sol::no_constructor,
        "id", sol::property( &shopkeeper_definition_handle::id ),
        "entry", &shopkeeper_definition_handle::entry );
    ccb.new_usertype<trait_group_definition_handle>(
        "TraitGroupDefinition", sol::no_constructor,
        "id", sol::property( &trait_group_definition_handle::id ),
        "trait", &trait_group_definition_handle::trait,
        "group", &trait_group_definition_handle::group );
    ccb.new_usertype<monster_adjustment_definition_handle>(
        "MonsterAdjustmentDefinition", sol::no_constructor );
    impl *const transaction = pimpl_.get();
    sol::table content = lua.create_table();
    content.set_function( "TerrainTransform", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<terrain_transform_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return terrain_transform_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "PostProcessGenerator", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<post_process_generator_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return post_process_generator_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Scenario", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<scenario_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->inherits = options.get_or( "inherits", std::string() );
        const auto read_text = [&]( const char *field ) -> std::optional<detail::authored_text> {
            const sol::object value = options[field];
            if( !value.valid() || value.get_type() == sol::type::lua_nil )
            {
                return std::nullopt;
            }
            return detail::read_singular_text( value, {}, std::string( "Scenario." ) + field );
        };
        const auto read_integer = [&]( const char *field ) -> std::optional<std::int64_t> {
            const sol::optional<std::int64_t> value =
            options.get<sol::optional<std::int64_t>>( field );
            return value ? std::optional<std::int64_t>( *value ) : std::nullopt;
        };
        const auto read_boolean = [&]( const char *field ) -> std::optional<bool> {
            const sol::optional<bool> value = options.get<sol::optional<bool>>( field );
            return value ? std::optional<bool>( *value ) : std::nullopt;
        };
        const auto read_string = [&]( const char *field ) -> std::optional<std::string> {
            const sol::optional<std::string> value = options.get<sol::optional<std::string>>( field );
            return value ? std::optional<std::string>( *value ) : std::nullopt;
        };
        const auto read_ids = [&]( const char *field, std::vector<std::string> &ids,
        bool & present ) {
            const sol::optional<sol::table> values = options.get<sol::optional<sol::table>>( field );
            if( !values ) {
                return;
            }
            const std::size_t count = require_dense_array( *values,
                std::string( "Scenario." ) + field, 0, values->size() );
            for( std::size_t index = 1; index <= count; ++index ) {
                const std::string id = values->get<std::string>( index );
                if( id.empty() ) {
                    throw std::invalid_argument( std::string( "Scenario." ) + field +
                                                 " cannot contain an empty id" );
                }
                ids.push_back( id );
            }
            present = true;
        };
        definition->name = read_text( "name" );
        definition->female_name = read_text( "female_name" );
        definition->description = read_text( "description" );
        definition->female_description = read_text( "female_description" );
        definition->start_name = read_text( "start_name" );
        definition->points = read_integer( "points" );
        definition->blacklist = read_boolean( "blacklist" );
        definition->extra_professions = read_boolean( "extra_professions" );
        definition->hobbies_whitelist = read_boolean( "whitelist_hobbies" );
        definition->reveal_locale = read_boolean( "reveal_locale" );
        definition->hard_requirement = read_boolean( "hard_requirement" );
        definition->distance_initial_visibility = read_integer( "distance_initial_visibility" );
        definition->map_extra = read_string( "map_extra" );
        definition->requirement = read_string( "requirement" );
        definition->start_handler = read_string( "on_start" );
        if( !definition->start_handler ) {
            definition->start_handler = read_string( "start_handler" );
        }
        read_ids( "locations", definition->locations, definition->has_locations );
        read_ids( "professions", definition->professions, definition->has_professions );
        read_ids( "hobbies", definition->hobbies, definition->has_hobbies );
        read_ids( "allowed_traits", definition->allowed_traits, definition->has_allowed_traits );
        read_ids( "forced_traits", definition->forced_traits, definition->has_forced_traits );
        read_ids( "forbidden_traits", definition->forbidden_traits, definition->has_forbidden_traits );
        read_ids( "flags", definition->flags, definition->has_flags );
        return scenario_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "VehicleColorPalette",
    [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<vehicle_color_palette_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return vehicle_color_palette_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "MonsterGroup", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<monster_group_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->default_monster = options.get_or( "default_monster", std::string() );
        definition->is_animal = options.get_or( "is_animal", false );
        definition->is_safe = options.get_or( "is_safe", false );
        if( const auto mode = options.get<sol::optional<std::string>>( "load_mode" ) ) {
            if( *mode != "append" && *mode != "replace" ) {
                throw std::runtime_error( "monster group load_mode must be 'append' or 'replace'" );
            }
            definition->replace_layer = *mode == "replace";
        }
        return monster_group_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "OvermapConnection",
    [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<overmap_connection_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return overmap_connection_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "SpeedDescription", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<speed_description_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return speed_description_definition_handle{ std::move( definition ), transaction->token };
    } );
    content.set_function( "HarvestDropType", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<harvest_drop_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->field_dress_success = options.get_or(
                                              "field_dress_success", std::string() );
        definition->field_dress_failure = options.get_or(
                                              "field_dress_failure", std::string() );
        definition->butcher_success = options.get_or( "butcher_success", std::string() );
        definition->butcher_failure = options.get_or( "butcher_failure", std::string() );
        definition->dissect_success = options.get_or( "dissect_success", std::string() );
        definition->dissect_failure = options.get_or( "dissect_failure", std::string() );
        definition->item_group = options.get_or( "item_group", false );
        definition->dissect_only = options.get_or( "dissect_only", false );
        return harvest_drop_type_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Harvest", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<harvest_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->message = options.get_or( "message", std::string() );
        definition->leftovers = options.get_or(
                                    "leftovers", std::string( "ruined_chunks" ) );
        definition->butchery_requirements = options.get_or(
                                                "butchery_requirements", std::string( "default" ) );
        return harvest_definition_handle{ std::move( definition ), transaction->token };
    } );
    // Install constructors for native catalogs owned by this transaction.
    content.set_function( "ConstructionCategory", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<construction_category_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text( options["name"], definition->id,
            "ConstructionCategory.name" );
        return construction_category_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "ConstructionGroup", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<construction_group_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text( options["name"], definition->id,
            "ConstructionGroup.name" );
        return construction_group_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "VehiclePartLocation", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<vehicle_part_location_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = options.get_or( "name", definition->id );
        definition->description = options.get_or( "description", std::string() );
        definition->z_order = options.get_or<std::int64_t>( "z_order", 0 );
        definition->list_order = options.get_or<std::int64_t>( "list_order", 5 );
        return vehicle_part_location_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "MoodFace", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<mood_face_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return mood_face_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "DamageInfoOrder", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<damage_info_order_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->display = options.get_or( "display", std::string( "detailed" ) );
        definition->verb = detail::read_singular_text( options["verb"], {},
            "DamageInfoOrder.verb" );
        return damage_info_order_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "VehiclePartCategory", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<vehicle_part_category_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text( options["name"], definition->id,
            "VehiclePartCategory.name" );
        definition->short_name = detail::read_singular_text_or( options["short_name"],
            definition->name, "VehiclePartCategory.short_name" );
        definition->priority = options.get_or<std::int64_t>( "priority", 0 );
        return vehicle_part_category_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "NamedColor", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<named_color_definition_data>();
        definition->name = options.get_or( "name", std::string() );
        definition->id = definition->name;
        definition->red = options.get_or<std::int64_t>( "red", 0 );
        definition->green = options.get_or<std::int64_t>( "green", 0 );
        definition->blue = options.get_or<std::int64_t>( "blue", 0 );
        definition->alpha = options.get_or<std::int64_t>( "alpha", 255 );
        return named_color_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "RotatableSymbol", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<rotatable_symbol_definition_data>();
        const sol::optional<sol::table> symbols =
            options.get<sol::optional<sol::table>>( "symbols" );
        if( !symbols ) {
            throw std::runtime_error( "rotatable symbols require a symbols array" );
        }
        const std::size_t count = require_dense_array(
                                      *symbols, "rotatable symbols", 2, 4 );
        if( count != 2 && count != 4 ) {
            throw std::runtime_error( "rotatable symbols require two or four symbols" );
        }
        definition->symbols.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            const std::string symbol = symbols->raw_get<std::string>( index );
            const utf8_wrapper wrapped( symbol );
            if( wrapped.size() != 1 ) {
                throw std::runtime_error(
                    "rotatable symbols must be single Unicode codepoints" );
            }
            definition->symbols.push_back( wrapped.at( 0 ) );
        }
        definition->key = utf32_to_utf8( definition->symbols.front() );
        definition->id = definition->key;
        return rotatable_symbol_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "AsciiArt", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<ascii_art_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return ascii_art_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "LimbScore", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<limb_score_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = options.get_or( "name", definition->id );
        definition->affected_by_wounds = options.get_or( "affected_by_wounds", true );
        definition->affected_by_encumbrance =
            options.get_or( "affected_by_encumbrance", true );
        return limb_score_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "HitRange", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<hit_range_definition_data>();
        const sol::optional<sol::table> values =
            options.get<sol::optional<sol::table>>( "even_good" );
        if( !values ) {
            throw std::runtime_error( "hit range requires an even_good array" );
        }
        const std::size_t count = require_dense_array( *values, "hit range", 1, 4096 );
        definition->even_good.reserve( count );
        for( std::size_t index = 1; index <= count; ++index ) {
            definition->even_good.push_back( values->raw_get<std::int64_t>( index ) );
        }
        return hit_range_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "BashDamageProfile", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<bash_damage_profile_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return bash_damage_profile_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "ClothingMod", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<clothing_mod_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->flag = options.get_or( "flag", std::string() );
        definition->material_item = options.get_or( "material_item", std::string() );
        definition->apply_prompt = options.get_or( "apply_prompt", std::string() );
        definition->remove_prompt = options.get_or( "remove_prompt", std::string() );
        definition->restricted = options.get_or( "restricted", false );
        return clothing_mod_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "OvermapLandUseCode", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<overmap_land_use_code_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->code = options.get_or<std::int64_t>( "code", 0 );
        definition->name = options.get_or( "name", definition->id );
        definition->description = options.get_or( "description", std::string() );
        definition->color = options.get_or( "color", std::string( "black" ) );
        const std::string symbol = options.get_or( "symbol", std::string() );
        const utf8_wrapper wrapped( symbol );
        if( wrapped.size() != 1 ) {
            throw std::runtime_error(
                "overmap land-use codes require one Unicode symbol" );
        }
        definition->symbol = wrapped.at( 0 );
        return overmap_land_use_code_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "OvermapVision", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<overmap_vision_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return overmap_vision_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "OvermapLocation", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<overmap_location_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        overmap_location_definition_handle handle{ std::move( definition ), transaction->token };
        const auto read_list = [&options, &handle]( const char *key, auto add ) {
            const sol::object option = options.raw_get<sol::object>( key );
            if( !option.valid() || option.get_type() == sol::type::nil ) {
                return;
            }
            const sol::table entries = option.as<sol::table>();
            const std::size_t count = require_dense_array( entries, key, 0,
                std::numeric_limits<std::size_t>::max() );
            for( std::size_t i = 1; i <= count; ++i ) {
                ( handle.*add )( entries.raw_get<std::string>( i ) );
            }
        };
        read_list( "terrains", &overmap_location_definition_handle::terrain );
        read_list( "flags", &overmap_location_definition_handle::terrain_flag );
        return handle;
    } );
    content.set_function( "MapExtraCollection", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<map_extra_collection_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->chance = options.get_or<std::int64_t>( "chance", 0 );
        return map_extra_collection_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "VehicleGroup", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<vehicle_group_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return vehicle_group_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "VehiclePlacement", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<vehicle_placement_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        vehicle_placement_definition_handle handle{
            std::move( definition ), transaction->token
        };
        if( const sol::optional<sol::table> locations =
                options.get<sol::optional<sol::table>>( "locations" ) ) {
            const std::size_t count = require_dense_array(
                                          *locations, "vehicle placement locations", 1, 1024 );
            for( std::size_t index = 1; index <= count; ++index ) {
                handle.location( locations->raw_get<sol::table>( index ) );
            }
        }
        return handle;
    } );
    content.set_function( "VehicleSpawn", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<vehicle_spawn_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return vehicle_spawn_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "FaultGroup", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<fault_group_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return fault_group_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "ExplosionLight", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<explosion_light_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return explosion_light_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "AddictionType", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<addiction_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = options.get_or( "name", std::string() );
        definition->type_name = options.get_or( "type_name", std::string() );
        definition->description = options.get_or( "description", std::string() );
        definition->craving_morale = options.get_or( "craving_morale", std::string() );
        if( const sol::optional<std::int64_t> sated = options.get<sol::optional<std::int64_t>>
            ( "sated_turns" ) ) {
            if( *sated < 0 || *sated > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument( "addiction type sated_turns must be a non-negative 32-bit integer" );
            }
            definition->sated_turns = *sated;
        }
        if( const sol::optional<sol::table> effects =
                options.get<sol::optional<sol::table>>( "satisfying_effects" ) ) {
            const std::size_t count = require_dense_array(
                                          *effects, "addiction satisfying_effects", 0, 256 );
            definition->satisfying_effects.reserve( count );
            for( std::size_t index = 1; index <= count; ++index ) {
                const sol::object entry = effects->raw_get<sol::object>( index );
                if( !entry.is<std::string>() ) {
                    throw std::invalid_argument( "addiction satisfying_effects entries must be strings" );
                }
                definition->satisfying_effects.push_back( entry.as<std::string>() );
            }
        }
        return addiction_type_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "CharacterModifier", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<character_modifier_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->description = options.get_or( "description", std::string() );
        definition->operation = options.get_or( "operation", std::string( "multiply" ) );
        return character_modifier_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "StartLocation", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<start_location_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text(
                               options.get<sol::object>( "name" ), {}, "start location name" );
        return start_location_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "ClimbingAid", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<climbing_aid_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->slip_chance_modifier = options.get_or<std::int64_t>(
                                               "slip_chance_modifier", 0 );
        return climbing_aid_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "WeatherType", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<weather_type_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text( options["name"], {}, "WeatherType.name" );
        definition->color = options.get_or( "color", std::string( "white" ) );
        definition->map_color = options.get_or( "map_color", std::string( "white" ) );
        definition->symbol = options.get_or( "symbol", std::string( "%" ) );
        definition->sun_symbol = options.get_or( "sun_symbol", std::string( "☼" ) );
        definition->ranged_penalty = options.get_or<std::int64_t>( "ranged_penalty", 0 );
        definition->sight_penalty = options.get_or( "sight_penalty", 1.0 );
        definition->light_modifier = options.get_or<std::int64_t>( "light_modifier", 0 );
        definition->temperature_delta_kelvin = options.get_or( "temperature_delta_kelvin", 0.0 );
        definition->light_multiplier = options.get_or( "light_multiplier", 1.0 );
        definition->sun_multiplier = options.get_or( "sun_multiplier", 1.0 );
        definition->sound_attenuation = options.get_or<std::int64_t>( "sound_attenuation", 0 );
        definition->dangerous = options.get_or( "dangerous", false );
        definition->precipitation = options.get_or( "precipitation", std::string( "none" ) );
        definition->rains = options.get_or( "rains", false );
        definition->tiles_animation = options.get_or( "tiles_animation", std::string() );
        definition->sound_category = options.get_or( "sound_category", std::string( "silent" ) );
        definition->priority = options.get_or<std::int64_t>( "priority", 0 );
        return weather_type_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "EventTransformation", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<event_transformation_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->source = event_transformation_definition_handle::source( options );
        return event_transformation_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "EventStatistic", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<event_statistic_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->statistic_type = options.get_or(
                                         "statistic_type",
                                         options.get_or( "stat_type", std::string() ) );
        definition->source = event_transformation_definition_handle::source( options );
        definition->field = options.get_or( "field", std::string() );
        definition->description = options.get_or( "description", std::string() );
        definition->description_plural = options.get_or(
                                             "description_plural", std::string() );
        return event_statistic_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "RelicProcgen", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<relic_procgen_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return relic_procgen_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "AttackVector", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<attack_vector_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->weapon = options.get_or( "weapon", false );
        definition->strict_limbs = options.get_or( "strict_limbs", false );
        definition->armor_bonus = options.get_or( "armor_bonus", true );
        definition->encumbrance_limit = options.get_or<std::int64_t>(
                                            "encumbrance_limit", 100 );
        definition->health_percent_limit = options.get_or<std::int64_t>(
                                               "health_percent_limit", 10 );
        return attack_vector_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Trap", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<trap_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        const sol::object name = options["name"];
        if( !name.valid() || name.get_type() == sol::type::nil ) {
            throw std::runtime_error( "Trap.name is required" );
        }
        definition->name = detail::read_singular_text( name, {}, "Trap.name" );
        definition->color = options.get_or( "color", std::string() );
        definition->symbol = options.get_or( "symbol", std::string() );
        definition->visibility = options.get_or<std::int64_t>( "visibility", 1 );
        definition->avoidance = options.get_or<std::int64_t>( "avoidance", 0 );
        definition->difficulty = options.get_or<std::int64_t>( "difficulty", 0 );
        definition->action = options.get_or( "action", std::string() );
        definition->spell = options.get_or( "spell", std::string() );
        definition->trigger_handler = options.get_or(
                                          "on_trigger",
                                          options.get_or( "trigger_handler", std::string() ) );
        if( definition->action.empty() && !definition->trigger_handler.empty() ) {
            definition->action = "none";
        }
        definition->memorial_male = detail::read_singular_text( options["memorial_male"], {},
            "Trap.memorial_male" );
        definition->memorial_female = detail::read_singular_text( options["memorial_female"], {},
            "Trap.memorial_female" );
        definition->trigger_message_u = detail::read_singular_text( options["trigger_message_u"], {},
            "Trap.trigger_message_u" );
        definition->trigger_message_npc = detail::read_singular_text( options["trigger_message_npc"], {},
            "Trap.trigger_message_npc" );
        definition->trap_radius = options.get_or<std::int64_t>( "trap_radius", 0 );
        definition->benign = options.get_or( "benign", false );
        definition->always_invisible = options.get_or( "always_invisible", false );
        definition->funnel_radius = options.get_or<std::int64_t>( "funnel_radius", 0 );
        definition->comfort = options.get_or<std::int64_t>( "comfort", 0 );
        definition->trigger_weight_grams =
            options.get_or<std::int64_t>( "trigger_weight_grams", 500 );
        definition->sound_threshold_min =
            options.get_or<std::int64_t>( "sound_threshold_min", 0 );
        definition->sound_threshold_max =
            options.get_or<std::int64_t>( "sound_threshold_max", 0 );
        return trap_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Construction", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<construction_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->group = options.get_or( "group", std::string() );
        definition->category = options.get_or( "category", std::string() );
        definition->pre_note = options.get_or( "pre_note", std::string() );
        definition->post_terrain = options.get_or( "post_terrain", std::string() );
        definition->time_moves = options.get_or<std::int64_t>( "duration_moves", 0 );
        definition->activity_level = options.get_or( "activity_level", 1.0 );
        definition->byproducts = options.get_or( "byproducts", std::string() );
        const sol::object requirements = options["requirements"];
        if( requirements.valid() && requirements.get_type() != sol::type::nil ) {
            definition->inline_requirements = transaction->item_content.read_inline_requirement(
                                                  requirements );
        }
        return construction_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Furniture", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<furniture_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text( options["name"], {}, "Furniture.name" );
        definition->description = detail::read_singular_text( options["description"], {},
            "Furniture.description" );
        definition->color = options.get_or( "color", std::string() );
        definition->symbol = options.get_or( "symbol", std::string() );
        definition->looks_like = options.get_or( "looks_like", std::string() );
        definition->coverage = options.get_or<std::int64_t>( "coverage", 0 );
        definition->movecost = options.get_or<std::int64_t>( "move_cost_mod", 0 );
        definition->required_str = options.get_or<std::int64_t>( "required_str", 0 );
        definition->light_emitted = options.get_or<std::int64_t>( "light_emitted", 0 );
        definition->comfort = options.get_or<std::int64_t>( "comfort", 0 );
        if( const sol::optional<std::int64_t> volume = options["max_volume_ml"] ) {
            definition->max_volume_ml = *volume;
        }
        definition->mass_grams = options.get_or<std::int64_t>( "mass_grams", 0 );
        definition->keg_capacity_ml = options.get_or<std::int64_t>( "keg_capacity_ml", 0 );
        definition->transparent = options.get_or( "transparent", false );
        definition->open = options.get_or( "open", std::string() );
        definition->close = options.get_or( "close", std::string() );
        definition->lockpick_result = options.get_or( "lockpick_result", std::string() );
        definition->crafting_pseudo_item =
            options.get_or( "crafting_pseudo_item", std::string() );
        definition->deployed_item = options.get_or( "deployed_item", std::string() );
        definition->builtin_examine = options.get_or( "builtin_examine", std::string() );
        if( const auto multiplier = options.get<std::optional<double>>( "surgery_skill_multiplier" ) ) {
            if( !std::isfinite( *multiplier ) || *multiplier <= 0 ||
                *multiplier > std::numeric_limits<float>::max() ) {
                throw std::runtime_error( "furniture surgery skill multiplier must be a positive native number" );
            }
            definition->surgery_skill_multiplier = static_cast<float>( *multiplier );
        }
        if( const auto bash = options.get<std::optional<sol::table>>( "bash" ) ) {
            definition->bash = read_tile_bash( *bash );
        }
        definition->deconstruct_drops = options.get<std::optional<std::string>>( "deconstruct_drops" );
        definition->examine_handler = options.get_or(
                                          "on_examine",
                                          options.get_or( "examine_handler", std::string() ) );
        definition->examine_name = options.get_or( "examine_name", std::string() );
        return furniture_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Terrain", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<terrain_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->copy_from = options.get_or( "copy_from", std::string() );
        definition->name = detail::read_singular_text( options["name"], {}, "Terrain.name" );
        if( const sol::object description = options["description"];
            description.get_type() != sol::type::nil ) {
            definition->description = detail::read_singular_text( description, {}, "Terrain.description" );
        }
        definition->color = options.get_or( "color", std::string() );
        definition->symbol = options.get_or( "symbol", std::string() );
        definition->looks_like = options.get<std::optional<std::string>>( "looks_like" );
        definition->coverage = options.get<std::optional<std::int64_t>>( "coverage" );
        definition->movecost = options.get<std::optional<std::int64_t>>( "move_cost" );
        definition->light_emitted = options.get<std::optional<std::int64_t>>( "light_emitted" );
        definition->comfort = options.get<std::optional<std::int64_t>>( "comfort" );
        definition->max_volume_ml = options.get<std::optional<std::int64_t>>( "max_volume_ml" );
        definition->heat_radiation = options.get<std::optional<std::int64_t>>( "heat_radiation" );
        definition->transparent = options.get<std::optional<bool>>( "transparent" );
        definition->open = options.get_or( "open", std::string() );
        definition->close = options.get_or( "close", std::string() );
        definition->transforms_into = options.get_or( "transforms_into", std::string() );
        definition->roof = options.get<std::optional<std::string>>( "roof" );
        definition->lockpick_result = options.get<std::optional<std::string>>( "lockpick_result" );
        definition->trap = options.get<std::optional<std::string>>( "trap" );
        const auto read_groups = [&options]( const char *key ) -> std::optional<std::vector<std::string>> {
            const auto groups = options.get<std::optional<sol::table>>( key );
            if( !groups )
            {
                return std::nullopt;
            }
            const std::size_t count = require_dense_array( *groups, key, 0, 1024 );
            std::vector<std::string> result;
            result.reserve( count );
            for( std::size_t index = 1; index <= count; ++index )
            {
                result.push_back( groups->raw_get<std::string>( index ) );
            }
            return result;
        };
        definition->connect_groups = read_groups( "connect_groups" );
        definition->connects_to = read_groups( "connects_to" );
        if( const auto rgb = options.get<std::optional<sol::table>>( "light_color" ) ) {
            require_dense_array( *rgb, "terrain light color", 3, 3 );
            std::array<int, 3> channels;
            for( std::size_t index = 0; index < channels.size(); ++index ) {
                const auto value = rgb->raw_get<std::int64_t>( index + 1 );
                if( value < 0 || value > 255 ) {
                    throw std::runtime_error( "terrain light color requires RGB channels from 0 to 255" );
                }
                channels[index] = static_cast<int>( value );
            }
            definition->light_color = channels;
        }
        if( const auto bash = options.get<std::optional<sol::table>>( "bash" ) ) {
            definition->bash = read_tile_bash( *bash );
        }
        if( const auto shoot = options.get<std::optional<sol::table>>( "shoot" ) ) {
            definition->shoot = read_tile_shoot( *shoot );
        }
        definition->examine_handler = options.get_or(
                                          "on_examine",
                                          options.get_or( "examine_handler", std::string() ) );
        definition->examine_name = options.get_or( "examine_name", std::string() );
        return terrain_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Gate", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<gate_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->door = options.get_or( "door", std::string() );
        definition->floor = options.get_or( "floor", std::string() );
        definition->pull_message = options.get_or( "pull_message", std::string() );
        definition->open_message = options.get_or( "open_message", std::string() );
        definition->close_message = options.get_or( "close_message", std::string() );
        definition->fail_message = options.get_or( "fail_message", std::string() );
        definition->moves = options.get_or<std::int64_t>( "moves", 0 );
        definition->bashing_damage = options.get_or<std::int64_t>( "bashing_damage", 0 );
        return gate_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Fault", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<fault_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->fault_type = options.get_or( "fault_type", std::string() );
        definition->name = options.get_or( "name", std::string() );
        definition->description = options.get_or( "description", std::string() );
        definition->item_prefix = options.get_or( "item_prefix", std::string() );
        definition->item_suffix = options.get_or( "item_suffix", std::string() );
        definition->message = options.get_or( "message", std::string() );
        // Legacy faults default to the "bad" display color.
        definition->color = options.get_or( "color", std::string( "bad" ) );
        definition->price_modifier = options.get_or( "price_modifier", 1.0 );
        definition->degradation_mod = options.get_or<std::int64_t>( "degradation_mod", 0 );
        definition->instant_damage = options.get_or<std::int64_t>( "instant_damage", 0 );
        definition->contact_area_mod = options.get_or( "contact_area_mod", 1.0 );
        definition->rolling_resistance_mod =
            options.get_or( "rolling_resistance_mod", 1.0 );
        // Legacy faults default to no vehicle move penalty.
        definition->vehicle_move_penalty_mod =
            options.get_or<std::int64_t>( "vehicle_move_penalty_mod", 0 );
        definition->encumbrance_mod_flat =
            options.get_or<std::int64_t>( "encumbrance_mod_flat", 0 );
        definition->encumbrance_mod_mult =
            options.get_or( "encumbrance_mod_mult", 1.0 );
        definition->affected_by_degradation =
            options.get_or( "affected_by_degradation", false );
        return fault_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "FaultFix", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<fault_fix_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = options.get_or( "name", std::string() );
        definition->success_msg = options.get_or( "success_msg", std::string() );
        definition->time_seconds = options.get_or<std::int64_t>( "time_seconds", 0 );
        definition->mod_damage = options.get_or<std::int64_t>( "mod_damage", 0 );
        definition->mod_degradation =
            options.get_or<std::int64_t>( "mod_degradation", 0 );
        return fault_fix_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Dream", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<dream_definition_data>();
        definition->category = options.get_or( "category", std::string() );
        definition->strength = options.get_or<std::int64_t>( "strength", 0 );
        return dream_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Achievement", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<achievement_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = options.get_or( "name", std::string() );
        definition->description = options.get_or( "description", std::string() );
        definition->is_conduct = options.get_or( "is_conduct", false );
        return achievement_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Blacklist", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<detail::platform_blacklist_data>();
        definition->kind = options.get_or( "kind", std::string() );
        definition->whitelist = options.get_or( "whitelist", false );
        definition->exclusive = options.get_or( "exclusive", false );
        if( definition->exclusive && ( definition->kind != "monster" || !definition->whitelist ) ) {
            throw std::runtime_error( "exclusive mode requires a monster whitelist" );
        }
        return blacklist_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "MapExtra", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<map_extra_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = detail::read_singular_text( options["name"], {}, "MapExtra.name" );
        definition->description = detail::read_singular_text( options["description"], {},
            "MapExtra.description" );
        definition->generator_id = options.get_or( "generator_id", std::string() );
        definition->generator_method = io::string_to_enum<map_extra_method>(
                                           options.get_or( "generator_method", std::string( "null" ) ) );
        definition->visibility = io::string_to_enum<map_extra_visibility>(
                                     options.get_or( "autonote_visibility", std::string( "none" ) ) );
        if( definition->generator_method != map_extra_method::null && definition->generator_id.empty() ) {
            throw std::invalid_argument( "MapExtra generator_method requires a generator_id" );
        }
        if( const sol::optional<sol::table> levels =
                options.get<sol::optional<sol::table>>( "z_levels" ) ) {
            require_dense_array( *levels, "MapExtra.z_levels", 2, 2 );
            const lua_Integer minimum = levels->raw_get<lua_Integer>( 1 );
            const lua_Integer maximum = levels->raw_get<lua_Integer>( 2 );
            if( minimum > maximum || minimum < std::numeric_limits<int>::min() ||
                maximum > std::numeric_limits<int>::max() ) {
                throw std::invalid_argument( "MapExtra.z_levels requires an ascending pair of integers" );
            }
            definition->z_levels.emplace( static_cast<int>( minimum ), static_cast<int>( maximum ) );
        }
        definition->symbol = options.get_or( "symbol", std::string() );
        definition->color = options.get_or( "color", std::string() );
        return map_extra_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "WeatherGenerator",
    [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<weather_generator_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->inherits = options.get_or( "inherits", std::string() );
        const auto read_number = [&]( const char *field ) -> std::optional<double> {
            const sol::optional<double> value = options.get<sol::optional<double>>( field );
            return value ? std::optional<double>( *value ) : std::nullopt;
        };
        const auto read_integer = [&]( const char *field ) -> std::optional<std::int64_t> {
            const sol::optional<std::int64_t> value =
            options.get<sol::optional<std::int64_t>>( field );
            return value ? std::optional<std::int64_t>( *value ) : std::nullopt;
        };
        const sol::optional<std::string> climate_station =
            options.get<sol::optional<std::string>>( "climate_station" );
        if( climate_station ) {
            definition->climate_station = *climate_station;
        }
        definition->base_temperature = read_number( "base_temperature" );
        definition->base_humidity = read_number( "base_humidity" );
        definition->base_pressure = read_number( "base_pressure" );
        definition->base_wind = read_number( "base_wind" );
        definition->base_wind_distrib_peaks = read_integer( "base_wind_distrib_peaks" );
        definition->base_wind_season_variation = read_integer( "base_wind_season_variation" );
        definition->summer_temp_manual_mod = read_integer( "summer_temp_manual_mod" );
        definition->spring_temp_manual_mod = read_integer( "spring_temp_manual_mod" );
        definition->autumn_temp_manual_mod = read_integer( "autumn_temp_manual_mod" );
        definition->winter_temp_manual_mod = read_integer( "winter_temp_manual_mod" );
        definition->spring_humidity_manual_mod = read_integer( "spring_humidity_manual_mod" );
        definition->summer_humidity_manual_mod = read_integer( "summer_humidity_manual_mod" );
        definition->autumn_humidity_manual_mod = read_integer( "autumn_humidity_manual_mod" );
        definition->winter_humidity_manual_mod = read_integer( "winter_humidity_manual_mod" );
        return weather_generator_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Migration",
    [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<detail::platform_migration_data>();
        definition->kind = options.get_or( "kind", std::string() );
        definition->from_id = options.get_or( "from", std::string() );
        definition->to_id = options.get_or( "to", std::string() );
        return migration_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    const auto make_shopkeeper = [transaction]( const sol::table & options,
    const std::string & kind ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<shopkeeper_blacklist_definition_data>();
        definition->kind = kind;
        definition->id = options.get_or( "id", std::string() );
        definition->message = detail::read_singular_text( options["message"], {}, "shopkeeper message" );
        definition->predicate = options.get_or( "predicate", std::string() );
        definition->default_rate = options.get_or<std::int64_t>(
                                       "default_rate", kind == "consumption" ? -1 : 0 );
        definition->junk_threshold_cents = options.get_or<std::int64_t>(
                                               "junk_threshold_cents", 1 );
        return shopkeeper_definition_handle{
            std::move( definition ), transaction->token
        };
    };
    content.set_function( "ShopkeeperBlacklist",
    [make_shopkeeper]( const sol::table & options ) {
        return make_shopkeeper( options, "blacklist" );
    } );
    content.set_function( "ShopkeeperWhitelist",
    [make_shopkeeper]( const sol::table & options ) {
        return make_shopkeeper( options, "whitelist" );
    } );
    content.set_function( "ShopkeeperConsumptionRates",
    [make_shopkeeper]( const sol::table & options ) {
        return make_shopkeeper( options, "consumption" );
    } );
    content.set_function( "TraitGroup",
    [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<trait_group_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        return trait_group_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "MonsterAdjustment",
    [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<monster_adjustment_definition_data>();
        definition->species = options.get_or( "species", std::string() );
        definition->stat = options.get_or( "stat", std::string() );
        definition->stat_adjust = options.get_or( "stat_adjust", 1.0 );
        definition->flag = options.get_or( "flag", std::string() );
        definition->flag_val = options.get_or( "flag_val", false );
        definition->special = options.get_or( "special", std::string() );
        return monster_adjustment_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    content.set_function( "Conduct", [transaction]( const sol::table & options ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        auto definition = std::make_shared<achievement_definition_data>();
        definition->id = options.get_or( "id", std::string() );
        definition->name = options.get_or( "name", std::string() );
        definition->description = options.get_or( "description", std::string() );
        definition->is_conduct = true;
        return achievement_definition_handle{
            std::move( definition ), transaction->token
        };
    } );
    auto register_catalog = [transaction]( auto handle, auto & registrations,
    const definition_operation operation, const char *kind ) {
        if( handle.token != transaction->token ) {
            throw std::runtime_error( std::string( "cannot register a " ) + kind +
                                      " definition owned by another Mod" );
        }
        require_building_handle( handle.token, *handle.definition, kind );
        handle.definition->registered = true;
        if( operation == definition_operation::edit ) {
            const auto target = std::find_if(
                                    registrations.rbegin(), registrations.rend(),
            [&handle]( const auto & entry ) {
                return entry.definition->id == handle.definition->id;
            } );
            if( target == registrations.rend() ) {
                handle.definition->registered = false;
                throw std::runtime_error( std::string( "edit requires a " ) + kind +
                                          " staged earlier by this Mod" );
            }
            target->definition = handle.definition;
            return;
        }
        registrations.push_back( { operation, handle.definition } );
    };

    auto mt_dispatch = std::make_shared <
                       std::unordered_map < const void *,
                       std::function<bool( const sol::object &, definition_operation )> >> ();
    auto register_definition = [transaction, register_catalog, mt_dispatch](
    const sol::object & value, definition_operation operation ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const void *const mt = lua_object_metatable_key( value );
        if( mt != nullptr ) {
            const auto cached = mt_dispatch->find( mt );
            if( cached != mt_dispatch->end() && cached->second( value, operation ) ) {
                return;
            }
        }
        const auto cache_sub = [&]( auto & sub ) -> bool {
            if( !sub.register_definition( value, static_cast<int>( operation ) ) )
        {
            return false;
        }
        if( mt != nullptr )
        {
            ( *mt_dispatch )[mt] = [&sub]( const sol::object & v,
                                               const definition_operation op ) -> bool {
                    return sub.register_definition( v, static_cast<int>( op ) );
                };
            }
            return true;
        };
        if( cache_sub( transaction->item_content ) ||
            cache_sub( transaction->presentation ) ||
            cache_sub( transaction->creatures ) ||
            cache_sub( transaction->character ) ||
            cache_sub( transaction->worldgen ) ||
            cache_sub( transaction->world ) ) {
            return;
        }
        const auto try_top_catalog = [&]( const auto & tag, auto & registrations,
        const char *kind ) -> bool {
            using handle_type = std::decay_t<decltype( tag )>;
            if( !value.is<handle_type>() )
            {
                return false;
            }
            auto dispatch = [register_catalog, &registrations, kind](
                const sol::object & v, const definition_operation op ) -> bool {
                if( !v.is<handle_type>() )
            {
                return false;
            }
            register_catalog( v.as<handle_type>(), registrations, op, kind );
            return true;
        };
        if( mt != nullptr )
            {
                ( *mt_dispatch )[mt] = dispatch;
            }
            dispatch( value, operation );
            return true;
        };
        if( try_top_catalog( construction_group_definition_handle{},
                             transaction->construction_groups, "construction group" ) ||
            try_top_catalog( monster_group_definition_handle{},
                             transaction->monster_groups, "monster group" ) ||
            try_top_catalog( character_modifier_definition_handle{},
                             transaction->character_modifiers, "character modifier" ) ||
            try_top_catalog( terrain_definition_handle{},
                             transaction->terrain, "terrain" ) ||
            try_top_catalog( furniture_definition_handle{},
                             transaction->furniture, "furniture" ) ||
            try_top_catalog( construction_definition_handle{},
                             transaction->constructions, "construction" ) ||
            try_top_catalog( trap_definition_handle{},
                             transaction->traps, "trap" ) ||
            try_top_catalog( gate_definition_handle{},
                             transaction->gates, "gate" ) ||
            try_top_catalog( fault_definition_handle{},
                             transaction->faults, "fault" ) ||
            try_top_catalog( fault_fix_definition_handle{},
                             transaction->fault_fixes, "fault fix" ) ||
            try_top_catalog( terrain_transform_definition_handle{},
                             transaction->terrain_transforms, "terrain transform" ) ||
            try_top_catalog( post_process_generator_definition_handle{},
                             transaction->post_process_generators, "post-process generator" ) ||
            try_top_catalog( scenario_definition_handle{},
                             transaction->scenarios, "scenario" ) ||
            try_top_catalog( vehicle_color_palette_definition_handle{},
                             transaction->vehicle_color_palettes, "vehicle color palette" ) ||
            try_top_catalog( overmap_connection_definition_handle{},
                             transaction->overmap_connections, "overmap connection" ) ||
            try_top_catalog( speed_description_definition_handle{},
                             transaction->speed_descriptions, "speed description" ) ||
            try_top_catalog( harvest_drop_type_definition_handle{},
                             transaction->harvest_drop_types, "harvest drop type" ) ||
            try_top_catalog( harvest_definition_handle{},
                             transaction->harvests, "harvest" ) ||
            try_top_catalog( construction_category_definition_handle{},
                             transaction->construction_categories, "construction category" ) ||
            try_top_catalog( vehicle_part_location_definition_handle{},
                             transaction->vehicle_part_locations, "vehicle part location" ) ||
            try_top_catalog( mood_face_definition_handle{},
                             transaction->mood_faces, "mood face" ) ||
            try_top_catalog( damage_info_order_definition_handle{},
                             transaction->damage_info_orders, "damage info order" ) ||
            try_top_catalog( vehicle_part_category_definition_handle{},
                             transaction->vehicle_part_categories, "vehicle part category" ) ||
            try_top_catalog( named_color_definition_handle{},
                             transaction->named_colors, "named color" ) ||
            try_top_catalog( rotatable_symbol_definition_handle{},
                             transaction->rotatable_symbols, "rotatable symbol" ) ||
            try_top_catalog( ascii_art_definition_handle{},
                             transaction->ascii_arts, "ASCII art" ) ||
            try_top_catalog( limb_score_definition_handle{},
                             transaction->limb_scores, "limb score" ) ||
            try_top_catalog( hit_range_definition_handle{},
                             transaction->hit_ranges, "hit range" ) ||
            try_top_catalog( bash_damage_profile_definition_handle{},
                             transaction->bash_damage_profiles, "bash damage profile" ) ||
            try_top_catalog( clothing_mod_definition_handle{},
                             transaction->clothing_mods, "clothing modification" ) ||
            try_top_catalog( overmap_land_use_code_definition_handle{},
                             transaction->overmap_land_use_codes, "overmap land-use code" ) ||
            try_top_catalog( overmap_vision_definition_handle{},
                             transaction->overmap_visions, "overmap vision" ) ||
            try_top_catalog( overmap_location_definition_handle{},
                             transaction->overmap_locations, "overmap location" ) ||
            try_top_catalog( map_extra_collection_definition_handle{},
                             transaction->map_extra_collections, "map-extra collection" ) ||
            try_top_catalog( vehicle_group_definition_handle{},
                             transaction->vehicle_groups, "vehicle group" ) ||
            try_top_catalog( vehicle_placement_definition_handle{},
                             transaction->vehicle_placements, "vehicle placement" ) ||
            try_top_catalog( vehicle_spawn_definition_handle{},
                             transaction->vehicle_spawns, "vehicle spawn" ) ||
            try_top_catalog( fault_group_definition_handle{},
                             transaction->fault_groups, "fault group" ) ||
            try_top_catalog( explosion_light_definition_handle{},
                             transaction->explosion_lights, "explosion light" ) ||
            try_top_catalog( addiction_type_definition_handle{},
                             transaction->addiction_types, "addiction type" ) ||
            try_top_catalog( start_location_definition_handle{},
                             transaction->start_locations, "start location" ) ||
            try_top_catalog( climbing_aid_definition_handle{},
                             transaction->climbing_aids, "climbing aid" ) ||
            try_top_catalog( weather_type_definition_handle{},
                             transaction->weather_types, "weather type" ) ||
            try_top_catalog( event_transformation_definition_handle{},
                             transaction->event_transformations, "event transformation" ) ||
            try_top_catalog( event_statistic_definition_handle{},
                             transaction->event_statistics, "event statistic" ) ||
            try_top_catalog( relic_procgen_definition_handle{},
                             transaction->relic_procgens, "relic procgen" ) ||
            try_top_catalog( attack_vector_definition_handle{},
                             transaction->attack_vectors, "attack vector" ) ||
            try_top_catalog( map_extra_definition_handle{},
                             transaction->map_extras, "map extra" ) ||
            try_top_catalog( weather_generator_definition_handle{},
                             transaction->weather_generators, "weather generator" ) ||
            try_top_catalog( shopkeeper_definition_handle{},
                             transaction->shopkeeper_rules, "shopkeeper rule" ) ||
            try_top_catalog( trait_group_definition_handle{},
                             transaction->trait_groups, "trait group" ) ) {
            return;
        }
        if( value.is<dream_definition_handle>() ) {
            auto dispatch = [transaction]( const sol::object & v,
            const definition_operation op ) -> bool {
                if( !v.is<dream_definition_handle>() )
            {
                return false;
            }
            dream_definition_handle handle = v.as<dream_definition_handle>();
            if( handle.token != transaction->token )
            {
                throw std::runtime_error( "cannot register a dream definition owned by another Mod" );
                }
                require_building_handle( handle.token, *handle.definition, "dream" );
                handle.definition->registered = true;
                if( op == definition_operation::edit )
            {
                throw std::runtime_error( "dreams cannot be edited" );
                }
                transaction->dreams.push_back( { op, handle.definition } );
                return true;
            };
            if( mt != nullptr ) {
                ( *mt_dispatch )[mt] = dispatch;
            }
            dispatch( value, operation );
            return;
        }
        if( value.is<achievement_definition_handle>() ) {
            auto dispatch = [transaction]( const sol::object & v,
            const definition_operation op ) -> bool {
                if( !v.is<achievement_definition_handle>() )
            {
                return false;
            }
            achievement_definition_handle handle = v.as<achievement_definition_handle>();
            if( handle.token != transaction->token )
            {
                throw std::runtime_error( "cannot register an achievement definition owned by another Mod" );
                }
                require_building_handle( handle.token, *handle.definition, "achievement" );
                if( op != definition_operation::add )
            {
                throw std::runtime_error( "achievements cannot be edited or replaced" );
                }
                handle.definition->registered = true;
                transaction->achievements.push_back( { op, handle.definition } );
                return true;
            };
            if( mt != nullptr ) {
                ( *mt_dispatch )[mt] = dispatch;
            }
            dispatch( value, operation );
            return;
        }
        if( value.is<blacklist_definition_handle>() ) {
            auto dispatch = [transaction]( const sol::object & v,
            const definition_operation op ) -> bool {
                if( !v.is<blacklist_definition_handle>() )
            {
                return false;
            }
            blacklist_definition_handle handle = v.as<blacklist_definition_handle>();
            if( handle.token != transaction->token )
            {
                throw std::runtime_error( "cannot register a blacklist definition owned by another Mod" );
                }
                require_building_handle( handle.token, *handle.definition, "blacklist" );
                if( op != definition_operation::add &&
                    ( op != definition_operation::replace || handle.definition->kind != "scenario" ) )
            {
                throw std::runtime_error( "only scenario blacklists support replacement" );
                }
                handle.definition->registered = true;
                transaction->blacklists.push_back( { op, handle.definition } );
                return true;
            };
            if( mt != nullptr ) {
                ( *mt_dispatch )[mt] = dispatch;
            }
            dispatch( value, operation );
            return;
        }
        if( value.is<monster_adjustment_definition_handle>() ) {
            auto dispatch = [transaction]( const sol::object & v,
            const definition_operation op ) -> bool {
                if( !v.is<monster_adjustment_definition_handle>() )
            {
                return false;
            }
            monster_adjustment_definition_handle handle =
            v.as<monster_adjustment_definition_handle>();
            if( handle.token != transaction->token )
            {
                throw std::runtime_error( "cannot register a monster adjustment owned by another Mod" );
                }
                require_building_handle( handle.token, *handle.definition, "monster adjustment" );
                if( op != definition_operation::add )
            {
                throw std::runtime_error( "monster adjustments cannot be edited or replaced" );
                }
                handle.definition->registered = true;
                transaction->monster_adjustments.push_back( { op, handle.definition } );
                return true;
            };
            if( mt != nullptr ) {
                ( *mt_dispatch )[mt] = dispatch;
            }
            dispatch( value, operation );
            return;
        }
        if( value.is<migration_definition_handle>() ) {
            auto dispatch = [transaction]( const sol::object & v,
            const definition_operation op ) -> bool {
                if( !v.is<migration_definition_handle>() )
            {
                return false;
            }
            migration_definition_handle handle = v.as<migration_definition_handle>();
            if( handle.token != transaction->token )
            {
                throw std::runtime_error( "cannot register a migration definition owned by another Mod" );
                }
                require_building_handle( handle.token, *handle.definition, "migration" );
                if( op != definition_operation::add )
            {
                throw std::runtime_error( "migrations cannot be edited or replaced" );
                }
                handle.definition->registered = true;
                transaction->migrations.push_back( { op, handle.definition } );
                return true;
            };
            if( mt != nullptr ) {
                ( *mt_dispatch )[mt] = dispatch;
            }
            dispatch( value, operation );
            return;
        }
        throw std::runtime_error(
            "content registration requires a native Platform definition" );
    };
    content.set_function( "extend_monster_group",
    [transaction, register_catalog]( const monster_group_definition_handle & handle ) {
        register_catalog( handle, transaction->monster_groups, definition_operation::extend,
                          "monster group" );
    } );
    content.set_function( "upsert_construction_group",
    [transaction, register_catalog]( const construction_group_definition_handle & handle ) {
        register_catalog( handle, transaction->construction_groups, definition_operation::upsert,
                          "construction group" );
    } );
    content.set_function( "add", [register_definition]( const sol::object & value ) {
        register_definition( value, definition_operation::add );
    } );
    content.set_function( "replace", [register_definition]( const sol::object & value ) {
        register_definition( value, definition_operation::replace );
    } );
    content.set_function( "edit", [register_definition]( const sol::object & value ) {
        register_definition( value, definition_operation::edit );
    } );
    content.set_function( "upsert", [register_definition]( const sol::object & value ) {
        register_definition( value, definition_operation::upsert );
    } );
    auto edit_catalog = [transaction]( const std::string & id, auto & registrations,
    const char *kind ) {
        if( transaction->token->lifecycle != handle_lifecycle::building ) {
            throw std::runtime_error( "content transaction is no longer building" );
        }
        const auto found = std::find_if(
                               registrations.rbegin(), registrations.rend(),
        [&id]( const auto & entry ) {
            return entry.definition->id == id;
        } );
        if( found == registrations.rend() ) {
            throw std::runtime_error( std::string( "edit_" ) + kind +
                                      " requires a definition staged earlier by this Mod" );
        }
        auto definition = std::make_shared < std::decay_t < decltype( *found->definition ) >> (
                              *found->definition );
        definition->registered = false;
        return definition;
    };
    const auto register_edit = [&content, transaction, edit_catalog](
    const char *fn_name, auto & registrations, const char *kind, auto make_handle ) {
        content.set_function( fn_name, [transaction, edit_catalog, &registrations, kind,
        make_handle]( const std::string & id ) {
            return make_handle( edit_catalog( id, registrations, kind ), transaction->token );
        } );
    };
    register_edit( "edit_terrain_transform", transaction->terrain_transforms,
    "terrain_transform", []( auto def, auto tok ) {
        return terrain_transform_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_post_process_generator", transaction->post_process_generators,
    "post_process_generator", []( auto def, auto tok ) {
        return post_process_generator_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_speed_description", transaction->speed_descriptions,
    "speed_description", []( auto def, auto tok ) {
        return speed_description_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_harvest_drop_type", transaction->harvest_drop_types,
    "harvest_drop_type", []( auto def, auto tok ) {
        return harvest_drop_type_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_harvest", transaction->harvests, "harvest", []( auto def, auto tok ) {
        return harvest_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_construction_category", transaction->construction_categories,
    "construction_category", []( auto def, auto tok ) {
        return construction_category_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_construction_group", transaction->construction_groups,
    "construction_group", []( auto def, auto tok ) {
        return construction_group_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_vehicle_part_location", transaction->vehicle_part_locations,
    "vehicle_part_location", []( auto def, auto tok ) {
        return vehicle_part_location_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_mood_face", transaction->mood_faces, "mood_face", []( auto def, auto tok ) {
        return mood_face_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_damage_info_order", transaction->damage_info_orders,
    "damage_info_order", []( auto def, auto tok ) {
        return damage_info_order_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_vehicle_part_category", transaction->vehicle_part_categories,
    "vehicle_part_category", []( auto def, auto tok ) {
        return vehicle_part_category_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_named_color", transaction->named_colors, "named_color", []( auto def,
    auto tok ) {
        return named_color_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_rotatable_symbol", transaction->rotatable_symbols,
    "rotatable_symbol", []( auto def, auto tok ) {
        return rotatable_symbol_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_ascii_art", transaction->ascii_arts, "ascii_art", []( auto def, auto tok ) {
        return ascii_art_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_limb_score", transaction->limb_scores, "limb_score", []( auto def, auto tok ) {
        return limb_score_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_bash_damage_profile", transaction->bash_damage_profiles,
    "bash_damage_profile", []( auto def, auto tok ) {
        return bash_damage_profile_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_clothing_mod", transaction->clothing_mods, "clothing_mod", []( auto def,
    auto tok ) {
        return clothing_mod_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_overmap_land_use_code", transaction->overmap_land_use_codes,
    "overmap_land_use_code", []( auto def, auto tok ) {
        return overmap_land_use_code_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_overmap_vision", transaction->overmap_visions, "overmap_vision", []( auto def,
    auto tok ) {
        return overmap_vision_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_overmap_location", transaction->overmap_locations,
    "overmap_location", []( auto def, auto tok ) {
        return overmap_location_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_map_extra_collection", transaction->map_extra_collections,
    "map_extra_collection", []( auto def, auto tok ) {
        return map_extra_collection_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_vehicle_group", transaction->vehicle_groups, "vehicle_group", []( auto def,
    auto tok ) {
        return vehicle_group_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_vehicle_placement", transaction->vehicle_placements,
    "vehicle_placement", []( auto def, auto tok ) {
        return vehicle_placement_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_vehicle_spawn", transaction->vehicle_spawns, "vehicle_spawn", []( auto def,
    auto tok ) {
        return vehicle_spawn_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_fault_group", transaction->fault_groups, "fault_group", []( auto def,
    auto tok ) {
        return fault_group_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_explosion_light", transaction->explosion_lights,
    "explosion_light", []( auto def, auto tok ) {
        return explosion_light_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_addiction_type", transaction->addiction_types, "addiction_type", []( auto def,
    auto tok ) {
        return addiction_type_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_character_modifier", transaction->character_modifiers,
    "character_modifier", []( auto def, auto tok ) {
        return character_modifier_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_start_location", transaction->start_locations, "start_location", []( auto def,
    auto tok ) {
        return start_location_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_climbing_aid", transaction->climbing_aids, "climbing_aid", []( auto def,
    auto tok ) {
        return climbing_aid_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_weather_type", transaction->weather_types, "weather_type", []( auto def,
    auto tok ) {
        return weather_type_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_event_transformation", transaction->event_transformations,
    "event_transformation", []( auto def, auto tok ) {
        return event_transformation_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_event_statistic", transaction->event_statistics,
    "event_statistic", []( auto def, auto tok ) {
        return event_statistic_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_relic_procgen", transaction->relic_procgens, "relic_procgen", []( auto def,
    auto tok ) {
        return relic_procgen_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    register_edit( "edit_attack_vector", transaction->attack_vectors, "attack_vector", []( auto def,
    auto tok ) {
        return attack_vector_definition_handle{ std::move( def ), std::move( tok ) };
    } );
    transaction->item_content.install_lua_api( lua, ccb, content );
    transaction->creatures.install_lua_api( lua, ccb, content );
    transaction->character.install_lua_api( lua, ccb, content );
    transaction->presentation.install_lua_api( lua, ccb, content );
    transaction->worldgen.install_lua_api( lua, ccb, content );
    transaction->world.install_lua_api( lua, ccb, content );
    ccb["content"] = std::move( content );

    static_cast<void>( owner_runtime );
}

} // namespace cata::lua_platform

#else

namespace cata::lua_platform
{

struct content_transaction::impl {};

content_transaction::content_transaction( std::string, std::size_t ) :
    pimpl_( std::make_unique<impl>() )
{
}

content_transaction::~content_transaction() = default;

bool content_transaction::validate( const runtime &, bool, std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

bool content_transaction::apply( std::string &error )
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

bool content_transaction::validate_finalized( std::string &error ) const
{
    error = "Lua-first Platform is not enabled in this build";
    return false;
}

void content_transaction::rollback() {}
void content_transaction::commit() {}
void content_transaction::seal() {}
void content_transaction::discard() {}
std::string content_transaction::fingerprint() const
{
    return {};
}
bool content_transaction::was_applied() const
{
    return false;
}
bool content_transaction::find_item_handler( std::string_view, std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_damage_handler( std::string_view, std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_ammo_effect_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_addiction_type_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_character_modifier_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_weather_type_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_weather_debug_handler( std::string_view, bool,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_end_screen_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_activity_type_handler( std::string_view,
        std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_snippet_handler( std::string_view,
        std::string &category_id, std::string &handler_id ) const
{
    category_id.clear();
    handler_id.clear();
    return false;
}
bool content_transaction::find_magic_type_handler( std::string_view, std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_emission_handler( std::string_view,
        std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_overmap_terrain_handler(
    std::string_view, std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_overmap_special_handler(
    std::string_view, std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_vehicle_part_handler(
    std::string_view, std::string_view, std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
bool content_transaction::find_plant_lifecycle_handler(
    std::string_view, std::string_view, std::string_view,
    std::string &handler_id ) const
{
    handler_id.clear();
    return false;
}
void invoke_damage_type_handler( std::string_view, std::string_view,
                                 Creature *, Creature *, std::string_view,
                                 double, double )
{
}

void invoke_ammo_effect_handler( std::string_view, Creature *, Creature *,
                                 const tripoint_bub_ms &, int )
{
}

std::optional<bool> invoke_addiction_type_handler(
    std::string_view, Character &, int, std::int64_t )
{
    return std::nullopt;
}

std::optional<double> invoke_character_modifier_handler(
    std::string_view, const Character &, std::string_view )
{
    return std::nullopt;
}

std::optional<bool> invoke_shop_condition_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    std::string_view, std::string_view, const item *, const npc &, const Character & )
{
    return std::nullopt;
}

void invoke_overmap_terrain_handler(
    const oter_t &, std::string_view, const tripoint_abs_omt &,
    const tripoint_abs_omt &, const Character & )
{
}

std::optional<bool> invoke_overmap_special_condition_handler(
    std::string_view, const tripoint_abs_omt &, int, std::string_view, int, int )
{
    return std::nullopt;
}

void invoke_overmap_special_placement_handler(
    std::string_view, const tripoint_abs_omt &, int, std::string_view, int, int )
{
}

void invoke_vehicle_part_activation_handler(
    std::string_view, vehicle &, vehicle_part &, Character & )
{
}

std::optional<bool> invoke_computer_access_handler( computer &, Character & )
{
    return std::nullopt;
}

void invoke_character_start_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    Character & )
{
}

void invoke_recipe_completion_handler(
    std::string_view, std::string_view, std::string_view, Character &, int )
{
}

std::optional<bool> invoke_trap_trigger_handler(
    std::string_view, std::string_view, std::string_view,
    const tripoint_abs_ms &, Creature *, const item * )
{
    return std::nullopt;
}

void invoke_plant_lifecycle_handlers(
    std::string_view, Character &, map &, const tripoint_bub_ms &,
    std::string_view, std::string_view, std::string_view, int, int,
    const std::map<std::string, std::string> &,
    const std::map<std::string, double> & )
{
}

void invoke_martial_art_handler( std::string_view, std::string_view,
                                 std::string_view, const std::string &, Character & )
{
}

void invoke_technique_application_handler(
    std::string_view, std::string_view, std::string_view,
    Character &, Creature &, int, int, double, std::string_view )
{
}

void invoke_item_consumption_handler(
    std::string_view, std::string_view, std::string_view, Character &, item & )
{
}

void invoke_weakpoint_effect_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    Creature &, int, const weakpoint_attack & )
{
}

std::optional<bool> invoke_behavior_condition_handler(
    std::string_view, std::string_view, std::string_view,
    const Creature *, std::string_view )
{
    return std::nullopt;
}

std::optional<bool> invoke_shopkeeper_whitelist_handler(
    std::string_view, std::string_view, const item &, const npc & )
{
    return std::nullopt;
}

std::optional<double> invoke_behavior_score_handler(
    std::string_view, std::string_view, std::string_view,
    const Creature *, std::string_view )
{
    return std::nullopt;
}

std::optional<bool> invoke_monster_attack_handler(
    std::string_view, std::string_view, std::string_view, const Creature &, const Creature * )
{
    return std::nullopt;
}

void invoke_monster_attack_result_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    Creature &, Creature *, int )
{
}

void invoke_monster_death_handler(
    std::string_view, std::string_view, std::string_view,
    Creature &, Creature *, const tripoint_abs_ms & )
{
}

std::optional<bool> invoke_npc_death_handler(
    std::string_view, std::string_view, std::string_view,
    npc &, Creature *, const tripoint_abs_ms & )
{
    return std::nullopt;
}

void invoke_examine_handler(
    std::string_view, std::string_view, std::string_view, std::string_view,
    Character &, const tripoint_bub_ms & )
{
}

std::optional<bool> invoke_mortar_condition_handler(
    std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<double> invoke_mortar_number_handler(
    std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<bool> invoke_monster_revive_handler(
    std::string_view, std::string_view, const const_dialogue & )
{
    return std::nullopt;
}

std::optional<bool> invoke_weather_type_handler( std::string_view, const w_point &,
        std::optional<bool> )
{
    return std::nullopt;
}

bool invoke_weather_debug_handler( std::string_view, bool, Character & )
{
    return false;
}

std::optional<bool> invoke_end_screen_handler( std::string_view, const Character & )
{
    return std::nullopt;
}

bool invoke_activity_type_handler( std::string_view, std::string_view,
                                   player_activity &, Character & )
{
    return false;
}

bool invoke_snippet_examine_handler( std::string_view, std::string_view,
                                     Character & )
{
    return false;
}

std::optional<double> invoke_magic_type_number_handler(
    std::string_view, std::string_view, std::string_view, const Creature *, double )
{
    return std::nullopt;
}

void invoke_magic_type_failure_handler( std::string_view, std::string_view,
                                        Character & )
{
}

std::optional<emission_profile> invoke_emission_profile_handler(
    std::string_view, const tripoint_bub_ms &, const emission_profile & )
{
    return std::nullopt;
}

void notify_avatar_death( const Character & )
{
}

bool has_platform_item_use_handler( std::string_view )
{
    return false;
}

std::optional<int> invoke_platform_item_use_handler(
    Character *, item &, map *, const tripoint_bub_ms & )
{
    return std::nullopt;
}

} // namespace cata::lua_platform

#endif
