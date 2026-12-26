#include "domains/worldgen/mapgen_internal.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/systems/cata_assert.h"
#include "domains/systems/catacharset.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/map/map.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/worldgen/mapgen_functions.h"
#include "domains/worldgen/north_america.h"
#include "domains/worldgen/north_america_ecology.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/map/map_world_ops.h"

size_t mapgen_function_json_base::calc_index( const point_rel_ms &p ) const
{
    if( p.x() >= mapgensize.x() ) {
        debugmsg( "invalid value %zu for x in calc_index", p.x() );
    }
    if( p.y() >= mapgensize.y() ) {
        debugmsg( "invalid value %zu for y in calc_index", p.y() );
    }
    return p.y() * mapgensize.y() + p.x();
}

void mapgen_function_json_base::merge_non_nest_parameters_into(
    mapgen_parameters &params, const std::string &outer_context ) const
{
    // NOLINTNEXTLINE(cata-translate-string-literal)
    const std::string context = string_format( "%s within %s", context_, outer_context );
    params.check_and_merge( parameters, context, mapgen_parameter_scope::nest );
}

bool mapgen_function_json_base::check_inbounds( const jmapgen_int &x, const jmapgen_int &y,
        const jmapgen_int &z,
        const JsonObject &jso ) const
{
    return ccb::internal::mapgen_split::common_check_bounds( x, y, z, mapgensize, jso );
}

mapgen_function_json_base::mapgen_function_json_base(
    JsonObject &&jsobj, const std::string &context )
    : jsobj( std::move( jsobj ) )
    , context_( context )
    , is_ready( false )
    , mapgensize( SEEX * 2, SEEY * 2 )
    , total_size( mapgensize )
    , objects( m_offset, mapgensize, total_size )
{
}

mapgen_function_json_base::~mapgen_function_json_base()
{
    jsobj.allow_omitted_members();
}

mapgen_function_json::mapgen_function_json( JsonObject &&jsobj,
        dbl_or_var w, const std::string &context, const point_rel_omt &grid_offset,
        const point_rel_omt &grid_total )
    : mapgen_function( std::move( w ) )
    , mapgen_function_json_base( std::move( jsobj ), context )
    , rotation( 0 )
    , fallback_predecessor_mapgen_( oter_str_id::NULL_ID() )
{
    m_offset.x() = grid_offset.x() * mapgensize.x();
    m_offset.y() = grid_offset.y() * mapgensize.y();
    m_offset.z() = 0;
    total_size.x() = grid_total.x() * mapgensize.x();
    total_size.y() = grid_total.y() * mapgensize.y();
    objects = jmapgen_objects( m_offset, mapgensize, total_size );
}

mapgen_function_json_nested::mapgen_function_json_nested(
    JsonObject &&jsobj, const std::string &context )
    : mapgen_function_json_base( std::move( jsobj ), context )
    , rotation( 0 )
{
}

