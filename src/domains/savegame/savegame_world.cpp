#include "sim/scripting/domain_content_registries.h"
#include "sim/session/viewport_presentation_port.h"

#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/savegame.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"

#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cata_path.h"
#include "domains/worldgen/city.h"
#include "domains/systems/colony.h"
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
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/worldgen/north_america_transport.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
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

void mission_store::unserialize_all( const JsonArray &ja )
{
    for( JsonObject jo : ja ) {
        mission mis;
        mis.bind_world( world() );
        mis.deserialize( jo );
        add_existing( mis );
    }
}

static void serialize_weather( const weather_manager &weather, JsonOut &json );
static void unserialize_weather( weather_manager &weather, const JsonObject &w );
static void serialize_timed_events( const timed_event_manager &events_mgr, JsonOut &jsout );
static void unserialize_timed_events( timed_event_manager &events_mgr, const JsonArray &ja );

namespace
{
void require_world_save_array( const JsonObject &data, std::string_view name )
{
    const JsonValue value = data.get_member( name );
    if( !value.test_array() ) {
        value.throw_error( "Expected an array" );
    }
}
} // namespace

namespace ccb::domains::game
{

void unserialize_master( ccb::sim::WorldRuntime &wr, const cata_path &file_name,
                         std::istream &fin )
{
    savegame_loading_version = 0;
    try {
        const size_t json_offset = savegame_detail::chkversion( fin );
        JsonValue jv = json_loader::from_path_at_offset( file_name, json_offset );
        unserialize_master( wr, jv );
    } catch( const std::exception & ) {
        wr.transient_state().save_loading_failed = true;
        throw;
    }
}

void unserialize_master( ccb::sim::WorldRuntime &wr, const JsonValue &jv )
{
    jv.bind_world( &wr );
    JsonObject game_json = jv;
    game_json.get_int( "next_mission_id" );
    game_json.get_int( "next_npc_id" );
    game_json.get_member( "seed" ).get_uint();
    for( const std::string_view name : {
             "active_missions", "factions"
         } ) {
        require_world_save_array( game_json, name );
    }
    if( game_json.has_member( "timed_events" ) ) {
        require_world_save_array( game_json, "timed_events" );
    }
    for( const std::string_view name : {
             "next_item_uid", "next_monster_uid", "next_vehicle_uid"
         } ) {
        if( game_json.has_member( name ) ) {
            game_json.get_member( name ).get_int64();
        }
    }
    // Reset state that has no clear-on-load hook of its own; otherwise a
    // save without the field inherits the previous game's queue.
    north_america::drain_overmap_prefetch( &wr );
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    wr.item_wakeups()->clear();
    sw.north_america_world = false;
    ccb::domains::savegame::save_generation_state &gen_state =
        ccb::domains::savegame::get_save_generation_state( &wr );
    gen_state.loaded_master_generation = 0;
    for( JsonMember jsin : game_json ) {
        std::string name = jsin.name();
        if( name == "save_generation" ) {
            jsin.read( gen_state.loaded_master_generation );
        } else if( name == "next_mission_id" ) {
            sw.next_mission_id = jsin.get_int();
        } else if( name == "next_npc_id" ) {
            sw.next_npc_id.deserialize( jsin );
        } else if( name == "next_item_uid" ) {
            int64_t uid = 1;
            jsin.read( uid );
            wr.set_next_item_uid( uid );
        } else if( name == "next_monster_uid" ) {
            int64_t uid = 1;
            jsin.read( uid );
            wr.set_next_monster_uid( uid );
        } else if( name == "next_vehicle_uid" ) {
            int64_t uid = 1;
            jsin.read( uid );
            wr.set_next_vehicle_uid( uid );
        } else if( name == "next_construction_uid" ) {
            int64_t uid = 1;
            jsin.read( uid );
            wr.set_next_construction_uid( uid );
        } else if( name == "active_missions" ) {
            wr.missions()->unserialize_all( jsin );
        } else if( name == "factions" ) {
            jsin.read( *sw.faction_manager_ptr );
        } else if( name == "seed" ) {
            jsin.read( sw.seed );
        } else if( name == "north_america_world" ) {
            sw.north_america_world = jsin.get_bool();
            if( sw.north_america_world ) {
                north_america::prewarm_static_atlases_async();
            }
        } else if( name == "climate_origin" ) {
            jsin.read( sw.weather.climate_origin );
        } else if( name == "weather" ) {
            unserialize_weather( *wr.weather(), jsin );
        } else if( name == "timed_events" ) {
            unserialize_timed_events( *wr.timed_events(), jsin );
        } else if( name == "item_wakeups" ) {
            wr.item_wakeups()->deserialize( jsin );
        } else if( name == "overmapbuffer" ) {
            wr.overmaps()->global_state.deserialize( jsin );
        } else if( name == "placed_unique_specials" ) {
            wr.overmaps()->deserialize_placed_unique_specials( jsin );
        }
    }
}

bool unserialize_legacy_dimension_data( ccb::sim::WorldRuntime &wr, const cata_path &path,
                                        std::istream &fin )
{
    restore_on_out_of_scope restore_version( savegame_loading_version );
    savegame_loading_version = 0;
    const size_t json_offset = savegame_detail::chkversion( fin );
    const JsonValue data = json_loader::from_path_at_offset( path, json_offset );
    data.bind_world( &wr );
    const JsonObject master = data.get_object();
    master.allow_omitted_members();
    if( !master.has_member( "weather" ) ||
        ( !master.has_member( "overmapbuffer" ) && !master.has_member( "placed_unique_specials" ) ) ) {
        return false;
    }
    if( master.has_member( "overmapbuffer" ) ) {
        unserialize_dimension_data( wr, data );
    } else {
        unserialize_weather( *wr.weather(), master.get_object( "weather" ) );
        wr.overmaps()->global_state.clear();
        wr.overmaps()->deserialize_placed_unique_specials( master.get_member( "placed_unique_specials" ) );
        wr.power_networks()->clear();
    }
    return true;
}

void unserialize_dimension_data( ccb::sim::WorldRuntime &wr, const cata_path &file_name,
                                 std::istream &fin )
{
    restore_on_out_of_scope restore_version( savegame_loading_version );
    savegame_loading_version = 0;
    try {
        const size_t json_offset = savegame_detail::chkversion( fin );
        JsonValue jv = json_loader::from_path_at_offset( file_name, json_offset );
        unserialize_dimension_data( wr, jv );
    } catch( const std::exception & ) {
        wr.transient_state().save_loading_failed = true;
        throw;
    }
}

void unserialize_dimension_data( ccb::sim::WorldRuntime &wr, const JsonValue &jv )
{
    jv.bind_world( &wr );
    JsonObject game_json = jv;
    const JsonObject weather = game_json.get_member( "weather" ).get_object();
    weather.allow_omitted_members();
    weather.get_float( "temperature" );
    const JsonObject overmap = game_json.get_member( "overmapbuffer" ).get_object();
    overmap.allow_omitted_members();
    require_world_save_array( overmap, "placed_unique_specials" );
    overmap.get_int( "overmap_count" );
    if( game_json.has_member( "power_networks" ) ) {
        const JsonObject networks = game_json.get_member( "power_networks" ).get_object();
        networks.allow_omitted_members();
        networks.get_int( "next_id" );
        require_world_save_array( networks, "networks" );
    }
    wr.power_networks()->clear();
    ccb::domains::savegame::get_save_generation_state( &wr ).loaded_dimension_generation = 0;
    for( JsonMember jsin : game_json ) {
        std::string name = jsin.name();
        if( name == "weather" ) {
            unserialize_weather( *wr.weather(), jsin );
        } else if( name == "overmapbuffer" ) {
            wr.overmaps()->global_state.deserialize( jsin );
        } else if( name == "placed_unique_specials" ) {
            wr.overmaps()->deserialize_placed_unique_specials( jsin );
        } else if( name == "power_networks" ) {
            wr.power_networks()->deserialize( jsin );
        } else if( name == "save_generation" ) {
            jsin.read( ccb::domains::savegame::get_save_generation_state( &wr )
                       .loaded_dimension_generation );
        }
    }
}

} // namespace ccb::domains::game

