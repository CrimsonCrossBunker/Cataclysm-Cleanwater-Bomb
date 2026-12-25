#include "protocol/command.h"

#include <tuple>
#include <utility>

namespace ccb::protocol
{

bool ChoiceOption::operator==( const ChoiceOption &other ) const noexcept
{
    return id == other.id && label == other.label && enabled == other.enabled &&
           description == other.description && location == other.location;
}

bool ChoiceOption::operator!=( const ChoiceOption &other ) const noexcept
{
    return !( *this == other );
}

ChoiceSpec ChoiceSpec::confirm( std::string id, std::string prompt, const bool cancelable )
{
    ChoiceSpec spec;
    spec.choice_id = std::move( id );
    spec.kind = ChoiceKind::confirm;
    spec.prompt_fallback = std::move( prompt );
    spec.allow_cancel = cancelable;
    return spec;
}

ChoiceSpec ChoiceSpec::select_one( std::string id, std::string prompt,
                                   std::vector<ChoiceOption> opts, const bool cancelable )
{
    ChoiceSpec spec;
    spec.choice_id = std::move( id );
    spec.kind = ChoiceKind::select_one;
    spec.prompt_fallback = std::move( prompt );
    spec.options = std::move( opts );
    spec.allow_cancel = cancelable;
    return spec;
}

ChoiceSpec ChoiceSpec::select_many( std::string id, std::string prompt,
                                    std::vector<ChoiceOption> opts, const bool cancelable )
{
    ChoiceSpec spec;
    spec.choice_id = std::move( id );
    spec.kind = ChoiceKind::select_many;
    spec.prompt_fallback = std::move( prompt );
    spec.options = std::move( opts );
    spec.allow_cancel = cancelable;
    return spec;
}

ChoiceSpec ChoiceSpec::target_coord( std::string id, std::string prompt,
                                     std::vector<ChoiceOption> hints, const bool cancelable )
{
    ChoiceSpec spec;
    spec.choice_id = std::move( id );
    spec.kind = ChoiceKind::target_coord;
    spec.prompt_fallback = std::move( prompt );
    spec.options = std::move( hints );
    spec.allow_cancel = cancelable;
    return spec;
}

ChoiceSpec ChoiceSpec::integer_input( std::string id, std::string prompt, const bool cancelable,
                                      const std::optional<int> default_val )
{
    ChoiceSpec spec;
    spec.choice_id = std::move( id );
    spec.kind = ChoiceKind::integer_input;
    spec.prompt_fallback = std::move( prompt );
    spec.default_int = default_val;
    spec.allow_cancel = cancelable;
    return spec;
}

ChoiceSpec ChoiceSpec::text_input( std::string id, std::string prompt, const bool cancelable,
                                   std::string default_val )
{
    ChoiceSpec spec;
    spec.choice_id = std::move( id );
    spec.kind = ChoiceKind::text_input;
    spec.prompt_fallback = std::move( prompt );
    spec.default_text = std::move( default_val );
    spec.allow_cancel = cancelable;
    return spec;
}

ChoiceSpec ChoiceSpec::notice( std::string choice_id, std::string prompt_key,
                               std::string prompt_fallback, const int popup_flags )
{
    ChoiceSpec spec;
    spec.choice_id = std::move( choice_id );
    spec.kind = ChoiceKind::notice;
    spec.prompt_key = std::move( prompt_key );
    spec.prompt_fallback = std::move( prompt_fallback );
    if( popup_flags != 0 ) {
        spec.default_int = popup_flags;
    }
    spec.allow_cancel = false;
    return spec;
}

bool ChoiceSpec::operator==( const ChoiceSpec &other ) const noexcept
{
    return choice_id == other.choice_id && kind == other.kind &&
           prompt_key == other.prompt_key && prompt_fallback == other.prompt_fallback &&
           options == other.options && suggested_target == other.suggested_target &&
           default_int == other.default_int && default_text == other.default_text &&
           allow_cancel == other.allow_cancel;
}

bool ChoiceSpec::operator!=( const ChoiceSpec &other ) const noexcept
{
    return !( *this == other );
}

bool ChoiceAnswer::operator==( const ChoiceAnswer &other ) const noexcept
{
    return std::tie( choice_id, cancelled, confirmed, selected_index, selected_id,
                     selected_indices, target_coord, int_value, text_value, selected_items ) ==
           std::tie( other.choice_id, other.cancelled, other.confirmed, other.selected_index,
                     other.selected_id, other.selected_indices, other.target_coord,
                     other.int_value, other.text_value, other.selected_items );
}

bool ChoiceAnswer::operator!=( const ChoiceAnswer &other ) const noexcept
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
    return std::tie( items, autopickup, item_id, source_pos, count, raw_request_json ) ==
           std::tie( other.items, other.autopickup, other.item_id, other.source_pos,
                     other.count, other.raw_request_json );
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
                     disposition_pocket, item_id ) ==
           std::tie( other.method, other.origin, other.target, other.blind_from, other.item,
                     other.wielded, other.peek_request, other.allow_theft,
                     other.disposition_action, other.disposition_container,
                     other.disposition_pocket, other.item_id );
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

bool VerticalMoveCmd::operator==( const VerticalMoveCmd &other ) const noexcept
{
    return std::tie( dz, force, peeking, allow_danger, allow_dismount, push_direction, destination ) ==
           std::tie( other.dz, other.force, other.peeking, other.allow_danger, other.allow_dismount,
                     other.push_direction, other.destination );
}

