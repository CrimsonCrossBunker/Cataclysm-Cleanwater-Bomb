#include "sim/scripting/domain_content_registries.h"
#include "sim/session/viewport_presentation_port.h"

#include "domains/savegame/savegame.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cata_io.h"
#include "domains/systems/cata_path.h"
#include "domains/worldgen/city.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
#include "domains/systems/hash_utils.h"
#include "domains/creatures/horde_entity.h"
#include "domains/items/item_wakeup.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/combat/kill_tracker.h"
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
#include "domains/savegame/savegame_split_internal.h"

namespace
{
// Compares all fields except position and monsters
// If any group has monsters, it is never equal to any group (because monsters are unique)
struct mongroup_bin_eq {
    bool operator()( const mongroup &a, const mongroup &b ) const {
        return a.monsters.empty() &&
               b.monsters.empty() &&
               a.type == b.type &&
               a.population == b.population &&
               a.target == b.target &&
               a.interest == b.interest &&
               a.dying == b.dying &&
               a.horde == b.horde &&
               a.behaviour == b.behaviour;
    }
};

struct mongroup_hash {
    std::size_t operator()( const mongroup &mg ) const {
        // Note: not hashing monsters or position
        size_t ret = std::hash < mongroup_id > ()( mg.type );
        cata::hash_combine( ret, mg.population );
        cata::hash_combine( ret, mg.target );
        cata::hash_combine( ret, mg.interest );
        cata::hash_combine( ret, mg.dying );
        cata::hash_combine( ret, mg.horde );
        cata::hash_combine( ret, mg.behaviour );
        return ret;
    }
};
} // namespace

void overmap::save_monster_groups( JsonOut &jout ) const
{
    jout.member( "monster_groups" );
    jout.start_array();
    // Bin groups by their fields, except positions and monsters
    std::unordered_map < mongroup, std::list < tripoint_om_sm>, mongroup_hash, mongroup_bin_eq >
    binned_groups;
    binned_groups.reserve( zg.size() );
    for( const auto &pos_group : zg ) {
        // Each group in bin adds only position
        // so that 100 identical groups are 1 group data and 100 tripoints
        std::list < tripoint_om_sm > &positions = binned_groups[pos_group.second];
        positions.emplace_back( pos_group.first );
    }

    for( auto &group_bin : binned_groups ) {
        jout.start_array();
        // Zero the bin position so that it isn't serialized
        // The position is stored separately, in the list
        // TODO: Do it without the copy
        mongroup saved_group = group_bin.first;
        saved_group.abs_pos = tripoint_abs_sm::zero;
        jout.write( saved_group );
        jout.write( group_bin.second );
        jout.end_array();
    }
    jout.end_array();
}

namespace
{

void serialize_overmap_layers_and_map_data( JsonOut &json, std::ostream &fout,
        const std::array<map_layer, OVERMAP_LAYERS> &layer )
{
    json.member( "layers" );
    json.start_array();
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        const auto &layer_terrain = layer[z].terrain;
        int count = 0;
        oter_id last_tertype( -1 );
        json.start_array();
        for( int j = 0; j < OMAPY; j++ ) {
            // NOLINTNEXTLINE(modernize-loop-convert)
            for( int i = 0; i < OMAPX; i++ ) {
                oter_id t = layer_terrain[i][j];
                if( t != last_tertype ) {
                    if( count ) {
                        json.write( count );
                        json.end_array();
                    }
                    last_tertype = t;
                    json.start_array();
                    json.write( t.id() );
                    count = 1;
                } else {
                    count++;
                }
            }
        }
        json.write( count );
        json.end_array();
        json.end_array();
        fout << std::endl;
    }
    json.end_array();

    json.member( "map_data" );
    json.start_array();
    for( int z = 0; z < OVERMAP_LAYERS; ++z ) {
        for( tripoint_om_omt entry_location{ 0, 0, z - OVERMAP_HEIGHT };
             entry_location.y() < 180; entry_location.y()++ ) {
            for( entry_location.x() = 0; entry_location.x() < 180; entry_location.x()++ ) {
                std::shared_ptr<map_data_summary> summary = layer[z].map_cache[ entry_location.xy() ];
                if( summary->placeholder ) {
                    continue;
                }
                json.write( entry_location );
                json.write( base64_encode_bitset( summary->passable ) );
            }
        }
    }
    json.end_array();
}