void mission_store::serialize_all( JsonOut &json ) const
{
    json.start_array();
    for( mission *e : const_cast<mission_store *>( this )->get_all_active() ) {
        e->serialize( json );
    }
    json.end_array();
}

static void serialize_weather( const weather_manager &weather, JsonOut &json )
{
    json.start_object();
    json.member( "lightning", weather.lightning_active );
    json.member( "weather_id", weather.weather_id );
    json.member( "next_weather", weather.nextweather );
    json.member( "temperature", units::to_fahrenheit( weather.temperature ) );
    json.member( "winddirection", weather.winddirection );
    json.member( "windspeed", weather.windspeed );
    if( weather.climate_precipitation_mm_per_hour ) {
        json.member( "climate_precipitation_mm_per_hour", *weather.climate_precipitation_mm_per_hour );
    }
    if( weather.forced_temperature ) {
        json.member( "forced_temperature", units::to_fahrenheit( *weather.forced_temperature ) );
    }
    if( !weather.snow_depth_map.empty() ) {
        json.member( "snow_depth" );
        json.start_array();
        for( const auto &pair : weather.snow_depth_map ) {
            if( pair.second.depth_mm > 0.001 ) {
                json.start_object();
                json.member( "x", pair.first.x() );
                json.member( "y", pair.first.y() );
                json.member( "depth_mm", pair.second.depth_mm );
                json.member( "water_mm", pair.second.water_mm );
                json.member( "last_update", pair.second.last_update );
                json.end_object();
            }
        }
        json.end_array();
    }
    serialize_room_heat( weather, json );
    json.end_object();
}


