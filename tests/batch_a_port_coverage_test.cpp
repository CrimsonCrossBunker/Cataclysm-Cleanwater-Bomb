#include "activities/activity_actor.h"
#include "activities/p2_shatter_frozen.h"
#include "domains/character/character.h"
#include "domains/combat/ranged.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_render_view.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_uid.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/systems/color_grading_mask.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/hsv_color.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/systems/type_id.h"
#include "sim/world/world_runtime.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "avatar.h"
#include "cata_catch.h"
#include "game.h"
#include "item.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "player_helpers.h"
#include "domains/character/char_progression_social_ops.h"

static const efftype_id effect_stunned( "stunned" );

static const itype_id itype_backpack( "backpack" );
static const itype_id itype_hammer( "hammer" );
static const itype_id itype_rock( "rock" );

static const mtype_id mon_zombie( "mon_zombie" );

TEST_CASE( "item_color_grading_mask_stacks_overlays_and_serializes",
           "[item][color_grading][save]" )
{
    const std::optional<RGBColor> tint = color_grading_mask::parse_color( "#336699" );
    REQUIRE( tint.has_value() );
    const color_grading_mask mask{ tint, 0.75f, 0.5f };
    REQUIRE( mask.active() );

    item first( itype_rock );
    item second( itype_rock );
    CHECK( first.stacks_with( second ) );
    CHECK_FALSE( first.get_color_grading_mask().has_value() );

    first.set_color_grading_mask( mask );
    REQUIRE( first.get_color_grading_mask() == mask );
    CHECK_FALSE( first.stacks_with( second ) );

    second.set_color_grading_mask( mask );
    CHECK( first.stacks_with( second ) );

    std::ostringstream saved;
    {
        JsonOut jsout( saved );
        first.serialize( jsout );
    }
    item loaded;
    JsonObject data = json_loader::from_string( saved.str() ).get_object();
    loaded.deserialize( data );
    CHECK( loaded.get_color_grading_mask() == mask );
}

TEST_CASE( "creature_color_grading_mask_and_overlay_masks_stay_aligned",
           "[creature][color_grading][save]" )
{
    clear_avatar();
    avatar &u = get_avatar();
    const std::optional<RGBColor> tint = color_grading_mask::parse_color( "#884422" );
    REQUIRE( tint.has_value() );
    const color_grading_mask mask{ tint, 0.8f, 1.0f };

    item coat( itype_backpack );
    coat.set_color_grading_mask( mask );
    REQUIRE( u.wear_item( coat, false ) );
    u.add_effect( effect_stunned, 1_minutes );

    std::vector<std::optional<color_grading_mask>> char_masks;
    const auto char_overlays = ccb::domains::character::get_overlay_ids( u,  &char_masks );
    REQUIRE( char_masks.size() == char_overlays.size() );
    bool found_coat_mask = false;
    for( std::size_t i = 0; i < char_overlays.size(); ++i ) {
        if( char_overlays[i].first == "worn_backpack" ) {
            found_coat_mask = true;
            CHECK( char_masks[i] == mask );
        }
    }
    CHECK( found_coat_mask );
    CHECK( is_creature_overlay_icon( "effect_stunned" ) );
    CHECK_FALSE( is_creature_overlay_icon( "worn_backpack" ) );

    monster z( mon_zombie );
    z.set_color_grading_mask( mask );
    CHECK( z.get_color_grading_mask() == mask );
    std::ostringstream saved;
    {
        JsonOut jsout( saved );
        z.serialize( jsout );
    }
    monster loaded;
    JsonObject mon_data = json_loader::from_string( saved.str() ).get_object();
    mon_data.bind_world( u.world() );
    loaded.deserialize( mon_data );
    CHECK( loaded.get_color_grading_mask() == mask );

#if defined(TILES)
    const entity_render_view view = capture_character_render_view( u, FacingDirection::NONE );
    CHECK( view.overlays.size() == view.overlay_masks.size() );
#endif
}

TEST_CASE( "frozen_monster_dormancy_and_shatter_actor_roundtrip",
           "[monster][weather][activity][save]" )
{
    clear_avatar();
    avatar &u = get_avatar();
    item hammer( itype_hammer );
    u.wield( hammer );
    monster z( mon_zombie );
    z.bind_world( &g->runtime() );
    CHECK_FALSE( ccb::domains::creatures::is_weather_frozen( z ) );
    CHECK( shatter_frozen_activity_actor::estimated_moves( u, z ) == 0 );

    ccb::domains::creatures::init_frozen_temperature( z,  -16.0 );
    CHECK( ccb::domains::creatures::is_weather_frozen( z ) );
    CHECK( ccb::domains::creatures::is_deep_frozen( z ) );
    CHECK( ccb::domains::creatures::frozen_temperature_c( z ) == Approx( -16.0 ) );
    CHECK( shatter_frozen_activity_actor::estimated_moves( u, z ) > 0 );

    ccb::domains::creatures::warm_frozen_body( z,  20 );
    CHECK( ccb::domains::creatures::frozen_temperature_c( z ) > -16.0 );

    const shatter_frozen_activity_actor actor( z.uid().get_value() );
    std::ostringstream out_before;
    {
        JsonOut jsout( out_before );
        actor.serialize( jsout );
    }
    JsonValue val = json_loader::from_string( out_before.str() );
    const std::unique_ptr<activity_actor> restored =
        shatter_frozen_activity_actor::deserialize( val );
    REQUIRE( restored );
    std::ostringstream out_after;
    {
        JsonOut jsout( out_after );
        restored->serialize( jsout );
    }
    CHECK( out_after.str() == out_before.str() );
}

TEST_CASE( "gender_burst_cap_and_world_transient_flag_defaults",
           "[character][turret][world]" )
{
    clear_avatar();
    avatar &u = get_avatar();
    u.set_gender( false, false );
    CHECK_FALSE( u.get_gender() );
    u.set_gender( true, true );
    CHECK( u.get_gender() );
    ccb::domains::character::notify_gender_change( u,  true );
    CHECK( u.get_gender() );

    CHECK( short_firearm_burst_rounds == 3 );
    REQUIRE( u.world() != nullptr );
    CHECK_FALSE( u.world()->transient_state().save_loading_failed );
}
