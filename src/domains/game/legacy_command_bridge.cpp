#include "domains/game/legacy_command_bridge.h"

#include <utility>

#include "coordinates.h"
#include "item_disposition.h"
#include "mp_firearm.h"
#include "mp_melee.h"
#include "mp_throw.h"
#include "spell_casting_choice.h"
#include "walking.h"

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

protocol::ThrowCmd to_throw_cmd( const cata_mp::throw_intent &intent )
{
    protocol::ThrowCmd cmd;
    cmd.method = intent.method == cata_mp::throw_method::sling
                 ? protocol::ThrowMethod::sling
                 : protocol::ThrowMethod::hand;
    cmd.origin = to_world_coord( intent.origin );
    if( intent.target ) {
        cmd.target = to_world_coord( *intent.target );
    }
    if( intent.blind_from ) {
        cmd.blind_from = to_world_coord( *intent.blind_from );
    }
    cmd.item.kind = intent.item.kind;
    cmd.item.position = to_world_coord( intent.item.position );
    cmd.item.path.assign( intent.item.path.begin(), intent.item.path.end() );
    cmd.item.vehicle = intent.item.vehicle;
    cmd.item.cargo = intent.item.cargo;
    cmd.wielded = intent.wielded;
    cmd.peek_request = intent.peek_request;
    cmd.allow_theft = intent.allow_theft;
    if( intent.disposition ) {
        cmd.disposition_action = intent.disposition->action;
        cmd.disposition_container = intent.disposition->container;
        cmd.disposition_pocket = intent.disposition->pocket;
    }
    return cmd;
}

cata_mp::throw_intent from_throw_cmd( const protocol::ThrowCmd &cmd )
{
    cata_mp::throw_intent intent;
    intent.method = cmd.method == protocol::ThrowMethod::sling
                    ? cata_mp::throw_method::sling
                    : cata_mp::throw_method::hand;
    intent.origin = to_abs_ms( cmd.origin );
    if( cmd.target ) {
        intent.target = to_abs_ms( *cmd.target );
    }
    if( cmd.blind_from ) {
        intent.blind_from = to_abs_ms( *cmd.blind_from );
    }
    intent.item.kind = cmd.item.kind;
    intent.item.position = to_abs_ms( cmd.item.position );
    intent.item.path.assign( cmd.item.path.begin(), cmd.item.path.end() );
    intent.item.vehicle = cmd.item.vehicle;
    intent.item.cargo = cmd.item.cargo;
    intent.wielded = cmd.wielded;
    intent.peek_request = cmd.peek_request;
    intent.allow_theft = cmd.allow_theft;
    if( cmd.disposition_action ) {
        item_disposition disp;
        disp.action = *cmd.disposition_action;
        disp.container = cmd.disposition_container;
        disp.pocket = cmd.disposition_pocket;
        intent.disposition = std::move( disp );
    }
    return intent;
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

protocol::MeleeAttackCmd to_melee_cmd( const cata_mp::melee_intent &intent )
{
    protocol::MeleeAttackCmd cmd;
    switch( intent.action ) {
        case cata_mp::melee_action::strike:
            cmd.action = protocol::MeleeActionKind::strike;
            break;
        case cata_mp::melee_action::reach:
            cmd.action = protocol::MeleeActionKind::reach;
            break;
        case cata_mp::melee_action::technique:
            cmd.action = protocol::MeleeActionKind::technique;
            break;
    }
    cmd.origin = to_world_coord( intent.origin );
    cmd.target = to_world_coord( intent.target );
    cmd.technique = intent.technique.str();
    cmd.allow_collateral = intent.allow_collateral;
    return cmd;
}

cata_mp::melee_intent from_melee_cmd( const protocol::MeleeAttackCmd &cmd )
{
    cata_mp::melee_intent intent;
    switch( cmd.action ) {
        case protocol::MeleeActionKind::strike:
            intent.action = cata_mp::melee_action::strike;
            break;
        case protocol::MeleeActionKind::reach:
            intent.action = cata_mp::melee_action::reach;
            break;
        case protocol::MeleeActionKind::technique:
            intent.action = cata_mp::melee_action::technique;
            break;
    }
    intent.origin = to_abs_ms( cmd.origin );
    intent.target = to_abs_ms( cmd.target );
    intent.technique = matec_id( cmd.technique );
    intent.allow_collateral = cmd.allow_collateral;
    return intent;
}

protocol::FirearmActionCmd to_firearm_cmd( const cata_mp::firearm_intent &intent )
{
    protocol::FirearmActionCmd cmd;
    cmd.action = intent.action;
    cmd.weapon = intent.weapon;
    cmd.bionic = intent.bionic;
    cmd.request = intent.request;
    cmd.mode = intent.mode.str();
    cmd.burst_rounds = intent.burst_rounds;
    if( intent.ammo ) {
        protocol::ItemSourceRef ammo_ref;
        ammo_ref.kind = intent.ammo->kind;
        ammo_ref.position = to_world_coord( intent.ammo->position );
        ammo_ref.path.assign( intent.ammo->path.begin(), intent.ammo->path.end() );
        ammo_ref.vehicle = intent.ammo->vehicle;
        ammo_ref.cargo = intent.ammo->cargo;
        cmd.ammo = std::move( ammo_ref );
    }
    cmd.origin = to_world_coord( intent.origin );
    cmd.target = to_world_coord( intent.target );
    return cmd;
}

cata_mp::firearm_intent from_firearm_cmd( const protocol::FirearmActionCmd &cmd )
{
    cata_mp::firearm_intent intent;
    intent.action = cmd.action;
    intent.weapon = cmd.weapon;
    intent.bionic = cmd.bionic;
    intent.request = cmd.request;
    intent.mode = gun_mode_id( cmd.mode );
    intent.burst_rounds = cmd.burst_rounds;
    if( cmd.ammo ) {
        cata_mp::item_source ammo_src;
        ammo_src.kind = cmd.ammo->kind;
        ammo_src.position = to_abs_ms( cmd.ammo->position );
        ammo_src.path.assign( cmd.ammo->path.begin(), cmd.ammo->path.end() );
        ammo_src.vehicle = cmd.ammo->vehicle;
        ammo_src.cargo = cmd.ammo->cargo;
        intent.ammo = std::move( ammo_src );
    }
    intent.origin = to_abs_ms( cmd.origin );
    intent.target = to_abs_ms( cmd.target );
    return intent;
}

} // namespace ccb::domains::game