static void unserialize_weather( weather_manager &weather, const JsonObject &w )
{
    weather.reset_room_heat();
    w.read( "lightning", weather.lightning_active );
    w.read( "weather_id", weather.weather_id );
    w.read( "next_weather", weather.nextweather );
    const float read_temperature = w.get_float( "temperature" );
    weather.temperature = units::from_fahrenheit( read_temperature );
    w.read( "winddirection", weather.winddirection );
    w.read( "windspeed", weather.windspeed );
    weather.climate_precipitation_mm_per_hour.reset();
    w.read( "climate_precipitation_mm_per_hour", weather.climate_precipitation_mm_per_hour );
    if( w.has_member( "forced_temperature" ) ) {
        float read_forced_temp;
        w.read( "forced_temperature", read_forced_temp );
        weather.forced_temperature = units::from_fahrenheit( read_forced_temp );
    } else {
        weather.forced_temperature.reset();
    }
    weather.snow_depth_map.clear();
    if( w.has_array( "snow_depth" ) ) {
        for( JsonObject entry : w.get_array( "snow_depth" ) ) {
            // Coalesce old per-tile entries into surface weather cells.
            const tripoint_abs_omt pos = snow_climate_cell(
                                             tripoint_abs_omt( entry.get_int( "x" ), entry.get_int( "y" ), 0 ) );
            // Consume "z" if present (old save format stored per-z entries)
            if( entry.has_int( "z" ) ) {
                entry.get_int( "z" );
            }
            omt_snow_state state;
            entry.read( "depth_mm", state.depth_mm );
            entry.read( "water_mm", state.water_mm );
            entry.read( "last_update", state.last_update );
            // Keep the deeper observation when several old entries share a cell.
            auto it = weather.snow_depth_map.find( pos );
            if( it == weather.snow_depth_map.end() || state.depth_mm > it->second.depth_mm ) {
                weather.snow_depth_map[pos] = state;
            }
        }
    }
    unserialize_room_heat( weather, w );
}


void global_variables::unserialize( const JsonObject &jo )
{
    // global variables
    jo.read( "global_vals", global_values );
    // potentially migrate some variable names
    for( std::pair < std::string, std::string > migration : migrations ) {
        if( global_values.count( migration.first ) != 0 ) {
            auto extracted = global_values.extract( migration.first );
            extracted.key() = migration.second;
            global_values.insert( std::move( extracted ) );
        }
    }

    ccb::domains::game::legacy_migrate_npctalk_var_prefix( global_values );
}

static void load_timed_event_tile( const JsonObject &jp, submap &revert, point_sm_ms &pt )
{
    if( jp.has_member( "point" ) ) {
        jp.get_member( "point" ).read( pt, false );
    }
    revert.set_furn( pt, furn_id( jp.get_string( "furn" ) ) );
    revert.set_ter( pt, ter_id( jp.get_string( "ter" ) ) );
    revert.set_trap( pt, trap_id( jp.get_string( "trap" ) ) );
    if( jp.has_member( "items" ) ) {
        cata::colony<item> itm;
        jp.get_member( "items" ).read( itm, false );
        revert.get_items( pt ) = std::move( itm );
    }
    if( jp.has_member( "fertilized_at" ) ) {
        terrain_growth_state state;
        jp.read( "fertilized_at", state.fertilized_at );
        revert.set_terrain_growth( pt, state );
    }
    if( jp.has_member( "finite_liquid" ) ) {
        revert.set_finite_liquid( pt, jp.get_int( "finite_liquid" ) );
    }
    // We didn't always save the point, this is the original logic, it doesn't work right but for older saves at least they won't crash
    if( !jp.has_member( "point" ) && pt.x()++ < SEEX ) {
        pt.x() = 0;
        pt.y()++;
    }
}

