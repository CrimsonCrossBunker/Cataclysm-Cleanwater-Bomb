#include "sim/session/viewport_presentation_port.h"

#include "domains/savegame/savegame.h"
#include "domains/savegame/savegame_overmap_internal.h"

#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
#include "domains/items/item_wakeup.h"
#include "domains/systems/json_loader.h"
#include "domains/worldgen/mapgen_post_process.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/map/power_network.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/timed_event.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/savegame/savegame_stream_internal.h"

static const oter_str_id oter_forest( "forest" );
static const oter_str_id oter_forest_thick( "forest_thick" );
static const oter_str_id oter_lake_bed( "lake_bed" );
static const oter_str_id oter_lake_shore( "lake_shore" );
static const oter_str_id oter_lake_surface( "lake_surface" );
static const oter_str_id oter_lake_water_cube( "lake_water_cube" );
static const oter_str_id oter_ocean_bed( "ocean_bed" );
static const oter_str_id oter_ocean_shore( "ocean_shore" );
static const oter_str_id oter_ocean_surface( "ocean_surface" );
static const oter_str_id oter_ocean_water_cube( "ocean_water_cube" );
static const oter_str_id oter_omt_obsolete( "omt_obsolete" );

namespace
{

bool has_omap_neighbor_outside( const std::unordered_set<tripoint_om_omt> &point_set,
                                const tripoint_om_omt &p )
{
    for( int ni = -1; ni <= 1; ni++ ) {
        for( int nj = -1; nj <= 1; nj++ ) {
            const tripoint_om_omt n = p + point( ni, nj );
            if( overmap::inbounds( n, 1 ) && point_set.find( n ) == point_set.end() ) {
                return true;
            }
        }
    }
    return false;
}

template<typename SetRawSurface>
void apply_omap_water_biome( overmap &om, const std::vector<tripoint_om_omt> &points,
                             const int depth, const oter_str_id &shore_ter,
                             const oter_str_id &surface_ter, const oter_str_id &cube_ter,
                             const oter_str_id &bed_ter, SetRawSurface &&set_raw_surface )
{
    std::unordered_set<tripoint_om_omt> point_set( points.begin(), points.end() );
    for( const tripoint_om_omt &p : points ) {
        if( !overmap::inbounds( p ) ) {
            continue;
        }
        const bool shore = has_omap_neighbor_outside( point_set, p );
        om.ter_set( p, shore ? shore_ter : surface_ter );
        if( !shore ) {
            for( int z = -1; z > depth; z-- ) {
                om.ter_set( tripoint_om_omt( p.xy(), z ), cube_ter );
            }
            om.ter_set( tripoint_om_omt( p.xy(), depth ), bed_ter );
            set_raw_surface( p );
        }
    }
}

void apply_omap_forest_biome( overmap &om, const std::vector<tripoint_om_omt> &forest_points )
{
    std::unordered_set<tripoint_om_omt> forest_set( forest_points.begin(), forest_points.end() );
    for( const tripoint_om_omt &p : forest_points ) {
        if( !overmap::inbounds( p ) ) {
            continue;
        }
        const bool forest_border = has_omap_neighbor_outside( forest_set, p );
        om.ter_set( p, forest_border ? oter_forest : oter_forest_thick );
    }
}

} // namespace