void serialize_overmap_geography_and_radios(
    JsonOut &json, std::ostream &fout,
    const std::vector<city> &cities,
    const std::unordered_set<point_om_omt> &city_tiles,
    const std::vector<overmap_river_node> &rivers,
    const std::array<tripoint_om_omt, 4> &highway_connections,
    const std::map<string_id<overmap_connection>, std::vector<tripoint_om_omt>> &connections_out,
    const std::vector<radio_tower> &radios )
{
    json.member( "cities" );
    json.start_array();
    for( const city &i : cities ) {
        json.start_object();
        json.member( "name", i.name );
        json.member( "id", i.id );
        json.member( "database_id", i.database_id );
        json.member( "pos_om", i.pos_om );
        json.member( "pos", i.pos );
        json.member( "population", i.population );
        json.member( "size", i.size );
        json.end_object();
    }
    json.end_array();
    fout << std::endl;

    json.member( "city_tiles", city_tiles );
    json.member( "rivers" );
    json.start_array();
    for( const overmap_river_node &i : rivers ) {
        json.start_object();
        json.member( "entry", i.river_start );
        json.member( "exit", i.river_end );
        json.member( "size", i.size );
        if( !i.control_p1.is_invalid() ) {
            json.member( "control1", i.control_p1 );
        }
        if( !i.control_p2.is_invalid() ) {
            json.member( "control2", i.control_p2 );
        }
        json.end_object();
    }
    json.end_array();
    fout << std::endl;

    json.member( "highway_connections", highway_connections );
    fout << std::endl;

    json.member( "connections_out", connections_out );
    fout << std::endl;

    json.member( "radios" );
    json.start_array();
    for( const radio_tower &i : radios ) {
        json.start_object();
        json.member( "x", i.pos.x() );
        json.member( "y", i.pos.y() );
        json.member( "strength", i.strength );
        json.member( "type", radio_type_names[i.type] );
        json.member( "message", i.message );
        json.member( "frequency", i.frequency );
        json.end_object();
    }
    json.end_array();
    fout << std::endl;
}

void serialize_overmap_entities_and_specials(
    JsonOut &json, std::ostream &fout,
    const horde_map &hordes,
    const std::map<int, om_vehicle> &vehicles,
    const std::unordered_map<tripoint_abs_omt, scent_trace> &scents,
    const std::vector<shared_ptr_fast<npc>> &npcs,
    const std::map<point_abs_omt, basecamp> &camps,
    const std::unordered_map<tripoint_om_omt, overmap_special_id> &overmap_special_placements )
{
    json.member( "horde_map" );
    json.start_array();
    for( const auto &monster_entry : hordes ) {
        monster_entry.first.serialize( json );
        if( monster_entry.second.monster_data ) {
            monster_entry.second.monster_data->serialize( json );
        } else {
            json.write( monster_entry.second.type_id->id.str() );
        }
        monster_entry.second.destination.serialize( json );
        json.write( monster_entry.second.tracking_intensity );
        monster_entry.second.last_processed.serialize( json );
        json.write( monster_entry.second.moves );
    }
    json.end_array();
    fout << std::endl;

    json.member( "tracked_vehicles" );
    json.start_array();
    for( const auto &i : vehicles ) {
        json.start_object();
        json.member( "id", i.first );
        json.member( "name", i.second.name );
        json.member( "x", i.second.p.x() );
        json.member( "y", i.second.p.y() );
        json.end_object();
    }
    json.end_array();
    fout << std::endl;

    json.member( "scent_traces" );
    json.start_array();
    for( const auto &scent : scents ) {
        json.start_object();
        json.member( "pos", scent.first );
        json.member( "time", scent.second.creation_time );
        json.member( "strength", scent.second.initial_strength );
        json.end_object();
    }
    json.end_array();
    fout << std::endl;

    json.member( "npcs" );
    json.start_array();
    for( const auto &i : npcs ) {
        // Authenticated guests persist through the world player store.
        if( !i->is_mp_player_proxy() ) {
            json.write( *i );
        }
    }
    json.end_array();
    fout << std::endl;

    json.member( "camps" );
    json.start_array();
    for( const auto &i : camps ) {
        json.write( i.second );
    }
    json.end_array();
    fout << std::endl;

    std::map<overmap_special_id, std::vector<tripoint_om_omt>> condensed_overmap_special_placements;
    for( const auto &placement : overmap_special_placements ) {
        condensed_overmap_special_placements[placement.second].emplace_back( placement.first );
    }

    json.member( "overmap_special_placements" );
    json.start_array();
    for( const auto &placement : condensed_overmap_special_placements ) {
        json.start_object();
        json.member( "special", placement.first );
        json.member( "placements" );
        json.start_array();
        json.start_object();
        json.member( "points" );
        json.start_array();
        for( const tripoint_om_omt &pos : placement.second ) {
            json.start_object();
            json.member( "p", pos );
            json.end_object();
        }
        json.end_array();
        json.end_object();
        json.end_array();
        json.end_object();
    }
    json.end_array();
    fout << std::endl;
}

