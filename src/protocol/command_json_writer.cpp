#include "protocol/command.h"

#include <sstream>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

namespace ccb::protocol
{
namespace
{

void write_escaped( std::ostringstream &os, const std::string &s )
{
    os << '"';
    for( const char c : s ) {
        switch( c ) {
            case '"':
                os << "\\\"";
                break;
            case '\\':
                os << "\\\\";
                break;
            case '\n':
                os << "\\n";
                break;
            case '\r':
                os << "\\r";
                break;
            case '\t':
                os << "\\t";
                break;
            default:
                os << c;
                break;
        }
    }
    os << '"';
}

void write_coord( std::ostringstream &os, const world_coord &c )
{
    os << "{\"x\":" << c.x << ",\"y\":" << c.y << ",\"z\":" << c.z << '}';
}

void write_int_array( std::ostringstream &os, const std::vector<std::int64_t> &vals )
{
    os << '[';
    for( std::size_t i = 0; i < vals.size(); ++i ) {
        if( i > 0 ) {
            os << ',';
        }
        os << vals[i];
    }
    os << ']';
}

void write_spell_comps( std::ostringstream &os, const std::vector<SpellComponentChoice> &items )
{
    os << '[';
    for( std::size_t i = 0; i < items.size(); ++i ) {
        if( i > 0 ) {
            os << ',';
        }
        os << "{\"type_id\":";
        write_escaped( os, items[i].type_id );
        os << ",\"count\":" << items[i].count << ",\"usage_from\":";
        write_escaped( os, items[i].usage_from );
        os << '}';
    }
    os << ']';
}

const char *authority_str( const command_authority auth ) noexcept
{
    switch( auth ) {
        case command_authority::player:
            return "player";
        case command_authority::zeus_gm:
            return "zeus_gm";
        case command_authority::script_director:
            return "script_director";
        case command_authority::dev_mcp:
            return "dev_mcp";
    }
    return "player";
}

const char *entity_kind_str( const entity_kind kind ) noexcept
{
    switch( kind ) {
        case entity_kind::none:
            return "none";
        case entity_kind::character:
            return "character";
        case entity_kind::monster:
            return "monster";
        case entity_kind::vehicle:
            return "vehicle";
        case entity_kind::item_stack:
            return "item_stack";
        case entity_kind::terrain:
            return "terrain";
        case entity_kind::furniture:
            return "furniture";
        case entity_kind::field:
            return "field";
        case entity_kind::trap:
            return "trap";
    }
    return "none";
}

const char *choice_kind_str( const ChoiceKind kind ) noexcept
{
    switch( kind ) {
        case ChoiceKind::confirm:
            return "confirm";
        case ChoiceKind::select_one:
            return "select_one";
        case ChoiceKind::select_many:
            return "select_many";
        case ChoiceKind::target_coord:
            return "target_coord";
        case ChoiceKind::integer_input:
            return "integer_input";
        case ChoiceKind::text_input:
            return "text_input";
        case ChoiceKind::notice:
            return "notice";
    }
    return "confirm";
}

const char *status_str( const CommandStatus st ) noexcept
{
    switch( st ) {
        case CommandStatus::applied:
            return "applied";
        case CommandStatus::rejected:
            return "rejected";
        case CommandStatus::need_choice:
            return "need_choice";
    }
    return "rejected";
}

void write_walk_payload( std::ostringstream &os, const WalkMoveCmd &c )
{
    os << "{\"dx\":" << c.dx << ",\"dy\":" << c.dy << ",\"dz\":" << c.dz
       << ",\"allow_danger\":" << ( c.allow_danger ? "true" : "false" )
       << ",\"allow_theft\":" << ( c.allow_theft ? "true" : "false" )
       << ",\"allow_swimming\":" << ( c.allow_swimming ? "true" : "false" )
       << ",\"allow_dismount\":" << ( c.allow_dismount ? "true" : "false" )
       << ",\"destination\":";
    if( c.destination ) {
        write_coord( os, *c.destination );
    } else {
        os << "null";
    }
    os << ",\"theft_vehicles\":";
    write_int_array( os, c.theft_vehicles );
    os << '}';
}

void write_pickup_payload( std::ostringstream &os, const PickupCmd &c )
{
    os << "{\"autopickup\":" << ( c.autopickup ? "true" : "false" )
       << ",\"item_id\":";
    write_escaped( os, c.item_id );
    os << ",\"source_pos\":";
    if( c.source_pos ) {
        write_coord( os, *c.source_pos );
    } else {
        os << "null";
    }
    os << ",\"count\":" << c.count << ",\"raw_request_json\":";
    write_escaped( os, c.raw_request_json );
    os << ",\"items\":[";
    for( std::size_t i = 0; i < c.items.size(); ++i ) {
        if( i > 0 ) {
            os << ',';
        }
        os << "{\"item_uid\":" << c.items[i].item_uid << ",\"pos\":";
        write_coord( os, c.items[i].pos );
        os << ",\"quantity\":" << c.items[i].quantity << '}';
    }
    os << "]}";
}

void write_item_source_ref( std::ostringstream &os, const ItemSourceRef &src )
{
    os << "{\"kind\":";
    write_escaped( os, src.kind );
    os << ",\"position\":";
    write_coord( os, src.position );
    os << ",\"path\":";
    write_int_array( os, src.path );
    os << ",\"vehicle\":" << src.vehicle << ",\"cargo\":" << src.cargo << '}';
}

void write_throw_payload( std::ostringstream &os, const ThrowCmd &c )
{
    os << "{\"method\":";
    write_escaped( os, c.method == ThrowMethod::sling ? "sling" : "hand" );
    os << ",\"origin\":";
    write_coord( os, c.origin );
    os << ",\"target\":";
    if( c.target ) {
        write_coord( os, *c.target );
    } else {
        os << "null";
    }
    os << ",\"blind_from\":";
    if( c.blind_from ) {
        write_coord( os, *c.blind_from );
    } else {
        os << "null";
    }
    os << ",\"item\":";
    write_item_source_ref( os, c.item );
    os << ",\"wielded\":" << c.wielded << ",\"peek_request\":" << c.peek_request
       << ",\"allow_theft\":" << ( c.allow_theft ? "true" : "false" )
       << ",\"disposition_action\":";
    if( c.disposition_action ) {
        write_escaped( os, *c.disposition_action );
    } else {
        os << "null";
    }
    os << ",\"disposition_container\":" << c.disposition_container
       << ",\"disposition_pocket\":" << c.disposition_pocket
       << ",\"item_id\":";
    write_escaped( os, c.item_id );
    os << '}';
}

void write_cast_payload( std::ostringstream &os, const CastSpellCmd &c )
{
    os << "{\"spell_id\":";
    write_escaped( os, c.spell_id );
    os << ",\"target\":";
    if( c.target ) {
        write_coord( os, *c.target );
    } else {
        os << "null";
    }
    os << ",\"components\":";
    write_spell_comps( os, c.components );
    os << ",\"tools\":";
    write_spell_comps( os, c.tools );
    os << '}';
}

const char *melee_action_str( const MeleeActionKind kind ) noexcept
{
    switch( kind ) {
        case MeleeActionKind::strike:
            return "strike";
        case MeleeActionKind::reach:
            return "reach";
        case MeleeActionKind::technique:
            return "technique";
    }
    return "strike";
}

void write_melee_payload( std::ostringstream &os, const MeleeAttackCmd &c )
{
    os << "{\"action\":";
    write_escaped( os, melee_action_str( c.action ) );
    os << ",\"origin\":";
    write_coord( os, c.origin );
    os << ",\"target\":";
    write_coord( os, c.target );
    os << ",\"technique\":";
    write_escaped( os, c.technique );
    os << ",\"allow_collateral\":" << ( c.allow_collateral ? "true" : "false" ) << '}';
}

void write_firearm_payload( std::ostringstream &os, const FirearmActionCmd &c )
{
    os << "{\"action\":";
    write_escaped( os, c.action );
    os << ",\"weapon\":" << c.weapon
       << ",\"bionic\":" << c.bionic
       << ",\"request\":" << c.request
       << ",\"mode\":";
    write_escaped( os, c.mode );
    os << ",\"burst_rounds\":" << c.burst_rounds
       << ",\"ammo\":";
    if( c.ammo ) {
        write_item_source_ref( os, *c.ammo );
    } else {
        os << "null";
    }
    os << ",\"origin\":";
    write_coord( os, c.origin );
    os << ",\"target\":";
    write_coord( os, c.target );
    os << '}';
}

void write_opt_coord( std::ostringstream &os, const std::optional<world_coord> &c )
{
    if( c ) {
        write_coord( os, *c );
    } else {
        os << "null";
    }
}

void write_opt_source( std::ostringstream &os, const std::optional<ItemSourceRef> &s )
{
    if( s ) {
        write_item_source_ref( os, *s );
    } else {
        os << "null";
    }
}

void write_choice_answer( std::ostringstream &os, const ChoiceAnswer &a )
{
    os << "{\"choice_id\":";
    write_escaped( os, a.choice_id );
    os << ",\"cancelled\":" << ( a.cancelled ? "true" : "false" )
       << ",\"confirmed\":" << ( a.confirmed ? "true" : "false" )
       << ",\"selected_index\":";
    if( a.selected_index ) {
        os << *a.selected_index;
    } else {
        os << "null";
    }
    os << ",\"selected_id\":";
    write_escaped( os, a.selected_id );
    os << ",\"selected_indices\":[";
    for( std::size_t i = 0; i < a.selected_indices.size(); ++i ) {
        if( i > 0 ) {
            os << ',';
        }
        os << a.selected_indices[i];
    }
    os << "],\"target_coord\":";
    write_opt_coord( os, a.target_coord );
    os << ",\"int_value\":";
    if( a.int_value ) {
        os << *a.int_value;
    } else {
        os << "null";
    }
    os << ",\"text_value\":";
    write_escaped( os, a.text_value );
    os << ",\"selected_items\":[";
    for( std::size_t i = 0; i < a.selected_items.size(); ++i ) {
        if( i > 0 ) {
            os << ',';
        }
        write_item_source_ref( os, a.selected_items[i] );
    }
    os << "]}";
}

void write_vertical_payload( std::ostringstream &os, const VerticalMoveCmd &c )
{
    os << "{\"dz\":" << c.dz << ",\"force\":" << ( c.force ? "true" : "false" )
       << ",\"peeking\":" << ( c.peeking ? "true" : "false" )
       << ",\"allow_danger\":" << ( c.allow_danger ? "true" : "false" )
       << ",\"allow_dismount\":" << ( c.allow_dismount ? "true" : "false" )
       << ",\"push_direction\":";
    write_opt_coord( os, c.push_direction );
    os << ",\"destination\":";
    write_opt_coord( os, c.destination );
    os << '}';
}

void write_drop_payload( std::ostringstream &os, const DropItemCmd &c )
{
    os << "{\"item_id\":";
    write_escaped( os, c.item_id );
    os << ",\"count\":" << c.count << ",\"source\":";
    write_opt_source( os, c.source );
    os << '}';
}

void write_equip_payload( std::ostringstream &os, const EquipItemCmd &c )
{
    os << "{\"item_id\":";
    write_escaped( os, c.item_id );
    os << ",\"wear\":" << ( c.wear ? "true" : "false" ) << ",\"raw_intent_json\":";
    write_escaped( os, c.raw_intent_json );
    os << ",\"source\":";
    write_opt_source( os, c.source );
    os << '}';
}

void write_wield_payload( std::ostringstream &os, const WieldItemCmd &c )
{
    os << "{\"item_id\":";
    write_escaped( os, c.item_id );
    os << ",\"source\":";
    write_opt_source( os, c.source );
    os << '}';
}

void write_use_item_payload( std::ostringstream &os, const UseItemCmd &c )
{
    os << "{\"item_id\":";
    write_escaped( os, c.item_id );
    os << ",\"method\":";
    write_escaped( os, c.method );
    os << ",\"target\":";
    write_opt_coord( os, c.target );
    os << ",\"source\":";
    write_opt_source( os, c.source );
    os << ",\"allow_theft\":" << ( c.allow_theft ? "true" : "false" )
       << ",\"allow_wet\":" << ( c.allow_wet ? "true" : "false" ) << '}';
}

void write_craft_payload( std::ostringstream &os, const CraftRecipeCmd &c )
{
    os << "{\"recipe_id\":";
    write_escaped( os, c.recipe_id );
    os << ",\"batch\":" << c.batch << '}';
}

void write_dialogue_payload( std::ostringstream &os, const DialogueActionCmd &c )
{
    os << "{\"session_id\":" << c.session_id
       << ",\"response_index\":" << c.response_index
       << ",\"npc_id\":" << c.npc_id
       << ",\"start\":" << ( c.start ? "true" : "false" )
       << ",\"cancel\":" << ( c.cancel ? "true" : "false" ) << '}';
}

void write_interact_payload( std::ostringstream &os, const InteractTileCmd &c )
{
    os << "{\"target\":";
    write_coord( os, c.target );
    os << ",\"mode\":";
    write_escaped( os, c.mode );
    os << '}';
}

void write_drive_payload( std::ostringstream &os, const DriveVehicleCmd &c )
{
    os << "{\"operation\":";
    write_escaped( os, c.operation );
    os << ",\"dx\":" << c.dx << ",\"dy\":" << c.dy << ",\"dz\":" << c.dz << '}';
}

void write_partner_payload( std::ostringstream &os, const PartnerActionCmd &c )
{
    os << "{\"operation\":";
    write_escaped( os, c.operation );
    os << ",\"target_player\":";
    write_escaped( os, c.target_player );
    os << ",\"target_npc\":" << c.target_npc << ",\"raw_request_json\":";
    write_escaped( os, c.raw_request_json );
    os << '}';
}

void write_wait_payload( std::ostringstream &os, const WaitCmd &c )
{
    os << "{\"moves\":" << c.moves << '}';
}

void write_inv_act_payload( std::ostringstream &os, const InventoryActivityCmd &c )
{
    os << "{\"operation\":";
    write_escaped( os, c.operation );
    os << ",\"request_seq\":" << c.request_seq << ",\"activity_id\":";
    write_escaped( os, c.activity_id );
    os << ",\"raw_request_json\":";
    write_escaped( os, c.raw_request_json );
    os << '}';
}

} // namespace

std::string to_json( const WorldCommand &cmd )
{
    std::ostringstream os;
    os << "{\"sequence\":" << cmd.sequence << ",\"authority\":";
    write_escaped( os, authority_str( cmd.authority ) );
    os << ",\"actor\":{\"kind\":";
    write_escaped( os, entity_kind_str( cmd.actor.entity.kind() ) );
    os << ",\"raw_id\":" << cmd.actor.entity.raw_id()
       << ",\"control_generation\":" << cmd.actor.control_generation << '}'
       << ",\"kind\":";
    write_escaped( os, cmd.kind_name() );
    os << ",\"payload\":";
    std::visit( [&os]( const auto & p ) {
        using T = std::decay_t<decltype( p )>;
        if constexpr( std::is_same_v<T, WalkMoveCmd> ) {
            write_walk_payload( os, p );
        } else if constexpr( std::is_same_v<T, PickupCmd> ) {
            write_pickup_payload( os, p );
        } else if constexpr( std::is_same_v<T, ThrowCmd> ) {
            write_throw_payload( os, p );
        } else if constexpr( std::is_same_v<T, MeleeAttackCmd> ) {
            write_melee_payload( os, p );
        } else if constexpr( std::is_same_v<T, FirearmActionCmd> ) {
            write_firearm_payload( os, p );
        } else if constexpr( std::is_same_v<T, VerticalMoveCmd> ) {
            write_vertical_payload( os, p );
        } else if constexpr( std::is_same_v<T, DropItemCmd> ) {
            write_drop_payload( os, p );
        } else if constexpr( std::is_same_v<T, EquipItemCmd> ) {
            write_equip_payload( os, p );
        } else if constexpr( std::is_same_v<T, WieldItemCmd> ) {
            write_wield_payload( os, p );
        } else if constexpr( std::is_same_v<T, UseItemCmd> ) {
            write_use_item_payload( os, p );
        } else if constexpr( std::is_same_v<T, CraftRecipeCmd> ) {
            write_craft_payload( os, p );
        } else if constexpr( std::is_same_v<T, DialogueActionCmd> ) {
            write_dialogue_payload( os, p );
        } else if constexpr( std::is_same_v<T, InteractTileCmd> ) {
            write_interact_payload( os, p );
        } else if constexpr( std::is_same_v<T, DriveVehicleCmd> ) {
            write_drive_payload( os, p );
        } else if constexpr( std::is_same_v<T, PartnerActionCmd> ) {
            write_partner_payload( os, p );
        } else if constexpr( std::is_same_v<T, WaitCmd> ) {
            write_wait_payload( os, p );
        } else if constexpr( std::is_same_v<T, InventoryActivityCmd> ) {
            write_inv_act_payload( os, p );
        } else {
            write_cast_payload( os, p );
        }
    }, cmd.payload );
    if( !cmd.choices.empty() ) {
        os << ",\"choices\":[";
        for( std::size_t i = 0; i < cmd.choices.size(); ++i ) {
            if( i > 0 ) {
                os << ',';
            }
            write_choice_answer( os, cmd.choices[i] );
        }
        os << ']';
    }
    os << '}';
    return os.str();
}

std::string to_json( const CommandResult &result )
{
    std::ostringstream os;
    os << "{\"status\":";
    write_escaped( os, status_str( result.status ) );
    os << ",\"reason_code\":";
    write_escaped( os, result.reason_code );
    os << ",\"detail\":";
    write_escaped( os, result.detail );
    os << ",\"moves_spent\":" << result.moves_spent << ",\"choice\":";
    if( !result.choice ) {
        os << "null";
    } else {
        const ChoiceSpec &c = *result.choice;
        os << "{\"choice_id\":";
        write_escaped( os, c.choice_id );
        os << ",\"kind\":";
        write_escaped( os, choice_kind_str( c.kind ) );
        os << ",\"prompt_key\":";
        write_escaped( os, c.prompt_key );
        os << ",\"prompt_fallback\":";
        write_escaped( os, c.prompt_fallback );
        os << ",\"suggested_target\":";
        if( c.suggested_target ) {
            write_coord( os, *c.suggested_target );
        } else {
            os << "null";
        }
        if( c.default_int ) {
            os << ",\"default_int\":" << *c.default_int;
        }
        if( !c.default_text.empty() ) {
            os << ",\"default_text\":";
            write_escaped( os, c.default_text );
        }
        os << ",\"allow_cancel\":" << ( c.allow_cancel ? "true" : "false" ) << ",\"options\":[";
        for( std::size_t i = 0; i < c.options.size(); ++i ) {
            if( i > 0 ) {
                os << ',';
            }
            os << "{\"id\":";
            write_escaped( os, c.options[i].id );
            os << ",\"label\":";
            write_escaped( os, c.options[i].label );
            os << ",\"enabled\":" << ( c.options[i].enabled ? "true" : "false" );
            if( !c.options[i].description.empty() ) {
                os << ",\"description\":";
                write_escaped( os, c.options[i].description );
            }
            if( c.options[i].location ) {
                os << ",\"location\":";
                write_coord( os, *c.options[i].location );
            }
            os << '}';
        }
        os << "]}";
    }
    os << '}';
    return os.str();
}

} // namespace ccb::protocol
