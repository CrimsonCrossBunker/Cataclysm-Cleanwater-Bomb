#include "protocol/command.h"

#include <tuple>
#include <utility>

namespace ccb::protocol
{

bool ChoiceOption::operator==( const ChoiceOption &other ) const noexcept
{
    return id == other.id && label == other.label && enabled == other.enabled;
}

bool ChoiceOption::operator!=( const ChoiceOption &other ) const noexcept
{
    return !( *this == other );
}

bool ChoiceSpec::operator==( const ChoiceSpec &other ) const noexcept
{
    return choice_id == other.choice_id && kind == other.kind &&
           prompt_key == other.prompt_key && prompt_fallback == other.prompt_fallback &&
           options == other.options && suggested_target == other.suggested_target &&
           allow_cancel == other.allow_cancel;
}

bool ChoiceSpec::operator!=( const ChoiceSpec &other ) const noexcept
{
    return !( *this == other );
}

CommandResult CommandResult::applied( const std::int64_t spent )
{
    CommandResult res;
    res.status = CommandStatus::applied;
    res.moves_spent = spent;
    return res;
}

CommandResult CommandResult::rejected( std::string code, std::string msg )
{
    CommandResult res;
    res.status = CommandStatus::rejected;
    res.reason_code = std::move( code );
    res.detail = std::move( msg );
    return res;
}

CommandResult CommandResult::need_choice( ChoiceSpec spec )
{
    CommandResult res;
    res.status = CommandStatus::need_choice;
    res.choice = std::move( spec );
    return res;
}

bool CommandResult::operator==( const CommandResult &other ) const noexcept
{
    return status == other.status && reason_code == other.reason_code &&
           detail == other.detail && choice == other.choice && moves_spent == other.moves_spent;
}

bool CommandResult::operator!=( const CommandResult &other ) const noexcept
{
    return !( *this == other );
}

bool WalkMoveCmd::operator==( const WalkMoveCmd &other ) const noexcept
{
    return std::tie( dx, dy, dz, allow_danger, allow_theft, allow_swimming, allow_dismount,
                     destination, theft_vehicles ) ==
           std::tie( other.dx, other.dy, other.dz, other.allow_danger, other.allow_theft,
                     other.allow_swimming, other.allow_dismount, other.destination,
                     other.theft_vehicles );
}

bool WalkMoveCmd::operator!=( const WalkMoveCmd &other ) const noexcept
{
    return !( *this == other );
}

bool PickupItemEntry::operator==( const PickupItemEntry &other ) const noexcept
{
    return item_uid == other.item_uid && pos == other.pos && quantity == other.quantity;
}

bool PickupItemEntry::operator!=( const PickupItemEntry &other ) const noexcept
{
    return !( *this == other );
}

bool PickupCmd::operator==( const PickupCmd &other ) const noexcept
{
    return items == other.items && autopickup == other.autopickup;
}

bool PickupCmd::operator!=( const PickupCmd &other ) const noexcept
{
    return !( *this == other );
}

bool ItemSourceRef::operator==( const ItemSourceRef &other ) const noexcept
{
    return std::tie( kind, position, path, vehicle, cargo ) ==
           std::tie( other.kind, other.position, other.path, other.vehicle, other.cargo );
}

bool ItemSourceRef::operator!=( const ItemSourceRef &other ) const noexcept
{
    return !( *this == other );
}

bool ThrowCmd::operator==( const ThrowCmd &other ) const noexcept
{
    return std::tie( method, origin, target, blind_from, item, wielded, peek_request,
                     allow_theft, disposition_action, disposition_container,
                     disposition_pocket ) ==
           std::tie( other.method, other.origin, other.target, other.blind_from, other.item,
                     other.wielded, other.peek_request, other.allow_theft,
                     other.disposition_action, other.disposition_container,
                     other.disposition_pocket );
}

bool ThrowCmd::operator!=( const ThrowCmd &other ) const noexcept
{
    return !( *this == other );
}

bool SpellComponentChoice::operator==( const SpellComponentChoice &other ) const noexcept
{
    return type_id == other.type_id && count == other.count && usage_from == other.usage_from;
}

bool SpellComponentChoice::operator!=( const SpellComponentChoice &other ) const noexcept
{
    return !( *this == other );
}

bool CastSpellCmd::operator==( const CastSpellCmd &other ) const noexcept
{
    return std::tie( spell_id, target, components, tools ) ==
           std::tie( other.spell_id, other.target, other.components, other.tools );
}

bool CastSpellCmd::operator!=( const CastSpellCmd &other ) const noexcept
{
    return !( *this == other );
}

bool MeleeAttackCmd::operator==( const MeleeAttackCmd &other ) const noexcept
{
    return std::tie( action, origin, target, technique, allow_collateral ) ==
           std::tie( other.action, other.origin, other.target, other.technique,
                     other.allow_collateral );
}

bool MeleeAttackCmd::operator!=( const MeleeAttackCmd &other ) const noexcept
{
    return !( *this == other );
}

bool FirearmActionCmd::operator==( const FirearmActionCmd &other ) const noexcept
{
    return std::tie( action, weapon, bionic, request, mode, burst_rounds, ammo, origin, target ) ==
           std::tie( other.action, other.weapon, other.bionic, other.request, other.mode,
                     other.burst_rounds, other.ammo, other.origin, other.target );
}

bool FirearmActionCmd::operator!=( const FirearmActionCmd &other ) const noexcept
{
    return !( *this == other );
}

const char *WorldCommand::kind_name() const noexcept
{
    if( std::holds_alternative<WalkMoveCmd>( payload ) ) {
        return "walk_move";
    }
    if( std::holds_alternative<PickupCmd>( payload ) ) {
        return "pickup";
    }
    if( std::holds_alternative<ThrowCmd>( payload ) ) {
        return "throw";
    }
    if( std::holds_alternative<MeleeAttackCmd>( payload ) ) {
        return "melee_attack";
    }
    if( std::holds_alternative<FirearmActionCmd>( payload ) ) {
        return "firearm_action";
    }
    return "cast_spell";
}

bool WorldCommand::operator==( const WorldCommand &other ) const noexcept
{
    return sequence == other.sequence && actor == other.actor &&
           authority == other.authority && payload == other.payload;
}

bool WorldCommand::operator!=( const WorldCommand &other ) const noexcept
{
    return !( *this == other );
}

} // namespace ccb::protocol
