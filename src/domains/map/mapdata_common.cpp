#include "domains/map/mapdata.h"

#include "domains/systems/clone_ptr.h"
#include "domains/systems/enum_bitset.h"
#include "domains/map/lightmap.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/translation.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include <algorithm>
#include <exception>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <utility>

#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "item.h"
#include "domains/systems/color.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_conversions.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/iexamine/iexamine_actors.h"
#include "domains/game/init.h"
#include "domains/items/item_group.h"
#include "domains/items/iteminfo_query.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/game/worldfactory.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_display_ops.h"

static const flag_id json_flag_DIGGABLE( "DIGGABLE" );
static const flag_id json_flag_EASY_DECONSTRUCT( "EASY_DECONSTRUCT" );
static const flag_id json_flag_FLAT( "FLAT" );
static const flag_id json_flag_PHASE_BACK( "PHASE_BACK" );
static const flag_id json_flag_PLOWABLE( "PLOWABLE" );
static const skill_id skill_survival( "survival" );

static bool has_any_harvest( const std::array<harvest_id, NUM_SEASONS> &harvest_by_season )
{
    static const std::array<harvest_id, NUM_SEASONS> null_harvest_by_season = {{harvest_id::NULL_ID(), harvest_id::NULL_ID(), harvest_id::NULL_ID(), harvest_id::NULL_ID()}};
    return harvest_by_season != null_harvest_by_season;
}

const harvest_id &map_data_common_t::get_harvest( const time_point &now,
        const ccb::sim::WorldRuntime *const world ) const
{
    return harvest_by_season[season_of_year( world, now )];
}

const std::set<std::string> &map_data_common_t::get_harvest_names( const time_point &now,
        const ccb::sim::WorldRuntime *const world ) const
{
    static const std::set<std::string> null_names = {};
    const harvest_id &hid = get_harvest( now, world );
    return hid.is_null() ? null_names : hid->names();
}

std::vector<std::string> ter_t::extended_description( const time_point &now,
        const Character *who ) const
{
    std::vector<std::string> ret;

    if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                           "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        const mod_manager *const mman =
            ( who != nullptr && who->world() != nullptr && who->world()->worlds() != nullptr ) ?
            &who->world()->worlds()->get_mod_manager() : nullptr;
        const std::string origin = get_origin( src, mman );
        if( !origin.empty() ) {
            ret.emplace_back( origin );
            ret.emplace_back( "--" );
        }
    }

    std::vector<std::string> tmp = map_data_common_t::extended_description( now, who );
    ret.insert( ret.end(), tmp.begin(), tmp.end() );

    if( deconstruct.has_value() ) {
        ret.emplace_back( "--" );
        ret.emplace_back( deconstruct->potential_deconstruct_items( *this, who ) );
    } else if( !base_item.is_null() ) {
        ret.emplace_back( "--" );
        ret.emplace_back( string_format(
                              _( "Deconstructing the %s would yield:\n- <color_cyan>1 %s</color>\n" ), name(),
                              item::nname( base_item ) ) );
    }

    if( is_smashable() ) {
        ret.emplace_back( "--" );
        ret.emplace_back( bash->potential_bash_items( *this ) );
    }

    return ret;
}