static void unserialize_timed_events( timed_event_manager &events_mgr, const JsonArray &ja )
{
    for( JsonObject jo : ja ) {
        int type;
        time_point when;
        int faction_id;
        int strength;
        tripoint_abs_ms map_square;
        tripoint_abs_sm map_point;
        std::string string_id;
        std::string key;
        submap revert;
        jo.read( "faction", faction_id );
        jo.read( "map_point", map_point );
        jo.read( "map_square", map_square, false );
        jo.read( "strength", strength );
        jo.read( "string_id", string_id );
        jo.read( "type", type );
        jo.read( "when", when );
        jo.read( "key", key );
        point_sm_ms pt;
        if( jo.has_string( "revert" ) ) {
            revert.set_all_ter( ter_id( jo.get_string( "revert" ) ), true );
        } else {
            for( JsonObject jp : jo.get_array( "revert" ) ) {
                load_timed_event_tile( jp, revert, pt );
            }
        }
        if( jo.has_member( "revert_cosmetics" ) ) {
            revert.load( jo.get_member( "revert_cosmetics" ), "cosmetics", savegame_loading_version );
        }
        events_mgr.add( static_cast < timed_event_type >( type ), when, faction_id,
                        map_square,
                        strength,
                        string_id, std::move( revert ), key );
    }
}

void timed_event_manager::unserialize_all( const JsonArray &ja )
{
    unserialize_timed_events( *this, ja );
}

namespace ccb::domains::game
{

namespace
{
void serialize_master_body( ccb::sim::WorldRuntime &wr, JsonOut &json )
{
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    json.start_object();

    const std::uint64_t save_gen =
        ccb::domains::savegame::get_save_generation_state( &wr ).current_generation;
    if( save_gen > 0 ) {
        json.member( "save_generation", save_gen );
    }
    json.member( "next_mission_id", sw.next_mission_id );
    json.member( "next_npc_id", sw.next_npc_id );
    json.member( "next_item_uid", wr.next_item_uid() );
    json.member( "next_monster_uid", wr.next_monster_uid() );
    json.member( "next_vehicle_uid", wr.next_vehicle_uid() );
    json.member( "next_construction_uid", wr.next_construction_uid() );

    json.member( "active_missions" );
    wr.missions()->serialize_all( json );

    json.member( "timed_events" );
    serialize_timed_events( *wr.timed_events(), json );

    json.member( "item_wakeups" );
    wr.item_wakeups()->serialize( json );

    json.member( "factions", *sw.faction_manager_ptr );
    json.member( "seed", sw.seed );
    if( sw.north_america_world ) {
        json.member( "north_america_world", sw.north_america_world );
    }
    if( sw.weather.climate_origin ) {
        json.member( "climate_origin", *sw.weather.climate_origin );
    }

    json.end_object();
}

void serialize_dimension_data_body( ccb::sim::WorldRuntime &wr, JsonOut &json )
{
    json.start_object();

    const std::uint64_t save_gen =
        ccb::domains::savegame::get_save_generation_state( &wr ).current_generation;
    if( save_gen > 0 ) {
        json.member( "save_generation", save_gen );
    }
    json.member( "overmapbuffer" );
    wr.overmaps()->global_state.serialize( json );

    json.member( "weather" );
    serialize_weather( *wr.weather(), json );

    json.member( "power_networks" );
    wr.power_networks()->serialize( json );

    json.end_object();
}
} // namespace

void serialize_master( ccb::sim::WorldRuntime &wr, std::ostream &fout )
{
    fout << "# version " << savegame_version << std::endl;
    JsonOut json( fout, true ); // pretty-print
    serialize_master_body( wr, json );
}

void serialize_master( ccb::sim::WorldRuntime &wr, std::string &out )
{
    out.reserve( 65536U );
    out.append( "# version " );
    out.append( std::to_string( savegame_version ) );
    out.push_back( '\n' );
    JsonOut json( out, true ); // pretty-print
    serialize_master_body( wr, json );
}

void serialize_dimension_data( ccb::sim::WorldRuntime &wr, std::ostream &fout )
{
    fout << "# version " << savegame_version << std::endl;
    JsonOut json( fout, true ); // pretty-print
    serialize_dimension_data_body( wr, json );
}

void serialize_dimension_data( ccb::sim::WorldRuntime &wr, std::string &out )
{
    out.reserve( 65536U );
    out.append( "# version " );
    out.append( std::to_string( savegame_version ) );
    out.push_back( '\n' );
    JsonOut json( out, true ); // pretty-print
    serialize_dimension_data_body( wr, json );
}

} // namespace ccb::domains::game

