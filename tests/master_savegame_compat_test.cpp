#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "cata_catch.h"
#include "domains/character/character_components.h"
#include "domains/character/character_id.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/point.h"
#include "domains/missions/mission.h"
#include "domains/npc/faction.h"
#include "domains/npc/npc.h"
#include "domains/savegame/character_component_codec.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/global_vars.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "item.h"
#include "legacy_frontends/avatar.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"

namespace
{

const faction_id faction_your_followers( "your_followers" );
const itype_id itype_backpack( "backpack" );
const itype_id itype_crowbar( "crowbar" );
const itype_id itype_flashlight( "flashlight" );
const itype_id itype_hammer( "hammer" );
const itype_id itype_jeans( "jeans" );
const itype_id itype_knife_hunting( "knife_hunting" );
const itype_id itype_wrench( "wrench" );
const mission_type_id mission_get_inhaler( "MISSION_GET_INHALER" );
const skill_id skill_mechanics( "mechanics" );
const skill_id skill_tailor( "tailor" );
const trait_id trait_NIGHTVISION( "NIGHTVISION" );

std::filesystem::path create_compat_temp_dir()
{
    for( int attempt = 0; attempt < 100; ++attempt ) {
        const std::filesystem::path dir =
            std::filesystem::temp_directory_path() /
            std::filesystem::u8path( "ccb-master-compat-" + std::to_string( attempt ) );
        if( std::filesystem::create_directory( dir ) ) {
            return dir;
        }
    }
    FAIL( "Could not create temp directory for master savegame compat test" );
    return {};
}

std::filesystem::path locate_master_v39_fixture_dir()
{
    const std::filesystem::path via_base =
        PATH_INFO::base_path().get_unrelative_path() / "tests" / "data" / "master_v39_save_fixture";
    if( std::filesystem::exists( via_base / "#TWFzdGVyQ29tcGF0UnVubmVy.sav" ) ) {
        return via_base;
    }
    const std::filesystem::path via_source =
        std::filesystem::path( __FILE__ ).parent_path() / "data" / "master_v39_save_fixture";
    if( std::filesystem::exists( via_source / "#TWFzdGVyQ29tcGF0UnVubmVy.sav" ) ) {
        return via_source;
    }
    return {};
}

std::string replace_json_member( const std::string &contents, std::string_view name,
                                 const std::optional<std::string> &replacement )
{
    std::istringstream input( contents );
    std::string header;
    if( input.peek() == '#' ) {
        std::getline( input, header );
    }
    TextJsonIn source( input );
    const TextJsonObject data = source.get_object();
    data.allow_omitted_members();
    const size_t sep = name.find( '.' );
    if( sep != std::string_view::npos ) {
        const std::string parent( name.substr( 0, sep ) );
        if( !data.has_member( parent ) ) {
            return contents;
        }
        return replace_json_member(
                   contents,
                   parent,
                   replace_json_member( data.get_object( parent ).str(),
                                        name.substr( sep + 1 ), replacement ) );
    }
    std::ostringstream output;
    if( !header.empty() ) {
        output << header << '\n';
    }
    JsonOut json( output );
    json.start_object();
    for( const TextJsonMember &member : data ) {
        if( member.name() == name ) {
            continue;
        }
        json.member( member.name() );
        TextJsonIn &value = *data.get_raw( member.name() );
        const int start = value.tell();
        value.skip_value();
        std::string token = value.substr( start, value.tell() - start );
        const size_t last = token.find_last_not_of( std::string{ ' ', '\t', '\r', '\n' } );
        if( last != std::string::npos && token[last] == ',' ) {
            token.erase( last );
        }
        output << token;
        json.set_need_separator();
    }
    if( replacement ) {
        json.member( std::string( name ) );
        output << *replacement;
        json.set_need_separator();
    }
    json.end_object();
    return output.str();
}

bool vehicle_has_cargo_item( const map &here, const vehicle &veh, const itype_id &item_id )
{
    for( const vpart_reference &vpr : veh.get_any_parts( VPFLAG_CARGO ) ) {
        ( void )here;
        for( const item &it : veh.get_items( vpr.part() ) ) {
            if( it.typeId() == item_id ) {
                return true;
            }
        }
    }
    return false;
}

void verify_master_v39_fixture_payload( const std::string &raw_sav )
{
    const JsonObject root = json_loader::from_string( raw_sav ).get_object();
    root.allow_omitted_members();
    CHECK( root.get_int( "savegame_loading_version", 0 ) == 39 );
    CHECK( root.has_array( "queued_global_effect_on_conditions" ) );
    CHECK_FALSE( root.get_array( "queued_global_effect_on_conditions" ).empty() );
    CHECK( root.has_array( "inactive_global_effect_on_condition_vector" ) );
    CHECK_FALSE( root.has_member( "lua_avatar_turn_tasks" ) );

    const JsonObject player = root.get_object( "player" );
    player.allow_omitted_members();
    CHECK_FALSE( player.has_member( "ccb_component_schema_version" ) );
    CHECK_FALSE( player.has_member( "lua_turn_tasks" ) );
    CHECK( player.has_array( "queued_effect_on_conditions" ) );
    CHECK_FALSE( player.get_array( "queued_effect_on_conditions" ).empty() );
}

void verify_loaded_avatar_and_vars( const avatar &reloaded )
{
    CHECK( reloaded.identity().name == "MasterCompatRunner" );
    CHECK( reloaded.get_str_base() == 11 );
    CHECK( reloaded.get_dex_base() == 9 );
    CHECK( reloaded.get_int_base() == 10 );
    CHECK( reloaded.get_per_base() == 12 );
    CHECK( reloaded.get_stored_kcal() == 75 );
    CHECK( reloaded.metabolism().stored_calories == 75000 );
    CHECK( reloaded.get_skill_level( skill_mechanics ) == 3 );
    CHECK( reloaded.get_skill_level( skill_tailor ) == 2 );
    CHECK( reloaded.has_trait( trait_NIGHTVISION ) );
    CHECK( reloaded.is_wearing( itype_jeans ) );
    CHECK( reloaded.is_wearing( itype_backpack ) );
    CHECK( reloaded.has_amount( itype_flashlight, 1 ) );
    CHECK( reloaded.has_amount( itype_crowbar, 1 ) );

    const diag_value *const personal_var =
        reloaded.maybe_get_value( "npctalk_var_master_v39_personal" );
    REQUIRE( personal_var != nullptr );
    REQUIRE( personal_var->is_str() );
    CHECK( personal_var->str() == "survivor_ok" );

    const global_variables &globals = g->sim_world().global_variables_instance;
    const diag_value *const global_var =
        globals.maybe_get_global_value( "npctalk_var_master_v39_global" );
    REQUIRE( global_var != nullptr );
    REQUIRE( global_var->is_str() );
    CHECK( global_var->str() == "bridge_ok" );

    const diag_value *const counter_var =
        globals.maybe_get_global_value( "master_v39_counter" );
    REQUIRE( counter_var != nullptr );
    REQUIRE( counter_var->is_str() );
    CHECK( counter_var->str() == "39" );
}

void verify_loaded_vehicle_npc_and_mission( const avatar &reloaded )
{
    const optional_vpart_position vp =
        get_map().veh_at( reloaded.pos_bub() + tripoint_rel_ms( 4, 0, 0 ) );
    REQUIRE( vp );
    CHECK( vp->vehicle().name == "MasterV39Car" );
    CHECK( vp->vehicle().engine_load == Approx( 0.42 ) );
    CHECK( vehicle_has_cargo_item( get_map(), vp->vehicle(), itype_wrench ) );
    CHECK( vehicle_has_cargo_item( get_map(), vp->vehicle(), itype_hammer ) );

    const std::vector<npc *> allies = g->get_npcs_if( []( const npc & guy ) {
        return guy.identity().name == "MasterCompatAlly";
    } );
    REQUIRE( allies.size() == 1 );
    npc *const ally = allies.front();
    REQUIRE( ally != nullptr );
    CHECK( ally->get_attitude() == NPCATT_NULL );
    CHECK( ally->get_previous_attitude() == NPCATT_FOLLOW );
    CHECK( ally->get_faction_id() == faction_your_followers );
    CHECK( ally->has_amount( itype_knife_hunting, 1 ) );

    const std::vector<mission *> missions = reloaded.get_active_missions();
    REQUIRE( missions.size() == 1 );
    const mission *const ms = missions.front();
    REQUIRE( ms != nullptr );
    CHECK( ms->mission_id() == mission_get_inhaler );
    CHECK( ms->in_progress() );
    CHECK( ms->get_assigned_player_id() == reloaded.getID() );
    CHECK( ms->get_npc_id() == ally->getID() );
}

void verify_v31_component_migration( const cata_path &sav_path, const save_t &save,
                                     const std::string &master_v39 )
{
    // ComponentCodec schema v31 -> v32+ migration check (no ccb_component_schema_version in v31 save).
    std::string v31_payload = replace_json_member( master_v39, "savegame_loading_version",
                              std::string( "31" ) );
    v31_payload = replace_json_member( v31_payload, "player.stored_calories", std::string( "55" ) );
    write_to_file( sav_path, [&]( std::ostream & out ) {
        out << v31_payload;
    } );

    const std::string v31_errors = capture_debugmsg_during( [&]() {
        REQUIRE( g->reload_active_save( save ) );
    } );
    INFO( v31_errors );
    CHECK( v31_errors.empty() );
    CHECK( savegame_loading_version == 31 );
    CHECK( get_avatar().get_stored_kcal() == 55 );
    CHECK( get_avatar().metabolism().stored_calories == 55000 );

    std::ostringstream resaved;
    g->serialize_json( resaved );
    const JsonObject resaved_root = json_loader::from_string( resaved.str() ).get_object();
    resaved_root.allow_omitted_members();
    const JsonObject resaved_player = resaved_root.get_object( "player" );
    resaved_player.allow_omitted_members();
    CHECK( resaved_player.get_int( "ccb_component_schema_version", 0 ) ==
           static_cast<int>( ccb::domains::savegame::CHARACTER_COMPONENT_SCHEMA_VERSION ) );
}

} // namespace

