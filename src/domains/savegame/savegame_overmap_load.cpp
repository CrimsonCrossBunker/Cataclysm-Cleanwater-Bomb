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
#include "domains/systems/mmap_file.h"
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
    const size_t json_offset = savegame_detail::chkversion( fin );
    const std::filesystem::path disk_path = file_name.get_unrelative_path();
    if( const std::shared_ptr<const mmap_file> mapped = mmap_file::map_file( disk_path ) ) {
        if( json_offset < mapped->len() ) {
            const std::string_view json_body(
                reinterpret_cast<const char *>( mapped->base() ) + json_offset,
                mapped->len() - json_offset );
            std::size_t layers_begin = 0;
            std::size_t layers_end = 0;
            std::vector<tripoint_abs_omt> preloaded_camps;
            bool preloaded_migrations = false;
            if( ccb::internal::overmap_save_split::try_stream_unserialize_overmap_layers(
                    *this, json_body, layers_begin, layers_end, layer,
                    preloaded_camps, preloaded_migrations ) ) {
                std::string stripped;
                stripped.reserve( layers_begin + 4U + ( json_body.size() - layers_end ) );
                stripped.append( json_body.data(), layers_begin );
                stripped.append( "null", 4 );
                stripped.append( json_body.data() + layers_end, json_body.size() - layers_end );
                JsonValue jsin = json_loader::from_string( std::move( stripped ) );
                jsin.bind_world( world() );
                unserialize( jsin.get_object() );
                if( !preloaded_camps.empty() ) {
                    migrate_camps( preloaded_camps );
                    invalidate_save_caches();
                    save_cache_.last_loaded_save_version = savegame_loading_version;
                    save_cache_.loaded_had_migrations = true;
                }
                if( preloaded_migrations ) {
                    save_cache_.loaded_had_migrations = true;
                }
                return;
            }
        }
    }
    JsonValue jsin = json_loader::from_path_uncached( disk_path, json_offset );
    jsin.bind_world( world() );
    unserialize( jsin.get_object() );
}

void overmap::unserialize( std::istream &fin )
{
    std::string s{ std::istreambuf_iterator<char>( fin ),
                   std::istreambuf_iterator<char>() };
    unserialize_from_string( std::move( s ) );
}

void overmap::unserialize_from_string( std::string payload )
{
    const restore_on_out_of_scope<int> restore_version( savegame_loading_version );
    const size_t json_offset = savegame_detail::chkversion_buffer( payload );
    if( json_offset < payload.size() ) {
        const std::string_view json_body( payload.data() + json_offset,
                                          payload.size() - json_offset );
        std::size_t layers_begin = 0;
        std::size_t layers_end = 0;
        std::vector<tripoint_abs_omt> preloaded_camps;
        bool preloaded_migrations = false;
        if( ccb::internal::overmap_save_split::try_stream_unserialize_overmap_layers(
                *this, json_body, layers_begin, layers_end, layer,
                preloaded_camps, preloaded_migrations ) ) {
            payload.replace( json_offset + layers_begin, layers_end - layers_begin, "null", 4 );
            JsonValue jsin = json_loader::from_string_at_offset( std::move( payload ),
                             json_offset );
            jsin.bind_world( world() );
            unserialize( jsin.get_object() );
            if( !preloaded_camps.empty() ) {
                migrate_camps( preloaded_camps );
                invalidate_save_caches();
                save_cache_.last_loaded_save_version = savegame_loading_version;
                save_cache_.loaded_had_migrations = true;
            }
            if( preloaded_migrations ) {
                save_cache_.loaded_had_migrations = true;
            }
            return;
        }
    }
    JsonValue jsin = json_loader::from_string_at_offset( std::move( payload ), json_offset );
    jsin.bind_world( world() );
    unserialize( jsin.get_object() );
}

void ccb::internal::overmap_save_split::unserialize_overmap_from_string(
    overmap &om, std::string payload )
{
    om.unserialize_from_string( std::move( payload ) );
}

namespace
{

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
            mtype_id monster_id( monster_map_json.next_string_view() );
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
            const std::string_view tracker_member_name = tracker_member.name_view();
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
        vehicles[id] = std::move( new_tracker );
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
            const std::string_view scent_member_name = scent_member.name_view();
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
    // Extract layers first so predecessor deduplication can happen.
    if( jsobj.has_array( "layers" ) ) {
        if( ccb::internal::overmap_save_split::unserialize_overmap_layers(
                *this, jsobj, layer, camps_to_place ) ) {
            had_migrations = true;
        }
    } else if( jsobj.has_null( "layers" ) ) {
        // Pre-decoded directly from raw JSON before metadata parsing.
    }
    for( JsonMember om_member : jsobj ) {
        const std::string_view name = om_member.name_view();
        if( name == "region_id" ) {
            std::string new_region_id;
            om_member.read( new_region_id );
        } else if( name == "mongroups" ) {
            had_migrations = true;
            load_legacy_monstergroups( om_member );
        } else if( name == "monster_groups" ) {
            load_monster_groups( om_member );
        } else if( name == "cities" ) {
            ccb::internal::overmap_save_split::unserialize_overmap_cities( om_member, cities );
        } else if( name == "city_tiles" ) {
            om_member.read( city_tiles );
        } else if( name == "rivers" ) {
            ccb::internal::overmap_save_split::unserialize_overmap_rivers( om_member, rivers );
        } else if( name == "highway_connections" ) {
            om_member.read( highway_connections );
        } else if( name == "connections_out" ) {
            om_member.read( connections_out );
        } else if( name == "roads_out" ) {
            had_migrations = true;
            ccb::internal::overmap_save_split::unserialize_overmap_roads_out(
                om_member, connections_out[overmap_connection_local_road] );
        } else if( name == "radios" ) {
            ccb::internal::overmap_save_split::unserialize_overmap_radios( om_member, radios );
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
            ccb::internal::overmap_save_split::unserialize_overmap_special_placements(
                om_member, overmap_special_placements, safe_at_worldgen, had_migrations );
        } else if( name == "joins_used" ) {
            std::vector<std::pair<om_pos_dir, std::string>> flat_index;
            om_member.read( flat_index, true );
            for( const std::pair<om_pos_dir, std::string> &p : flat_index ) {
                joins_used.insert( p );
            }
        } else if( name == "predecessors" ) {
            ccb::internal::overmap_save_split::unserialize_overmap_predecessors(
                *this, om_member, layer, predecessors_, had_migrations );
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