void faction_manager::serialize( JsonOut &jsout ) const
{
    std::vector < faction > local_facs;
    local_facs.reserve( factions.size() );
    for( const auto &elem : factions ) {
        local_facs.push_back( elem.second );
    }
    jsout.write( local_facs );
}

void global_variables::serialize( JsonOut &jsout ) const
{
    jsout.member( "global_vals", global_values );
}

void global_variables::load_migrations( ccb::sim::WorldRuntime *const world,
                                        const JsonObject &jo, std::string_view )
{
    const std::string from( jo.get_string( "from" ) );
    const std::string to = jo.has_string( "to" )
                           ? jo.get_string( "to" )
                           : "NULL_VALUE";
    if( world != nullptr && world->global_vars() != nullptr ) {
        world->global_vars()->migrations[ from ] = to;
    }
}

void ccb::domains::registries::insert_platform_var_migration(
    ccb::sim::WorldRuntime *const world, const PlatformMigrationData &value )
{
    if( world != nullptr && world->global_vars() != nullptr ) {
        world->global_vars()->migrations[ value.from_id ] =
            value.to_id.empty() ? "NULL_VALUE" : value.to_id;
    }
}

void ccb::domains::registries::erase_platform_var_migration(
    ccb::sim::WorldRuntime *const world, const PlatformMigrationData &value )
{
    if( world != nullptr && world->global_vars() != nullptr ) {
        world->global_vars()->migrations.erase( value.from_id );
    }
}

static void serialize_timed_events( const timed_event_manager &events_mgr, JsonOut &jsout )
{
    jsout.start_array();
    for( const timed_event &elem : events_mgr.get_all() ) {
        jsout.start_object();
        jsout.member( "faction", elem.faction_id );
        jsout.member( "map_point", elem.map_point );
        jsout.member( "map_square", elem.map_square );
        jsout.member( "strength", elem.strength );
        jsout.member( "string_id", elem.string_id );
        jsout.member( "type", elem.type );
        jsout.member( "when", elem.when );
        jsout.member( "key", elem.key );
        if( elem.revert.is_uniform() ) {
            jsout.member( "revert", elem.revert.get_ter( point_sm_ms::zero ) );
        } else {
            jsout.member( "revert" );
            jsout.start_array();
            for( int y = 0; y < SEEY; y++ ) {
                for( int x = 0; x < SEEX; x++ ) {
                    jsout.start_object();
                    point_sm_ms pt( x, y );
                    jsout.member( "point", pt );
                    jsout.member( "furn", elem.revert.get_furn( pt ) );
                    jsout.member( "ter", elem.revert.get_ter( pt ) );
                    jsout.member( "trap", elem.revert.get_trap( pt ) );
                    jsout.member( "items", elem.revert.get_items( pt ) );
                    if( const terrain_growth_state *growth = elem.revert.get_terrain_growth( pt ) ) {
                        jsout.member( "fertilized_at", growth->fertilized_at );
                    }
                    if( elem.revert.has_finite_liquid( pt ) ) {
                        jsout.member( "finite_liquid", elem.revert.get_finite_liquid( pt ) );
                    }
                    jsout.end_object();
                }
            }
            jsout.end_array();
        }
        if( !elem.revert.cosmetics.empty() ) {
            jsout.member( "revert_cosmetics" );
            jsout.start_array();
            for( const submap::cosmetic_t &cosmetic : elem.revert.cosmetics ) {
                // Use the ordinary submap cosmetics format and loader.
                jsout.start_array();
                jsout.write( cosmetic.pos.x() );
                jsout.write( cosmetic.pos.y() );
                jsout.write( cosmetic.type );
                jsout.write( cosmetic.str );
                jsout.end_array();
            }
            jsout.end_array();
        }
        jsout.end_object();
    }
    jsout.end_array();
}

void timed_event_manager::serialize_all( JsonOut &jsout ) const
{
    serialize_timed_events( *this, jsout );
}

