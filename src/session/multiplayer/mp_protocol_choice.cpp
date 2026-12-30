#include "session/multiplayer/mp_protocol.h"

#include <array>
#include <sstream>

#include "domains/systems/json.h"

namespace cata_mp
{
namespace
{
constexpr size_t max_choice_packet_bytes = 8 * 1024 * 1024;

struct choice_kind_entry {
    ccb::protocol::ChoiceKind kind;
    const char *name;
};

constexpr std::array<choice_kind_entry, 7> choice_kind_table = { {
        { ccb::protocol::ChoiceKind::confirm, "confirm" },
        { ccb::protocol::ChoiceKind::select_one, "select_one" },
        { ccb::protocol::ChoiceKind::select_many, "select_many" },
        { ccb::protocol::ChoiceKind::target_coord, "target_coord" },
        { ccb::protocol::ChoiceKind::integer_input, "integer_input" },
        { ccb::protocol::ChoiceKind::text_input, "text_input" },
        { ccb::protocol::ChoiceKind::notice, "notice" }
    }
};

const char *choice_kind_str( ccb::protocol::ChoiceKind kind ) noexcept
{
    for( const choice_kind_entry &entry : choice_kind_table ) {
        if( entry.kind == kind ) {
            return entry.name;
        }
    }
    return "confirm";
}

bool parse_choice_kind( const std::string &s, ccb::protocol::ChoiceKind &out ) noexcept
{
    for( const choice_kind_entry &entry : choice_kind_table ) {
        if( s == entry.name ) {
            out = entry.kind;
            return true;
        }
    }
    return false;
}

void write_opt_int( JsonOut &out, const std::string &member, const std::optional<int> &val )
{
    out.member( member );
    if( val ) {
        out.write( *val );
    } else {
        out.write_null();
    }
}

void read_opt_int_member( const TextJsonObject &obj, const std::string &name,
                          std::optional<int> &out )
{
    out.reset();
    if( obj.has_member( name ) && !obj.has_null( name ) ) {
        out = obj.get_int( name );
    }
}

void write_opt_coord( JsonOut &out, const std::string &member,
                      const std::optional<ccb::protocol::world_coord> &coord )
{
    out.member( member );
    if( coord ) {
        out.write_tripoint_array( coord->x, coord->y, coord->z );
    } else {
        out.write_null();
    }
}

bool read_coord_value( const TextJsonValue &val, ccb::protocol::world_coord &coord )
{
    if( val.test_array() ) {
        TextJsonArray arr = val.get_array();
        if( arr.size() != 3 ) {
            return false;
        }
        coord.x = arr.get_int( 0 );
        coord.y = arr.get_int( 1 );
        coord.z = arr.get_int( 2 );
        return true;
    }
    if( val.test_object() ) {
        TextJsonObject obj = val.get_object();
        obj.allow_omitted_members();
        coord.x = obj.get_int( "x" );
        coord.y = obj.get_int( "y" );
        coord.z = obj.get_int( "z" );
        return true;
    }
    return false;
}

bool read_opt_coord_member( const TextJsonObject &obj, const std::string &name,
                            std::optional<ccb::protocol::world_coord> &out )
{
    out.reset();
    if( !obj.has_member( name ) || obj.has_null( name ) ) {
        return true;
    }
    ccb::protocol::world_coord coord;
    if( !read_coord_value( obj.get_member( name ), coord ) ) {
        return false;
    }
    out = coord;
    return true;
}

void write_item_source_ref( JsonOut &out, const ccb::protocol::ItemSourceRef &src )
{
    out.start_object();
    out.member( "kind", src.kind );
    out.member( "position" );
    out.write_tripoint_array( src.position.x, src.position.y, src.position.z );
    out.member( "path" );
    out.start_array();
    for( const std::int64_t step : src.path ) {
        out.write( step );
    }
    out.end_array();
    out.member( "vehicle", src.vehicle );
    out.member( "cargo", src.cargo );
    out.end_object();
}

bool read_item_source_ref( TextJsonObject &obj, ccb::protocol::ItemSourceRef &src )
{
    obj.allow_omitted_members();
    src.kind = obj.get_string( "kind" );
    if( !obj.has_member( "position" ) ||
        !read_coord_value( obj.get_member( "position" ), src.position ) ) {
        return false;
    }
    src.path.clear();
    if( obj.has_array( "path" ) ) {
        for( const TextJsonValue entry : obj.get_array( "path" ) ) {
            std::int64_t step = 0;
            if( !entry.read( step, true ) ) {
                return false;
            }
            src.path.push_back( step );
        }
    }
    src.vehicle = 0;
    obj.read( "vehicle", src.vehicle, true );
    src.cargo = 0;
    obj.read( "cargo", src.cargo, true );
    return true;
}
} // namespace

std::string serialize_choice_request( uint64_t request_seq, const ccb::protocol::ChoiceSpec &spec )
{
    std::string out;
    JsonOut writer( out );
    writer.start_object();
    writer.member( "type", "choice_request" );
    writer.member( "request_seq", request_seq );
    writer.member( "choice_id", spec.choice_id );
    writer.member( "kind", choice_kind_str( spec.kind ) );
    writer.member( "prompt_key", spec.prompt_key );
    writer.member( "prompt_fallback", spec.prompt_fallback );
    writer.member( "allow_cancel", spec.allow_cancel );
    write_opt_coord( writer, "suggested_target", spec.suggested_target );
    write_opt_int( writer, "default_int", spec.default_int );
    writer.member( "default_text", spec.default_text );
    writer.member( "options" );
    writer.start_array();
    for( const ccb::protocol::ChoiceOption &opt : spec.options ) {
        writer.start_object();
        writer.member( "id", opt.id );
        writer.member( "label", opt.label );
        writer.member( "enabled", opt.enabled );
        writer.member( "description", opt.description );
        write_opt_coord( writer, "location", opt.location );
        writer.end_object();
    }
    writer.end_array();
    writer.end_object();
    return out;
}

bool deserialize_choice_request( const std::string &wire, uint64_t &request_seq,
                                 ccb::protocol::ChoiceSpec &spec )
{
    if( wire.empty() || wire.size() > max_choice_packet_bytes ) {
        return false;
    }
    try {
        std::istringstream input( wire );
        TextJsonIn reader( input );
        TextJsonObject obj = reader.get_object();
        obj.allow_omitted_members();
        if( !input.eof() || reader.get_ate_separator() ) {
            return false;
        }
        if( obj.get_string( "type" ) != "choice_request" ) {
            return false;
        }
        spec = {};
        if( !obj.read( "request_seq", request_seq, true ) ) {
            return false;
        }
        spec.choice_id = obj.get_string( "choice_id" );
        if( !parse_choice_kind( obj.get_string( "kind" ), spec.kind ) ) {
            return false;
        }
        spec.prompt_key = obj.get_string( "prompt_key", "" );
        spec.prompt_fallback = obj.get_string( "prompt_fallback", "" );
        spec.allow_cancel = obj.get_bool( "allow_cancel", true );
        if( !read_opt_coord_member( obj, "suggested_target", spec.suggested_target ) ) {
            return false;
        }
        read_opt_int_member( obj, "default_int", spec.default_int );
        spec.default_text = obj.get_string( "default_text", "" );
        if( obj.has_array( "options" ) ) {
            for( const TextJsonValue entry : obj.get_array( "options" ) ) {
                TextJsonObject opt_obj = entry.get_object();
                opt_obj.allow_omitted_members();
                ccb::protocol::ChoiceOption opt;
                opt.id = opt_obj.get_string( "id" );
                opt.label = opt_obj.get_string( "label" );
                opt.enabled = opt_obj.get_bool( "enabled", true );
                opt.description = opt_obj.get_string( "description", "" );
                if( !read_opt_coord_member( opt_obj, "location", opt.location ) ) {
                    return false;
                }
                spec.options.push_back( std::move( opt ) );
            }
        }
        return true;
    } catch( const JsonError & ) {
        return false;
    }
}

std::string serialize_choice_response( uint64_t request_seq,
                                       const ccb::protocol::ChoiceAnswer &answer )
{
    std::string out;
    JsonOut writer( out );
    writer.start_object();
    writer.member( "type", "choice_response" );
    writer.member( "request_seq", request_seq );
    writer.member( "choice_id", answer.choice_id );
    writer.member( "cancelled", answer.cancelled );
    writer.member( "confirmed", answer.confirmed );
    write_opt_int( writer, "selected_index", answer.selected_index );
    writer.member( "selected_id", answer.selected_id );
    writer.member( "selected_indices" );
    writer.start_array();
    for( const int idx : answer.selected_indices ) {
        writer.write( idx );
    }
    writer.end_array();
    write_opt_coord( writer, "target_coord", answer.target_coord );
    write_opt_int( writer, "int_value", answer.int_value );
    writer.member( "text_value", answer.text_value );
    writer.member( "selected_items" );
    writer.start_array();
    for( const ccb::protocol::ItemSourceRef &item : answer.selected_items ) {
        write_item_source_ref( writer, item );
    }
    writer.end_array();
    writer.end_object();
    return out;
}

bool deserialize_choice_response( const std::string &wire, uint64_t &request_seq,
                                  ccb::protocol::ChoiceAnswer &answer )
{
    if( wire.empty() || wire.size() > max_choice_packet_bytes ) {
        return false;
    }
    try {
        std::istringstream input( wire );
        TextJsonIn reader( input );
        TextJsonObject obj = reader.get_object();
        obj.allow_omitted_members();
        if( !input.eof() || reader.get_ate_separator() ) {
            return false;
        }
        if( obj.get_string( "type" ) != "choice_response" ) {
            return false;
        }
        answer = {};
        if( !obj.read( "request_seq", request_seq, true ) ) {
            return false;
        }
        answer.choice_id = obj.get_string( "choice_id" );
        answer.cancelled = obj.get_bool( "cancelled", false );
        answer.confirmed = obj.get_bool( "confirmed", false );
        read_opt_int_member( obj, "selected_index", answer.selected_index );
        answer.selected_id = obj.get_string( "selected_id", "" );
        if( obj.has_array( "selected_indices" ) ) {
            for( const TextJsonValue entry : obj.get_array( "selected_indices" ) ) {
                answer.selected_indices.push_back( entry.get_int() );
            }
        }
        if( !read_opt_coord_member( obj, "target_coord", answer.target_coord ) ) {
            return false;
        }
        read_opt_int_member( obj, "int_value", answer.int_value );
        answer.text_value = obj.get_string( "text_value", "" );
        if( obj.has_array( "selected_items" ) ) {
            for( const TextJsonValue entry : obj.get_array( "selected_items" ) ) {
                TextJsonObject item_obj = entry.get_object();
                ccb::protocol::ItemSourceRef item;
                if( !read_item_source_ref( item_obj, item ) ) {
                    return false;
                }
                answer.selected_items.push_back( std::move( item ) );
            }
        }
        return true;
    } catch( const JsonError & ) {
        return false;
    }
}
} // namespace cata_mp
