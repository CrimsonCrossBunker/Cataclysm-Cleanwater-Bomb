#include "sim/session/viewport_presentation_port.h"

#include "domains/savegame/async_save_writer.h"
#include "domains/savegame/savegame.h"
#include "domains/game/game_internal.h"
#include "domains/game/sim_world.h"

#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "domains/systems/achievement.h"
#include "domains/camp/basecamp.h"
#include "domains/systems/cata_io.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/worldgen/city.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/npc/faction.h"
#include "domains/items/item_wakeup.h"
#include "domains/systems/input_enums.h"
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
#include "domains/map/map.h"
#include "domains/npc/npc.h"

static const dimension_id dimension_world_default( "default" );

#if defined(__ANDROID__)

    extern std::map<std::string, std::list<input_event>> quick_shortcuts_map;
#endif

/*
 * Changes that break backwards compatibility should bump this number, so the game can
 * load a legacy format loader.
 */
const int savegame_version = 39;

/*
 * This is a global set by detected version header in .sav, maps.txt, or overmap.
 * This allows loaders for classes that exist in multiple files (such as item) to have
 * support for backwards compatibility as well.
 */
int savegame_loading_version = savegame_version;


/*
 * Save to opened character.sav
 */
namespace ccb::domains::game
{

namespace
{
void serialize_json_body( ccb::sim::WorldRuntime &wr, JsonOut &json )
{
    /*
     * Format version 12: Fully json, save the header. Weather and memorial exist elsewhere.
     * To prevent (or encourage) confusion, there is no version 8. (cata 0.8 uses v7)
     */
    // Header
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );

    json.start_object();
    // basic game state information.
    json.member( "savegame_loading_version", savegame_version );
    const std::uint64_t save_gen =
        ccb::domains::savegame::get_save_generation_state( &wr ).current_generation;
    if( save_gen > 0 ) {
        json.member( "save_generation", save_gen );
    }
    json.member( "turn", calendar::now( wr ) );
    json.member( "debug_mode", debug_mode );
    json.member( "calendar_start", calendar::start_of_cataclysm_for( wr ) );
    json.member( "game_start", calendar::start_of_game_for( wr ) );
    json.member( "initial_season", static_cast<int>( calendar::initial_season_for( wr ) ) );
    json.member( "dimension_prefix", get_dimension_prefix( wr ) );
    json.member( "auto_travel_mode", sw.auto_travel_mode );
    json.member( "run_mode", static_cast<int>( sw.safe_mode ) );
    json.member( "mostseen", sw.mostseen );
    // current map coordinates
    tripoint_abs_sm pos_abs_sm = wr.current_map().get_abs_sub();
    point_abs_om pos_om;
    tripoint_om_sm pos_sm;
    std::tie( pos_om, pos_sm ) = project_remain<coords::om>( pos_abs_sm );
    json.member( "levx", pos_sm.x() );
    json.member( "levy", pos_sm.y() );
    json.member( "levz", pos_sm.z() );
    json.member( "om_x", pos_om.x() );
    json.member( "om_y", pos_om.y() );
    // view offset
    json.member( "view_offset_x", sw.u.mind().view_offset.x() );
    json.member( "view_offset_y", sw.u.mind().view_offset.y() );
    json.member( "view_offset_z", sw.u.mind().view_offset.z() );

    json.member( "grscent", sw.scent.serialize() );
    json.member( "typescent", sw.scent.serialize( true ) );

    // Then each monster
    json.member( "active_monsters", *sw.critter_tracker );

    json.member( "driving_view_offset", sw.driving_view_offset );
    json.member( "turnssincelastmon", sw.turnssincelastmon );
    json.member( "bVMonsterLookFire", sw.bVMonsterLookFire );

    // save stats.
    json.member( "stats_tracker", *sw.stats_tracker_ptr );
    json.member( "achievements_tracker", *sw.achievements_tracker_ptr );