// throws std::exception
// This loads old-style overmaps and is only kept around in order to support
// MA mod's pregenerated overmaps that are shimmed in by overmap::generate.
void overmap::unserialize_omap( const JsonValue &jsin, const cata_path &json_path )
{
    // The files can contain water even in regions with procedural water disabled.
    const int lake_depth = settings->overmap_lake ? settings->get_settings_lake().lake_depth :
                           region_settings_lake().lake_depth;
    const int ocean_depth = settings->overmap_ocean ? settings->get_settings_ocean().ocean_depth :
                            region_settings_ocean().ocean_depth;

    JsonArray ja = jsin.get_array();
    JsonObject jo = ja.next_object();

    std::string type;
    point_abs_om om_pos = point_abs_om::invalid;
    int z = 0;

    jo.read( "type", type );
    jo.read( "om_pos", om_pos );
    jo.read( "z", z );
    JsonArray jal = jo.get_array( "layers" );

    std::vector<tripoint_om_omt> lake_points;
    std::vector<tripoint_om_omt> ocean_points;
    std::vector<tripoint_om_omt> forest_points;

    if( type == "overmap" ) {
        std::unordered_map<tripoint_om_omt, std::string> oter_id_migrations;
        if( om_pos != pos() ) {
            debugmsg( "Loaded invalid overmap from omap file %s. Loaded %s, expected %s",
                      json_path.generic_u8string(), om_pos.to_string(), pos().to_string() );
        } else {
            int count = 0;
            std::string tmp_ter;
            oter_id tmp_otid( 0 );
            for( int j = 0; j < OMAPY; j++ ) {
                for( int i = 0; i < OMAPX; i++ ) {
                    if( count == 0 ) {
                        JsonArray jat = jal.next_array();
                        tmp_ter = jat.next_string();
                        count = jat.next_int();
                        if( is_oter_id_obsolete( tmp_ter ) ) {
                            for( int p = i; p < i + count; p++ ) {
                                oter_id_migrations.emplace( tripoint_om_omt( p, j, z - OVERMAP_DEPTH ), tmp_ter );
                            }
                        } else if( oter_str_id( tmp_ter ).is_valid() ) {
                            tmp_otid = oter_id( tmp_ter );
                        } else {
                            debugmsg( "Loaded invalid oter_id '%s'", tmp_ter.c_str() );
                            tmp_otid = oter_omt_obsolete;
                        }
                    }
                    count--;
                    layer[z + OVERMAP_DEPTH].terrain[i][j] = tmp_otid;
                    if( tmp_otid == oter_lake_shore || tmp_otid == oter_lake_surface ) {
                        lake_points.emplace_back( i, j, z );
                    }
                    if( tmp_otid == oter_ocean_shore || tmp_otid == oter_ocean_surface ) {
                        ocean_points.emplace_back( i, j, z );
                    }
                    if( tmp_otid == oter_forest || tmp_otid == oter_forest_thick ) {
                        forest_points.emplace_back( i, j, z );
                    }
                }
            }
        }
        migrate_oter_ids( oter_id_migrations );
    }

    apply_omap_water_biome(
        *this, lake_points, lake_depth,
        oter_lake_shore, oter_lake_surface, oter_lake_water_cube, oter_lake_bed,
    [this]( const tripoint_om_omt & p ) {
        layer[p.z() + OVERMAP_DEPTH].terrain[p.x()][p.y()] = oter_lake_surface;
    } );
    apply_omap_water_biome(
        *this, ocean_points, ocean_depth,
        oter_ocean_shore, oter_ocean_surface, oter_ocean_water_cube, oter_ocean_bed,
    [this]( const tripoint_om_omt & p ) {
        layer[p.z() + OVERMAP_DEPTH].terrain[p.x()][p.y()] = oter_ocean_surface;
    } );
    apply_omap_forest_biome( *this, forest_points );
    invalidate_save_caches();
}

template<typename MdArray>
static void unserialize_array_from_compacted_sequence( JsonArray &ja, MdArray &array )
{
    int count = 0;
    using Value = typename MdArray::value_type;
    Value value = Value();
    for( size_t j = 0; j < MdArray::size_y; ++j ) {
        for( size_t i = 0; i < MdArray::size_x; ++i ) {
            if( count == 0 ) {
                JsonArray sequence = ja.next_array();
                sequence.read_next( value );
                sequence.read_next( count );
                if( sequence.size() > 2 ) {
                    sequence.throw_error( "Too many values for compacted sequence" );
                }
                if( i == 0 && j == 0 &&
                    static_cast<size_t>( count ) == MdArray::size_x * MdArray::size_y ) {
                    array.fill( value );
                    return;
                }
            }
            count--;
            array[i][j] = value;
        }
    }
}

// throws std::exception
void overmap::unserialize_view( const cata_path &file_name, std::istream &fin )
{
    const restore_on_out_of_scope<int> restore_version( savegame_loading_version );
    size_t json_offset = savegame_detail::chkversion( fin );
    JsonValue jsin = json_loader::from_path_uncached( file_name.get_unrelative_path(), json_offset );
    unserialize_view( jsin.get_object() );
}