void faction_manager::deserialize( const JsonValue &jv )
{
    if( jv.test_object() ) {
        // whoops - this recovers factions saved under the wrong format.
        JsonObject jo = jv;
        for( JsonMember jm : jo ) {
            faction add_fac;
            add_fac.id = faction_id( jm.name() );
            jm.read( add_fac );
            add_fac.bind_world( world() );
            faction *old_fac = get( add_fac.id, false );
            if( old_fac ) {
                *old_fac = add_fac;
                // force a revalidation of add_fac
                get( add_fac.id, false );
            } else {
                factions[add_fac.id] = add_fac;
            }
        }
    } else if( jv.test_array() ) {
        // how it should have been serialized.
        JsonArray ja = jv;
        for( JsonValue jav : ja ) {
            faction add_fac;
            jav.read( add_fac );
            add_fac.bind_world( world() );
            faction *old_fac = get( add_fac.id, false );
            if( old_fac ) {
                *old_fac = add_fac;
                // force a revalidation of add_fac
                get( add_fac.id, false );
            } else {
                factions[add_fac.id] = add_fac;
            }
        }
    }
}

void creature_tracker::deserialize( const JsonArray &ja )
{
    monsters_list.clear();
    monsters_by_location.clear();
    for( JsonValue jv : ja ) {
        // TODO: would be nice if monster had a constructor using JsonIn or similar, so this could be one statement.
        shared_ptr_fast < monster > mptr = make_shared_fast < monster > ();
        jv.read( *mptr );
        add( mptr );
    }
}

void creature_tracker::serialize( JsonOut &jsout ) const
{
    jsout.start_array();
    for( const auto &monster_ptr : monsters_list ) {
        jsout.write( *monster_ptr );
    }
    jsout.end_array();
}

void unique_special_deck_state::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "successes", successes );
    json.member( "deck_size", deck_size );
    json.member( "successes_remain", successes_remain );
    json.member( "cards_remain", cards_remain );
    json.member( "to_place", to_place );
    json.end_object();
}

void unique_special_deck_state::deserialize( const JsonObject &json )
{
    json.read( "successes", successes );
    json.read( "deck_size", deck_size );
    json.read( "successes_remain", successes_remain );
    json.read( "cards_remain", cards_remain );
    json.read( "to_place", to_place );
}

void overmap_tracked_pet::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "uid", uid );
    json.member( "owner", owner );
    json.member( "position", position );
    json.member( "name", name );
    json.end_object();
}

void overmap_tracked_pet::deserialize( const JsonObject &json )
{
    json.read( "uid", uid );
    json.read( "owner", owner );
    json.read( "position", position );
    json.read( "name", name );
}

void overmap_global_state::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "placed_unique_specials" );
    json.write_as_array( placed_unique_specials );
    json.member( "overmap_count", overmap_count );
    json.member( "unique_special_count", unique_special_count );
    json.member( "overmap_highway_intersection_grid", highway_intersections );
    json.member( "major_river_count", major_river_count );
    json.member( "unique_special_decks", unique_special_decks );
    json.member( "placed_regions", placed_regions );
    json.member( "tracked_pets", tracked_pets );

    json.end_object();
}

void overmap_global_state::deserialize( const JsonObject &json )
{
    tracked_pets.clear();
    json.read( "tracked_pets", tracked_pets );
    placed_unique_specials.clear();
    JsonArray ja = json.get_array( "placed_unique_specials" );
    for( const JsonValue &special : ja ) {
        placed_unique_specials.emplace( special.get_string() );
    }
    unique_special_count.clear();
    json.read( "unique_special_count", unique_special_count );
    json.read( "overmap_count", overmap_count );

    highway_intersections.clear();
    //TODO: remove legacy loading in 0.J
    if( json.has_member( "overmap_highway_intersections" ) ) {
        std::map < std::string, overmap_feature_grid_node > feature_grid;
        json.read( "overmap_highway_intersections", feature_grid );
        point_abs_om highway_global_offset;
        json.read( "overmap_highway_offset", highway_global_offset );

        highway_intersections.set_feature_grid( feature_grid );
        highway_intersections.set_grid_origin( highway_global_offset );
    } else {
        json.read( "overmap_highway_intersection_grid", highway_intersections );
    }
    json.read( "major_river_count", major_river_count );
    unique_special_decks.clear();
    json.read( "unique_special_decks", unique_special_decks );
    json.read( "placed_regions", placed_regions );
}

void overmapbuffer::deserialize_placed_unique_specials( const JsonValue &jsin )
{
    global_state.placed_unique_specials.clear();
    JsonArray ja = jsin.get_array();
    for( const JsonValue &special : ja ) {
        global_state.placed_unique_specials.emplace( special.get_string() );
    }
}