    json.member( "player", sw.u );
    json.member( "lua_avatar_turn_tasks" );
    json.start_array();
    for( const lua_turn_task &task : sw.lua_avatar_turn_tasks ) {
        json.start_object();
        json.member( "due", task.due );
        json.member( "mod", task.mod );
        json.member( "handler", task.handler );
        json.member( "data", task.data );
        json.end_object();
    }
    json.end_array();
    sw.global_variables_instance.serialize( json );
    ccb::sim::messages::serialize( &wr, json );
    json.member( "unique_npcs", sw.unique_npcs );
    json.end_object();
}
} // namespace

void serialize_json( ccb::sim::WorldRuntime &wr, std::ostream &fout )
{
    JsonOut json( fout, true ); // pretty-print
    serialize_json_body( wr, json );
}

void serialize_json( ccb::sim::WorldRuntime &wr, std::string &out )
{
    out.reserve( 131072U );
    JsonOut json( out, true ); // pretty-print
    serialize_json_body( wr, json );
}

} // namespace ccb::domains::game

namespace
{
void append_scent_rle_grid( std::ostringstream &rle_out,
                            const std::array<std::array<int, MAPSIZE_Y>, MAPSIZE_X> &grscent )
{
    int rle_lastval = -1;
    int rle_count = 0;
    for( const auto &elem : grscent ) {
        for( const int &val : elem ) {
            if( val == rle_lastval ) {
                rle_count++;
            } else {
                if( rle_count ) {
                    rle_out << rle_count << " ";
                }
                rle_out << val << " ";
                rle_lastval = val;
                rle_count = 1;
            }
        }
    }
    rle_out << rle_count;
}

void require_save_array( const JsonObject &data, std::string_view name )
{
    const JsonValue value = data.get_member( name );
    if( !value.test_array() ) {
        value.throw_error( "Expected an array" );
    }
}

std::optional<tripoint_bub_ms> validate_save_payload_fields( const JsonObject &data )
{
    const JsonObject player = data.get_member( "player" ).get_object();
    player.allow_omitted_members();
    player.get_string( "name" );
    for( const std::string_view name : {
             "str_max", "dex_max", "int_max", "per_max"
         } ) {
        player.get_int( name );
    }
    std::optional<tripoint_bub_ms> legacy_position;
    if( player.has_member( "location" ) ) {
        tripoint_abs_ms location;
        player.get_member( "location" ).read( location, true );
    } else {
        legacy_position.emplace( player.get_int( "posx" ), player.get_int( "posy" ),
                                 player.get_int( "posz" ) );
    }
    require_save_array( player, "inv" );
    const JsonValue worn = player.get_member( "worn" );
    if( !worn.test_array() ) {
        const JsonObject outfit = worn.get_object();
        outfit.allow_omitted_members();
        require_save_array( outfit, "worn" );
    }
    for( const std::string_view name : {
             "turn", "calendar_start", "run_mode", "levx", "levy",
             "levz", "om_x", "om_y"
         } ) {
        data.get_int( name );
    }
    return legacy_position;
}
} // namespace

std::string scent_map::serialize( bool is_type ) const
{
    std::ostringstream rle_out;
    rle_out.imbue( std::locale::classic() );
    if( is_type ) {
        rle_out << typescent.str();
    } else {
        append_scent_rle_grid( rle_out, grscent );
    }

    return rle_out.str();
}

