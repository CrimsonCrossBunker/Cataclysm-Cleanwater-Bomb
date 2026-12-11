#include "scripting/lua_platform/runtime/transaction_impl.h"

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_field_transformations.h"
#include "domains/map/field_type.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/hsv_color.h"
#include "domains/iexamine/iexamine_actors.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/systems/json.h"
#include "scripting/lua_platform/lua_platform_bindings_values.h"
#include "scripting/lua_platform/lua_platform_handle.h"
#include "scripting/lua_platform/lua_platform_state.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_accessories.h"
#include "domains/map/map_scale_constants.h"
#include "domains/character/martialarts.h"
#include "domains/worldgen/mod_tileset.h"
#include "domains/systems/mod_tracker.h"
#include "domains/character/mutation.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/profession.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/shop_cons_rate.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"

namespace cata::lua_platform
{

using namespace runtime_detail;

namespace
{

void validate_core_catalogs(
    const std::vector<construction_category_registration> &construction_categories,
    const std::vector<construction_group_registration> &construction_groups,
    const std::vector<vehicle_part_location_registration> &vehicle_part_locations,
    const std::vector<mood_face_registration> &mood_faces,
    const std::vector<damage_info_order_registration> &damage_info_orders,
    const std::vector<vehicle_part_category_registration> &vehicle_part_categories,
    const runtime_detail::transaction_validation_context &ctx )
{
    const auto validate_operation = [&ctx]( const definition_operation operation,
    const bool exists, const std::string & id, const char *kind ) {
        validate_definition_operation( operation, exists, id, kind, ctx.check_engine_state );
    };

    std::set<std::string> construction_category_ids;
    for( const construction_category_registration &entry :
         construction_categories ) {
        const construction_category_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "construction category" );
        if( definition.name.empty() ||
            !construction_category_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "construction category '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        validate_operation( entry.operation,
                            construction_category_id( definition.id ).is_valid(),
                            definition.id, "construction category" );
    }

    std::set<std::string> construction_group_ids;
    for( const construction_group_registration &entry : construction_groups ) {
        const construction_group_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "construction group" );
        if( definition.name.empty() ||
            !construction_group_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "construction group '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        validate_operation( entry.operation,
                            construction_group_str_id( definition.id ).is_valid(),
                            definition.id, "construction group" );
    }

    std::set<std::string> vehicle_part_location_ids;
    for( const vehicle_part_location_registration &entry :
         vehicle_part_locations ) {
        const vehicle_part_location_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "vehicle part location" );
        if( definition.name.empty() ||
            definition.z_order < std::numeric_limits<int>::min() ||
            definition.z_order > std::numeric_limits<int>::max() ||
            definition.list_order < std::numeric_limits<int>::min() ||
            definition.list_order > std::numeric_limits<int>::max() ||
            !vehicle_part_location_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "vehicle part location '" + definition.id +
                                      "' has invalid values or a duplicate registration" );
        }
        validate_operation( entry.operation,
                            vpart_location_id( definition.id ).is_valid(),
                            definition.id, "vehicle part location" );
    }

    std::set<std::string> mood_face_ids;
    for( const mood_face_registration &entry : mood_faces ) {
        const mood_face_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "mood face" );
        std::set<std::int64_t> scores;
        if( definition.values.empty() ||
            !mood_face_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "mood face '" + definition.id +
                                      "' requires values and one registration per transaction" );
        }
        for( const mood_face_value_definition_data &value : definition.values ) {
            if( value.face.empty() || !scores.insert( value.score ).second ) {
                throw std::runtime_error( "mood face '" + definition.id +
                                          "' has empty text or a duplicate score" );
            }
        }
        validate_operation( entry.operation, mood_face_id( definition.id ).is_valid(),
                            definition.id, "mood face" );
    }

    std::set<std::string> damage_info_order_ids;
    for( const damage_info_order_registration &entry : damage_info_orders ) {
        const damage_info_order_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "damage info order" );
        if( definition.display != "none" && definition.display != "basic" &&
            definition.display != "detailed" ) {
            throw std::runtime_error( "damage info order '" + definition.id +
                                      "' has unknown display mode '" +
                                      definition.display + "'" );
        }
        if( definition.sections.empty() ||
            !damage_info_order_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "damage info order '" + definition.id +
                                      "' requires sections and one registration per transaction" );
        }
        if( ctx.check_engine_state && ctx.staged_items.damage_types.count( definition.id ) == 0 &&
            !damage_type_id( definition.id ).is_valid() ) {
            throw std::runtime_error( "damage info order '" + definition.id +
                                      "' has no matching damage type" );
        }
        validate_operation( entry.operation,
                            damage_info_order_id( definition.id ).is_valid(),
                            definition.id, "damage info order" );
    }

    std::set<std::string> vehicle_part_category_ids;
    for( const vehicle_part_category_registration &entry :
         vehicle_part_categories ) {
        const vehicle_part_category_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "vehicle part category" );
        if( definition.name.empty() || definition.short_name.empty() ||
            definition.priority < std::numeric_limits<int>::min() ||
            definition.priority > std::numeric_limits<int>::max() ||
            !vehicle_part_category_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "vehicle part category '" + definition.id +
                                      "' has invalid values or a duplicate registration" );
        }
        validate_operation(
            entry.operation,
            detail::vehicle_part_category_registry_find( definition.id ) != nullptr,
            definition.id, "vehicle part category" );
    }
}

