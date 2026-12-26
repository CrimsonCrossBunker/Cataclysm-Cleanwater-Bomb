#include "protocol/command_json_detail.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ccb::protocol::json_detail
{
namespace
{

bool decode_opt_source( const JsonObject &p, const std::string &key,
                        std::optional<ItemSourceRef> &out, std::string &err )
{
    const JsonVal *v = find_field( p, key );
    if( v == nullptr || v->is_null() ) {
        return true;
    }
    const JsonObject *so = v->as_object();
    ItemSourceRef ref;
    if( so == nullptr || !decode_item_source_ref( *so, ref, err ) ) {
        return false;
    }
    out = std::move( ref );
    return true;
}

bool decode_item_payload( const std::string &kind_s, const JsonObject &p,
                          WorldCommandPayload &out, std::string &err, bool &matched )
{
    matched = true;
    if( kind_s == "drop_item" ) {
        DropItemCmd c;
        const bool ok = read_opt_str( p, "item_id", c.item_id, err ) &&
                        read_opt_int( p, "count", c.count, err ) &&
                        decode_opt_source( p, "source", c.source, err );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "equip_item" ) {
        EquipItemCmd c;
        const bool ok = read_opt_str( p, "item_id", c.item_id, err ) &&
                        read_opt_bool( p, "wear", c.wear, err ) &&
                        read_opt_str( p, "raw_intent_json", c.raw_intent_json, err ) &&
                        decode_opt_source( p, "source", c.source, err );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "wield_item" ) {
        WieldItemCmd c;
        const bool ok = read_opt_str( p, "item_id", c.item_id, err ) &&
                        decode_opt_source( p, "source", c.source, err );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "use_item" ) {
        UseItemCmd c;
        const bool ok = read_opt_str( p, "item_id", c.item_id, err ) &&
                        read_opt_str( p, "method", c.method, err ) &&
                        decode_opt_coord( p, "target", c.target, err ) &&
                        decode_opt_source( p, "source", c.source, err ) &&
                        read_opt_bool( p, "allow_theft", c.allow_theft, err ) &&
                        read_opt_bool( p, "allow_wet", c.allow_wet, err );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "craft_recipe" ) {
        CraftRecipeCmd c;
        const bool ok = read_req_str( p, "recipe_id", c.recipe_id, err ) &&
                        read_opt_int( p, "batch", c.batch, err );
        out = std::move( c );
        return ok;
    }
    matched = false;
    return false;
}

} // namespace

bool decode_choice_answers( const JsonObject &root, std::vector<ChoiceAnswer> &out,
                            std::string &err )
{
    const JsonVal *cv = find_field( root, "choices" );
    if( cv == nullptr || cv->is_null() ) {
        return true;
    }
    const JsonArray *arr = cv->as_array();
    if( arr == nullptr ) {
        err = "invalid choices array";
        return false;
    }
    for( const JsonVal &el : *arr ) {
        const JsonObject *ao = el.as_object();
        ChoiceAnswer ans;
        if( ao == nullptr || !read_req_str( *ao, "choice_id", ans.choice_id, err ) ||
            !read_opt_bool( *ao, "cancelled", ans.cancelled, err ) ||
            !read_opt_bool( *ao, "confirmed", ans.confirmed, err ) ||
            !read_opt_str( *ao, "selected_id", ans.selected_id, err ) ||
            !decode_opt_coord( *ao, "target_coord", ans.target_coord, err ) ||
            !read_opt_str( *ao, "text_value", ans.text_value, err ) ) {
            return false;
        }
        if( const JsonVal *si = find_field( *ao, "selected_index" ); si != nullptr && !si->is_null() ) {
            const std::int64_t *n = si->as_int();
            if( n == nullptr ) {
                err = "invalid selected_index";
                return false;
            }
            ans.selected_index = static_cast<int>( *n );
        }
        if( const JsonVal *iv = find_field( *ao, "int_value" ); iv != nullptr && !iv->is_null() ) {
            const std::int64_t *n = iv->as_int();
            if( n == nullptr ) {
                err = "invalid int_value";
                return false;
            }
            ans.int_value = static_cast<int>( *n );
        }
        if( const JsonVal *sis = find_field( *ao, "selected_indices" ); sis != nullptr &&
            !sis->is_null() ) {
            std::vector<std::int64_t> tmp;
            if( !decode_int_array( *sis, tmp, err ) ) {
                return false;
            }
            for( const std::int64_t idx : tmp ) {
                ans.selected_indices.push_back( static_cast<int>( idx ) );
            }
        }
        if( const JsonVal *sitems = find_field( *ao, "selected_items" ); sitems != nullptr &&
            !sitems->is_null() ) {
            const JsonArray *iarr = sitems->as_array();
            if( iarr == nullptr ) {
                err = "invalid selected_items";
                return false;
            }
            for( const JsonVal &sel : *iarr ) {
                const JsonObject *so = sel.as_object();
                ItemSourceRef ref;
                if( so == nullptr || !decode_item_source_ref( *so, ref, err ) ) {
                    return false;
                }
                ans.selected_items.push_back( std::move( ref ) );
            }
        }
        out.push_back( std::move( ans ) );
    }
    return true;
}

bool decode_extended_payload( const std::string &kind_s, const JsonObject &p,
                              WorldCommandPayload &out, std::string &err )
{
    bool matched = false;
    const bool item_ok = decode_item_payload( kind_s, p, out, err, matched );
    if( matched ) {
        return item_ok;
    }
    if( kind_s == "vertical_move" ) {
        VerticalMoveCmd c;
        const bool ok = read_req_int( p, "dz", c.dz, err ) && read_opt_bool( p, "force", c.force, err ) &&
                        read_opt_bool( p, "peeking", c.peeking, err ) &&
                        read_opt_bool( p, "allow_danger", c.allow_danger, err ) &&
                        read_opt_bool( p, "allow_dismount", c.allow_dismount, err ) &&
                        decode_opt_coord( p, "push_direction", c.push_direction, err ) &&
                        decode_opt_coord( p, "destination", c.destination, err );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "dialogue_action" ) {
        DialogueActionCmd c;
        std::int64_t sid = 0;
        const bool ok = read_req_i64( p, "session_id", sid, err ) && sid >= 0 &&
                        read_opt_int( p, "response_index", c.response_index, err ) &&
                        read_req_i64( p, "npc_id", c.npc_id, err ) &&
                        read_opt_bool( p, "start", c.start, err ) &&
                        read_opt_bool( p, "cancel", c.cancel, err );
        c.session_id = static_cast<std::uint64_t>( sid );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "interact_tile" ) {
        InteractTileCmd c;
        const JsonVal *tv = find_field( p, "target" );
        const bool ok = tv != nullptr && decode_coord( *tv, c.target, err ) &&
                        read_opt_str( p, "mode", c.mode, err );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "drive_vehicle" ) {
        DriveVehicleCmd c;
        const bool ok = read_req_str( p, "operation", c.operation, err ) &&
                        read_opt_int( p, "dx", c.dx, err ) && read_opt_int( p, "dy", c.dy, err ) &&
                        read_opt_int( p, "dz", c.dz, err );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "partner_action" ) {
        PartnerActionCmd c;
        const bool ok = read_req_str( p, "operation", c.operation, err ) &&
                        read_opt_str( p, "target_player", c.target_player, err ) &&
                        read_opt_int( p, "target_npc", c.target_npc, err ) &&
                        read_opt_str( p, "raw_request_json", c.raw_request_json, err );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "wait" ) {
        WaitCmd c;
        const bool ok = read_opt_int( p, "moves", c.moves, err );
        out = std::move( c );
        return ok;
    }
    if( kind_s == "inventory_activity" ) {
        InventoryActivityCmd c;
        const bool ok = read_req_str( p, "operation", c.operation, err ) &&
                        read_req_i64( p, "request_seq", c.request_seq, err ) &&
                        read_opt_str( p, "activity_id", c.activity_id, err ) &&
                        read_opt_str( p, "raw_request_json", c.raw_request_json, err );
        out = std::move( c );
        return ok;
    }
    err = "unknown command kind";
    return false;
}

bool decode_choice_spec( const JsonVal &v, ChoiceSpec &out, std::string &err )
{
    const JsonObject *co = v.as_object();
    std::string kstr;
    int def_int = 0;
    if( co == nullptr || !read_req_str( *co, "choice_id", out.choice_id, err ) ||
        !read_req_str( *co, "kind", kstr, err ) ||
        !read_req_str( *co, "prompt_key", out.prompt_key, err ) ||
        !read_req_str( *co, "prompt_fallback", out.prompt_fallback, err ) ||
        !decode_opt_coord( *co, "suggested_target", out.suggested_target, err ) ||
        !read_opt_str( *co, "default_text", out.default_text, err ) ||
        !read_req_bool( *co, "allow_cancel", out.allow_cancel, err ) ) {
        return false;
    }
    if( const JsonVal *di = find_field( *co, "default_int" ); di != nullptr && !di->is_null() ) {
        if( !read_opt_int( *co, "default_int", def_int, err ) ) {
            return false;
        }
        out.default_int = def_int;
    } else {
        out.default_int.reset();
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
    } else if( kstr == "notice" ) {
        out.kind = ChoiceKind::notice;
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
            !read_req_bool( *oo, "enabled", opt.enabled, err ) ||
            !read_opt_str( *oo, "description", opt.description, err ) ||
            !decode_opt_coord( *oo, "location", opt.location, err ) ) {
            return false;
        }
        out.options.push_back( std::move( opt ) );
    }
    return true;
}

} // namespace ccb::protocol::json_detail