void overmap::unserialize_view( std::istream &fin )
{
    const restore_on_out_of_scope<int> restore_version( savegame_loading_version );
    savegame_detail::chkversion( fin );
    std::string s{ std::istreambuf_iterator<char>( fin ),
                   std::istreambuf_iterator<char>() };
    JsonValue jsin = json_loader::from_string( std::move( s ) );
    unserialize_view( jsin.get_object() );
}

void ccb::internal::overmap_save_split::unserialize_overmap_view_from_string(
    overmap &om, std::string payload )
{
    const restore_on_out_of_scope<int> restore_version( savegame_loading_version );
    const size_t json_offset = savegame_detail::chkversion_buffer( payload );
    JsonValue jsin = json_loader::from_string_at_offset( std::move( payload ), json_offset );
    om.unserialize_view( jsin.get_object() );
}

namespace
{

void unserialize_view_extras(
    JsonArray extras_json,
    std::array<map_layer, OVERMAP_LAYERS> &layer,
    bool &view_had_migrations )
{
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        JsonArray extras_by_z = extras_json.next_array();
        for( JsonArray extra_json : extras_by_z ) {
            om_map_extra tmp;
            extra_json.read_next( tmp.p.x() );
            extra_json.read_next( tmp.p.y() );
            extra_json.read_next( tmp.id );
            if( extra_json.has_more() ) {
                extra_json.throw_error( "Too many values for extra" );
            }

            // obsoleted extras can still appear here, so skip them
            if( tmp.id.is_valid() ) {
                layer[z].extras.push_back( tmp );
            } else {
                view_had_migrations = true;
            }
        }
    }
    if( extras_json.has_more() ) {
        extras_json.throw_error( "Too many extras by z count" );
    }
}

} // namespace

void overmap::unserialize_view( const JsonObject &jsobj )
{
    bool view_had_migrations = ( savegame_loading_version != savegame_version );
    for( JsonMember view_member : jsobj ) {
        const std::string_view name = view_member.name_view();
        if( name == "visible" ) {
            JsonArray visible_json = view_member;
            for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
                JsonArray visible_by_z_json = visible_json.next_array();
                if( savegame_loading_version < 34 ) {
                    cata::mdarray<bool, point_om_omt> old_vision;
                    unserialize_array_from_compacted_sequence( visible_by_z_json, old_vision );
                    for( int y = 0; y < OMAPY; ++y ) {
                        for( int x = 0; x < OMAPX; ++x ) {
                            point_om_omt idx( x, y );
                            layer[z].visible[idx] = old_vision[idx] ? om_vision_level::full :
                                                    om_vision_level::unseen;
                        }
                    }
                } else {
                    unserialize_array_from_compacted_sequence( visible_by_z_json, layer[z].visible );
                }
                if( visible_by_z_json.has_more() ) {
                    visible_by_z_json.throw_error( "Too many sequences for z visible view" );
                }
            }
            if( visible_json.has_more() ) {
                visible_json.throw_error( "Too many views by z count" );
            }
        } else if( name == "explored" ) {
            JsonArray explored_json = view_member;
            for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
                JsonArray explored_by_z_json = explored_json.next_array();
                unserialize_array_from_compacted_sequence( explored_by_z_json, layer[z].explored );
                if( explored_by_z_json.has_more() ) {
                    explored_by_z_json.throw_error( "Too many sequences for z explored view" );
                }
            }
            if( explored_json.has_more() ) {
                explored_json.throw_error( "Too many views by z count" );
            }
        } else if( name == "notes" ) {
            JsonArray notes_json = view_member;
            for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
                JsonArray notes_by_z_json = notes_json.next_array();
                for( JsonArray note_json : notes_by_z_json ) {
                    om_note tmp;
                    note_json.read_next( tmp.p.x() );
                    note_json.read_next( tmp.p.y() );
                    note_json.read_next( tmp.text );
                    note_json.read_next( tmp.dangerous );
                    note_json.read_next( tmp.danger_radius );
                    if( note_json.size() > 5 ) {
                        note_json.throw_error( "Too many values for note" );
                    }

                    layer[z].notes.push_back( tmp );
                }
            }
            if( notes_json.has_more() ) {
                notes_json.throw_error( "Too many notes by z count" );
            }
        } else if( name == "extras" ) {
            JsonArray extras_json = view_member;
            unserialize_view_extras( extras_json, layer, view_had_migrations );
        }
    }
    save_cache_.view_dirty = true;
    save_cache_.has_saved_view_hash = false;
    save_cache_.cached_view_payload.clear();
    save_cache_.last_loaded_view_version = savegame_loading_version;
    save_cache_.loaded_view_had_migrations = view_had_migrations;
    save_cache_.clean_loaded_view_on_disk = false;
}
template<typename MdArray>
static void serialize_enum_array_to_compacted_sequence( JsonOut &json, const MdArray &array )
{
    using enum_type = typename MdArray::value_type;
    int count = 0;
    enum_type lastval = enum_traits<enum_type>::last;
    for( size_t j = 0; j < MdArray::size_y; ++j ) {
        for( size_t i = 0; i < MdArray::size_x; ++i ) {
            const enum_type value = array[i][j];
            if( value == lastval ) {
                ++count;
                continue;
            }
            if( count != 0 ) {
                json.write( count );
                json.end_array();
            }
            lastval = value;
            json.start_array();
            json.write( value );
            count = 1;
        }
    }
    json.write( count );
    json.end_array();
}