bool VerticalMoveCmd::operator!=( const VerticalMoveCmd &other ) const noexcept
{
    return !( *this == other );
}

bool DropItemCmd::operator==( const DropItemCmd &other ) const noexcept
{
    return std::tie( item_id, count, source ) == std::tie( other.item_id, other.count, other.source );
}

bool DropItemCmd::operator!=( const DropItemCmd &other ) const noexcept
{
    return !( *this == other );
}

bool EquipItemCmd::operator==( const EquipItemCmd &other ) const noexcept
{
    return std::tie( item_id, wear, raw_intent_json, source ) ==
           std::tie( other.item_id, other.wear, other.raw_intent_json, other.source );
}

bool EquipItemCmd::operator!=( const EquipItemCmd &other ) const noexcept
{
    return !( *this == other );
}

bool WieldItemCmd::operator==( const WieldItemCmd &other ) const noexcept
{
    return std::tie( item_id, source ) == std::tie( other.item_id, other.source );
}

bool WieldItemCmd::operator!=( const WieldItemCmd &other ) const noexcept
{
    return !( *this == other );
}

bool UseItemCmd::operator==( const UseItemCmd &other ) const noexcept
{
    return std::tie( item_id, method, target, source, allow_theft, allow_wet ) ==
           std::tie( other.item_id, other.method, other.target, other.source, other.allow_theft,
                     other.allow_wet );
}

bool UseItemCmd::operator!=( const UseItemCmd &other ) const noexcept
{
    return !( *this == other );
}

bool CraftRecipeCmd::operator==( const CraftRecipeCmd &other ) const noexcept
{
    return recipe_id == other.recipe_id && batch == other.batch;
}

bool CraftRecipeCmd::operator!=( const CraftRecipeCmd &other ) const noexcept
{
    return !( *this == other );
}

bool DialogueActionCmd::operator==( const DialogueActionCmd &other ) const noexcept
{
    return std::tie( session_id, response_index, npc_id, start, cancel ) ==
           std::tie( other.session_id, other.response_index, other.npc_id, other.start,
                     other.cancel );
}

bool DialogueActionCmd::operator!=( const DialogueActionCmd &other ) const noexcept
{
    return !( *this == other );
}

bool InteractTileCmd::operator==( const InteractTileCmd &other ) const noexcept
{
    return target == other.target && mode == other.mode;
}

bool InteractTileCmd::operator!=( const InteractTileCmd &other ) const noexcept
{
    return !( *this == other );
}

bool DriveVehicleCmd::operator==( const DriveVehicleCmd &other ) const noexcept
{
    return std::tie( operation, dx, dy, dz ) ==
           std::tie( other.operation, other.dx, other.dy, other.dz );
}

bool DriveVehicleCmd::operator!=( const DriveVehicleCmd &other ) const noexcept
{
    return !( *this == other );
}

bool PartnerActionCmd::operator==( const PartnerActionCmd &other ) const noexcept
{
    return std::tie( operation, target_player, target_npc, raw_request_json ) ==
           std::tie( other.operation, other.target_player, other.target_npc,
                     other.raw_request_json );
}

bool PartnerActionCmd::operator!=( const PartnerActionCmd &other ) const noexcept
{
    return !( *this == other );
}

bool WaitCmd::operator==( const WaitCmd &other ) const noexcept
{
    return moves == other.moves;
}

bool WaitCmd::operator!=( const WaitCmd &other ) const noexcept
{
    return !( *this == other );
}

bool InventoryActivityCmd::operator==( const InventoryActivityCmd &other ) const noexcept
{
    return std::tie( operation, request_seq, activity_id, raw_request_json ) ==
           std::tie( other.operation, other.request_seq, other.activity_id,
                     other.raw_request_json );
}

bool InventoryActivityCmd::operator!=( const InventoryActivityCmd &other ) const noexcept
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
    if( std::holds_alternative<VerticalMoveCmd>( payload ) ) {
        return "vertical_move";
    }
    if( std::holds_alternative<DropItemCmd>( payload ) ) {
        return "drop_item";
    }
    if( std::holds_alternative<EquipItemCmd>( payload ) ) {
        return "equip_item";
    }
    if( std::holds_alternative<WieldItemCmd>( payload ) ) {
        return "wield_item";
    }
    if( std::holds_alternative<UseItemCmd>( payload ) ) {
        return "use_item";
    }
    if( std::holds_alternative<CraftRecipeCmd>( payload ) ) {
        return "craft_recipe";
    }
    if( std::holds_alternative<DialogueActionCmd>( payload ) ) {
        return "dialogue_action";
    }
    if( std::holds_alternative<InteractTileCmd>( payload ) ) {
        return "interact_tile";
    }
    if( std::holds_alternative<DriveVehicleCmd>( payload ) ) {
        return "drive_vehicle";
    }
    if( std::holds_alternative<PartnerActionCmd>( payload ) ) {
        return "partner_action";
    }
    if( std::holds_alternative<WaitCmd>( payload ) ) {
        return "wait";
    }
    if( std::holds_alternative<InventoryActivityCmd>( payload ) ) {
        return "inventory_activity";
    }
    return "cast_spell";
}

bool WorldCommand::operator==( const WorldCommand &other ) const noexcept
{
    return sequence == other.sequence && actor == other.actor &&
           authority == other.authority && payload == other.payload && choices == other.choices;
}

bool WorldCommand::operator!=( const WorldCommand &other ) const noexcept
{
    return !( *this == other );
}

} // namespace ccb::protocol