void mapgen_function_json_base::setup_setmap( const JsonArray &parray )
{
    std::string tmpval;
    static const std::map<std::string, jmapgen_setmap_op> setmap_opmap = {
        { "terrain", JMAPGEN_SETMAP_TER },
        { "furniture", JMAPGEN_SETMAP_FURN },
        { "trap", JMAPGEN_SETMAP_TRAP },
        { "trap_remove", JMAPGEN_SETMAP_TRAP_REMOVE },
        { "creature_remove", JMAPGEN_SETMAP_CREATURE_REMOVE },
        { "creature_kill", JMAPGEN_SETMAP_CREATURE_KILL },
        { "item_remove", JMAPGEN_SETMAP_ITEM_REMOVE },
        { "field_remove", JMAPGEN_SETMAP_FIELD_REMOVE },
        { "radiation", JMAPGEN_SETMAP_RADIATION },
        { "bash", JMAPGEN_SETMAP_BASH },
        { "burn", JMAPGEN_SETMAP_BURN },
        { "variable", JMAPGEN_SETMAP_VARIABLE }
    };
    std::map<std::string, jmapgen_setmap_op>::const_iterator sm_it;
    jmapgen_setmap_op tmpop;
    int setmap_optype = 0;

    for( const JsonObject pjo : parray ) {
        if( pjo.read( "point", tmpval ) ) {
            setmap_optype = JMAPGEN_SETMAP_OPTYPE_POINT;
        } else if( pjo.read( "set", tmpval ) ) {
            setmap_optype = JMAPGEN_SETMAP_OPTYPE_POINT;
            debugmsg( "Warning, set: [ { \"set\": … } is deprecated, use set: [ { \"point\": … " );
        } else if( pjo.read( "line", tmpval ) ) {
            setmap_optype = JMAPGEN_SETMAP_OPTYPE_LINE;
        } else if( pjo.read( "square", tmpval ) ) {
            setmap_optype = JMAPGEN_SETMAP_OPTYPE_SQUARE;
        } else {
            pjo.throw_error( R"(invalid data: must contain "point", "set", "line" or "square" member)" );
        }

        sm_it = setmap_opmap.find( tmpval );
        if( sm_it == setmap_opmap.end() ) {
            pjo.throw_error( string_format( "invalid subfunction %s", tmpval.c_str() ) );
        }

        tmpop = sm_it->second;
        jmapgen_int tmp_x2( 0, 0 );
        jmapgen_int tmp_y2( 0, 0 );
        jmapgen_int tmp_i( 0, 0 );
        std::string string_val;
        int tmp_chance = 1;

        const jmapgen_int tmp_x( pjo, "x" );
        const jmapgen_int tmp_y( pjo, "y" );
        const jmapgen_int tmp_z( pjo, "z", 0, 0 );
        if( !check_inbounds( tmp_x, tmp_y, tmp_z, pjo ) ) {
            pjo.allow_omitted_members();
            continue;
        }
        if( setmap_optype != JMAPGEN_SETMAP_OPTYPE_POINT ) {
            tmp_x2 = jmapgen_int( pjo, "x2" );
            tmp_y2 = jmapgen_int( pjo, "y2" );
            if( !check_inbounds( tmp_x2, tmp_y2, tmp_z, pjo ) ) {
                pjo.allow_omitted_members();
                continue;
            }
        }
        if( tmpop == JMAPGEN_SETMAP_RADIATION ) {
            tmp_i = jmapgen_int( pjo, "amount" );
        } else if( tmpop == JMAPGEN_SETMAP_BASH || tmpop == JMAPGEN_SETMAP_BURN ||
                   tmpop == JMAPGEN_SETMAP_ITEM_REMOVE || tmpop == JMAPGEN_SETMAP_FIELD_REMOVE ||
                   tmpop == JMAPGEN_SETMAP_CREATURE_REMOVE || tmpop == JMAPGEN_SETMAP_CREATURE_KILL ) {
            //suppress warning
        } else if( tmpop == JMAPGEN_SETMAP_VARIABLE ) {
            string_val = pjo.get_string( "id" );
        } else {
            std::string tmpid = pjo.get_string( "id" );
            switch( tmpop ) {
                case JMAPGEN_SETMAP_TER: {
                    const ter_str_id tid( tmpid );

                    if( !tid.is_valid() ) {
                        ccb::internal::mapgen_split::set_mapgen_defer( pjo, "id", "no such terrain" );
                        return;
                    }
                    tmp_i.val = tid.id().to_i();
                }
                break;
                case JMAPGEN_SETMAP_FURN: {
                    const furn_str_id fid( tmpid );

                    if( !fid.is_valid() ) {
                        ccb::internal::mapgen_split::set_mapgen_defer( pjo, "id", "no such furniture" );
                        return;
                    }
                    tmp_i.val = fid.id().to_i();
                }
                break;
                case JMAPGEN_SETMAP_TRAP_REMOVE:
                case JMAPGEN_SETMAP_TRAP: {
                    const trap_str_id sid( tmpid );
                    if( !sid.is_valid() ) {
                        ccb::internal::mapgen_split::set_mapgen_defer( pjo, "id", "no such trap" );
                        return;
                    }
                    tmp_i.val = sid.id().to_i();
                }
                break;

                default:
                    break;
            }
            tmp_i.valmax = tmp_i.val;
        }
        const jmapgen_int tmp_repeat = jmapgen_int( pjo, "repeat", 1, 1 );
        pjo.read( "chance", tmp_chance );
        jmapgen_setmap tmp( tmp_x, tmp_y, tmp_z, tmp_x2, tmp_y2,
                            static_cast<jmapgen_setmap_op>( tmpop + setmap_optype ), tmp_i,
                            tmp_chance, tmp_repeat, string_val );

        setmap_points.push_back( tmp );
        tmpval.clear();
    }
}