namespace savegame_detail
{
size_t chkversion( std::istream &fin )
{
    if( fin.peek() == '#' ) {
        std::string vline;
        getline( fin, vline );
        std::string tmphash;
        std::string tmpver;
        int savedver = -1;
        std::stringstream vliness( vline );
        vliness >> tmphash >> tmpver >> savedver;
        if( tmpver == "version" && savedver != -1 ) {
            savegame_loading_version = savedver;
        }
    }
    const std::streampos position = fin.tellg();
    if( position == std::streampos( -1 ) ) {
        throw std::runtime_error( "Could not determine save JSON offset" );
    }
    return static_cast<size_t>( position );
}

size_t chkversion_buffer( const std::string_view buf )
{
    if( buf.empty() || buf.front() != '#' ) {
        return 0;
    }
    const size_t nl = buf.find( '\n' );
    std::string_view line = nl == std::string_view::npos ? buf : buf.substr( 0, nl );
    if( !line.empty() && line.back() == '\r' ) {
        line.remove_suffix( 1 );
    }
    const auto is_ws = []( const char c ) noexcept {
        return c == ' ' || c == '\t' || c == '\r';
    };
    size_t pos = 0;
    while( pos < line.size() && is_ws( line[pos] ) ) {
        ++pos;
    }
    while( pos < line.size() && !is_ws( line[pos] ) ) {
        ++pos;
    }
    while( pos < line.size() && is_ws( line[pos] ) ) {
        ++pos;
    }
    const size_t ver_kw_start = pos;
    while( pos < line.size() && !is_ws( line[pos] ) ) {
        ++pos;
    }
    const std::string_view tmpver = line.substr( ver_kw_start, pos - ver_kw_start );
    while( pos < line.size() && is_ws( line[pos] ) ) {
        ++pos;
    }
    if( tmpver == "version" && pos < line.size() ) {
        bool neg = false;
        if( line[pos] == '-' || line[pos] == '+' ) {
            neg = ( line[pos] == '-' );
            ++pos;
        }
        int savedver = 0;
        bool any_digit = false;
        while( pos < line.size() && line[pos] >= '0' && line[pos] <= '9' ) {
            any_digit = true;
            savedver = savedver * 10 + ( line[pos] - '0' );
            ++pos;
        }
        if( any_digit ) {
            if( neg ) {
                savedver = -savedver;
            }
            if( savedver != -1 ) {
                savegame_loading_version = savedver;
            }
        }
    }
    return nl == std::string_view::npos ? buf.size() : ( nl + 1 );
}
} // namespace savegame_detail

/*
 * Parse an open .sav file.
 */