void validate_colors_and_symbols(
    const std::vector<named_color_registration> &named_colors,
    const std::vector<rotatable_symbol_registration> &rotatable_symbols,
    runtime_detail::transaction_validation_context &ctx )
{
    std::set<std::uint32_t> named_color_values;
    for( const named_color_registration &entry : named_colors ) {
        const named_color_definition_data &definition = *entry.definition;
        if( definition.name.empty() || definition.red < 0 || definition.red > 255 ||
            definition.green < 0 || definition.green > 255 ||
            definition.blue < 0 || definition.blue > 255 ||
            definition.alpha < 0 || definition.alpha > 255 ||
            !ctx.named_color_ids.insert( definition.name ).second ) {
            throw std::runtime_error( "named color '" + definition.name +
                                      "' has invalid channels or a duplicate registration" );
        }
        const std::uint32_t packed =
            ( static_cast<std::uint32_t>( definition.red ) << 24 ) |
            ( static_cast<std::uint32_t>( definition.green ) << 16 ) |
            ( static_cast<std::uint32_t>( definition.blue ) << 8 ) |
            static_cast<std::uint32_t>( definition.alpha );
        const detail::named_color_native_definition native{
            definition.name,
            static_cast<std::uint8_t>( definition.red ),
            static_cast<std::uint8_t>( definition.green ),
            static_cast<std::uint8_t>( definition.blue ),
            static_cast<std::uint8_t>( definition.alpha )
        };
        if( !named_color_values.insert( packed ).second ||
            ( ctx.check_engine_state &&
              detail::named_color_registry_color_in_use( native, definition.name ) ) ) {
            throw std::runtime_error( "named color '" + definition.name +
                                      "' collides with another color value" );
        }
        validate_definition_operation( entry.operation,
                                       detail::named_color_registry_contains( definition.name ),
                                       definition.name, "named color", ctx.check_engine_state );
    }

    std::set<std::uint32_t> staged_rotatable_symbols;
    for( const rotatable_symbol_registration &entry : rotatable_symbols ) {
        const rotatable_symbol_definition_data &definition = *entry.definition;
        std::set<std::uint32_t> candidate( definition.symbols.begin(),
                                           definition.symbols.end() );
        if( definition.key.empty() ||
            ( definition.symbols.size() != 2 && definition.symbols.size() != 4 ) ||
            candidate.size() != definition.symbols.size() ) {
            throw std::runtime_error( "rotatable symbol '" + definition.key +
                                      "' requires two or four distinct glyphs" );
        }
        for( const std::uint32_t symbol : candidate ) {
            if( !staged_rotatable_symbols.insert( symbol ).second ) {
                throw std::runtime_error( "rotatable symbol groups overlap in one transaction" );
            }
        }
        std::vector<std::uint32_t> current =
            detail::rotatable_symbol_registry_group( definition.symbols.front() );
        validate_definition_operation( entry.operation, !current.empty(), definition.key,
                                       "rotatable symbol", ctx.check_engine_state );
        if( ctx.check_engine_state && ( entry.operation == definition_operation::add ||
                                        ( entry.operation == definition_operation::upsert &&
                                          current.empty() ) ) ) {
            for( const std::uint32_t symbol : candidate ) {
                if( !detail::rotatable_symbol_registry_group( symbol ).empty() ) {
                    throw std::runtime_error( "rotatable symbol '" + definition.key +
                                              "' overlaps an existing group" );
                }
            }
        } else if( ctx.check_engine_state ) {
            std::vector<std::uint32_t> expected( candidate.begin(), candidate.end() );
            if( current != expected ) {
                throw std::runtime_error( "rotatable symbol '" + definition.key +
                                          "' replacement must preserve its glyph set" );
            }
        }
    }
}

