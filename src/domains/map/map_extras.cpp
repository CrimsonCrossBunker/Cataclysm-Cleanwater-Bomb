#include "domains/map/map_extras.h"

#include "domains/systems/catacharset.h"
#include "domains/systems/color.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/translation.h"
#include <cstdlib>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/cellular_automata.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/map/field_type.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen.h"
#include "domains/worldgen/mapgen_functions.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "domains/systems/mapgendata.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sets_intersect.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_group.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/systems/weighted_list.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"

#include "domains/map/map_extras_internal.h"
#include "domains/map/map.h"

namespace ccb::internal::map_extras_split
{
const mongroup_id GROUP_FUNGI_FUNGALOID( "GROUP_FUNGI_FUNGALOID" );
const ter_str_id ter_t_dirt( "t_dirt" );
const ter_str_id ter_t_dirtmound( "t_dirtmound" );
const map_extra_id map_extra_mx_fungal_zone( "mx_fungal_zone" );
} // namespace ccb::internal::map_extras_split

static const map_extra_id map_extra_mx_casings( "mx_casings" );
static const map_extra_id map_extra_mx_corpses( "mx_corpses" );
static const map_extra_id map_extra_mx_grove( "mx_grove" );
static const map_extra_id map_extra_mx_helicopter( "mx_helicopter" );
static const map_extra_id map_extra_mx_looters( "mx_looters" );
static const map_extra_id map_extra_mx_null( "mx_null" );
static const map_extra_id map_extra_mx_pond( "mx_pond" );
static const map_extra_id map_extra_mx_portal_in( "mx_portal_in" );
static const map_extra_id map_extra_mx_reed( "mx_reed" );
static const map_extra_id map_extra_mx_roadworks( "mx_roadworks" );
static const map_extra_id map_extra_mx_sandy_beach( "mx_sandy_beach" );
static const map_extra_id map_extra_mx_shrubbery( "mx_shrubbery" );
static const region_settings_id region_settings_default( "default" );

class item;
class npc_template;

namespace io
{

template<>
std::string enum_to_string<map_extra_method>( map_extra_method data )
{
    switch( data ) {
        // *INDENT-OFF*
        case map_extra_method::null: return "null";
        case map_extra_method::map_extra_function: return "map_extra_function";
        case map_extra_method::mapgen: return "mapgen";
        case map_extra_method::update_mapgen: return "update_mapgen";
        case map_extra_method::num_map_extra_methods: break;
        // *INDENT-ON*
    }
    cata_fatal( "Invalid map_extra_method" );
}

template<>
std::string enum_to_string<map_extra_visibility>( map_extra_visibility data )
{
    switch( data ) {
        case map_extra_visibility::none:
            return "none";
        case map_extra_visibility::always:
            return "always";
        case map_extra_visibility::vague:
            return "vague";
        case map_extra_visibility::outlines:
            return "outlines";
        case map_extra_visibility::details:
            return "details";
        case map_extra_visibility::full:
            return "full";
        case map_extra_visibility::same_tile:
            return "same_tile";
        case map_extra_visibility::LAST:
            break;
    }
    cata_fatal( "Invalid map extra visibility" );
}

} // namespace io

namespace
{

generic_factory<map_extra> extras( "map extra" );

} // namespace

generic_factory<map_extra> &ccb::domains::registries::map_extra_registry()
{
    return extras;
}

/** @relates string_id */
template<>
const map_extra &string_id<map_extra>::obj() const
{
    return extras.obj( *this );
}

/** @relates string_id */
template<>
bool string_id<map_extra>::is_valid() const
{
    return extras.is_valid( *this );
}

namespace ccb::domains::registries
{
struct map_extras_catalog_state {
    std::vector<map_extra_id> all_function_names;
};
} // namespace ccb::domains::registries