void mapgen_function_json_base::finalize_parameters_common()
{
    objects.merge_parameters_into( parameters, context_ );
}

mapgen_arguments mapgen_function_json_base::get_args(
    const mapgendata &md, mapgen_parameter_scope scope ) const
{
    return parameters.get_args( md, scope );
}

bool mapgen_function_json::setup_internal( const JsonObject &jo )
{
    if( jo.has_member( "mapgensize" ) ) {
        jo.throw_error( "\"mapgensize\" only allowed for nested mapgen" );
    }

    if( jo.has_member( "fill_ter" ) ) {
        fill_ter = cata::make_value<mapgen_value<ter_id>>( jo.get_member( "fill_ter" ) );
    }

    if( jo.has_member( "rotation" ) ) {
        rotation = jmapgen_int( jo, "rotation" );
    }

    if( jo.has_member( "predecessor_mapgen" ) ) {
        predecessor_mapgen = oter_str_id( jo.get_string( "predecessor_mapgen" ) ).id();
    } else {
        predecessor_mapgen = oter_str_id::NULL_ID();
    }

    jo.read( "fallback_predecessor_mapgen", fallback_predecessor_mapgen_ );

    return fill_ter || predecessor_mapgen != oter_str_id::NULL_ID() ||
           fallback_predecessor_mapgen_ != oter_str_id::NULL_ID();
}

bool mapgen_function_json_nested::setup_internal( const JsonObject &jo )
{
    if( jo.has_array( "mapgensize" ) ) {
        JsonArray jarr = jo.get_array( "mapgensize" );
        mapgensize = point_rel_ms( jarr.get_int( 0 ), jarr.get_int( 1 ) );
        if( mapgensize.x() == 0 || mapgensize.x() != mapgensize.y() ) {
            jo.throw_error( "\"mapgensize\" must be an array of two identical, positive numbers" );
        }
        total_size = mapgensize;
    } else {
        jo.throw_error( "Nested mapgen must have \"mapgensize\" set" );
    }

    if( jo.has_member( "rotation" ) ) {
        rotation = jmapgen_int( jo, "rotation" );
    }

    return true;
}

void mapgen_function_json::setup()
{
    setup_common();
}

void mapgen_function_json_nested::setup()
{
    setup_common();
}

void mapgen_function_json::finalize_parameters()
{
    finalize_parameters_common();
}

void mapgen_function_json_nested::finalize_parameters()
{
    finalize_parameters_common();
}

void mapgen_function_json_base::setup_common()
{
    if( is_ready ) {
        return;
    }
    JsonObject jo = jsobj;
    ccb::internal::mapgen_split::mapgen_defer::defer = false;
    if( !setup_common( jo ) ) {
        jo.throw_error( "format: no terrain map" );
    }
    if( ccb::internal::mapgen_split::mapgen_defer::defer ) {
        ccb::internal::mapgen_split::mapgen_defer::jsi.throw_error_at(
            ccb::internal::mapgen_split::mapgen_defer::member,
            ccb::internal::mapgen_split::mapgen_defer::message );
    } else {
        ccb::internal::mapgen_split::mapgen_defer::jsi = JsonObject();
    }
}

