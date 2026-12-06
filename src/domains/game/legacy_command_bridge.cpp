#include "domains/game/legacy_command_bridge.h"

#include <utility>

#include "domains/systems/coordinates.h"
#include "domains/items/item_disposition.h"
#include "domains/systems/spell_casting_choice.h"
#include "domains/movement/walking.h"

namespace ccb::domains::game
{
namespace
{

protocol::world_coord to_world_coord( const tripoint_abs_ms &p ) noexcept
{
    return protocol::world_coord{ p.x(), p.y(), p.z() };
}

tripoint_abs_ms to_abs_ms( const protocol::world_coord &c ) noexcept
{
    return tripoint_abs_ms( c.x, c.y, c.z );
}

const char *usage_from_str( const usage_from u ) noexcept
{
    switch( u ) {
        case usage_from::none:
            return "none";
        case usage_from::map:
            return "map";
        case usage_from::player:
            return "player";
        case usage_from::both:
            return "both";
        case usage_from::cancel:
            return "cancel";
        case usage_from::num_usages_from:
            break;
    }
    return "none";
}

} // namespace

protocol::WalkMoveCmd to_walk_move_cmd( const walk_move_choices &choices,
        const int dx, const int dy, const int dz )
{
    protocol::WalkMoveCmd cmd;
    cmd.dx = dx;
    cmd.dy = dy;
    cmd.dz = dz;
    cmd.allow_danger = choices.allow_danger;
    cmd.allow_theft = choices.allow_theft;
    cmd.allow_swimming = choices.allow_swimming;
    cmd.allow_dismount = choices.allow_dismount;
    if( choices.destination ) {
        cmd.destination = to_world_coord( *choices.destination );
    }
    cmd.theft_vehicles.assign( choices.theft_vehicles.begin(), choices.theft_vehicles.end() );
    return cmd;
}

walk_move_choices from_walk_move_cmd( const protocol::WalkMoveCmd &cmd )
{
    walk_move_choices choices;
    choices.allow_danger = cmd.allow_danger;
    choices.allow_theft = cmd.allow_theft;
    choices.allow_swimming = cmd.allow_swimming;
    choices.allow_dismount = cmd.allow_dismount;
    if( cmd.destination ) {
        choices.destination = to_abs_ms( *cmd.destination );
    }
    choices.theft_vehicles.assign( cmd.theft_vehicles.begin(), cmd.theft_vehicles.end() );
    return choices;
}

protocol::CastSpellCmd to_cast_spell_cmd( const spell_casting_choice &choice,
        const std::string &spell_id )
{
    protocol::CastSpellCmd cmd;
    cmd.spell_id = spell_id;
    if( choice.target ) {
        cmd.target = to_world_coord( *choice.target );
    }
    for( const auto &comp : choice.components ) {
        cmd.components.push_back( protocol::SpellComponentChoice{
            comp.comp.type.str(), comp.comp.count, usage_from_str( comp.use_from )
        } );
    }
    for( const auto &tool : choice.tools ) {
        cmd.tools.push_back( protocol::SpellComponentChoice{
            tool.comp.type.str(), tool.comp.count, usage_from_str( tool.use_from )
        } );
    }
    return cmd;
}

} // namespace ccb::domains::game