std::vector<std::string> furn_t::extended_description( const time_point &now,
        const Character *who ) const
{
    std::vector<std::string> ret;

    if( options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                           "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        const mod_manager *const mman =
            ( who != nullptr && who->world() != nullptr && who->world()->worlds() != nullptr ) ?
            &who->world()->worlds()->get_mod_manager() : nullptr;
        const std::string origin = get_origin( src, mman );
        if( !origin.empty() ) {
            ret.emplace_back( origin );
            ret.emplace_back( "--" );
        }
    }

    std::vector<std::string> tmp = map_data_common_t::extended_description( now, who );
    ret.insert( ret.end(), tmp.begin(), tmp.end() );

    // If this furniture has a crafting pseudo item, check for tool qualities and print them
    if( !crafting_pseudo_item.is_empty() ) {
        const item pseudo( crafting_pseudo_item );
        std::vector<iteminfo_parts> quality_part = { iteminfo_parts::QUALITIES };
        const iteminfo_query quality_query( quality_part );
        std::vector<iteminfo> info_vec;
        ccb::domains::items::qualities_info( pseudo, info_vec, &quality_query, 1, false,
                                             who != nullptr ? who->world() : nullptr );
        // A bit of cargo-culting here, pre-imgui printing code was adapted
        // to split string with line breaks into single-line strings
        std::string quality_string = format_item_info( info_vec, {} );
        size_t strpos = 0;
        while( ( strpos = quality_string.find( '\n' ) ) != std::string::npos ) {
            // \n character is skipped
            ret.emplace_back( quality_string.substr( 0, strpos ) );
            quality_string.erase( 0, strpos + 1 );
        }
    }

    if( deconstruct.has_value() ) {
        ret.emplace_back( "--" );
        ret.emplace_back( deconstruct->potential_deconstruct_items( *this, who ) );
    } else if( !base_item.is_null() ) {
        ret.emplace_back( "--" );
        ret.emplace_back( string_format(
                              _( "Deconstructing the %s would yield:\n- <color_cyan>1 %s</color>\n" ), name(),
                              item::nname( base_item ) ) );
    }

    if( is_smashable() ) {
        ret.emplace_back( "--" );
        ret.emplace_back( bash->potential_bash_items( *this ) );
    }

    return ret;
}

namespace
{
template <typename HarvestArray>
void append_harvest_description( const HarvestArray &harvest_by_season, const time_point &now,
                                 const Character *who, std::vector<std::string> &tmp )
{
    tmp.emplace_back( "--" );
    const int player_skill = who != nullptr ?
                             ccb::domains::character::get_greater_skill_or_knowledge_level(
                                 *who, skill_survival ) : 0;
    tmp.emplace_back( _( "You could harvest the following things from it:" ) );
    // Group them by identical ids to avoid repeating same blocks of data
    // First, invert the mapping: season->id to id->seasons
    std::multimap<harvest_id, season_type> identical_harvest;
    for( size_t season = SPRING; season <= WINTER; season++ ) {
        const auto &hv = harvest_by_season[season];
        if( hv.obj().empty() ) {
            continue;
        }

        identical_harvest.insert( std::make_pair( hv, static_cast<season_type>( season ) ) );
    }
    // Now print them in order of seasons
    // TODO: Highlight current season
    for( size_t season = SPRING; season <= WINTER; season++ ) {
        const auto range = identical_harvest.equal_range( harvest_by_season[season] );
        if( range.first == range.second ) {
            continue;
        }

        // List the seasons first
        std::string seasons = enumerate_as_string( range.first, range.second,
        [now, who]( const std::pair<harvest_id, season_type> &pr ) {
            if( pr.second == season_of_year( who != nullptr ? who->world() : nullptr, now ) ) {
                return "<good>" + calendar::name_season( pr.second ) + "</good>";
            }

            return "<dark>" + calendar::name_season( pr.second ) + "</dark>";
        } );
        seasons += ":";
        tmp.emplace_back( seasons );
        // List the drops
        // They actually describe what player can get from it now, so it isn't spoily
        // TODO: Allow spoily listing of everything
        tmp.emplace_back( range.first->first.obj().describe( player_skill ) );
        // Remove the range from the multimap so that it isn't listed twice
        identical_harvest.erase( range.first, range.second );
    }
}
} // namespace

std::vector<std::string> map_data_common_t::extended_description( const time_point &now,
        const Character *who ) const
{
    std::vector<std::string> tmp;

    tmp.emplace_back( string_format( _( "<header>That is a %s.</header>" ), name() ) );
    tmp.emplace_back( description.translated() );

    if( has_any_harvest( harvest_by_season ) ) {
        append_harvest_description( harvest_by_season, now, who, tmp );
    }

    tmp.emplace_back( "--" );
    tmp.emplace_back( string_format( _( "Concealment: %d%%" ), coverage ) );
    if( has_flag( ter_furn_flag::TFLAG_TREE ) ) {
        tmp.emplace_back( _( "Can be <color_green>cut down</color> with the right tools." ) );
    }

    // todo: generalize, copied from map::features which combines terrain and furniture info
    std::string result;
    const auto add = [&]( const std::string & text ) {
        if( !result.empty() ) {
            result += " ";
        }
        result += text;
    };
    const auto add_if = [&]( const bool cond, const std::string & text ) {
        if( cond ) {
            add( text );
        }
    };
    add_if( has_flag( ter_furn_flag::TFLAG_DIGGABLE ), json_flag_DIGGABLE->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_PHASE_BACK ), json_flag_PHASE_BACK->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_PLOWABLE ), json_flag_PLOWABLE->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_ROUGH ), _( "Rough." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_UNSTABLE ), _( "Unstable." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_SHARP ), _( "Sharp." ) );
    add_if( has_flag( ter_furn_flag::TFLAG_FLAT ), json_flag_FLAT->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_EASY_DECONSTRUCT ), json_flag_EASY_DECONSTRUCT->name() );
    add_if( has_flag( ter_furn_flag::TFLAG_MOUNTABLE ), _( "Mountable." ) );
    add_if( is_flammable(), _( "Flammable." ) );
    if( !result.empty() ) {
        tmp.emplace_back( result );
    }

    std::vector<std::string> ret;
    ret.reserve( tmp.size() );
    for( const std::string &s : tmp ) {
        ret.emplace_back( replace_colors( s ) );
    }

    return ret;
}

