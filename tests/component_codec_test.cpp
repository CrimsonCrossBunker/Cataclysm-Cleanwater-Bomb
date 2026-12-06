#include <string>
#include <sstream>
#include <vector>

#include "cata_catch.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/savegame/character_component_codec.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/npc/npc.h"
#include "domains/systems/rng.h"
#include "domains/savegame/savegame.h"
#include "sim/world/component_codec.h"

namespace
{

std::string serialize_npc( const npc &who )
{
    std::ostringstream saved;
    JsonOut out( saved );
    who.serialize( out );
    return saved.str();
}

} // namespace

TEST_CASE( "character_component_codec_roundtrip_and_legacy_calorie_migration",
           "[savegame][component_codec]" )
{
    npc original;
    original.normalize();
    original.body_state().str_max = 11;
    original.body_state().avg_nat_bpm = 68;
    original.identity().init_age = 31;
    original.identity().kill_xp = 250;
    original.metabolism().stored_calories = 42;
    original.metabolism().thirst = 17;
    original.mind().mental_metric_guilt_kills = 3;

    const std::string saved = serialize_npc( original );
    const JsonObject saved_obj = json_loader::from_string( saved ).get_object();
    saved_obj.allow_omitted_members();
    CHECK( saved_obj.get_int( "ccb_component_schema_version", 0 ) ==
           static_cast<int>( ccb::domains::savegame::CHARACTER_COMPONENT_SCHEMA_VERSION ) );

    const restore_on_out_of_scope restore_rng( rng_get_engine() );
    const restore_on_out_of_scope<int> restore_save_ver( savegame_loading_version );

    SECTION( "current schema version preserves stored_calories without rescaling" ) {
        savegame_loading_version = savegame_version;
        npc restored;
        restored.deserialize( json_loader::from_string( saved ).get_object() );
        CHECK( restored.body_state().str_max == 11 );
        CHECK( restored.body_state().avg_nat_bpm == 68 );
        CHECK( restored.identity().init_age == 31 );
        CHECK( restored.identity().kill_xp == 250 );
        CHECK( restored.metabolism().stored_calories == 42 );
        CHECK( restored.metabolism().thirst == 17 );
        CHECK( restored.mind().mental_metric_guilt_kills == 3 );
    }

    SECTION( "legacy version 31 triggers declarative stored_calories x1000 migration" ) {
        std::string legacy_json = saved;
        const std::string needle = "\"ccb_component_schema_version\":32,";
        const std::size_t pos = legacy_json.find( needle );
        REQUIRE( pos != std::string::npos );
        legacy_json.erase( pos, needle.size() );

        savegame_loading_version = 31;
        npc restored_legacy;
        restored_legacy.deserialize( json_loader::from_string( legacy_json ).get_object() );
        CHECK( restored_legacy.metabolism().stored_calories == 42000 );
    }

    SECTION( "binary and json component codecs agree for shared sim records" ) {
        ccb::sim::mp_monster_snapshot_record mon{
            12U, "mon_zombie", 5, 6, 0, 80, 1, "Shambler"
        };
        const std::string wire = ccb::sim::encode_mp_monster_snapshot_json( mon );
        const JsonObject parsed = json_loader::from_string( wire ).get_object();
        parsed.allow_omitted_members();
        CHECK( parsed.get_int( "nid" ) == 12 );
        CHECK( parsed.get_string( "id" ) == "mon_zombie" );
        CHECK( parsed.get_int( "hp" ) == 80 );
        CHECK( parsed.get_string( "nickname" ) == "Shambler" );

        const std::vector<std::uint8_t> bytes = ccb::protocol::encode_component_binary(
                ccb::sim::mp_monster_snapshot_schema(), mon );
        ccb::sim::mp_monster_snapshot_record mon_decoded;
        REQUIRE( ccb::protocol::decode_component_binary(
                     ccb::sim::mp_monster_snapshot_schema(), bytes, mon_decoded ) );
        CHECK( mon_decoded.nid == mon.nid );
        CHECK( mon_decoded.nickname == mon.nickname );
    }
}