namespace MapExtras
{

const generic_factory<map_extra> &mapExtraFactory()
{
    return extras;
}

void clear()
{
    extras.reset();
    if( auto *state = DynamicDataLoader::get_instance()
                      .find_domain_state<ccb::domains::registries::map_extras_catalog_state>() ) {
        state->all_function_names.clear();
    }
}

using ccb::internal::map_extras_split::map_extra_mx_fungal_zone;

static const FunctionMap builtin_functions = {
    { map_extra_mx_null, mx_null },
    { map_extra_mx_roadworks, mx_roadworks },
    { map_extra_mx_helicopter, mx_helicopter },
    { map_extra_mx_portal_in, mx_portal_in },
    { map_extra_mx_grove, mx_grove },
    { map_extra_mx_shrubbery, mx_shrubbery },
    { map_extra_mx_pond, mx_pond },
    { map_extra_mx_casings, mx_casings },
    { map_extra_mx_looters, mx_looters },
    { map_extra_mx_corpses, mx_corpses },
    { map_extra_mx_reed, mx_reed },
    { map_extra_mx_fungal_zone, mx_fungal_zone },
    { map_extra_mx_sandy_beach, mx_sandy_beach },
};

map_extra_pointer get_function( const map_extra_id &name )
{
    const auto iter = builtin_functions.find( name );
    if( iter == builtin_functions.end() ) {
        debugmsg( "no built-in map extra function with id %s", name.str() );
        return nullptr;
    }
    return iter->second;
}

std::vector<map_extra_id> get_all_function_names()
{
    const auto *state = DynamicDataLoader::get_instance()
                        .find_domain_state<ccb::domains::registries::map_extras_catalog_state>();
    return state != nullptr ? state->all_function_names : std::vector<map_extra_id> {};
}

void apply_function( const map_extra_id &id, map &m, const tripoint_abs_sm &abs_sub )
{
    bool applied_successfully = false;

    const map_extra &extra = id.obj();
    switch( extra.generator_method ) {
        case map_extra_method::map_extra_function: {
            const map_extra_pointer mx_func = get_function( map_extra_id( extra.generator_id ) );
            if( mx_func != nullptr ) {
                applied_successfully = mx_func( m, abs_sub );
            }
            break;
        }
        case map_extra_method::mapgen: {
            mapgendata dat( project_to<coords::omt>( abs_sub ), m, 0.0f, calendar::now( m.world() ),
                            nullptr );
            applied_successfully = run_mapgen_func( extra.generator_id, dat );
            break;
        }
        case map_extra_method::update_mapgen: {
            mapgendata dat( project_to<coords::omt>( abs_sub ), m, 0.0f,
                            calendar::start_of_cataclysm_for( m.world() ), nullptr );
            applied_successfully =
                run_mapgen_update_func( update_mapgen_id( extra.generator_id ), dat ).success();
            break;
        }
        case map_extra_method::null:
        default:
            break;
    }

    if( !applied_successfully ) {
        return;
    }

    if( m.world() != nullptr && m.world()->overmaps() != nullptr ) {
        m.world()->overmaps()->add_extra( project_to<coords::omt>( abs_sub ), id );
    }
}

void apply_function( const map_extra_id &id, tinymap &m, const tripoint_abs_omt &abs_omt )
{
    bool applied_successfully = false;

    const map_extra &extra = id.obj();
    switch( extra.generator_method ) {
        case map_extra_method::map_extra_function: {
            const map_extra_pointer mx_func = get_function( map_extra_id( extra.generator_id ) );
            if( mx_func != nullptr ) {
                applied_successfully = mx_func( *m.cast_to_map(), project_to<coords::sm>( abs_omt ) );
            }
            break;
        }
        case map_extra_method::mapgen: {
            mapgendata dat( abs_omt, *m.cast_to_map(), 0.0f, calendar::now( m.cast_to_map()->world() ),
                            nullptr );
            applied_successfully = run_mapgen_func( extra.generator_id, dat );
            break;
        }
        case map_extra_method::update_mapgen: {
            mapgendata dat( abs_omt, *m.cast_to_map(), 0.0f,
                            calendar::start_of_cataclysm_for( m.cast_to_map()->world() ), nullptr );
            applied_successfully =
                run_mapgen_update_func( update_mapgen_id( extra.generator_id ), dat ).success();
            break;
        }
        case map_extra_method::null:
        default:
            break;
    }

    if( !applied_successfully ) {
        return;
    }

    if( m.world() != nullptr && m.world()->overmaps() != nullptr ) {
        m.world()->overmaps()->add_extra( abs_omt, id );
    }
}

FunctionMap all_functions()
{
    return builtin_functions;
}

void load( const JsonObject &jo, const std::string &src )
{
    extras.load( jo, src );
}

void check_consistency()
{
    extras.check();
}

void debug_spawn_test( const ccb::sim::WorldRuntime *world )
{
    std::vector<std::string> mx_names;
    const region_settings_map_extras &settings_map_extras =
        region_settings_default->get_settings_map_extras();
    std::vector<ccb::sim::prompts::PromptMenuOption> mx_opts;
    for( const map_extra_collection_id &region_extra : settings_map_extras.extras ) {
        const std::string &mx_name = region_extra.str();
        mx_opts.push_back( {
            static_cast<int>( mx_names.size() ), mx_name, mx_name, true, -1
        } );
        mx_names.push_back( mx_name );
    }

    ccb::sim::prompts::PromptMenuConfig cfg;
    cfg.text = _( "Test which map extra list?" );
    while( true ) {
        const int index = ccb::sim::prompts::choose_gameplay_menu(
                              "map_extras::debug_spawn_test", cfg, mx_opts );
        if( index >= static_cast<int>( mx_names.size() ) || index < 0 ) {
            break;
        }

        std::map<map_extra_id, int> results;
        map_extra_id mx_null = map_extra_id::NULL_ID();

        for( size_t a = 0; a < 32400; a++ ) {
            auto mx_iter = settings_map_extras.extras.find( map_extra_collection_id( mx_names[index] ) );
            if( mx_iter == settings_map_extras.extras.end() ) {
                continue;
            }
            const map_extra_collection &ex = **mx_iter;
            if( ex.chance > 0 && ccb::sim::random::chance( world,  ex.chance ) ) {
                const map_extra_id *extra = ex.values.pick( ccb::sim::random::bits( world ) );
                if( extra == nullptr ) {
                    results[mx_null]++;
                } else {
                    results[*ex.values.pick( ccb::sim::random::bits( world ) )]++;
                }
            } else {
                results[mx_null]++;
            }
        }

        std::multimap<int, map_extra_id> sorted_results;
        for( std::pair<const map_extra_id, int> &e : results ) {
            sorted_results.emplace( e.second, e.first );
        }
        ccb::sim::prompts::PromptMenuConfig res_cfg;
        res_cfg.text = _( "Result of 32400 selections:" );
        std::vector<ccb::sim::prompts::PromptMenuOption> res_opts;
        res_opts.reserve( sorted_results.size() );
        for( std::pair<const int, map_extra_id> &r : sorted_results ) {
            ccb::sim::prompts::PromptMenuOption opt;
            opt.retval = static_cast<int>( res_opts.size() );
            opt.id = std::to_string( opt.retval );
            opt.label = string_format( "%d x %s", r.first, r.second.str() );
            opt.use_empty_input_event = true;
            res_opts.push_back( std::move( opt ) );
        }
        ccb::sim::prompts::choose_gameplay_menu(
            "map_extras::debug_spawn_test_results", res_cfg, res_opts );
    }
}

} // namespace MapExtras