void map_data_common_t::set_flag( const std::string &flag )
{
    flags.insert( flag );
    std::optional<ter_furn_flag> f = io::string_to_enum_optional<ter_furn_flag>( flag );
    if( f.has_value() ) {
        bitflags.set( f.value() );
        transparent |= f.value() == ter_furn_flag::TFLAG_TRANSPARENT ||
                       f.value() == ter_furn_flag::TFLAG_TRANSLUCENT;
    }
}

void map_data_common_t::set_flag( const ter_furn_flag flag )
{
    flags.insert( io::enum_to_string<ter_furn_flag>( flag ) );
    bitflags.set( flag );
    transparent |= flag == ter_furn_flag::TFLAG_TRANSPARENT || flag == ter_furn_flag::TFLAG_TRANSLUCENT;
}

void map_data_common_t::unset_flag( const std::string &flag )
{
    if( auto it_flag = flags.find( flag ); it_flag != flags.end() ) {
        flags.erase( it_flag );
    } //else return false?
    std::optional<ter_furn_flag> f = io::string_to_enum_optional<ter_furn_flag>( flag );
    if( f.has_value() ) {
        bitflags.reset( f.value() );
        if( transparent ) {
            transparent = f.value() != ter_furn_flag::TFLAG_TRANSPARENT;
        }
    }
}

void map_data_common_t::unset_flags()
{
    flags.clear();
    bitflags.reset();
    transparent = false; //?
}

void map_data_common_t::set_connect_groups( const std::vector<std::string> &connect_groups_vec )
{
    set_groups( connect_groups, connect_groups_vec );
}

void map_data_common_t::unset_connect_groups( const std::vector<std::string> &connect_groups_vec )
{
    set_groups( connect_groups, connect_groups_vec, true );
}

void map_data_common_t::set_connects_to( const std::vector<std::string> &connect_groups_vec )
{
    set_groups( connect_to_groups, connect_groups_vec );
}

void map_data_common_t::unset_connects_to( const std::vector<std::string> &connect_groups_vec )
{
    set_groups( connect_to_groups, connect_groups_vec, true );
}

void map_data_common_t::set_rotates_to( const std::vector<std::string> &connect_groups_vec )
{
    set_groups( rotate_to_groups, connect_groups_vec );
}

void map_data_common_t::unset_rotates_to( const std::vector<std::string> &connect_groups_vec )
{
    set_groups( rotate_to_groups, connect_groups_vec, true );
}

std::vector<item_comp> map_data_common_t::get_uncraft_components() const
{
    return ccb::domains::items::get_uncraft_components( item( base_item ) );
}

static cata::clone_ptr<iexamine_actor> iexamine_actor_from_jsobj( const JsonObject &jo )
{
    static const std::map<std::string, cata::clone_ptr<iexamine_actor>> examine_actors = []() {
        std::map<std::string, cata::clone_ptr<iexamine_actor>> actors;
        auto add = [&]( std::unique_ptr<iexamine_actor> ptr ) {
            std::string actor_type = ptr->type;
            actors[actor_type] = cata::clone_ptr<iexamine_actor>( std::move( ptr ) );
        };
        add( std::make_unique<appliance_convert_examine_actor>() );
        add( std::make_unique<cardreader_examine_actor>() );
        add( std::make_unique<mortar_examine_actor>() );
        return actors;
    }();
    std::string type = jo.get_string( "type" );
    try {
        return examine_actors.at( type );
    } catch( const std::exception & ) {
        jo.throw_error( string_format( "Invalid iexamine actor %s", type ) );
    }
}

