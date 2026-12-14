#include <string>

#include "domains/systems/clone_ptr.h"
#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "avatar.h"
#include "domains/systems/calendar.h"
#include "cata_catch.h"
#include "domains/dialogue/dialogue.h"
#include "domains/items/item_location.h"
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
    talk_effect_t effect;
    effect.set_effect( talk_effect_fun_t( []( dialogue & d ) {
        if( Character *const who = d.actor( false )->get_character() ) {
            who->assign_activity( tabletop_game_activity_actor( 45_minutes, item_location(), {} ) );
        }
    } ) );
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