void validate_art_limbs_and_hit_ranges(
    const std::vector<ascii_art_registration> &ascii_arts,
    const std::vector<limb_score_registration> &limb_scores,
    const std::vector<hit_range_registration> &hit_ranges,
    const runtime_detail::transaction_validation_context &ctx )
{
    std::set<std::string> ascii_art_ids;
    for( const ascii_art_registration &entry : ascii_arts ) {
        const ascii_art_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "ASCII art" );
        if( definition.lines.empty() ||
            !ascii_art_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "ASCII art '" + definition.id +
                                      "' requires lines and one registration per transaction" );
        }
        for( const std::string &line : definition.lines ) {
            if( utf8_width( remove_color_tags( line ) ) > 41 ) {
                throw std::runtime_error( "ASCII art '" + definition.id +
                                          "' contains a line wider than 41 cells" );
            }
        }
        validate_definition_operation( entry.operation, ascii_art_id( definition.id ).is_valid(),
                                       definition.id, "ASCII art", ctx.check_engine_state );
    }

    std::set<std::string> limb_score_ids;
    for( const limb_score_registration &entry : limb_scores ) {
        const limb_score_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "limb score" );
        if( definition.name.empty() ||
            !limb_score_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "limb score '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        validate_definition_operation( entry.operation, limb_score_id( definition.id ).is_valid(),
                                       definition.id, "limb score", ctx.check_engine_state );
    }

    if( hit_ranges.size() > 1 ) {
        throw std::runtime_error( "hit range is a singleton and may be registered once" );
    }
    for( const hit_range_registration &entry : hit_ranges ) {
        const hit_range_definition_data &definition = *entry.definition;
        if( definition.id != "global" || definition.even_good.empty() ) {
            throw std::runtime_error( "hit range requires the global singleton and values" );
        }
        if( ctx.check_engine_state && entry.operation != definition_operation::replace ) {
            throw std::runtime_error( "hit range is a global singleton and must use replace" );
        }
        for( const std::int64_t value : definition.even_good ) {
            if( value < 0 || value > std::numeric_limits<int>::max() ) {
                throw std::runtime_error( "hit-range dispersion is outside the native range" );
            }
        }
    }
}