namespace
{

void process_pure_ascii_mapgen_row(
    const JsonArray &parray, int c, const std::string &row, bool default_rows,
    const tripoint_rel_ms &m_offset, const point_rel_ms &expected_dim,
    bool fallback_terrain_exists, const std::array<bool, 128> &ascii_has_terrain,
    const std::array<const mapgen_palette::placing_map::mapped_type *, 128> &ascii_placing,
    jmapgen_objects &objects )
{
    for( int i = m_offset.x(); i < expected_dim.x(); i++ ) {
        const unsigned char ch = static_cast<unsigned char>( row[i] );
        const bool has_terrain = ascii_has_terrain[ch];
        const auto *placing_ptr = ascii_placing[ch];
        const bool has_placing = placing_ptr != nullptr;

        if( !has_terrain && !fallback_terrain_exists ) {
            cata_assert( !default_rows );
            parray.string_error( c, i + 1,
                                 string_format( "format: rows: row %d column %d: '%s' is not in 'terrain',"
                                                "and no 'fill_ter', 'predecessor_mapgen' or 'fallback_predecessor_mapgen' is set!",
                                                c + 1, i + 1, std::string( 1, row[i] ) ) );
        }
        if( !has_terrain && !has_placing && ch != ' ' && ch != '.' ) {
            try {
                cata_assert( !default_rows );
                parray.string_error( c, i + 1,
                                     string_format( "format: rows: row %d column %d: '%s' has no terrain, furniture, or other definition",
                                                    c + 1, i + 1, std::string( 1, row[i] ) ) );
            } catch( const JsonError &e ) {
                debugmsg( "(json-error)\n%s", e.what() );
            }
        }
        if( has_placing ) {
            jmapgen_place where( tripoint_rel_ms( i, c, 0 ) - m_offset );
            for( const auto &what : *placing_ptr ) {
                objects.add( where, what );
            }
        }
    }
}

void process_utf8_mapgen_row(
    const JsonArray &parray, int c, const std::string &row, bool default_rows,
    const tripoint_rel_ms &m_offset, const point_rel_ms &expected_dim,
    const point_rel_ms &total_size, bool fallback_terrain_exists,
    const mapgen_palette &palette, jmapgen_objects &objects )
{
    std::vector<std::string_view> row_keys;
    row_keys.reserve( total_size.x() );
    utf8_display_split_into( row, row_keys );
    if( row_keys.size() < static_cast<size_t>( expected_dim.x() ) ) {
        cata_assert( !default_rows );
        parray.throw_error(
            string_format( "format: row %d must have at least %d columns, not %d",
                           c + 1, expected_dim.x(), row_keys.size() ) );
    }
    if( row_keys.size() != static_cast<size_t>( total_size.x() ) ) {
        cata_assert( !default_rows );
        parray.throw_error(
            string_format( "format: row %d must have %d columns, not %d; check mapgensize if applicable",
                           c + 1, total_size.x(), row_keys.size() ) );
    }
    for( int i = m_offset.x(); i < expected_dim.x(); i++ ) {
        const tripoint_rel_ms p = tripoint_rel_ms( i, c, 0 ) - m_offset;
        const map_key key{ std::string( row_keys[i] ) };
        const auto iter_ter = palette.keys_with_terrain.find( key );
        const auto fpi = palette.format_placings.find( key );

        const bool has_terrain = iter_ter != palette.keys_with_terrain.end();
        const bool has_placing = fpi != palette.format_placings.end();

        if( !has_terrain && !fallback_terrain_exists ) {
            cata_assert( !default_rows );
            parray.string_error( c, i + 1,
                                 string_format( "format: rows: row %d column %d: '%s' is not in 'terrain',"
                                                "and no 'fill_ter', 'predecessor_mapgen' or 'fallback_predecessor_mapgen' is set!",
                                                c + 1, i + 1, key.str ) );
        }
        if( !has_terrain && !has_placing && key.str != " " && key.str != "." ) {
            try {
                cata_assert( !default_rows );
                parray.string_error( c, i + 1,
                                     string_format( "format: rows: row %d column %d: '%s' has no terrain, furniture, or other definition",
                                                    c + 1, i + 1, key.str ) );
            } catch( const JsonError &e ) {
                debugmsg( "(json-error)\n%s", e.what() );
            }
        }
        if( has_placing ) {
            jmapgen_place where( p );
            for( const auto &what : fpi->second ) {
                objects.add( where, what );
            }
        }
    }
}

void load_mapgen_object_sections( jmapgen_objects &objects, const JsonObject &jo,
                                  const std::string &context )
{
    using namespace ccb::internal::mapgen_split;
    using object_loader_fn = void ( * )( jmapgen_objects &, const JsonObject &,
                                         const std::string &, const std::string & );
    static const std::array<std::pair<const char *, object_loader_fn>, 28> object_loaders = { {
            { "place_remove_all", &load_spawn_object },
            { "place_item", &load_item_object },
            { "place_fields", &load_prop_object },
            { "place_npcs", &load_spawn_object },
            { "place_signs", &load_prop_object },
            { "place_vendingmachines", &load_item_object },
            { "place_toilets", &load_item_object },
            { "place_liquids", &load_item_object },
            { "place_corpses", &load_item_object },
            { "place_gaspumps", &load_item_object },
            { "place_items", &load_item_object },
            { "place_loot", &load_item_object },
            { "place_monsters", &load_spawn_object },
            { "place_vehicles", &load_spawn_object },
            { "remove_vehicles", &load_spawn_object },
            { "remove_npcs", &load_spawn_object },
            { "place_traps", &load_terrain_object },
            { "place_furniture", &load_terrain_object },
            { "place_terrain", &load_terrain_object },
            { "place_monster", &load_spawn_object },
            { "place_rubble", &load_terrain_object },
            { "place_computers", &load_prop_object },
            { "place_nested", &load_nested_object },
            { "place_graffiti", &load_prop_object },
            { "place_zones", &load_prop_object },
            { "place_ter_furn_transforms", &load_terrain_object },
            { "place_variables", &load_prop_object },
            { "faction_owner", &load_prop_object },
        }
    };
    for( const auto &[member_name, loader] : object_loaders ) {
        if( jo.has_member( member_name ) ) {
            loader( objects, jo, member_name, context );
        }
    }
}

} // namespace

