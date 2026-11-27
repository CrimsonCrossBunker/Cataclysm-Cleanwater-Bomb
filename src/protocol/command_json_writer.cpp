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
    os << "{\"autopickup\":" << ( c.autopickup ? "true" : "false" ) << ",\"items\":[";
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
       << ",\"disposition_pocket\":" << c.disposition_pocket << '}';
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
        } else {
            write_cast_payload( os, p );
        }
    }, cmd.payload );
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
        os << ",\"allow_cancel\":" << ( c.allow_cancel ? "true" : "false" ) << ",\"options\":[";
        for( std::size_t i = 0; i < c.options.size(); ++i ) {
            if( i > 0 ) {
                os << ',';
            }
            os << "{\"id\":";
            write_escaped( os, c.options[i].id );
            os << ",\"label\":";
            write_escaped( os, c.options[i].label );
            os << ",\"enabled\":" << ( c.options[i].enabled ? "true" : "false" ) << '}';
        }
        os << "]}";
    }
    os << '}';
    return os.str();
}

} // namespace ccb::protocol
