#include "sim/session/viewport_presentation_port.h"

#include "domains/savegame/savegame.h"
#include "domains/savegame/savegame_overmap_internal.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/worldgen/city.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
#include "domains/creatures/horde_entity.h"
#include "domains/items/item_wakeup.h"
#include "domains/systems/json_loader.h"
#include "domains/worldgen/mapgen_post_process.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/worldgen/overmap_map_data_cache.h"
#include "domains/systems/path_info.h"
#include "domains/map/power_network.h"
#include "domains/worldgen/regional_settings.h"
#include "domains/creatures/scent_map.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/stats_tracker.h"
#include "domains/systems/timed_event.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/savegame/savegame_stream_internal.h"
#include "domains/npc/npc.h"

class overmap_connection;

static const mongroup_id GROUP_ZOMBIE( "GROUP_ZOMBIE" );
static const mongroup_id GROUP_ZOMBIE_HORDE( "GROUP_ZOMBIE_HORDE" );
static const oter_str_id oter_omt_obsolete( "omt_obsolete" );
static const string_id<overmap_connection> overmap_connection_local_road( "local_road" );

namespace
{

void load_mongroup_tripoint( overmap &om, mongroup &new_group, const JsonValue &tripoint_json,
                             const bool reset_target,
                             const std::function<void( const tripoint_om_sm &, const mongroup_id &, int )> &spawn_fn,
                             const std::function<void( const tripoint_om_sm &, std::vector<monster> & )> &spawn_mon_fn,
                             const std::function<void( const mongroup & )> &add_fn )
{
    tripoint_om_sm temp;
    temp.deserialize( tripoint_json );
    new_group.abs_pos = project_combine( om.pos(), temp );
    if( reset_target ) { // Remove after 0.I
        new_group.set_target( new_group.abs_pos.xy() );
    }
    if( !new_group.horde ) {
        add_fn( new_group );
        return;
    }
    if( !new_group.monsters.empty() ) {
        spawn_mon_fn( temp, new_group.monsters );
        return;
    }
    if( new_group.type == GROUP_ZOMBIE ) {
        new_group.type = GROUP_ZOMBIE_HORDE;
    }
    spawn_fn( temp, new_group.type, new_group.population );
}

} // namespace

void overmap::load_monster_groups( const JsonArray &jsin )
{
    const auto spawn_group = [this]( const tripoint_om_sm & p, const mongroup_id & type, int count ) {
        spawn_mongroup( p, type, count );
    };
    const auto spawn_mons = [this]( const tripoint_om_sm & p, std::vector<monster> &monsters ) {
        spawn_monsters( p, monsters );
    };
    const auto add_group = [this]( const mongroup & group ) {
        add_mon_group( group );
    };
    for( JsonArray mongroup_with_tripoints : jsin ) {
        mongroup new_group;
        new_group.deserialize( mongroup_with_tripoints.next_object() );
        const bool reset_target = new_group.target == point_abs_sm(); // Remove after 0.I
        JsonArray tripoints_json = mongroup_with_tripoints.next_array();
        for( JsonValue tripoint_json : tripoints_json ) {
            load_mongroup_tripoint( *this, new_group, tripoint_json, reset_target,
                                    spawn_group, spawn_mons, add_group );
        }
        if( mongroup_with_tripoints.has_more() ) {
            mongroup_with_tripoints.throw_error( 2, "Unexpected value for mongroups json" );
        }
    }
}

void overmap::load_legacy_monstergroups( const JsonArray &jsin )
{
    for( JsonObject mongroup_json : jsin ) {
        mongroup new_group;
        new_group.deserialize_legacy( mongroup_json );
        add_mon_group( new_group );
    }
}

// throws std::exception
void overmap::unserialize( const cata_path &file_name, std::istream &fin )
{
    const restore_on_out_of_scope<int> restore_version( savegame_loading_version );
    size_t json_offset = savegame_detail::chkversion( fin );
    JsonValue jsin = json_loader::from_path_at_offset( file_name, json_offset );
    jsin.bind_world( world() );
    unserialize( jsin.get_object() );
}

void overmap::unserialize( std::istream &fin )
{
    const restore_on_out_of_scope<int> restore_version( savegame_loading_version );
    savegame_detail::chkversion( fin );
    std::string s = std::string( std::istreambuf_iterator<char>( fin ),
                                 std::istreambuf_iterator<char>() );
    JsonValue jsin = json_loader::from_string( std::move( s ) );
    jsin.bind_world( world() );
    unserialize( jsin.get_object() );
}