void init_mapdata()
{
}

namespace
{

void load_map_data_examine_actions(
    const JsonObject &jo, const std::string &src, bool was_loaded, bool is_terrain_entry,
    std::vector<iexamine_functions> &examine_func,
    std::vector<cata::clone_ptr<iexamine_actor>> &examine_actor )
{
    // this certainly need some cleanup, leverage it to generic factory or something
    if( jo.has_member( "examine_action" ) ) {
        examine_func.clear();
        examine_actor.clear();
    }

    if( jo.has_string( "examine_action" ) ) {
        examine_func.emplace_back( iexamine_functions_from_string( jo.get_string( "examine_action" ) ) );
    } else if( jo.has_object( "examine_action" ) ) {
        JsonObject data = jo.get_object( "examine_action" );
        cata::clone_ptr<iexamine_actor> a = iexamine_actor_from_jsobj( data );
        optional( data, was_loaded, "name", a->name );
        a->load( data, src );
        examine_actor.emplace_back( a );
    } else if( jo.has_array( "examine_action" ) ) {
        for( JsonValue jov : jo.get_array( "examine_action" ) ) {
            // if string, examine_func
            if( jov.test_string() ) {
                examine_func.emplace_back( iexamine_functions_from_string( jov.get_string() ) );
            } else { // object, examine_actor
                JsonObject data = jov.get_object();
                cata::clone_ptr<iexamine_actor> a = iexamine_actor_from_jsobj( data );
                optional( data, was_loaded, "name", a->name );
                a->load( data, src );
                examine_actor.emplace_back( a );
            }
        }
    }

    if( const auto lua_examine = jo.get_member_opt( "//ccb_lua_examine_handler" ) ) {
        if( lua_examine->has_source_file() ) {
            lua_examine->throw_error( "Lua examine metadata is reserved for ordered Lua definitions" );
        }
        const std::string handler = lua_examine->get_string();
        if( handler.empty() || handler.find( '\0' ) != std::string::npos ) {
            lua_examine->throw_error( "Lua examine requires a registered handler name" );
        }
        examine_func.clear();
        examine_actor.clear();
        examine_actor.emplace_back( make_lua_examine_actor(
                                        is_terrain_entry ? "terrain" : "furniture", {}, src, handler ) );
    }
}

void load_map_data_flags_and_connections( map_data_common_t &data, const JsonObject &jo,
        bool was_loaded )
{
    if( was_loaded && jo.has_member( "flags" ) ) {
        data.unset_flags();
    }
    for( auto &flag : jo.get_string_array( "flags" ) ) {
        data.set_flag( flag );
    }
    if( was_loaded && jo.has_member( "extend" ) ) {
        JsonObject joe = jo.get_object( "extend" );
        for( auto &flag : joe.get_string_array( "flags" ) ) {
            data.set_flag( flag );
        }
        if( joe.has_member( "connect_groups" ) ) {
            data.set_connect_groups( joe.get_as_string_array( "connect_groups" ) );
        }
        if( joe.has_member( "connects_to" ) ) {
            data.set_connect_groups( joe.get_as_string_array( "connects_to" ) );
        }
        if( joe.has_member( "rotates_to" ) ) {
            data.set_connect_groups( joe.get_as_string_array( "rotates_to" ) );
        }
    }
    if( was_loaded && jo.has_member( "delete" ) ) {
        JsonObject jod = jo.get_object( "delete" );
        for( auto &flag : jod.get_string_array( "flags" ) ) {
            data.unset_flag( flag );
        }
        if( jod.has_member( "connect_groups" ) ) {
            data.unset_connect_groups( jod.get_as_string_array( "connect_groups" ) );
        }
        if( jod.has_member( "connects_to" ) ) {
            data.unset_connect_groups( jod.get_as_string_array( "connects_to" ) );
        }
        if( jod.has_member( "rotates_to" ) ) {
            data.unset_connect_groups( jod.get_as_string_array( "rotates_to" ) );
        }
    }
}

} // namespace