namespace ccb::domains::game
{

namespace
{

void unserialize_player_and_tasks(
    ccb::sim::WorldRuntime &wr,
    ccb::sim::SimWorld &sw,
    const JsonObject &data,
    const std::optional<tripoint_bub_ms> &legacy_position )
{
    if( legacy_position ) {
        sw.u.set_pos_abs_only( wr.current_map().get_abs( *legacy_position ) );
    }
    // Older saves kept this character's count in the game root. Migrate it
    // before native loading/cache reconstruction, which can query that count.
    const JsonObject player_data = data.get_object( "player" );
    if( !player_data.has_member( "kill_tracker" ) && data.has_object( "kill_tracker" ) ) {
        const JsonObject legacy_kills = data.get_object( "kill_tracker" );
        sw.u.load( player_data, &legacy_kills );
    } else {
        sw.u.deserialize( player_data );
    }
    sw.lua_avatar_turn_tasks.clear();
    if( data.has_array( "lua_avatar_turn_tasks" ) ) {
        for( JsonObject elem : data.get_array( "lua_avatar_turn_tasks" ) ) {
            lua_turn_task temp;
            temp.due = time_point( elem.get_int( "due" ) );
            elem.read( "mod", temp.mod );
            elem.read( "handler", temp.handler );
            elem.read( "data", temp.data );
            sw.lua_avatar_turn_tasks.push_back( std::move( temp ) );
        }
    }
    // D1 save compatibility: gracefully skip legacy global EOC keys from old saves
    for( const char *legacy_key : {
             "inactive_global_effect_on_condition_vector",
             "queued_global_effect_on_conditions"
         } ) {
        if( data.has_member( legacy_key ) ) {
            static_cast<void>( data.get_member( legacy_key ) );
        }
    }
    if( data.has_member( "save_generation" ) ) {
        std::uint64_t player_gen = 0;
        data.read( "save_generation", player_gen );
        ccb::domains::savegame::get_save_generation_state( &wr ).loaded_player_generation = player_gen;
    } else {
        ccb::domains::savegame::get_save_generation_state( &wr ).loaded_player_generation = 0;
    }
}

void unserialize_impl( ccb::sim::WorldRuntime &wr, const JsonObject &data )
{
    data.bind_world( &wr );
    ccb::sim::SimWorld &sw = ccb::internal::game_split::sim_world_ref( wr );
    const std::optional<tripoint_bub_ms> legacy_position = validate_save_payload_fields( data );
    int tmpturn = 0;
    int tmpcalstart = 0;
    int tmprun = 0;
    tripoint_om_sm lev;
    point_abs_om com;

    data.read( "turn", tmpturn );
    data.read( "debug_mode", debug_mode );
    data.read( "calendar_start", tmpcalstart );
    calendar::set_initial_season( wr, static_cast<season_type>( data.get_int( "initial_season",
                                  static_cast<int>( SPRING ) ) ) );

    dimension_id loaded_dimension_prefix = dimension_world_default;
    data.read( "dimension_prefix", loaded_dimension_prefix );
    if( !loaded_dimension_prefix.is_valid() ) {
        debugmsg( "invalid dimension loaded, using default dimension instead" );
        loaded_dimension_prefix = dimension_world_default;
    }
    sw.dimension_prefix = loaded_dimension_prefix;
    load_dimension_data( wr );
    if( wr.transient_state().save_loading_failed ) {
        throw std::runtime_error( "Failed to load the character's dimension data" );
    }

    data.read( "auto_travel_mode", sw.auto_travel_mode );
    data.read( "run_mode", tmprun );
    data.read( "mostseen", sw.mostseen );
    data.read( "levx", lev.x() );
    data.read( "levy", lev.y() );
    data.read( "levz", lev.z() );
    data.read( "om_x", com.x() );
    data.read( "om_y", com.y() );

    data.read( "view_offset_x", sw.u.mind().view_offset.x() );
    data.read( "view_offset_y", sw.u.mind().view_offset.y() );
    data.read( "view_offset_z", sw.u.mind().view_offset.z() );

    calendar::set_now( wr, time_point( tmpturn ) );
    const time_point cataclysm_start( tmpcalstart );
    calendar::set_start_of_cataclysm( wr, cataclysm_start );

    time_point game_start_tp;
    if( !data.read( "game_start", game_start_tp ) ) {
        game_start_tp = cataclysm_start;
    }
    calendar::set_start_of_game( wr, game_start_tp );

    {
        const restore_on_out_of_scope<int> restore_version( savegame_loading_version );
        load_map( wr, project_combine( com, lev ), /*pump_events=*/true );
    }

    sw.safe_mode = static_cast<safe_mode_type>( tmprun );

    std::string linebuff;
    std::string linebuf;
    if( data.read( "grscent", linebuf ) && data.read( "typescent", linebuff ) ) {
        sw.scent.deserialize( linebuf );
        sw.scent.deserialize( linebuff, true );
    } else {
        sw.scent.reset();
    }
    data.read( "active_monsters", *sw.critter_tracker );

    data.has_null( "stair_monsters" ); // TEMPORARY until 0.G
    data.has_null( "monstairz" ); // TEMPORARY until 0.G

    data.read( "driving_view_offset", sw.driving_view_offset );
    data.read( "turnssincelastmon", sw.turnssincelastmon );
    data.read( "bVMonsterLookFire", sw.bVMonsterLookFire );

    unserialize_player_and_tasks( wr, sw, data, legacy_position );
    sw.global_variables_instance.unserialize( data );
    data.read( "unique_npcs", sw.unique_npcs );
    ccb::sim::session::pump_input_events();
    data.read( "stats_tracker", *sw.stats_tracker_ptr );
    data.read( "achievements_tracker", *sw.achievements_tracker_ptr );
    ccb::sim::session::pump_input_events();
    ccb::sim::messages::deserialize( &wr, data );
}

} // namespace

void unserialize( ccb::sim::WorldRuntime &wr, std::istream &fin, const cata_path &path )
{
    try {
        size_t json_file_offset = savegame_detail::chkversion( fin );
        JsonObject data = json_loader::from_path_at_offset( path, json_file_offset );
        if( data.has_member( "savegame_loading_version" ) ) {
            data.read( "savegame_loading_version", savegame_loading_version );
        }
        unserialize_impl( wr, data );
    } catch( const std::exception & ) {
        wr.transient_state().save_loading_failed = true;
        throw;
    }
}

void unserialize( ccb::sim::WorldRuntime &wr, std::string fin )
{
    try {
        const size_t json_file_offset = savegame_detail::chkversion_buffer( fin );
        JsonObject data = json_loader::from_string_at_offset( std::move( fin ), json_file_offset );
        if( data.has_member( "savegame_loading_version" ) ) {
            data.read( "savegame_loading_version", savegame_loading_version );
        }
        unserialize_impl( wr, data );
    } catch( const std::exception & ) {
        wr.transient_state().save_loading_failed = true;
        throw;
    }
}

} // namespace ccb::domains::game

