#include "domains/game/gamemode.h"
#include "domains/game/gamemode_tutorial.h"

#include "domains/systems/debug.h"
#include "domains/systems/translations.h"

std::string special_game_name( special_game_type id )
{
    switch( id ) {
        case special_game_type::NONE:
        case special_game_type::NUM_SPECIAL_GAME_TYPES:
            return "Bug (gamemode.cpp:special_game_name)";
        case special_game_type::TUTORIAL:
            return _( "Tutorial" );
        default:
            return "Uncoded (gamemode.cpp:special_game_name)";
    }
}

std::unique_ptr<special_game> get_special_game( special_game_type id,
        ccb::sim::WorldRuntime *const world )
{
    std::unique_ptr<special_game> ret;
    switch( id ) {
        case special_game_type::NONE:
            ret = std::make_unique<special_game>( world );
            break;
        case special_game_type::TUTORIAL:
            ret = std::make_unique<tutorial_game>( world );
            break;
        default:
            debugmsg( "Missing something in gamemode.cpp:get_special_game()?" );
            ret = std::make_unique<special_game>( world );
            break;
    }

    return ret;
}

std::unique_ptr<special_game> get_special_game( special_game_type id )
{
    return get_special_game( id, nullptr );
}
