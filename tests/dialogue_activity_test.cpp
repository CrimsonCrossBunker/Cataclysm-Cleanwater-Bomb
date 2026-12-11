#include <string>

#include "domains/systems/clone_ptr.h"
#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/json_loader.h"
#include "legacy_frontends/legacy_world_globals.h"
#include "domains/npc/npc.h"
#include "activities/player_activity.h"
#include "player_helpers.h"
#include "domains/systems/type_id.h"

static const activity_id ACT_GENERIC_GAME( "ACT_GENERIC_GAME" );

TEST_CASE( "dialogue_starts_tabletop_game_actor", "[npc][activity][dialogue]" )
{
    avatar &you = get_avatar();
    clear_character( you );
    calendar::turn = calendar::turn_zero;
    npc partner;
    dialogue d( get_talker_for( you ), get_talker_for( partner ) );
    const JsonObject definition = json_loader::from_string( R"({
        "effect": { "u_assign_activity": "ACT_GENERIC_GAME", "duration": "45 minutes" }
    })" ).get_object();
    const talk_effect_t effect( definition, "effect", "test_data" );
    effect.apply( d );
    REQUIRE( you.mind().activity.id() == ACT_GENERIC_GAME );
    REQUIRE( dynamic_cast<tabletop_game_activity_actor *>( you.mind().activity.actor.get() ) != nullptr );
    CHECK( you.mind().activity.moves_total == to_moves<int>( 45_minutes ) );
    CHECK( you.mind().activity.moves_left == you.mind().activity.moves_total );
    you.mind().activity.actor->do_turn( you.mind().activity, you );
    CHECK( you.get_morale_level() > 0 );
    you.mind().activity.actor->finish( you.mind().activity, you );
    CHECK_FALSE( you.mind().activity );
}