void scent_map::deserialize( const std::string &data, bool is_type )
{
    ++revision_;
    std::istringstream buffer( data );
    buffer.imbue( std::locale::classic() );
    if( is_type ) {
        std::string str;
        buffer >> str;
        typescent = scenttype_id( str );
    } else {
        int stmp = 0;
        int count = 0;
        for( auto &elem : grscent ) {
            for( int &val : elem ) {
                if( count == 0 ) {
                    buffer >> stmp >> count;
                }
                count--;
                val = stmp;
            }
        }
    }
}

#if defined(__ANDROID__)
namespace ccb::domains::game
{

///// quick shortcuts
void load_shortcuts( ccb::sim::WorldRuntime &wr, const cata_path &path )
{
    try {
        JsonValue jsin = json_loader::from_path( path );
        JsonObject data = jsin.get_object();

        if( options_manager::get_option<bool>( wr.options(),
                                               "ANDROID_SHORTCUT_PERSISTENCE" ) ) {
            quick_shortcuts_map.clear();
            for( const JsonMember &member : data.get_object( "quick_shortcuts" ) ) {
                std::list<input_event> &qslist = quick_shortcuts_map[member.name()];
                for( const int i : member.get_array() ) {
                    qslist.push_back( input_event( i, input_event_t::keyboard_char ) );
                }
            }
        }
    } catch( const JsonError &jsonerr ) {
        debugmsg( "Bad shortcuts json\n%s", jsonerr.c_str() );
        return;
    }
}

void save_shortcuts( ccb::sim::WorldRuntime &wr, std::ostream &fout )
{
    JsonOut json( fout, true ); // pretty-print

    json.start_object();
    if( options_manager::get_option<bool>( wr.options(),
                                           "ANDROID_SHORTCUT_PERSISTENCE" ) ) {
        json.member( "quick_shortcuts" );
        json.start_object();
        for( auto &e : quick_shortcuts_map ) {
            json.member( e.first );
            const std::list<input_event> &qsl = e.second;
            json.start_array();
            for( const auto &event : qsl ) {
                json.write( event.get_first_input() );
            }
            json.end_array();
        }
        json.end_object();
    }
    json.end_object();
}

} // namespace ccb::domains::game
#endif

////////////////////////////////////////////////////////////////////////////////////////
///// mongroup
template < typename Archive >
void mongroup::io( Archive &archive )
{
    archive.io( "type", type );
    archive.io( "abs_pos", abs_pos, tripoint_abs_sm::zero );
    archive.io( "population", population, 1u );
    archive.io( "dying", dying, false );
    archive.io( "horde", horde, false );
    archive.io( "target", target, point_abs_sm::zero );
    archive.io( "nemesis_target", nemesis_target, point_abs_sm::zero );
    archive.io( "nemesis_mission_id", nemesis_mission_id, -1 );
    archive.io( "interest", interest, 0 );
    archive.io( "horde_behaviour", behaviour, horde_behaviour::none );
    archive.io( "monsters", monsters, io::empty_default_tag() );
}

void mongroup::deserialize( const JsonObject &jo )
{
    jo.allow_omitted_members();
    io::JsonObjectInputArchive archive( jo );
    io( archive );
}

void mongroup::serialize( JsonOut &json ) const
{
    io::JsonObjectOutputArchive archive( json );
    const_cast < mongroup * >( this )->io( archive );
}

void mongroup::deserialize_legacy( const JsonObject &jo )
{
    nemesis_mission_id = -1;
    for( JsonMember json : jo ) {
        std::string name = json.name();
        if( name == "type" ) {
            type = mongroup_id( json.get_string() );
        } else if( name == "abs_pos" ) {
            abs_pos.deserialize( json );
        } else if( name == "population" ) {
            population = json.get_int();
        } else if( name == "dying" ) {
            dying = json.get_bool();
        } else if( name == "horde" ) {
            horde = json.get_bool();
        } else if( name == "target" ) {
            target.deserialize( json );
        } else if( name == "nemesis_target" ) {
            nemesis_target.deserialize( json );
        } else if( name == "interest" ) {
            interest = json.get_int();
        } else if( name == "horde_behaviour" ) {
            json.read( behaviour );
        } else if( name == "monsters" ) {
            JsonArray ja = json;
            for( JsonObject monster_json : ja ) {
                monster new_monster;
                new_monster.deserialize( monster_json );
                monsters.push_back( new_monster );
            }
        }
    }
}

