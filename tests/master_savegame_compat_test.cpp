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
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/point.h"
#include "domains/npc/faction.h"
#include "domains/savegame/character_component_codec.h"
#include "domains/savegame/savegame.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/path_info.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "item.h"
#include "legacy_frontends/avatar.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "legacy_frontends/game.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "options_helpers.h"
#include "player_helpers.h"

namespace
{

const itype_id itype_flashlight( "flashlight" );
const itype_id itype_jeans( "jeans" );
const skill_id skill_mechanics( "mechanics" );
const trait_id trait_NIGHTVISION( "NIGHTVISION" );
const vproto_id vehicle_prototype_car( "car" );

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

std::string to_master_v39_save_payload( const std::string &modern_save )
{
    std::string out = replace_json_member(
                          modern_save, "player.ccb_component_schema_version", std::nullopt );
    out = replace_json_member( out, "player.my_intrinsic_mutations", std::nullopt );
    out = replace_json_member( out, "lua_avatar_turn_tasks", std::nullopt );
    out = replace_json_member( out, "savegame_loading_version", std::string( "39" ) );
    out = replace_json_member(
              out,
              "inactive_global_effect_on_condition_vector",
              std::string( "[\"EOC_LEGACY_MASTER_NOP\"]" ) );
    out = replace_json_member(
              out,
              "queued_global_effect_on_conditions",
              std::string( "[]" ) );
    out = replace_json_member(
              out,
              "global_vals",
              std::string( "{\"npctalk_var_u_master_compat\":\"42\"}" ) );
    return out;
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

void verify_v31_component_migration( const std::string &master_v39 )
{
    // ComponentCodec schema v31 -> v32+ migration check (no ccb_component_schema_version in v31 save).
    std::string v31_payload = replace_json_member( master_v39, "savegame_loading_version",
                              std::string( "31" ) );
    v31_payload = replace_json_member( v31_payload, "player.stored_calories", std::string( "55" ) );
    const size_t json_start = v31_payload.find( '{' );
    REQUIRE( json_start != std::string::npos );
    g->reset_game_state();
    ccb::domains::character::setID( get_avatar(), character_id(), true );
    const std::string v31_errors = capture_debugmsg_during( [&]() {
        REQUIRE_NOTHROW( g->unserialize( v31_payload.substr( json_start ) ) );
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
    const save_t save = save_t::from_save_id( "master-compat-survivor" );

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
    compat_world->WORLD_OPTIONS = previous_world->WORLD_OPTIONS;
    compat_world->invalidate_compression_cache();
    REQUIRE_FALSE( compat_world->has_compression_enabled() );
    world_generator->set_active_world( compat_world );
    std::filesystem::create_directories( compat_world->folder_path().get_unrelative_path() );
    overmap_buffer.clear();
    MAPBUFFER.clear();
    overmap_buffer.init_region_layout();
    get_map().load( previous_map_position, false );
    g->reset_game_state();
    REQUIRE( ccb::domains::game::load_new_character_world( g->runtime() ) );
    g->sim_world().faction_manager_ptr->create_if_needed();
    std::filesystem::create_directories(
        PATH_INFO::current_dimension_save_path( &g->runtime() ).get_unrelative_path() );

    avatar &you = get_avatar();
    clear_avatar();
    ccb::domains::character::setID( you, g->assign_npc_id(), true );
    ccb::domains::character::ensure_player_id( you );
    ccb::domains::character::set_save_id( you, "master-compat-survivor" );
    you.identity().name = "MasterCompatRunner";
    you.set_str_base( 11 );
    you.set_stored_kcal( 75 );
    you.set_skill_level( skill_mechanics, 3 );
    you.toggle_trait( trait_NIGHTVISION );
    REQUIRE( you.wear_item( item( itype_jeans ), false ) );
    REQUIRE( you.i_add( item( itype_flashlight ) ) );
    g->bind_local_player_control();
    clear_map_without_vision();

    map &here = get_map();
    const tripoint_bub_ms veh_pos = you.pos_bub() + tripoint_rel_ms( 4, 0, 0 );
    vehicle *const spawned = here.add_vehicle( vehicle_prototype_car, veh_pos, 0_degrees, 50,
                                             veh_spawn_status::UNDAMAGED );
    REQUIRE( spawned != nullptr );
    const tripoint_abs_ms veh_abs = here.get_abs( spawned->bub_part_pos( here, 0 ) );
    spawned->engine_load = 0.42;
    const auto cargo_vprs = spawned->get_any_parts( VPFLAG_CARGO );
    REQUIRE( cargo_vprs.begin() != cargo_vprs.end() );
    REQUIRE( spawned->add_item( here, ( *cargo_vprs.begin() ).part(),
                                item( itype_flashlight ) ).has_value() );

    REQUIRE( g->save() );
    compat_world->world_saves.push_back( save );

    const cata_path sav_path = PATH_INFO::player_base_save_path() + SAVE_EXTENSION;
    const std::optional<std::string> raw_sav = read_whole_file( sav_path.get_unrelative_path() );
    REQUIRE( raw_sav.has_value() );

    const std::string master_v39 = to_master_v39_save_payload( *raw_sav );
    write_to_file( sav_path, [&]( std::ostream & out ) {
        out << master_v39;
    } );

    const std::string errors = capture_debugmsg_during( [&]() {
        REQUIRE( g->reload_active_save( save ) );
    } );
    INFO( errors );
    CHECK( errors.empty() );

    avatar &reloaded = get_avatar();
    CHECK( reloaded.identity().name == "MasterCompatRunner" );
    CHECK( reloaded.get_str_base() == 11 );
    CHECK( reloaded.get_stored_kcal() == 75 );
    CHECK( reloaded.metabolism().stored_calories == 75000 );
    CHECK( reloaded.get_skill_level( skill_mechanics ) == 3 );
    CHECK( reloaded.has_trait( trait_NIGHTVISION ) );
    CHECK( reloaded.is_wearing( itype_jeans ) );
    CHECK( reloaded.has_amount( itype_flashlight, 1 ) );

    const optional_vpart_position vp = get_map().veh_at( get_map().get_bub( veh_abs ) );
    REQUIRE( vp );
    CHECK( vp->vehicle().engine_load == Approx( 0.42 ) );
    CHECK( vehicle_has_cargo_item( get_map(), vp->vehicle(), itype_flashlight ) );

    verify_v31_component_migration( master_v39 );
}