void map_data_common_t::load( const JsonObject &jo, const std::string &src )
{
    mandatory( jo, was_loaded, "name", name_ );
    mandatory( jo, was_loaded, "description", description );

    if( jo.has_member( "copy-from" ) ) {
        looks_like = jo.get_string( "copy-from" );
    }
    optional( jo, was_loaded, "looks_like", looks_like );
    load_color_grading_mask( jo, color_grading );
    if( color_grading && color_grading->opacity != 1.0f ) {
        jo.get_object( "color_grading_mask" ).throw_error_at( "opacity",
                "terrain and furniture color grading does not support transparency" );
    }
    optional( jo, was_loaded, "comfort", comfort, 0 );

    if( jo.has_member( "connect_groups" ) ) {
        connect_groups.reset();
        set_connect_groups( jo.get_as_string_array( "connect_groups" ) );
    }
    if( jo.has_member( "connects_to" ) ) {
        connect_to_groups.reset();
        set_connects_to( jo.get_as_string_array( "connects_to" ) );
    }
    if( jo.has_member( "rotates_to" ) ) {
        rotate_to_groups.reset();
        set_rotates_to( jo.get_as_string_array( "rotates_to" ) );
    }
    optional( jo, was_loaded, "coverage", coverage );
    optional( jo, was_loaded, "curtain_transform", curtain_transform );
    optional( jo, was_loaded, "emissions", emissions );

    if( jo.has_array( "harvest_by_season" ) ) {
        for( JsonObject harvest_jo : jo.get_array( "harvest_by_season" ) ) {
            auto season_strings = harvest_jo.get_tags( "seasons" );
            std::set<season_type> seasons;
            std::transform( season_strings.begin(), season_strings.end(), std::inserter( seasons,
                    seasons.begin() ), io::string_to_enum<season_type> );

            harvest_id hl;
            harvest_jo.read( "id", hl );

            for( season_type s : seasons ) {
                harvest_by_season[ s ] = hl;
            }
        }
    } else if( was_loaded && has_any_harvest( harvest_by_season ) ) {
        // Explicitly don't inherit harvest_by_season so _harvested versions don't need to override it
        harvest_by_season.fill( harvest_id::NULL_ID() );
    }

    load_map_data_examine_actions( jo, src, was_loaded, is_terrain(), examine_func, examine_actor );
    load_map_data_flags_and_connections( *this, jo, was_loaded );

    if( jo.has_object( "liquid_source" ) ) {
        JsonObject liquid_source = jo.get_object( "liquid_source" );
        mandatory( liquid_source, was_loaded, "id", liquid_source_item_id );
        optional( liquid_source, was_loaded, "min_temp", liquid_source_min_temp );
        optional( liquid_source, was_loaded, "dries_to", dries_to );
        if( liquid_source.has_int( "count" ) ) {
            mandatory( liquid_source, was_loaded, "count", liquid_source_count.first );
            mandatory( liquid_source, was_loaded, "count", liquid_source_count.second );
        } else if( liquid_source.has_array( "count" ) ) {
            JsonArray ja = liquid_source.get_array( "count" );
            liquid_source_count = { ja.get_int( 0 ), ja.get_int( 1 ) };
        }
    }

    optional( jo, was_loaded, "curtain_transform", curtain_transform );
    int legacy_floor_bedding_warmth = units::to_legacy_bodypart_temp_delta(
                                          floor_bedding_warmth ); //TODO: Should be in map_data_common_t::load?
    optional( jo, was_loaded, "floor_bedding_warmth", legacy_floor_bedding_warmth, 0 );
    floor_bedding_warmth = units::from_legacy_bodypart_temp_delta( legacy_floor_bedding_warmth );

    optional( jo, was_loaded, "lockpick_message", lockpick_message, translation() );
    optional( jo, was_loaded, "light_emitted", light_emitted );
    if( jo.has_array( "light_color" ) ) {
        JsonArray jarr = jo.get_array( "light_color" );
        light_color.r = jarr.get_int( 0 ) / 255.0f;
        light_color.g = jarr.get_int( 1 ) / 255.0f;
        light_color.b = jarr.get_int( 2 ) / 255.0f;
    }

    if( jo.has_object( "shoot" ) ) {
        shoot = cata::make_value<map_shoot_info>();
        shoot->load( jo, "shoot", was_loaded );
    }

    optional( jo, was_loaded, "item", base_item, itype_id::NULL_ID() );
}

bool map_data_common_t::is_terrain() const
{
    return false;
}