void npc::import_and_clean( const cata_path &path )
{
    std::ifstream fin( path.get_unrelative_path(), std::ios::binary );
    size_t json_offset = savegame_detail::chkversion( fin );
    JsonValue jsin = json_loader::from_path_at_offset( path, json_offset );
    import_and_clean( jsin.get_object() );
}

void npc::import_and_clean( const JsonObject &data )
{
    ccb::sim::WorldRuntime *const wr = world() != nullptr ? world() :
                                       ( data.world() != nullptr ? const_cast<ccb::sim::WorldRuntime *>( data.world() ) : nullptr );
    if( world() == nullptr && wr != nullptr ) {
        bind_world( wr );
    }
    data.bind_world( wr );
    deserialize( data );

    npc defaults;  // to avoid hardcoding defaults here

    // avoid duplicate id
    if( wr != nullptr ) {
        ccb::domains::character::setID( *this, ccb::domains::game::assign_npc_id( *wr ),
                                        /* force */ true );
    }

    // timestamps are irrelevant if importing into a different world
    last_updated = defaults.last_updated;
    lifespan_end = defaults.lifespan_end;
    effects->clear();
    metabolism_.consumption_history = defaults.metabolism().consumption_history;
    metabolism_.last_sleep_check = defaults.metabolism().last_sleep_check;
    identity_.lua_turn_tasks = defaults.identity().lua_turn_tasks;
    metabolism_.queued_effects = defaults.metabolism().queued_effects;

    // space coordinates are irrelevant if importing into a different world
    set_pos_abs_only( defaults.pos_abs() );
    mind_.omt_path = defaults.mind().omt_path;
    progression_.known_traps.clear();
    identity_.camps = defaults.identity().camps;
    last_player_seen_pos = defaults.last_player_seen_pos;
    guard_pos = defaults.guard_pos;
    pulp_location = defaults.pulp_location;
    chair_pos = defaults.chair_pos;
    wander_pos = defaults.wander_pos;
    goal = defaults.goal;
    assigned_camp = defaults.assigned_camp;
    job = defaults.job;

    // mission related
    mission = defaults.mission;
    previous_mission = defaults.previous_mission;
    reset_companion_mission();
    companion_mission_role_id = defaults.companion_mission_role_id;
    companion_mission_points = defaults.companion_mission_points;
    companion_mission_time = defaults.companion_mission_time;
    companion_mission_time_ret = defaults.companion_mission_time_ret;
    companion_mission_exertion = defaults.companion_mission_exertion;
    companion_mission_travel_time = defaults.companion_mission_travel_time;
    companion_mission_inv.clear();
    chatbin.missions.clear();
    chatbin.missions_assigned.clear();
    chatbin.mission_selected = nullptr;

    // activity related
    mind_.activity = defaults.mind().activity;
    mind_.backlog = defaults.mind().backlog;
    ccb::domains::character::clear_destination( *this );
    mind_.stashed_outbounds_activity = defaults.mind().stashed_outbounds_activity;
    mind_.stashed_outbounds_backlog = defaults.mind().stashed_outbounds_backlog;
    mind_.activity_vehicle_part_index = defaults.mind().activity_vehicle_part_index;
    current_activity_id = defaults.current_activity_id;

    // miscellaneous
    body_state_.in_vehicle = defaults.body_state().in_vehicle;
    identity_.warning_record = defaults.identity().warning_record;
    complaints = defaults.complaints;
    unique_id = defaults.unique_id;
}

void npc::export_to( const cata_path &path ) const
{
    write_to_file( path, [&]( std::ostream & fout ) {
        fout << "# version " << savegame_version << std::endl;
        JsonOut jsout( fout );
        serialize( jsout );
    } );
}