void validate_scenarios( const std::vector<scenario_registration> &scenarios,
                         const runtime &owner_runtime,
                         const character_content_transaction &character,
                         const creatures_content_transaction &creatures,
                         const std::vector<achievement_registration> &achievements,
                         const runtime_detail::transaction_validation_context &ctx )
{
    if( !scenarios.empty() ) {
        // JSON locations may still await copy-from resolution. Resolve
        // available parents without finalizing or dropping missing ones.
        detail::start_location_registry().resolve_deferred();
        detail::scenario_registry().resolve_deferred();
    }
    std::set<std::string> scenario_ids;
    for( const scenario_registration &entry : scenarios ) {
        const scenario_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "scenario" );
        if( definition.start_handler && !definition.start_handler->empty() &&
            !runtime_has_handler( owner_runtime, *definition.start_handler ) ) {
            throw std::runtime_error(
                "scenario '" + definition.id +
                "' references missing start handler '" +
                *definition.start_handler + "'" );
        }
        if( !definition.inherits.empty() && ctx.check_engine_state &&
            scenario_ids.count( definition.inherits ) == 0 &&
            !string_id<scenario>( definition.inherits ).is_valid() ) {
            throw std::runtime_error( "scenario '" + definition.id +
                                      "' inherits an unavailable scenario '" + definition.inherits + "'" );
        }
        const auto native_int = []( const std::optional<std::int64_t> &value ) {
            return !value || ( *value >= std::numeric_limits<int>::min() &&
                               *value <= std::numeric_limits<int>::max() );
        };
        if( !native_int( definition.points ) ||
            !native_int( definition.distance_initial_visibility ) ) {
            throw std::runtime_error( "scenario '" + definition.id +
                                      "' has a value outside the native integer range" );
        }
        if( ( definition.name && definition.name->empty() ) ||
            ( definition.female_name && definition.female_name->empty() ) ||
            !scenario_ids.insert( definition.id ).second ) {
            // An empty start_name is a deliberate legacy value (e.g.
            // defense_mode_fortified renders no start label).
            throw std::runtime_error( "scenario '" + definition.id +
                                      "' requires a name and one registration per transaction" );
        }
        if( ctx.check_engine_state || DynamicDataLoader::get_instance().is_data_finalized() ) {
            for( const std::string &location : definition.locations ) {
                if( ctx.start_location_ids.count( location ) == 0 &&
                    !start_location_id( location ).is_valid() ) {
                    throw std::runtime_error( "scenario '" + definition.id +
                                              "' references unknown start location '" + location + "'" );
                }
            }
        }
        if( ctx.check_engine_state ) {
            for( const std::string &profession : definition.professions ) {
                if( !character.defines_profession( profession ) &&
                    !profession_id( profession ).is_valid() ) {
                    throw std::runtime_error( "scenario '" + definition.id +
                                              "' references unknown profession '" + profession + "'" );
                }
            }
            for( const std::string &hobby : definition.hobbies ) {
                const profession_id hobby_id( hobby );
                if( !character.defines_hobby( hobby ) &&
                    ( !hobby_id.is_valid() || !hobby_id->is_hobby() ) ) {
                    throw std::runtime_error( "scenario '" + definition.id +
                                              "' references an unavailable hobby '" + hobby + "'" );
                }
            }
            for( const std::string &trait : definition.allowed_traits ) {
                if( !creatures.defines_mutation( trait ) &&
                    !trait_id( trait ).is_valid() ) {
                    throw std::runtime_error( "scenario '" + definition.id +
                                              "' references unknown trait '" + trait + "'" );
                }
            }
            for( const std::string &trait : definition.forced_traits ) {
                if( !creatures.defines_mutation( trait ) &&
                    !trait_id( trait ).is_valid() ) {
                    throw std::runtime_error( "scenario '" + definition.id +
                                              "' references unknown trait '" + trait + "'" );
                }
            }
            for( const std::string &trait : definition.forbidden_traits ) {
                if( !creatures.defines_mutation( trait ) &&
                    !trait_id( trait ).is_valid() ) {
                    throw std::runtime_error( "scenario '" + definition.id +
                                              "' references unknown trait '" + trait + "'" );
                }
            }
            if( definition.map_extra && !definition.map_extra->empty() &&
                ctx.map_extra_ids.count( *definition.map_extra ) == 0 &&
                !map_extra_id( *definition.map_extra ).is_valid() ) {
                throw std::runtime_error( "scenario '" + definition.id +
                                          "' references unknown map extra '" +
                                          *definition.map_extra + "'" );
            }
            if( definition.requirement && !definition.requirement->empty() &&
                !is_id_staged( achievements, *definition.requirement ) &&
                !achievement_id( *definition.requirement ).is_valid() ) {
                throw std::runtime_error( "scenario '" + definition.id +
                                          "' references unknown achievement '" +
                                          *definition.requirement + "'" );
            }
        }
        validate_definition_operation(
            entry.operation, string_id<scenario>( definition.id ).is_valid(),
            definition.id, "scenario", ctx.check_engine_state );
    }
}

