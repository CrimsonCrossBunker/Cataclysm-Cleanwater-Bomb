#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

#include "protocol/component_schema.h"
#include "sim/world/component_codec.h"
#include "sim/world/content_database.h"
#include "sim/world/sim_config.h"
#include "sim/world/world_runtime.h"

class mission_store;
class options_manager;
class zone_manager;

int main()
{
    using namespace ccb::sim;

    // 1. Per-world item UID observation isolation.
    ContentDatabase content_db;
    SimConfig sim_cfg;
    WorldRuntime rt_a = WorldRuntime::create_standalone( content_db, sim_cfg );
    WorldRuntime rt_b = WorldRuntime::create_standalone( content_db, sim_cfg );

    assert( rt_a.next_item_uid() == 1 );
    assert( rt_b.next_item_uid() == 1 );

    rt_a.observe_item_uid( 500 );
    assert( rt_a.next_item_uid() == 501 );
    assert( rt_b.next_item_uid() == 1 );

    // Lower observed UID must never regress next_item_uid.
    rt_a.observe_item_uid( 10 );
    assert( rt_a.next_item_uid() == 501 );
    assert( rt_a.assign_item_uid() == 501 );
    assert( rt_b.assign_item_uid() == 1 );

    // 2. Monster snapshot facing default symmetry (-1) across wire/binary codec.
    const mp_monster_snapshot_record default_rec;
    assert( default_rec.facing == -1 );
    const std::string wire = encode_mp_monster_snapshot_json( default_rec );
    assert( wire.find( "\"facing\":-1" ) != std::string::npos );

    const std::vector<std::uint8_t> encoded =
        ccb::protocol::encode_component_binary( mp_monster_snapshot_schema(), default_rec );
    mp_monster_snapshot_record decoded;
    decoded.facing = 3;
    assert( ccb::protocol::decode_component_binary(
                mp_monster_snapshot_schema(), encoded, decoded ) );
    assert( decoded.facing == -1 );

    return 0;
}
