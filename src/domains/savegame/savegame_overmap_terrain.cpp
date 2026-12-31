#include "domains/savegame/savegame_overmap_internal.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/map/map_scale_constants.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/worldgen/city.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/worldgen/overmap_types.h"

static const oter_str_id oter_omt_obsolete( "omt_obsolete" );

namespace ccb::internal::overmap_save_split
{

namespace
{

void record_special_placement_points(
    const JsonArray &points_json, const overmap_special_id &s, const bool is_safe_zone,
    std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements,
    std::unordered_set<tripoint_om_omt> &safe_at_worldgen )
{
    for( JsonObject point_json : points_json ) {
        for( JsonMember point_member : point_json ) {
            if( point_member.name_view() != "p" ) {
                continue;
            }
            tripoint_om_omt p;
            point_member.read( p );
            if( !s.is_null() ) {
                overmap_special_placements[p] = s;
                if( is_safe_zone ) {
                    safe_at_worldgen.emplace( p );
                }
            }
        }
    }
}

} // namespace

bool unserialize_overmap_layers(
    overmap &om, const JsonObject &jsobj,
    std::array<map_layer, OVERMAP_LAYERS> &layer,
    std::vector<tripoint_abs_omt> &camps_to_place )
{
    bool had_layer_migrations = false;
    std::unordered_map<tripoint_om_omt, std::string> oter_id_migrations;
    JsonArray layers_json = jsobj.get_array( "layers" );
    const point_abs_om om_pos = om.pos();

    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        JsonArray layer_json = layers_json.next_array();
        const int passable_z = ( z - OVERMAP_HEIGHT ) + OVERMAP_DEPTH;
        const bool valid_passable_z = passable_z >= 0 && passable_z < OVERMAP_LAYERS;
        int count = 0;
        oter_id tmp_otid( 0 );
        std::shared_ptr<map_data_summary> run_passable;

        for( int j = 0; j < OMAPY; ++j ) {
            for( int i = 0; i < OMAPX; ++i ) {
                if( count == 0 ) {
                    JsonArray rle_terrain = layer_json.next_array();
                    const std::string_view tmp_ter = rle_terrain.next_string_view();
                    count = rle_terrain.next_int();
                    if( rle_terrain.has_more() ) {
                        rle_terrain.throw_error( 2, "Unexpected value in RLE encoding" );
                    }
                    const oter_str_id ter_sid( tmp_ter );
                    const bool is_obsolete = overmap::is_oter_id_obsolete( ter_sid.str() );
                    bool has_camp = false;
                    if( is_obsolete ) {
                        had_layer_migrations = true;
                        for( int p = i; p < i + count; ++p ) {
                            oter_id_migrations.emplace(
                                tripoint_om_omt( p, j, z - OVERMAP_DEPTH ), ter_sid.str() );
                        }
                    } else if( ter_sid.is_valid() ) {
                        tmp_otid = ter_sid.id();
                        has_camp = overmap::oter_id_should_have_camp(
                                       tmp_otid->get_type_id() );
                    } else {
                        debugmsg( "Loaded invalid oter_id '%s'", ter_sid.c_str() );
                        tmp_otid = oter_omt_obsolete;
                        had_layer_migrations = true;
                    }
                    if( has_camp ) {
                        for( int p = i; p < i + count; ++p ) {
                            camps_to_place.emplace_back( project_combine(
                                                             om_pos, tripoint_om_omt( p, j, z - OVERMAP_DEPTH ) ) );
                        }
                    }
                    if( valid_passable_z ) {
                        run_passable = std::const_pointer_cast<map_data_summary>(
                                           map_data_placeholders::get_ptr(
                                               tmp_otid->get_type_id()->default_map_data ) );
                    }
                    // Fast contiguous fill when an entire z-level is a single uniform RLE run.
                    if( i == 0 && j == 0 && count == OMAPX * OMAPY ) {
                        layer[z].terrain.fill( tmp_otid );
                        if( valid_passable_z ) {
                            layer[passable_z].map_cache.fill( run_passable );
                        }
                        count = 0;
                        j = OMAPY;
                        break;
                    }
                }
                --count;
                layer[z].terrain[i][j] = tmp_otid;
                if( valid_passable_z ) {
                    layer[passable_z].map_cache[i][j] = run_passable;
                }
            }
        }
    }
    om.migrate_oter_ids( oter_id_migrations );
    return had_layer_migrations || !oter_id_migrations.empty();
}