void validate_palettes_and_monster_groups(
    const std::vector<vehicle_color_palette_registration> &vehicle_color_palettes,
    const std::vector<monster_group_registration> &monster_groups,
    const creatures_content_transaction &creatures,
    const runtime_detail::transaction_validation_context &ctx )
{
    const auto staged_named_color = [&ctx]( const std::string & candidate ) {
        return std::any_of( ctx.named_color_ids.begin(), ctx.named_color_ids.end(),
        [&candidate]( const std::string & staged ) {
            return candidate.size() == staged.size() &&
                   std::equal( candidate.begin(), candidate.end(), staged.begin(),
            []( const char lhs, const char rhs ) {
                return std::tolower( static_cast<unsigned char>( lhs ) ) ==
                       std::tolower( static_cast<unsigned char>( rhs ) );
            } );
        } );
    };
    std::set<std::string> vehicle_color_palette_ids;
    for( const vehicle_color_palette_registration &entry :
         vehicle_color_palettes ) {
        const vehicle_color_palette_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "vehicle color palette" );
        if( definition.groups.empty() ||
            !vehicle_color_palette_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "vehicle color palette '" + definition.id +
                                      "' requires groups and one registration per transaction" );
        }
        for( const vehicle_color_palette_group_data &group : definition.groups ) {
            for( const std::string &fuzzy : group.fuzzy_ids ) {
                if( fuzzy.empty() ) {
                    throw std::runtime_error( "vehicle color palette '" + definition.id +
                                              "' has an empty fuzzy id" );
                }
            }
            for( const auto &[name, weight] : group.colors ) {
                if( name.empty() || ( ctx.check_engine_state && !staged_named_color( name ) &&
                                      !RGBColor::try_parse( name ) ) ) {
                    throw std::runtime_error( "vehicle color palette '" + definition.id +
                                              "' references unknown color '" + name + "'" );
                }
            }
        }
        validate_definition_operation(
            entry.operation,
            detail::vehicle_color_palette_registry_find(
                vpalette_id( definition.id ) ) != nullptr,
            definition.id, "vehicle color palette", ctx.check_engine_state );
    }

    std::map<std::string, bool> monster_group_ids;
    for( const monster_group_registration &entry : monster_groups ) {
        const monster_group_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "monster group" );
        const bool layered = definition.replace_layer.has_value();
        if( layered && entry.operation != definition_operation::add ) {
            throw std::runtime_error( "monster group load_mode requires content.add" );
        }
        const auto [previous, inserted] = monster_group_ids.emplace( definition.id, layered );
        if( !inserted && !( layered && previous->second ) ) {
            throw std::runtime_error( "monster group '" + definition.id +
                                      "' needs one registration per transaction" );
        }
    }
    const auto monster_exists = [&creatures]( const std::string & id ) {
        return id == "mon_null" || creatures.defines_monster( id ) || mtype_id( id ).is_valid();
    };
    for( const monster_group_registration &entry : monster_groups ) {
        if( !ctx.check_engine_state ) {
            break;
        }
        const monster_group_definition_data &definition = *entry.definition;
        if( !definition.default_monster.empty() && !monster_exists( definition.default_monster ) ) {
            throw std::runtime_error( "monster group '" + definition.id +
                                      "' references unknown default monster '" +
                                      definition.default_monster + "'" );
        }
        for( const monster_group_entry_definition_data &monster_entry : definition.entries ) {
            if( !monster_entry.resolve_after_finalization && !monster_entry.monster.empty() &&
                !monster_exists( monster_entry.monster ) ) {
                throw std::runtime_error( "monster group '" + definition.id +
                                          "' references unknown monster '" +
                                          monster_entry.monster + "'" );
            }
            if( !monster_entry.resolve_after_finalization && !monster_entry.group.empty() &&
                monster_group_ids.count( monster_entry.group ) == 0 &&
                !mongroup_id( monster_entry.group ).is_valid() ) {
                throw std::runtime_error( "monster group '" + definition.id +
                                          "' references unknown group '" +
                                          monster_entry.group + "'" );
            }
        }
        if( definition.replace_layer.has_value() ) {
            continue;
        }
        const bool exists = MonsterGroupManager::isValidMonsterGroup( mongroup_id( definition.id ) );
        if( entry.operation == definition_operation::extend ) {
            if( !exists ) {
                throw std::runtime_error( "extend_monster_group requires existing monster group '" +
                                          definition.id + "'" );
            }
        } else {
            validate_definition_operation( entry.operation, exists, definition.id,
                                           "monster group", ctx.check_engine_state );
        }
    }
}