void serialize_overmap_mapgen_metadata(
    JsonOut &json, std::ostream &fout,
    const cata::colony<std::optional<mapgen_arguments>> &mapgen_arg_storage,
    const std::unordered_map<tripoint_om_omt, std::optional<mapgen_arguments> *> &mapgen_args_index,
    const std::unordered_map<point_abs_omt, mapgen_arguments> &omt_stack_arguments_map,
    const cata::colony<std::vector<pp_resolved_generator>> &pp_decision_storage,
    const std::unordered_map<tripoint_om_omt, std::vector<pp_resolved_generator> *> &pp_decisions_index,
    const std::unordered_map<om_pos_dir, std::string> &joins_used,
    const std::unordered_map<tripoint_om_omt, std::vector<oter_id>> &predecessors_ )
{
    json.member( "mapgen_arg_storage", mapgen_arg_storage );
    fout << std::endl;
    json.member( "mapgen_arg_index" );
    json.start_array();
    for( const std::pair<const tripoint_om_omt, std::optional<mapgen_arguments> *> &p :
         mapgen_args_index ) {
        json.start_array();
        json.write( p.first );
        auto it = mapgen_arg_storage.get_iterator( p.second );
        int index = cata::get_index_from_iterator( mapgen_arg_storage, it );
        json.write( index );
        json.end_array();
    }
    json.end_array();
    fout << std::endl;

    json.member( "omt_stack_arguments_map" );
    json.start_array();
    for( const std::pair<const point_abs_omt, mapgen_arguments> &p : omt_stack_arguments_map ) {
        json.start_array();
        json.write( p.first );
        p.second.serialize( json );
        json.end_array();
    }
    json.end_array();
    fout << std::endl;

    json.member( "pp_decision_storage", pp_decision_storage );
    fout << std::endl;
    json.member( "pp_decisions_index" );
    json.start_array();
    for( const std::pair<const tripoint_om_omt, std::vector<pp_resolved_generator> *> &p :
         pp_decisions_index ) {
        json.start_array();
        json.write( p.first );
        auto it = pp_decision_storage.get_iterator( p.second );
        int index = cata::get_index_from_iterator( pp_decision_storage, it );
        json.write( index );
        json.end_array();
    }
    json.end_array();
    fout << std::endl;

    std::vector<std::pair<om_pos_dir, std::string>> flattened_joins_used(
                joins_used.begin(), joins_used.end() );
    json.member( "joins_used", flattened_joins_used );
    fout << std::endl;

    std::vector<std::pair<tripoint_om_omt, std::vector<oter_id>>> flattened_predecessors(
                predecessors_.begin(), predecessors_.end() );
    json.member( "predecessors", flattened_predecessors );
    fout << std::endl;
}

} // namespace

void overmap::serialize( std::ostream &fout ) const
{
    fout << "# version " << savegame_version << std::endl;

    JsonOut json( fout, false );
    json.start_object();

    serialize_overmap_layers_and_map_data( json, fout, layer );

    json.member( "region_id", settings->id );
    fout << std::endl;

    save_monster_groups( json );
    fout << std::endl;

    serialize_overmap_geography_and_radios( json, fout, cities, city_tiles, rivers,
                                            highway_connections, connections_out, radios );
    serialize_overmap_entities_and_specials( json, fout, hordes, vehicles, scents, npcs, camps,
                                             overmap_special_placements );
    serialize_overmap_mapgen_metadata( json, fout, mapgen_arg_storage, mapgen_args_index,
                                       omt_stack_arguments_map, pp_decision_storage,
                                       pp_decisions_index, joins_used, predecessors_ );

    json.end_object();
    fout << std::endl;
}