// gross
void map_extra::finalize_all()
{
    extras.finalize();
}

bool map_extra::is_valid_for( const mapgendata &md ) const
{
    int z = md.zlevel();
    if( min_max_zlevel_ ) {
        if( z < min_max_zlevel_->first || z > min_max_zlevel_->second ) {
            return false;
        }
    }
    if( !md.region.overmap_feature_flag.blacklist.empty() ) {
        // map extra is blacklisted by flag
        if( cata::sets_intersect( md.region.overmap_feature_flag.blacklist, get_flags() ) ) {
            return false;
        }
    }
    if( !md.region.overmap_feature_flag.whitelist.empty() ) {
        // map extra is not whitelisted by flag
        if( !cata::sets_intersect( md.region.overmap_feature_flag.whitelist, get_flags() ) ) {
            return false;
        }
    }

    return true;
}

bool map_extra::potentially_visible_at( om_vision_level vis ) const
{
    switch( visibility ) {
        case map_extra_visibility::none:
            return false;
        case map_extra_visibility::always:
            return true;
        case map_extra_visibility::vague:
            return vis >= om_vision_level::vague;
        case map_extra_visibility::outlines:
            return vis >= om_vision_level::outlines;
        case map_extra_visibility::details:
            return vis >= om_vision_level::details;
        case map_extra_visibility::full:
            return vis >= om_vision_level::full;
        case map_extra_visibility::same_tile: // this is a weird case and has it's own checks
            return true;
        case map_extra_visibility::LAST:
            return false;
    }
    return false;
}