bool mapgen_function_json_base::setup_common( const JsonObject &jo )
{
    bool fallback_terrain_exists = setup_internal( jo );
    JsonArray parray;

    jo.read( "flags", flags_ );

    point_rel_ms expected_dim = mapgensize + m_offset.xy();
    cata_assert( expected_dim.x() >= 0 );
    cata_assert( expected_dim.y() >= 0 );
    const std::string default_row( expected_dim.x(), ' ' );
    const bool default_rows = !jo.has_array( "rows" );
    if( !default_rows ) {
        parray = jo.get_array( "rows" );
        if( static_cast<int>( parray.size() ) < expected_dim.y() ) {
            parray.throw_error( string_format( "format: rows: must have at least %d rows, not %d",
                                               expected_dim.y(), parray.size() ) );
        }
        if( static_cast<int>( parray.size() ) != total_size.y() ) {
            parray.throw_error(
                string_format( "format: rows: must have %d rows, not %d; check mapgensize if applicable",
                               total_size.y(), parray.size() ) );
        }
    }

    mapgen_palette palette = mapgen_palette::load_temp( jo, "ccb", context_ );
    if( palette.keys_with_terrain.empty() && !fallback_terrain_exists ) {
        return false;
    }

    parameters = palette.get_parameters();

    std::array<bool, 128> ascii_has_terrain{};
    for( const map_key &mk : palette.keys_with_terrain ) {
        if( mk.str.size() == 1 ) {
            const unsigned char ch = static_cast<unsigned char>( mk.str[0] );
            if( ch < 128 ) {
                ascii_has_terrain[ch] = true;
            }
        }
    }
    std::array<const mapgen_palette::placing_map::mapped_type *, 128> ascii_placing{};
    for( const auto &fp : palette.format_placings ) {
        if( fp.first.str.size() == 1 ) {
            const unsigned char ch = static_cast<unsigned char>( fp.first.str[0] );
            if( ch < 128 ) {
                ascii_placing[ch] = &fp.second;
            }
        }
    }

    if( expected_dim.x() > m_offset.x() && expected_dim.y() > m_offset.y() ) {
        objects.reserve(
            static_cast<std::size_t>( expected_dim.x() - m_offset.x() ) *
            static_cast<std::size_t>( expected_dim.y() - m_offset.y() ) );
    }
    for( int c = m_offset.y(); c < expected_dim.y(); c++ ) {
        const std::string row = default_rows ? default_row : parray.get_string( c );
        const bool pure_ascii = row.size() == static_cast<size_t>( total_size.x() ) &&
        std::all_of( row.begin(), row.end(), []( const char ch ) {
            const unsigned char u = static_cast<unsigned char>( ch );
            return u >= 0x20 && u < 0x7f;
        } );
        if( pure_ascii ) {
            process_pure_ascii_mapgen_row( parray, c, row, default_rows, m_offset, expected_dim,
                                           fallback_terrain_exists, ascii_has_terrain,
                                           ascii_placing, objects );
        } else {
            process_utf8_mapgen_row( parray, c, row, default_rows, m_offset, expected_dim,
                                     total_size, fallback_terrain_exists, palette, objects );
        }
    }

    if( jo.has_array( "set" ) ) {
        setup_setmap( jo.get_array( "set" ) );
    }

    load_mapgen_object_sections( objects, jo, context_ );

    objects.finalize();

    std::stable_sort( setmap_points.begin(), setmap_points.end(),
                      ccb::internal::mapgen_split::compare_phases );

    if( !ccb::internal::mapgen_split::mapgen_defer::defer ) {
        is_ready = true;
    }
    return true;
}

