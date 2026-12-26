#include <optional>

#include "cata_catch.h"
#include "domains/character/character.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/iuse/iuse.h"
#include "domains/map/map.h"
#include "domains/map/map_helpers.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/point.h"
#include "domains/systems/type_id.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"

static const efftype_id effect_earphones( "earphones" );
static const efftype_id effect_music( "music" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_mp3_on( "mp3_on" );

TEST_CASE( "mp3_on_ground_tick_does_not_crash_without_carrier", "[iuse][music][mp3]" )
{
    clear_avatar();
    clear_map();
    map &here = get_map();
    Character &you = get_player_character();
    const tripoint_bub_ms pos = you.pos_bub();

    item mp3( itype_mp3_on );
    mp3.ammo_set( itype_battery, 50 );
    mp3.active = true;

    CHECK_NOTHROW( iuse::play_music( nullptr, pos, 0, 20 ) );
    CHECK_FALSE( you.has_effect( effect_music ) );
    CHECK_FALSE( you.has_effect( effect_earphones ) );

    std::optional<int> null_ret;
    CHECK_NOTHROW( null_ret = iuse::mp3_on( nullptr, &mp3, pos ) );
    CHECK( null_ret == std::optional<int>( 0 ) );
    CHECK_FALSE( you.has_effect( effect_music ) );
    CHECK_FALSE( you.has_effect( effect_earphones ) );

    CHECK_NOTHROW( ccb::domains::items::process( mp3, here, nullptr, pos ) );
    here.add_item( pos, mp3 );
    CHECK_NOTHROW( ccb::domains::maps::process_items( here ) );

    std::optional<int> carried_ret;
    CHECK_NOTHROW( carried_ret = iuse::mp3_on( &you, &mp3, pos ) );
    CHECK( carried_ret == std::optional<int>( 0 ) );
    CHECK( you.has_effect( effect_music ) );
    CHECK( you.has_effect( effect_earphones ) );
}