void map_extra::load( const JsonObject &jo, std::string_view )
{
    mandatory( jo, was_loaded, "name", name_ );
    mandatory( jo, was_loaded, "description", description_ );
    if( jo.has_object( "generator" ) ) {
        JsonObject jg = jo.get_object( "generator" );
        generator_method = jg.get_enum_value<map_extra_method>( "generator_method",
                           map_extra_method::null );
        mandatory( jg, was_loaded, "generator_id", generator_id );
    }
    optional( jo, was_loaded, "sym", symbol, unicode_codepoint_from_symbol_reader, NULL_UNICODE );
    color = jo.has_member( "color" ) ? color_from_string( jo.get_string( "color" ) ) : was_loaded ?
            color : c_white;
    optional( jo, was_loaded, "autonote_visibility", visibility, map_extra_visibility::none );
    optional( jo, was_loaded, "min_max_zlevel", min_max_zlevel_ );
    optional( jo, was_loaded, "flags", flags_, string_reader{} );
    if( was_loaded && jo.has_member( "extend" ) ) {
        JsonObject joe = jo.get_object( "extend" );
        for( auto &flag : joe.get_string_array( "flags" ) ) {
            flags_.insert( flag );
        }
    }
    if( was_loaded && jo.has_member( "delete" ) ) {
        JsonObject joe = jo.get_object( "extend" );
        for( auto &flag : joe.get_string_array( "flags" ) ) {
            flags_.erase( flag );
        }
    }
}

void map_extra::finalize() const
{
    if( generator_method != map_extra_method::null ) {
        DynamicDataLoader::get_instance()
        .domain_state<ccb::domains::registries::map_extras_catalog_state>()
        .all_function_names.push_back( id );
    }
}

void map_extra::check() const
{
    switch( generator_method ) {
        case map_extra_method::map_extra_function: {
            const map_extra_pointer mx_func = MapExtras::get_function( map_extra_id( generator_id ) );
            if( mx_func == nullptr ) {
                debugmsg( "invalid map extra function (%s) defined for map extra (%s)", generator_id, id.str() );
            }
            break;
        }
        case map_extra_method::update_mapgen: {
            const auto update_mapgen_func = update_mapgens.find( update_mapgen_id( generator_id ) );
            if( update_mapgen_func == update_mapgens.end() ||
                update_mapgen_func->second.funcs().empty() ) {
                debugmsg( "invalid update mapgen function (%s) defined for map extra (%s)", generator_id,
                          id.str() );
            }
            break;
        }
        case map_extra_method::mapgen:
        case map_extra_method::null:
        default:
            break;
    }
}