void mapgen_function_json::generate( mapgendata &md )
{
    map *const m = &md.m;
    const oter_t &ter = *md.terrain_type();

    auto do_predecessor_mapgen = [&]( mapgendata & predecessor_md ) {
        const std::optional<ter_str_id> uniform_ter = predecessor_md.terrain_type()->get_uniform_terrain();
        if( uniform_ter ) {
            ccb::domains::maps::draw_fill_background( *( m ),  *uniform_ter );
        } else if( !north_america::draw_native_habitat( predecessor_md ) ) {
            const std::string function_key = predecessor_md.terrain_type()->get_mapgen_id();
            bool success = run_mapgen_func( function_key, predecessor_md );

            if( !success ) {
                debugmsg( "predecessor mapgen with key %s failed", function_key );
            }
        }
    };

    if( predecessor_mapgen != oter_str_id::NULL_ID() ) {
        const oter_id adapted_predecessor = north_america::active( md.m.world() ) ?
                                            north_america::native_habitat_terrain(
                                                md.pos().xy(), predecessor_mapgen ) :
                                            predecessor_mapgen;
        mapgendata predecessor_md( md, adapted_predecessor );
        do_predecessor_mapgen( predecessor_md );
    } else if( expects_predecessor() ) {
        if( md.has_predecessor() ) {
            mapgendata predecessor_md( md, md.last_predecessor() );
            predecessor_md.pop_last_predecessor();
            do_predecessor_mapgen( predecessor_md );
        } else {
            mapgendata predecessor_md( md, fallback_predecessor_mapgen_ );
            do_predecessor_mapgen( predecessor_md );
        }
    }

    const int rot = rotation.get( md.m.world() ) % 4;
    ccb::domains::maps::rotate( *( m ),  4 - rot );

    if( ter.is_rotatable() || ter.is_linear() ) {
        ccb::domains::maps::rotate( *( m ), ( -ter.get_rotation() + 4 ) % 4 );
    }

    mapgendata md_with_params( md, get_args( md, mapgen_parameter_scope::omt ), flags_ );

    if( fill_ter ) {
        const ter_id chosen_fill_ter = fill_ter->get( md_with_params );
        if( chosen_fill_ter != t_null ) {
            ccb::domains::maps::draw_fill_background( *( m ),  chosen_fill_ter );
        } else {
            debugmsg( "fill_ter resolved to t_null" );
        }
    }

    ccb::internal::mapgen_split::apply_mapgen_in_phases(
        md_with_params, setmap_points, objects, tripoint_rel_ms::zero, context_ );

    ccb::domains::maps::rotate( *( m ),  rot );

    if( ter.is_rotatable() || ter.is_linear() ) {
        ccb::domains::maps::rotate( *( m ),  ter.get_rotation() );
    }
    if( m->world() != nullptr ) {
        set_queued_points( *m->world() );
    }
}

bool mapgen_function_json::expects_predecessor() const
{
    return fallback_predecessor_mapgen_ != oter_str_id::NULL_ID();
}

mapgen_parameters mapgen_function_json::get_mapgen_params( mapgen_parameter_scope scope ) const
{
    return parameters.params_for_scope( scope );
}

void mapgen_function_json_nested::nest( const mapgendata &md, const tripoint_rel_ms &offset,
                                        const std::string &outer_context ) const
{
    mapgendata md_with_params( md, get_args( md, mapgen_parameter_scope::nest ), flags_ );

    std::string context = context_;
    context += " in ";
    context += outer_context;
    ccb::internal::mapgen_split::apply_mapgen_in_phases(
        md_with_params, setmap_points, objects, offset, context );
}