template<typename MdArray>
static void serialize_array_to_compacted_sequence( JsonOut &json, const MdArray &array )
{
    static_assert( std::is_same_v<typename MdArray::value_type, bool>,
                   "This implementation assumes bool, in that the initial value of lastval has "
                   "to not be a valid value of the content" );
    int count = 0;
    int lastval = -1;
    for( size_t j = 0; j < MdArray::size_y; ++j ) {
        for( size_t i = 0; i < MdArray::size_x; ++i ) {
            const int value = array[i][j];
            if( value != lastval ) {
                if( count ) {
                    json.write( count );
                    json.end_array();
                }
                lastval = value;
                json.start_array();
                json.write( static_cast<bool>( value ) );
                count = 1;
            } else {
                count++;
            }
        }
    }
    json.write( count );
    json.end_array();
}

void overmap::serialize_view_body( JsonOut &json ) const
{
    json.start_object();

    json.member( "visible" );
    json.start_array();
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        json.start_array();
        serialize_enum_array_to_compacted_sequence( json, layer[z].visible );
        json.end_array();
        json.write_raw_newline();
    }
    json.end_array();

    json.member( "explored" );
    json.start_array();
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        json.start_array();
        serialize_array_to_compacted_sequence( json, layer[z].explored );
        json.end_array();
        json.write_raw_newline();
    }
    json.end_array();

    json.member( "notes" );
    json.start_array();
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        json.start_array();
        for( const om_note &i : layer[z].notes ) {
            json.start_array();
            json.write( i.p.x() );
            json.write( i.p.y() );
            json.write( i.text );
            json.write( i.dangerous );
            json.write( i.danger_radius );
            json.end_array();
            json.write_raw_newline();
        }
        json.end_array();
    }
    json.end_array();

    json.member( "extras" );
    json.start_array();
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        json.start_array();
        for( const om_map_extra &i : layer[z].extras ) {
            json.start_array();
            json.write( i.p.x() );
            json.write( i.p.y() );
            json.write( i.id );
            json.end_array();
            json.write_raw_newline();
        }
        json.end_array();
    }
    json.end_array();

    json.end_object();
}

void overmap::serialize_view( std::ostream &fout ) const
{
    if( save_cache_.view_dirty || save_cache_.cached_view_payload.empty() ) {
        std::string refreshed;
        serialize_view_to_string( refreshed );
        fout.write( refreshed.data(), static_cast<std::streamsize>( refreshed.size() ) );
        return;
    }
    fout.write( save_cache_.cached_view_payload.data(),
                static_cast<std::streamsize>( save_cache_.cached_view_payload.size() ) );
}

void overmap::serialize_view_to_string( std::string &out ) const
{
    if( save_cache_.view_dirty || save_cache_.cached_view_payload.empty() ) {
        save_cache_.cached_view_payload.clear();
        save_cache_.cached_view_payload.reserve( 8192U );
        save_cache_.cached_view_payload.append( "# version " );
        save_cache_.cached_view_payload.append( std::to_string( savegame_version ) );
        save_cache_.cached_view_payload.push_back( '\n' );

        JsonOut json( save_cache_.cached_view_payload, false );
        serialize_view_body( json );
        save_cache_.view_dirty = false;
    }
    out = save_cache_.cached_view_payload;
}