TEST_CASE( "master_savegame_v39_and_component_codec_v32_compatibility",
           "[master_savegame_compat][save]" )
{
    restore_on_out_of_scope restore_version( savegame_loading_version );
    REQUIRE( world_generator != nullptr );
    REQUIRE( world_generator->current_world != nullptr );

    const std::filesystem::path fixture_dir = locate_master_v39_fixture_dir();
    REQUIRE_FALSE( fixture_dir.empty() );
    const std::optional<std::string> raw_sav =
        read_whole_file( fixture_dir / "#TWFzdGVyQ29tcGF0UnVubmVy.sav" );
    REQUIRE( raw_sav.has_value() );
    verify_master_v39_fixture_payload( *raw_sav );

    WORLD *previous_world = world_generator->current_world;
    const std::string previous_savedir = PATH_INFO::savedir();
    const std::string previous_save_id = ccb::domains::character::get_save_id( get_avatar() );
    const tripoint_abs_sm previous_map_position = get_map().get_abs_sub();
    const unsigned int previous_seed = g->get_seed();
    const units::temperature previous_temperature = get_weather().temperature;
    const overmap_global_state previous_overmap_state = overmap_buffer.global_state;
    restore_on_out_of_scope restore_last_world( world_generator->last_world_name );
    restore_on_out_of_scope restore_last_character( world_generator->last_character_name );
    const override_option disable_compression( "WORLD_COMPRESSION2", "false" );
    const std::filesystem::path temp_dir = create_compat_temp_dir();

    const std::string world_name = "master-compat-world";
    REQUIRE_FALSE( world_generator->has_world( world_name ) );
    const save_t save = save_t::from_save_id( "MasterCompatRunner" );

    on_out_of_scope cleanup( [&]() {
        world_generator->set_active_world( previous_world );
        world_generator->remove_world( world_name );
        PATH_INFO::set_savedir( previous_savedir );
        ccb::domains::character::set_save_id( get_avatar(), previous_save_id );
        overmap_buffer.clear();
        MAPBUFFER.clear();
        overmap_buffer.global_state = previous_overmap_state;
        overmap_buffer.init_region_layout();
        get_map().load( previous_map_position, false );
        get_map().bind_world( &g->runtime() );
        g->reset_game_state();
        g->sim_world().faction_manager_ptr->create_if_needed();
        ccb::domains::character::setID( get_avatar(), g->assign_npc_id(), true );
        clear_avatar();
        ccb::domains::character::ensure_player_id( get_avatar() );
        g->bind_local_player_control();
        g->set_seed( previous_seed );
        get_weather().temperature = previous_temperature;
        std::error_code ec;
        std::filesystem::remove_all( temp_dir, ec );
    } );

    PATH_INFO::set_savedir( temp_dir.generic_u8string() + "/" );
    WORLD *const compat_world = world_generator->make_new_world(
                                    world_name, previous_world->active_mod_order );
    REQUIRE( compat_world != nullptr );
    std::filesystem::copy(
        fixture_dir, compat_world->folder_path().get_unrelative_path(),
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing );
    REQUIRE( compat_world->load_options() );
    compat_world->load_timestamp();
    compat_world->invalidate_compression_cache();
    REQUIRE_FALSE( compat_world->has_compression_enabled() );
    compat_world->add_save( save );
    world_generator->set_active_world( compat_world );

    overmap_buffer.clear();
    MAPBUFFER.clear();
    overmap_buffer.init_region_layout();
    g->reset_game_state();
    g->sim_world().faction_manager_ptr->create_if_needed();
    ccb::domains::character::setID( get_avatar(), g->assign_npc_id(), true );
    ccb::domains::character::ensure_player_id( get_avatar() );
    g->bind_local_player_control();

    const std::string errors = capture_debugmsg_during( [&]() {
        REQUIRE( g->reload_active_save( save ) );
    } );
    INFO( errors );
    CHECK( errors.empty() );
    CHECK( savegame_loading_version == 39 );

    verify_loaded_avatar_and_vars( get_avatar() );
    verify_loaded_vehicle_npc_and_mission( get_avatar() );

    const cata_path sav_path = PATH_INFO::world_base_save_path() /
                               ( save.base_path() + SAVE_EXTENSION );
    verify_v31_component_migration( sav_path, save, *raw_sav );
}