void validate_connections_and_speeds(
    const std::vector<overmap_connection_registration> &overmap_connections,
    const std::vector<speed_description_registration> &speed_descriptions,
    const world_content_transaction &world,
    runtime_detail::transaction_validation_context &ctx )
{
    for( const overmap_connection_registration &entry :
         overmap_connections ) {
        const overmap_connection_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "overmap connection" );
        if( definition.subtypes.empty() ||
            !ctx.overmap_connection_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "overmap connection '" + definition.id +
                                      "' requires subtypes and one registration per transaction" );
        }
        for( const overmap_connection_subtype_definition_data &subtype :
             definition.subtypes ) {
            if( ctx.check_engine_state &&
                !world.defines_overmap_terrain_type( subtype.terrain ) &&
                !string_id<oter_type_t>( subtype.terrain ).is_valid() &&
                !detail::overmap_terrain_type_is_pending( subtype.terrain ) ) {
                throw std::runtime_error( "overmap connection '" + definition.id +
                                          "' references unknown terrain '" +
                                          subtype.terrain + "'" );
            }
            for( const std::string &location : subtype.locations ) {
                if( ctx.check_engine_state && ctx.overmap_location_ids.count( location ) == 0 &&
                    !string_id<overmap_location>( location ).is_valid() ) {
                    throw std::runtime_error( "overmap connection '" + definition.id +
                                              "' references unknown location '" +
                                              location + "'" );
                }
            }
        }
        validate_definition_operation(
            entry.operation,
            string_id<overmap_connection>( definition.id ).is_valid(),
            definition.id, "overmap connection", ctx.check_engine_state );
    }

    std::set<std::string> speed_description_ids;
    for( const speed_description_registration &entry : speed_descriptions ) {
        const speed_description_definition_data &definition = *entry.definition;
        require_valid_definition_id( definition.id, "speed description" );
        if( definition.values.empty() ||
            !speed_description_ids.insert( definition.id ).second ) {
            throw std::runtime_error( "speed description '" + definition.id +
                                      "' requires values and one registration per transaction" );
        }
        for( const speed_description_value_data &value : definition.values ) {
            if( !std::isfinite( value.threshold ) || value.threshold < 0.0 ||
                value.descriptions.empty() ) {
                throw std::runtime_error( "speed description '" + definition.id +
                                          "' has an invalid threshold or no text" );
            }
            for( const std::string &description : value.descriptions ) {
                if( description.empty() ) {
                    throw std::runtime_error( "speed description '" + definition.id +
                                              "' contains empty text" );
                }
            }
        }
        validate_definition_operation( entry.operation,
                                       speed_description_id( definition.id ).is_valid(),
                                       definition.id, "speed description", ctx.check_engine_state );
    }
}

} // namespace

bool content_transaction::impl::validate_catalogs( const runtime &owner_runtime,
        runtime_detail::transaction_validation_context &ctx,
        std::string &error ) const
{
    static_cast<void>( error );
    validate_core_catalogs( construction_categories, construction_groups, vehicle_part_locations,
                            mood_faces, damage_info_orders, vehicle_part_categories, ctx );
    validate_colors_and_symbols( named_colors, rotatable_symbols, ctx );
    validate_art_limbs_and_hit_ranges( ascii_arts, limb_scores, hit_ranges, ctx );
    validate_scenarios( scenarios, owner_runtime, character, creatures, achievements, ctx );
    validate_palettes_and_monster_groups( vehicle_color_palettes, monster_groups, creatures, ctx );
    validate_connections_and_speeds( overmap_connections, speed_descriptions, world, ctx );
    return true;
}


} // namespace cata::lua_platform

#endif // CATA_ENABLE_LUA_PLATFORM