void unserialize_overmap_cities( const JsonArray &cities_json, std::vector<city> &cities )
{
    for( JsonObject city_json : cities_json ) {
        city new_city;
        for( JsonMember city_member : city_json ) {
            const std::string_view city_member_name = city_member.name_view();
            if( city_member_name == "name" ) {
                city_member.read( new_city.name );
            } else if( city_member_name == "id" ) {
                city_member.read( new_city.id );
            } else if( city_member_name == "database_id" ) {
                city_member.read( new_city.database_id );
            } else if( city_member_name == "pos" ) {
                city_member.read( new_city.pos );
            } else if( city_member_name == "pos_om" ) {
                city_member.read( new_city.pos_om );
            } else if( city_member_name == "x" ) {
                city_member.read( new_city.pos.x() );
            } else if( city_member_name == "y" ) {
                city_member.read( new_city.pos.y() );
            } else if( city_member_name == "population" ) {
                city_member.read( new_city.population );
            } else if( city_member_name == "size" ) {
                city_member.read( new_city.size );
            }
        }
        cities.push_back( std::move( new_city ) );
    }
}

void unserialize_overmap_rivers( const JsonArray &rivers_json,
                                 std::vector<overmap_river_node> &rivers )
{
    for( JsonObject river_json : rivers_json ) {
        point_om_omt start_point;
        point_om_omt end_point;
        point_om_omt control_1;
        point_om_omt control_2;
        uint64_t size = 0;
        mandatory( river_json, false, "entry", start_point );
        mandatory( river_json, false, "exit", end_point );
        optional( river_json, false, "control1", control_1, point_om_omt::invalid );
        optional( river_json, false, "control2", control_2, point_om_omt::invalid );
        mandatory( river_json, false, "size", size );
        rivers.push_back( overmap_river_node{ start_point, end_point, control_1, control_2,
                                              static_cast<size_t>( size ) } );
    }
}

void unserialize_overmap_roads_out( const JsonArray &roads_json,
                                    std::vector<tripoint_om_omt> &roads_out )
{
    for( JsonObject road_json : roads_json ) {
        tripoint_om_omt new_road;
        for( JsonMember road_member : road_json ) {
            const std::string_view road_member_name = road_member.name_view();
            if( road_member_name == "x" ) {
                road_member.read( new_road.x() );
            } else if( road_member_name == "y" ) {
                road_member.read( new_road.y() );
            }
        }
        roads_out.push_back( new_road );
    }
}

void unserialize_overmap_radios( const JsonArray &radios_json,
                                 std::vector<radio_tower> &radios )
{
    for( JsonObject radio_json : radios_json ) {
        radio_tower new_radio{ point_om_sm::invalid };
        for( JsonMember radio_member : radio_json ) {
            const std::string_view radio_member_name = radio_member.name_view();
            if( radio_member_name == "type" ) {
                const std::string_view radio_name = radio_member.get_string_view();
                const auto mapping =
                    std::find_if( radio_type_names.begin(), radio_type_names.end(),
                [radio_name]( const std::pair<radio_type, std::string> &p ) {
                    return p.second == radio_name;
                } );
                if( mapping != radio_type_names.end() ) {
                    new_radio.type = mapping->first;
                }
            } else if( radio_member_name == "x" ) {
                radio_member.read( new_radio.pos.x() );
            } else if( radio_member_name == "y" ) {
                radio_member.read( new_radio.pos.y() );
            } else if( radio_member_name == "strength" ) {
                radio_member.read( new_radio.strength );
            } else if( radio_member_name == "message" ) {
                radio_member.read( new_radio.message );
            } else if( radio_member_name == "frequency" ) {
                radio_member.read( new_radio.frequency );
            }
        }
        radios.push_back( std::move( new_radio ) );
    }
}

