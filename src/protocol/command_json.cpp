#include "protocol/command.h"
#include "protocol/command_json_detail.h"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <limits>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace ccb::protocol
{
namespace json_detail
{

const JsonVal *find_field( const JsonObject &obj, const std::string &key )
{
    for( const auto &kv : obj ) {
        if( kv.first == key ) {
            return &kv.second;
        }
    }
    return nullptr;
}

class JsonParser
{
    public:
        explicit JsonParser( const std::string &src ) : s_( src ) {}

        bool parse( JsonVal &out, std::string &err ) {
            skip_ws();
            if( !parse_value( out, err ) ) {
                return false;
            }
            skip_ws();
            if( pos_ != s_.size() ) {
                err = "unexpected trailing characters";
                return false;
            }
            return true;
        }

    private:
        const std::string &s_;
        std::size_t pos_ = 0;

        void skip_ws() noexcept {
            while( pos_ < s_.size() &&
                   std::isspace( static_cast<unsigned char>( s_[pos_] ) ) != 0 ) {
                ++pos_;
            }
        }

        bool consume( const char c ) noexcept {
            skip_ws();
            if( pos_ < s_.size() && s_[pos_] == c ) {
                ++pos_;
                return true;
            }
            return false;
        }

        bool parse_value( JsonVal &out, std::string &err ) {
            skip_ws();
            if( pos_ >= s_.size() ) {
                err = "unexpected end of json";
                return false;
            }
            const char c = s_[pos_];
            if( c == '{' ) {
                return parse_object( out, err );
            }
            if( c == '[' ) {
                return parse_array( out, err );
            }
            if( c == '"' ) {
                std::string str;
                if( !parse_string( str, err ) ) {
                    return false;
                }
                out.data = std::move( str );
                return true;
            }
            if( c == 't' && s_.compare( pos_, 4, "true" ) == 0 ) {
                pos_ += 4;
                out.data = true;
                return true;
            }
            if( c == 'f' && s_.compare( pos_, 5, "false" ) == 0 ) {
                pos_ += 5;
                out.data = false;
                return true;
            }
            if( c == 'n' && s_.compare( pos_, 4, "null" ) == 0 ) {
                pos_ += 4;
                out.data = std::monostate{};
                return true;
            }
            return parse_number( out, err );
        }

        bool parse_string( std::string &out, std::string &err ) {
            if( s_[pos_] != '"' ) {
                err = "expected string";
                return false;
            }
            ++pos_;
            while( pos_ < s_.size() ) {
                const char c = s_[pos_++];
                if( c == '"' ) {
                    return true;
                }
                if( c != '\\' ) {
                    out.push_back( c );
                    continue;
                }
                if( pos_ >= s_.size() ) {
                    err = "unterminated escape";
                    return false;
                }
                const char esc = s_[pos_++];
                switch( esc ) {
                    case '"':
                    case '\\':
                    case '/':
                        out.push_back( esc );
                        break;
                    case 'n':
                        out.push_back( '\n' );
                        break;
                    case 'r':
                        out.push_back( '\r' );
                        break;
                    case 't':
                        out.push_back( '\t' );
                        break;
                    default:
                        err = "unsupported string escape";
                        return false;
                }
            }
            err = "unterminated string";
            return false;
        }

        bool parse_number( JsonVal &out, std::string &err ) {
            const std::size_t start = pos_;
            if( s_[pos_] == '-' ) {
                ++pos_;
            }
            if( pos_ >= s_.size() || std::isdigit( static_cast<unsigned char>( s_[pos_] ) ) == 0 ) {
                err = "invalid json token";
                return false;
            }
            while( pos_ < s_.size() && std::isdigit( static_cast<unsigned char>( s_[pos_] ) ) != 0 ) {
                ++pos_;
            }
            const std::string token = s_.substr( start, pos_ - start );
            errno = 0;
            char *end = nullptr;
            const long long val = std::strtoll( token.c_str(), &end, 10 );
            if( errno != 0 || end != token.c_str() + token.size() ) {
                err = "integer overflow";
                return false;
            }
            out.data = static_cast<std::int64_t>( val );
            return true;
        }

        bool parse_array( JsonVal &out, std::string &err ) {
            ++pos_;
            JsonArray arr;
            if( consume( ']' ) ) {
                out.data = std::move( arr );
                return true;
            }
            while( true ) {
                JsonVal item;
                if( !parse_value( item, err ) ) {
                    return false;
                }
                arr.push_back( std::move( item ) );
                if( consume( ']' ) ) {
                    out.data = std::move( arr );
                    return true;
                }
                if( !consume( ',' ) ) {
                    err = "expected ',' or ']' in array";
                    return false;
                }
            }
        }

        bool parse_object( JsonVal &out, std::string &err ) {
            ++pos_;
            JsonObject obj;
            if( consume( '}' ) ) {
                out.data = std::move( obj );
                return true;
            }
            while( true ) {
                skip_ws();
                if( pos_ >= s_.size() || s_[pos_] != '"' ) {
                    err = "expected object key";
                    return false;
                }
                std::string key;
                if( !parse_string( key, err ) || !consume( ':' ) ) {
                    if( err.empty() ) {
                        err = "expected ':'";
                    }
                    return false;
                }
                JsonVal val;
                if( !parse_value( val, err ) ) {
                    return false;
                }
                obj.emplace_back( std::move( key ), std::move( val ) );
                if( consume( '}' ) ) {
                    out.data = std::move( obj );
                    return true;
                }
                if( !consume( ',' ) ) {
                    err = "expected ',' or '}' in object";
                    return false;
                }
            }
        }
};

bool read_req_int( const JsonObject &obj, const std::string &key, int &out, std::string &err )
{
    const JsonVal *v = find_field( obj, key );
    const std::int64_t *iv = v != nullptr ? v->as_int() : nullptr;
    if( iv == nullptr || *iv < std::numeric_limits<int>::min() ||
        *iv > std::numeric_limits<int>::max() ) {
        err = "missing or invalid int field: " + key;
        return false;
    }
    out = static_cast<int>( *iv );
    return true;
}

bool read_req_i64( const JsonObject &obj, const std::string &key, std::int64_t &out, std::string &err )
{
    const JsonVal *v = find_field( obj, key );
    const std::int64_t *iv = v != nullptr ? v->as_int() : nullptr;
    if( iv == nullptr ) {
        err = "missing or invalid int64 field: " + key;
        return false;
    }
    out = *iv;
    return true;
}

bool read_req_bool( const JsonObject &obj, const std::string &key, bool &out, std::string &err )
{
    const JsonVal *v = find_field( obj, key );
    const bool *bv = v != nullptr ? v->as_bool() : nullptr;
    if( bv == nullptr ) {
        err = "missing or invalid bool field: " + key;
        return false;
    }
    out = *bv;
    return true;
}

bool read_req_str( const JsonObject &obj, const std::string &key, std::string &out, std::string &err )
{
    const JsonVal *v = find_field( obj, key );
    const std::string *sv = v != nullptr ? v->as_string() : nullptr;
    if( sv == nullptr ) {
        err = "missing or invalid string field: " + key;
        return false;
    }
    out = *sv;
    return true;
}

bool decode_coord( const JsonVal &v, world_coord &out, std::string &err )
{
    const JsonObject *obj = v.as_object();
    if( obj == nullptr ) {
        err = "expected coord object";
        return false;
    }
    return read_req_int( *obj, "x", out.x, err ) &&
           read_req_int( *obj, "y", out.y, err ) &&
           read_req_int( *obj, "z", out.z, err );
}

bool decode_opt_coord( const JsonObject &obj, const std::string &key,
                       std::optional<world_coord> &out, std::string &err )
{
    const JsonVal *v = find_field( obj, key );
    if( v == nullptr || v->is_null() ) {
        out.reset();
        return true;
    }
    world_coord tmp;
    if( !decode_coord( *v, tmp, err ) ) {
        return false;
    }
    out = tmp;
    return true;
}

bool decode_int_array( const JsonVal &v, std::vector<std::int64_t> &out, std::string &err )
{
    const JsonArray *arr = v.as_array();
    if( arr == nullptr ) {
        err = "expected int array";
        return false;
    }
    out.clear();
    out.reserve( arr->size() );
    for( const JsonVal &el : *arr ) {
        const std::int64_t *iv = el.as_int();
        if( iv == nullptr ) {
            err = "non-int array element";
            return false;
        }
        out.push_back( *iv );
    }
    return true;
}

bool read_opt_str( const JsonObject &obj, const std::string &key, std::string &out, std::string &err )
{
    const JsonVal *v = find_field( obj, key );
    if( v == nullptr || v->is_null() ) { return true; }
    if( const std::string *s = v->as_string() ) { out = *s; return true; }
    err = "invalid string field: " + key;
    return false;
}

bool read_opt_int( const JsonObject &obj, const std::string &key, int &out, std::string &err )
{
    const JsonVal *v = find_field( obj, key );
    if( v == nullptr || v->is_null() ) { return true; }
    if( const std::int64_t *n = v->as_int() ) { out = static_cast<int>( *n ); return true; }
    err = "invalid int field: " + key;
    return false;
}

bool read_opt_bool( const JsonObject &obj, const std::string &key, bool &out, std::string &err )
{
    const JsonVal *v = find_field( obj, key );
    if( v == nullptr || v->is_null() ) { return true; }
    if( const bool *b = v->as_bool() ) { out = *b; return true; }
    err = "invalid bool field: " + key;
    return false;
}

bool decode_item_source_ref( const JsonObject &io, ItemSourceRef &out, std::string &err )
{
    const JsonVal *ip = find_field( io, "position" );
    const JsonVal *ipath = find_field( io, "path" );
    if( ip == nullptr || ipath == nullptr ||
        !read_req_str( io, "kind", out.kind, err ) ||
        !decode_coord( *ip, out.position, err ) ||
        !decode_int_array( *ipath, out.path, err ) ||
        !read_req_i64( io, "vehicle", out.vehicle, err ) ||
        !read_req_i64( io, "cargo", out.cargo, err ) ) {
        return false;
    }
    return true;
}

namespace
{

bool parse_entity_kind( const std::string &s, entity_kind &out ) noexcept
{
    if( s == "none" ) {
        out = entity_kind::none;
    } else if( s == "character" ) {
        out = entity_kind::character;
    } else if( s == "monster" ) {
        out = entity_kind::monster;
    } else if( s == "vehicle" ) {
        out = entity_kind::vehicle;
    } else if( s == "item_stack" ) {
        out = entity_kind::item_stack;
    } else if( s == "terrain" ) {
        out = entity_kind::terrain;
    } else if( s == "furniture" ) {
        out = entity_kind::furniture;
    } else if( s == "field" ) {
        out = entity_kind::field;
    } else if( s == "trap" ) {
        out = entity_kind::trap;
    } else {
        return false;
    }
    return true;
}

bool decode_actor( const JsonObject &root, ActorRef &out, std::string &err )
{
    const JsonVal *av = find_field( root, "actor" );
    const JsonObject *aobj = av != nullptr ? av->as_object() : nullptr;
    if( aobj == nullptr ) {
        err = "missing actor object";
        return false;
    }
    std::string kind_s;
    std::int64_t raw = 0;
    std::int64_t gen = 0;
    if( !read_req_str( *aobj, "kind", kind_s, err ) ||
        !read_req_i64( *aobj, "raw_id", raw, err ) ||
        !read_req_i64( *aobj, "control_generation", gen, err ) ) {
        return false;
    }
    entity_kind kind = entity_kind::none;
    if( !parse_entity_kind( kind_s, kind ) || raw < 0 || gen < 0 ) {
        err = "invalid actor fields";
        return false;
    }
    out = ActorRef{
        entity_ref::from_raw( kind, static_cast<std::uint64_t>( raw ) ),
        static_cast<std::uint64_t>( gen )
    };
    return true;
}

bool decode_walk_cmd( const JsonObject &p, WalkMoveCmd &out, std::string &err )
{
    const JsonVal *tv = find_field( p, "theft_vehicles" );
    return read_req_int( p, "dx", out.dx, err ) &&
           read_req_int( p, "dy", out.dy, err ) &&
           read_req_int( p, "dz", out.dz, err ) &&
           read_req_bool( p, "allow_danger", out.allow_danger, err ) &&
           read_req_bool( p, "allow_theft", out.allow_theft, err ) &&
           read_req_bool( p, "allow_swimming", out.allow_swimming, err ) &&
           read_req_bool( p, "allow_dismount", out.allow_dismount, err ) &&
           decode_opt_coord( p, "destination", out.destination, err ) &&
           ( tv != nullptr ? decode_int_array( *tv, out.theft_vehicles, err ) : true );
}

bool decode_pickup_cmd( const JsonObject &p, PickupCmd &out, std::string &err )
{
    if( !read_req_bool( p, "autopickup", out.autopickup, err ) ||
        !read_opt_str( p, "item_id", out.item_id, err ) ||
        !decode_opt_coord( p, "source_pos", out.source_pos, err ) ||
        !read_opt_int( p, "count", out.count, err ) ||
        !read_opt_str( p, "raw_request_json", out.raw_request_json, err ) ) {
        return false;
    }
    const JsonVal *iv = find_field( p, "items" );
    const JsonArray *arr = iv != nullptr ? iv->as_array() : nullptr;
    if( arr == nullptr ) {
        err = "missing pickup items array";
        return false;
    }
    for( const JsonVal &el : *arr ) {
        const JsonObject *io = el.as_object();
        const JsonVal *pv = io != nullptr ? find_field( *io, "pos" ) : nullptr;
        PickupItemEntry entry;
        if( io == nullptr || pv == nullptr ||
            !read_req_i64( *io, "item_uid", entry.item_uid, err ) ||
            !decode_coord( *pv, entry.pos, err ) ||
            !read_req_int( *io, "quantity", entry.quantity, err ) ) {
            return false;
        }
        out.items.push_back( entry );
    }
    return true;
}

bool decode_throw_cmd( const JsonObject &p, ThrowCmd &out, std::string &err )
{
    std::string m_str;
    const JsonVal *ov = find_field( p, "origin" );
    const JsonVal *iv = find_field( p, "item" );
    const JsonObject *io = iv != nullptr ? iv->as_object() : nullptr;
    if( !read_req_str( p, "method", m_str, err ) || ov == nullptr || io == nullptr ||
        !decode_coord( *ov, out.origin, err ) ||
        !decode_opt_coord( p, "target", out.target, err ) ||
        !decode_opt_coord( p, "blind_from", out.blind_from, err ) ||
        !decode_item_source_ref( *io, out.item, err ) ) {
        return false;
    }
    out.method = ( m_str == "sling" ) ? ThrowMethod::sling : ThrowMethod::hand;
    const JsonVal *da = find_field( p, "disposition_action" );
    if( da != nullptr && !da->is_null() ) {
        if( da->as_string() == nullptr ) {
            err = "invalid disposition_action";
            return false;
        }
        out.disposition_action = *da->as_string();
    }
    return read_req_i64( p, "wielded", out.wielded, err ) &&
           read_req_i64( p, "peek_request", out.peek_request, err ) &&
           read_req_bool( p, "allow_theft", out.allow_theft, err ) &&
           read_req_i64( p, "disposition_container", out.disposition_container, err ) &&
           read_req_i64( p, "disposition_pocket", out.disposition_pocket, err ) &&
           read_opt_str( p, "item_id", out.item_id, err );
}

bool decode_spell_list( const JsonObject &p, const std::string &key,
                        std::vector<SpellComponentChoice> &out, std::string &err )
{
    const JsonVal *v = find_field( p, key );
    const JsonArray *arr = v != nullptr ? v->as_array() : nullptr;
    if( arr == nullptr ) {
        err = "missing array: " + key;
        return false;
    }
    for( const JsonVal &el : *arr ) {
        const JsonObject *co = el.as_object();
        SpellComponentChoice item;
        if( co == nullptr ||
            !read_req_str( *co, "type_id", item.type_id, err ) ||
            !read_req_int( *co, "count", item.count, err ) ||
            !read_req_str( *co, "usage_from", item.usage_from, err ) ) {
            return false;
        }
        out.push_back( std::move( item ) );
    }
    return true;
}

bool decode_cast_cmd( const JsonObject &p, CastSpellCmd &out, std::string &err )
{
    return read_req_str( p, "spell_id", out.spell_id, err ) &&
           decode_opt_coord( p, "target", out.target, err ) &&
           decode_spell_list( p, "components", out.components, err ) &&
           decode_spell_list( p, "tools", out.tools, err );
}

bool decode_melee_cmd( const JsonObject &p, MeleeAttackCmd &out, std::string &err )
{
    std::string action_s;
    const JsonVal *ov = find_field( p, "origin" );
    const JsonVal *tv = find_field( p, "target" );
    if( !read_req_str( p, "action", action_s, err ) || ov == nullptr || tv == nullptr ||
        !decode_coord( *ov, out.origin, err ) ||
        !decode_coord( *tv, out.target, err ) ||
        !read_req_str( p, "technique", out.technique, err ) ||
        !read_req_bool( p, "allow_collateral", out.allow_collateral, err ) ) {
        return false;
    }
    if( action_s == "strike" ) {
        out.action = MeleeActionKind::strike;
    } else if( action_s == "reach" ) {
        out.action = MeleeActionKind::reach;
    } else if( action_s == "technique" ) {
        out.action = MeleeActionKind::technique;
    } else {
        err = "unknown melee action";
        return false;
    }
    return true;
}

bool decode_firearm_cmd( const JsonObject &p, FirearmActionCmd &out, std::string &err )
{
    std::int64_t bionic_i64 = 0;
    const JsonVal *ov = find_field( p, "origin" );
    const JsonVal *tv = find_field( p, "target" );
    if( !read_req_str( p, "action", out.action, err ) ||
        !read_req_i64( p, "weapon", out.weapon, err ) ||
        !read_req_i64( p, "bionic", bionic_i64, err ) || bionic_i64 < 0 ||
        bionic_i64 > std::numeric_limits<std::uint32_t>::max() ||
        !read_req_i64( p, "request", out.request, err ) ||
        !read_req_str( p, "mode", out.mode, err ) ||
        !read_req_int( p, "burst_rounds", out.burst_rounds, err ) ||
        ov == nullptr || tv == nullptr ||
        !decode_coord( *ov, out.origin, err ) ||
        !decode_coord( *tv, out.target, err ) ) {
        return false;
    }
    out.bionic = static_cast<std::uint32_t>( bionic_i64 );
    const JsonVal *av = find_field( p, "ammo" );
    if( av != nullptr && !av->is_null() ) {
        const JsonObject *ao = av->as_object();
        if( ao == nullptr ) {
            err = "invalid firearm ammo";
            return false;
        }
        ItemSourceRef ammo_ref;
        if( !decode_item_source_ref( *ao, ammo_ref, err ) ) {
            return false;
        }
        out.ammo = std::move( ammo_ref );
    }
    return true;
}

bool decode_choice_spec( const JsonVal &v, ChoiceSpec &out, std::string &err )
{
    const JsonObject *co = v.as_object();
    std::string kstr;
    if( co == nullptr || !read_req_str( *co, "choice_id", out.choice_id, err ) ||
        !read_req_str( *co, "kind", kstr, err ) ||
        !read_req_str( *co, "prompt_key", out.prompt_key, err ) ||
        !read_req_str( *co, "prompt_fallback", out.prompt_fallback, err ) ||
        !decode_opt_coord( *co, "suggested_target", out.suggested_target, err ) ||
        !read_req_bool( *co, "allow_cancel", out.allow_cancel, err ) ) {
        return false;
    }
    if( kstr == "confirm" ) {
        out.kind = ChoiceKind::confirm;
    } else if( kstr == "select_one" ) {
        out.kind = ChoiceKind::select_one;
    } else if( kstr == "select_many" ) {
        out.kind = ChoiceKind::select_many;
    } else if( kstr == "target_coord" ) {
        out.kind = ChoiceKind::target_coord;
    } else if( kstr == "integer_input" ) {
        out.kind = ChoiceKind::integer_input;
    } else if( kstr == "text_input" ) {
        out.kind = ChoiceKind::text_input;
    } else {
        err = "unknown choice kind";
        return false;
    }
    const JsonVal *ov = find_field( *co, "options" );
    const JsonArray *arr = ov != nullptr ? ov->as_array() : nullptr;
    if( arr == nullptr ) {
        err = "missing choice options";
        return false;
    }
    for( const JsonVal &el : *arr ) {
        const JsonObject *oo = el.as_object();
        ChoiceOption opt;
        if( oo == nullptr || !read_req_str( *oo, "id", opt.id, err ) ||
            !read_req_str( *oo, "label", opt.label, err ) ||
            !read_req_bool( *oo, "enabled", opt.enabled, err ) ) {
            return false;
        }
        out.options.push_back( std::move( opt ) );
    }
    return true;
}

} // namespace
} // namespace json_detail

using namespace json_detail;

std::optional<WorldCommand> world_command_from_json( const std::string &json, std::string *error )
{
    std::string err;
    JsonVal root_val;
    JsonParser parser( json );
    const JsonObject *root = parser.parse( root_val, err ) ? root_val.as_object() : nullptr;
    if( root == nullptr ) {
        if( error != nullptr ) {
            *error = err.empty() ? "expected root json object" : err;
        }
        return std::nullopt;
    }
    WorldCommand cmd;
    std::int64_t seq = 0;
    std::string auth_s;
    std::string kind_s;
    const JsonVal *pv = find_field( *root, "payload" );
    const JsonObject *pobj = pv != nullptr ? pv->as_object() : nullptr;
    if( !read_req_i64( *root, "sequence", seq, err ) || seq < 0 ||
        !read_req_str( *root, "authority", auth_s, err ) ||
        !read_req_str( *root, "kind", kind_s, err ) ||
        !decode_actor( *root, cmd.actor, err ) || pobj == nullptr ) {
        if( error != nullptr ) {
            *error = err.empty() ? "invalid command envelope" : err;
        }
        return std::nullopt;
    }
    cmd.sequence = static_cast<std::uint64_t>( seq );
    if( auth_s == "player" ) {
        cmd.authority = command_authority::player;
    } else if( auth_s == "zeus_gm" ) {
        cmd.authority = command_authority::zeus_gm;
    } else if( auth_s == "script_director" ) {
        cmd.authority = command_authority::script_director;
    } else if( auth_s == "dev_mcp" ) {
        cmd.authority = command_authority::dev_mcp;
    } else {
        if( error != nullptr ) {
            *error = "unknown authority";
        }
        return std::nullopt;
    }
    bool ok = false;
    if( kind_s == "walk_move" ) {
        WalkMoveCmd p;
        ok = decode_walk_cmd( *pobj, p, err );
        cmd.payload = std::move( p );
    } else if( kind_s == "pickup" ) {
        PickupCmd p;
        ok = decode_pickup_cmd( *pobj, p, err );
        cmd.payload = std::move( p );
    } else if( kind_s == "throw" ) {
        ThrowCmd p;
        ok = decode_throw_cmd( *pobj, p, err );
        cmd.payload = std::move( p );
    } else if( kind_s == "cast_spell" ) {
        CastSpellCmd p;
        ok = decode_cast_cmd( *pobj, p, err );
        cmd.payload = std::move( p );
    } else if( kind_s == "melee_attack" ) {
        MeleeAttackCmd p;
        ok = decode_melee_cmd( *pobj, p, err );
        cmd.payload = std::move( p );
    } else if( kind_s == "firearm_action" ) {
        FirearmActionCmd p;
        ok = decode_firearm_cmd( *pobj, p, err );
        cmd.payload = std::move( p );
    } else {
        ok = decode_extended_payload( kind_s, *pobj, cmd.payload, err );
    }
    if( ok ) {
        ok = decode_choice_answers( *root, cmd.choices, err );
    }
    if( !ok ) {
        if( error != nullptr ) {
            *error = err;
        }
        return std::nullopt;
    }
    return cmd;
}

std::optional<CommandResult> command_result_from_json( const std::string &json, std::string *error )
{
    std::string err;
    JsonVal root_val;
    JsonParser parser( json );
    const JsonObject *root = parser.parse( root_val, err ) ? root_val.as_object() : nullptr;
    if( root == nullptr ) {
        if( error != nullptr ) {
            *error = err.empty() ? "expected root json object" : err;
        }
        return std::nullopt;
    }
    CommandResult res;
    std::string st_s;
    if( !read_req_str( *root, "status", st_s, err ) ||
        !read_req_str( *root, "reason_code", res.reason_code, err ) ||
        !read_req_str( *root, "detail", res.detail, err ) ||
        !read_req_i64( *root, "moves_spent", res.moves_spent, err ) ) {
        if( error != nullptr ) {
            *error = err;
        }
        return std::nullopt;
    }
    if( st_s == "applied" ) {
        res.status = CommandStatus::applied;
    } else if( st_s == "rejected" ) {
        res.status = CommandStatus::rejected;
    } else if( st_s == "need_choice" ) {
        res.status = CommandStatus::need_choice;
    } else {
        if( error != nullptr ) {
            *error = "unknown result status";
        }
        return std::nullopt;
    }
    const JsonVal *cv = find_field( *root, "choice" );
    if( cv != nullptr && !cv->is_null() ) {
        ChoiceSpec spec;
        if( !decode_choice_spec( *cv, spec, err ) ) {
            if( error != nullptr ) {
                *error = err;
            }
            return std::nullopt;
        }
        res.choice = std::move( spec );
    }
    return res;
}

} // namespace ccb::protocol