namespace
{

template<typename SetPassableFn>
bool unserialize_overmap_layers(
    overmap &om, const JsonObject &jsobj, const point_abs_om &loc,
    std::array<map_layer, OVERMAP_LAYERS> &layer,
    std::vector<tripoint_abs_omt> &camps_to_place,
    SetPassableFn &&set_passable_fn )
{
    bool had_layer_migrations = false;
    std::unordered_map<tripoint_om_omt, std::string> oter_id_migrations;
    JsonArray layers_json = jsobj.get_array( "layers" );

    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        JsonArray layer_json = layers_json.next_array();
        int count = 0;
        std::string tmp_ter;
        oter_id tmp_otid( 0 );
        for( int j = 0; j < OMAPY; j++ ) {
            for( int i = 0; i < OMAPX; i++ ) {
                if( count == 0 ) {
                    {
                        JsonArray rle_terrain = layer_json.next_array();
                        tmp_ter = rle_terrain.next_string();
                        count = rle_terrain.next_int();
                        if( rle_terrain.has_more() ) {
                            rle_terrain.throw_error( 2, "Unexpected value in RLE encoding" );
                        }
                    }
                    const bool is_obsolete = overmap::is_oter_id_obsolete( tmp_ter );
                    if( is_obsolete ) {
                        had_layer_migrations = true;
                        for( int p = i; p < i + count; p++ ) {
                            oter_id_migrations.emplace( tripoint_om_omt( p, j, z - OVERMAP_DEPTH ), tmp_ter );
                        }
                    } else if( oter_str_id( tmp_ter ).is_valid() ) {
                        tmp_otid = oter_id( tmp_ter );
                    } else {
                        debugmsg( "Loaded invalid oter_id '%s'", tmp_ter.c_str() );
                        tmp_otid = oter_omt_obsolete;
                        had_layer_migrations = true;
                    }
                    if( !is_obsolete &&
                        overmap::oter_id_should_have_camp( oter_str_id( tmp_ter )->get_type_id() ) ) {
                        for( int p = i; p < i + count; p++ ) {
                            camps_to_place.emplace_back( project_combine( om.pos(),
                                                         tripoint_om_omt( p, j, z - OVERMAP_DEPTH ) ) );
                        }
                    }
                }
                count--;
                set_passable_fn( project_combine( loc, tripoint_om_omt( i, j, z - OVERMAP_HEIGHT ) ),
                                 tmp_otid->get_type_id()->default_map_data );
                layer[z].terrain[i][j] = tmp_otid;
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
            const std::string city_member_name = city_member.name();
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
        cities.push_back( new_city );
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
        uint64_t size;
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
            const std::string road_member_name = road_member.name();
            if( road_member_name == "x" ) {
                road_member.read( new_road.x() );
            } else if( road_member_name == "y" ) {
                road_member.read( new_road.y() );
            }
        }
        roads_out.push_back( new_road );
    }
}

void unserialize_overmap_radios( const JsonArray &radios_json, std::vector<radio_tower> &radios )
{
    for( JsonObject radio_json : radios_json ) {
        radio_tower new_radio{ point_om_sm::invalid };
        for( JsonMember radio_member : radio_json ) {
            const std::string radio_member_name = radio_member.name();
            if( radio_member_name == "type" ) {
                const std::string radio_name = radio_member.get_string();
                const auto mapping =
                    find_if( radio_type_names.begin(), radio_type_names.end(),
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
        radios.push_back( new_radio );
    }
}

void unserialize_overmap_horde_map( JsonArray monster_map_json, horde_map &hordes,
                                    ccb::sim::WorldRuntime *const world = nullptr )
{
    while( monster_map_json.has_more() ) {
        tripoint_abs_ms monster_location;
        horde_map::spawn_result result;
        monster_location.deserialize( monster_map_json.next_value() );
        point_abs_om omp;
        tripoint_om_sm monster_submap;
        std::tie( omp, monster_submap ) = project_remain<coords::om>( project_to<coords::sm>
                                          ( monster_location ) );
        if( monster_map_json.test_string() ) {
            mtype_id monster_id( monster_map_json.next_string() );
            result = hordes.spawn_entity( monster_location, monster_id );
        } else {
            monster new_monster;
            new_monster.bind_world( world );
            new_monster.deserialize( monster_map_json.next_object() );
            result = hordes.spawn_entity( monster_location, new_monster );
        }

        if( result.position ) {
            ( *result.position )->second.destination.deserialize( monster_map_json.next_value() );
            ( *result.position )->second.tracking_intensity = monster_map_json.next_int();
            ( *result.position )->second.last_processed.deserialize( monster_map_json.next_value() );
            ( *result.position )->second.moves = monster_map_json.next_int();
        } else {
            // We deserialized something nasty, skip the rest of the stored values
            monster_map_json.next_value();
            monster_map_json.next_int();
            monster_map_json.next_value();
            monster_map_json.next_int();
        }
    }
}

void unserialize_overmap_tracked_vehicles( const JsonArray &tracked_vehicles_json,
        std::map<int, om_vehicle> &vehicles )
{
    for( JsonObject tracked_vehicle_json : tracked_vehicles_json ) {
        om_vehicle new_tracker;
        int id = 0;
        for( JsonMember tracker_member : tracked_vehicle_json ) {
            const std::string tracker_member_name = tracker_member.name();
            if( tracker_member_name == "id" ) {
                tracker_member.read( id );
            } else if( tracker_member_name == "x" ) {
                tracker_member.read( new_tracker.p.x() );
            } else if( tracker_member_name == "y" ) {
                tracker_member.read( new_tracker.p.y() );
            } else if( tracker_member_name == "name" ) {
                tracker_member.read( new_tracker.name );
            }
        }
        vehicles[id] = new_tracker;
    }
}

void unserialize_overmap_scents( const JsonArray &scents_json,
                                 std::unordered_map<tripoint_abs_omt, scent_trace> &scents )
{
    for( JsonObject scent_json : scents_json ) {
        tripoint_abs_omt pos;
        time_point time = calendar::before_time_starts;
        int strength = 0;
        for( JsonMember scent_member : scent_json ) {
            const std::string scent_member_name = scent_member.name();
            if( scent_member_name == "pos" ) {
                scent_member.read( pos );
            } else if( scent_member_name == "time" ) {
                scent_member.read( time );
            } else if( scent_member_name == "strength" ) {
                scent_member.read( strength );
            }
        }
        scents[pos] = scent_trace( time, strength );
    }
}

void record_special_placement_points(
    const JsonArray &points_json, const overmap_special_id &s, const bool is_safe_zone,
    std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements,
    std::unordered_set<tripoint_om_omt> &safe_at_worldgen )
{
    for( JsonObject point_json : points_json ) {
        for( JsonMember point_member : point_json ) {
            if( point_member.name() != "p" ) {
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
            point_and_predecessors.throw_error( 2,
                                                "Invalid overmap predecessors: expected a point and an array" );
        }
        tripoint_om_omt point;
        point_and_predecessors.read( 0, point, true );
        std::vector<oter_id> predecessors;
        for( std::string oterid : point_and_predecessors.get_array( 1 ) ) {
            const oter_id resolved = om.get_or_migrate_oter( oterid );
            if( resolved.id().str() != oterid ) {
                had_migrations = true;
            }
            predecessors.push_back( resolved );
        }
        flattened_predecessors.emplace_back( point, std::move( predecessors ) );
    }

    std::vector<oter_id> om_predecessors;
    for( auto& [p, serialized_predecessors] : flattened_predecessors ) {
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

void unserialize_overmap_monster_map(
    const JsonMember &om_member, const point_abs_om &loc,
    ccb::sim::WorldRuntime *const wr, horde_map &hordes )
{
    JsonArray monster_map_json = om_member;
    while( monster_map_json.has_more() ) {
        tripoint_om_sm monster_location;
        monster new_monster;
        new_monster.bind_world( wr );
        monster_location.deserialize( monster_map_json.next_value() );
        new_monster.deserialize( monster_map_json.next_object(),
                                 project_combine( loc, monster_location ) );
        hordes.spawn_entity( new_monster.pos_abs(), new_monster );
    }
}

void unserialize_overmap_npcs(
    const JsonMember &om_member, ccb::sim::WorldRuntime *const wr,
    std::vector<shared_ptr_fast<npc>> &npcs )
{
    JsonArray npcs_json = om_member;
    for( JsonObject npc_json : npcs_json ) {
        shared_ptr_fast<npc> new_npc = make_shared_fast<npc>();
        new_npc->bind_world( wr );
        new_npc->deserialize( npc_json );
        if( !new_npc->get_fac_id().str().empty() ) {
            new_npc->set_fac( new_npc->get_fac_id() );
        }
        npcs.push_back( new_npc );
    }
}

template<typename AddCampFn>
void unserialize_overmap_camps(
    const JsonMember &om_member, ccb::sim::WorldRuntime *const wr, AddCampFn &&add_camp_fn )
{
    JsonArray camps_json = om_member;
    for( JsonObject camp_json : camps_json ) {
        basecamp new_camp;
        new_camp.bind_world( wr );
        new_camp.deserialize( camp_json );
        add_camp_fn( new_camp.camp_omt_pos().xy(), new_camp );
    }
}

template<typename SetPassableFn>
void unserialize_overmap_map_data(
    const JsonMember &om_member, const point_abs_om &loc, SetPassableFn &&set_passable_fn )
{
    JsonArray map_data_json = om_member;
    while( map_data_json.has_more() ) {
        tripoint_om_omt entry_location;
        entry_location.deserialize( map_data_json.next_value() );
        std::shared_ptr<map_data_summary> new_summary = std::make_shared<map_data_summary>();
        base64_decode_bitset( map_data_json.next_string(), new_summary->passable );
        set_passable_fn( project_combine( loc, entry_location ), std::move( new_summary ) );
    }
}

} // namespace

void overmap::unserialize( const JsonObject &jsobj )
{
    bool had_migrations = ( savegame_loading_version != savegame_version );
    // These must be read in this order.
    ccb::internal::overmap_save_split::unserialize_overmap_arg_tables(
        jsobj, mapgen_arg_storage, mapgen_args_index,
        omt_stack_arguments_map, pp_decision_storage, pp_decisions_index );
    riot_damage.clear();
    std::vector<tripoint_abs_omt> camps_to_place;
    auto assign_passable = [this]( const tripoint_abs_omt & p,
    const string_id<map_data_summary> &d ) {
        set_passable( p, d );
    };
    // Extract layers first so predecessor deduplication can happen.
    if( jsobj.has_member( "layers" ) ) {
        if( unserialize_overmap_layers( *this, jsobj, loc, layer, camps_to_place, assign_passable ) ) {
            had_migrations = true;
        }
    }
    for( JsonMember om_member : jsobj ) {
        const std::string name = om_member.name();
        if( name == "region_id" ) {
            std::string new_region_id;
            om_member.read( new_region_id );
        } else if( name == "mongroups" ) {
            had_migrations = true;
            load_legacy_monstergroups( om_member );
        } else if( name == "monster_groups" ) {
            load_monster_groups( om_member );
        } else if( name == "cities" ) {
            unserialize_overmap_cities( om_member, cities );
        } else if( name == "city_tiles" ) {
            om_member.read( city_tiles );
        } else if( name == "rivers" ) {
            unserialize_overmap_rivers( om_member, rivers );
        } else if( name == "highway_connections" ) {
            om_member.read( highway_connections );
        } else if( name == "connections_out" ) {
            om_member.read( connections_out );
        } else if( name == "roads_out" ) {
            had_migrations = true;
            unserialize_overmap_roads_out( om_member,
                                           connections_out[overmap_connection_local_road] );
        } else if( name == "radios" ) {
            unserialize_overmap_radios( om_member, radios );
        } else if( name == "monster_map" ) {
            // Migration code for old "monster_map" to new "horde_map"
            had_migrations = true;
            unserialize_overmap_monster_map( om_member, loc, world(), hordes );
        } else if( name == "horde_map" ) {
            unserialize_overmap_horde_map( om_member, hordes, world() );
        } else if( name == "map_data" ) {
            unserialize_overmap_map_data( om_member, loc,
            [this]( const tripoint_abs_omt & p, std::shared_ptr<map_data_summary> summary ) {
                set_passable( p, std::move( summary ) );
            } );
        } else if( name == "tracked_vehicles" ) {
            unserialize_overmap_tracked_vehicles( om_member, vehicles );
        } else if( name == "scent_traces" ) {
            unserialize_overmap_scents( om_member, scents );
        } else if( name == "npcs" ) {
            unserialize_overmap_npcs( om_member, world(), npcs );
        } else if( name == "camps" ) {
            unserialize_overmap_camps( om_member, world(),
            [this]( const point_abs_omt & pos, const basecamp & camp ) {
                add_camp( pos, camp );
            } );
        } else if( name == "overmap_special_placements" ) {
            unserialize_overmap_special_placements( om_member, overmap_special_placements,
                                                    safe_at_worldgen, had_migrations );
        } else if( name == "joins_used" ) {
            std::vector<std::pair<om_pos_dir, std::string>> flat_index;
            om_member.read( flat_index, true );
            for( const std::pair<om_pos_dir, std::string> &p : flat_index ) {
                joins_used.insert( p );
            }
        } else if( name == "predecessors" ) {
            unserialize_overmap_predecessors( *this, om_member, layer, predecessors_, had_migrations );
        } else if( name == "riot_damage" ) {
            om_member.read( riot_damage );
        }
    }
    const std::size_t pre_specials = overmap_special_placements.size();
    const std::size_t pre_arg_idx = mapgen_args_index.size();
    const std::size_t pre_pp_idx = pp_decisions_index.size();
    const std::size_t pre_joins = joins_used.size();
    release_orphaned_special_metadata();
    if( overmap_special_placements.size() != pre_specials ||
        mapgen_args_index.size() != pre_arg_idx ||
        pp_decisions_index.size() != pre_pp_idx ||
        joins_used.size() != pre_joins || !camps_to_place.empty() ) {
        had_migrations = true;
    }
    migrate_camps( camps_to_place );
    invalidate_save_caches();
    save_cache_.last_loaded_save_version = savegame_loading_version;
    save_cache_.loaded_had_migrations = had_migrations;
}