void unserialize_overmap_special_placements(
    const JsonArray &special_placements_json,
    std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements,
    std::unordered_set<tripoint_om_omt> &safe_at_worldgen,
    bool &had_migrations )
{
    for( JsonObject special_placement_json : special_placements_json ) {
        overmap_special_id s;
        bool is_safe_zone = false;
        if( special_placement_json.has_member( "special" ) ) {
            special_placement_json.read( "special", s );
            const overmap_special_id migrated = overmap_special_migration::migrate( s );
            if( migrated != s ) {
                had_migrations = true;
            }
            s = migrated;
            if( !s.is_null() ) {
                is_safe_zone = s->has_flag( "SAFE_AT_WORLDGEN" );
            }
        }
        if( !special_placement_json.has_array( "placements" ) ) {
            continue;
        }
        for( JsonObject placement_json : special_placement_json.get_array( "placements" ) ) {
            if( placement_json.has_array( "points" ) ) {
                record_special_placement_points(
                    placement_json.get_array( "points" ), s, is_safe_zone,
                    overmap_special_placements, safe_at_worldgen );
            }
        }
    }
}

void unserialize_overmap_predecessors(
    overmap &om, const JsonArray &predecessors_json,
    std::array<map_layer, OVERMAP_LAYERS> &layer,
    std::unordered_map<tripoint_om_omt, std::vector<oter_id>> &predecessors_,
    bool &had_migrations )
{
    std::vector<std::pair<tripoint_om_omt, std::vector<oter_id>>> flattened_predecessors;
    for( JsonArray point_and_predecessors : predecessors_json ) {
        if( point_and_predecessors.size() != 2 ) {
            point_and_predecessors.throw_error(
                2, "Invalid overmap predecessors: expected a point and an array" );
        }
        tripoint_om_omt point;
        point_and_predecessors.read( 0, point, true );
        std::vector<oter_id> predecessors;
        JsonArray pred_arr = point_and_predecessors.get_array( 1 );
        while( pred_arr.has_more() ) {
            const std::string_view oter_sv = pred_arr.next_string_view();
            const oter_str_id fast_sid( oter_sv );
            if( fast_sid.is_valid() && !overmap::is_oter_id_obsolete( fast_sid.str() ) ) {
                predecessors.push_back( fast_sid.id() );
                continue;
            }
            const oter_id resolved = om.get_or_migrate_oter( fast_sid.str() );
            if( resolved.id().str() != oter_sv ) {
                had_migrations = true;
            }
            predecessors.push_back( resolved );
        }
        flattened_predecessors.emplace_back( point, std::move( predecessors ) );
    }

    std::vector<oter_id> om_predecessors;
    for( auto &[p, serialized_predecessors] : flattened_predecessors ) {
        if( !serialized_predecessors.empty() ) {
            om_predecessors.reserve( serialized_predecessors.size() );
            oter_id current_oter;
            auto local_set_ter = [&]( oter_id & id ) {
                const oter_type_str_id &current_type_id = current_oter->get_type_id();
                const oter_type_str_id &incoming_type_id = id->get_type_id();
                const bool current_type_same = current_type_id == incoming_type_id;
                if( om_predecessors.empty() || ( !current_oter->is_linear() && !current_type_same ) ) {
                    om_predecessors.push_back( current_oter );
                } else if( !current_type_same ) {
                    oter_id &last_predecessor = om_predecessors.back();
                    if( last_predecessor->get_type_id() == current_type_id ) {
                        last_predecessor = current_oter;
                    } else {
                        om_predecessors.push_back( current_oter );
                    }
                }
                current_oter = id;
            };

            current_oter = serialized_predecessors.front();
            for( size_t i = 1; i < serialized_predecessors.size(); ++i ) {
                local_set_ter( serialized_predecessors[i] );
            }
            local_set_ter( layer[p.z() + OVERMAP_DEPTH].terrain[p.xy()] );
        }
        predecessors_.insert_or_assign( p, std::move( om_predecessors ) );

        om_predecessors = std::move( serialized_predecessors );
        om_predecessors.clear();
    }
}

} // namespace ccb::internal::overmap_save_split
