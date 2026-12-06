#include "domains/savegame/savegame_internal.h"

#include <list>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "domains/systems/debug.h"
#include "domains/systems/flat_set.h"
#include "domains/items/inventory.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/type_id.h"

void item_contents::serialize( JsonOut &json ) const
{
    if( !contents.empty() || !get_ablative_pockets().empty() || !additional_pockets.empty() ) {
        json.start_object();

        json.member( "contents", contents );
        json.member( "additional_pockets", additional_pockets );

        json.end_object();
    }
}

void item_contents::deserialize( const JsonObject &data, item_load_context context )
{
    data.allow_omitted_members();
    if( context == item_load_context::current_state ) {
        contents.clear();
        for( JsonObject entry : data.get_array( "contents" ) ) {
            contents.emplace_back();
            contents.back().deserialize( entry, context );
        }
        additional_pockets.clear();
        for( JsonObject entry : data.get_array( "additional_pockets" ) ) {
            additional_pockets.emplace_back( item::from_current_state( entry ) );
        }
    } else {
        data.read( "contents", contents );
        data.read( "additional_pockets", additional_pockets );
    }

}

void item_pocket::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "pocket_type", data->type );
    json.member( "contents", contents );
    json.member( "_sealed", _sealed );
    json.member( "no_rigid", no_rigid );
    if( !this->settings.is_null() ) {
        json.member( "favorite_settings", this->settings );
    }
    json.end_object();
}

void item_pocket::deserialize( const JsonObject &data, item_load_context context )
{
    data.allow_omitted_members();
    if( context == item_load_context::current_state ) {
        contents.clear();
        for( JsonObject entry : data.get_array( "contents" ) ) {
            contents.emplace_back( item::from_current_state( entry ) );
        }
    } else {
        data.read( "contents", contents );
        ccb::internal::savegame_split::split_loaded_stackable_container_contents( contents );
    }
    int saved_type_int;
    data.read( "pocket_type", saved_type_int );
    _saved_type = static_cast<pocket_type>( saved_type_int );
    data.read( "_sealed", _sealed );
    _saved_sealed = _sealed;
    data.read( "no_rigid", no_rigid );
    if( data.has_member( "favorite_settings" ) ) {
        data.read( "favorite_settings", this->settings );
    } else {
        this->settings.clear();
    }
}

void item_pocket::favorite_settings::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "name", preset_name );
    json.member( "priority", priority_rating );
    json.member( "item_whitelist", item_whitelist );
    json.member( "item_blacklist", item_blacklist );
    json.member( "category_whitelist", category_whitelist );
    json.member( "category_blacklist", category_blacklist );
    json.member( "collapsed", collapsed );
    json.member( "disabled", disabled );
    json.member( "unload", unload );
    json.member( "player_edited", player_edited );
    json.end_object();
}

static cata::flat_set<itype_id> migrate_ids( const cata::flat_set<itype_id> &list )
{
    cata::flat_set<itype_id> new_list;
    for( const itype_id &it : list ) {
        new_list.insert( item_controller->migrate_id( it ) );
    }
    return new_list;
}

void item_pocket::favorite_settings::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    if( data.has_member( "name" ) ) {
        data.read( "name", preset_name );
    }
    data.read( "priority", priority_rating );
    data.read( "item_whitelist", item_whitelist );
    data.read( "item_blacklist", item_blacklist );
    item_whitelist = migrate_ids( item_whitelist );
    item_blacklist = migrate_ids( item_blacklist );
    data.read( "category_whitelist", category_whitelist );
    data.read( "category_blacklist", category_blacklist );
    if( data.has_member( "collapsed" ) ) {
        data.read( "collapsed", collapsed );
    }
    if( data.has_member( "disabled" ) ) {
        data.read( "disabled", disabled );
    }
    if( data.has_member( "unload" ) ) {
        data.read( "unload", unload );
    }
    if( data.has_member( "player_edited" ) ) {
        data.read( "player_edited", player_edited );
    } else {
        player_edited = true;
    }
}

void pocket_data::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    load( data );
}

void sealable_data::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    load( data );
}

void pocket_noise::deserialize( const JsonObject &data )
{
    data.allow_omitted_members();
    load( data );
}

////////////////////////////////////////////////////////////////////////////////////////////////////
///// inventory.h
/*
 * Save invlet cache
 */
void inventory::json_save_invcache( JsonOut &json ) const
{
    json.start_array();
    for( const auto &elem : invlet_cache.get_invlets_by_id() ) {
        json.start_object();
        json.member( elem.first.str() );
        json.start_array();
        for( const char &_sym : elem.second ) {
            json.write( static_cast<int>( _sym ) );
        }
        json.end_array();
        json.end_object();
    }
    json.end_array();
}

/*
 * Invlet cache: player specific, thus not wrapped in inventory::json_load/save
 */
void inventory::json_load_invcache( const JsonValue &jsin )
{
    try {
        std::unordered_map<itype_id, std::string> map;
        for( JsonObject jo : jsin.get_array() ) {
            jo.allow_omitted_members();
            for( const JsonMember member : jo ) {
                std::string invlets;
                for( const int i : member.get_array() ) {
                    invlets.push_back( i );
                }
                map[itype_id( member.name() )] = invlets;
            }
        }
        invlet_cache = invlet_favorites{ map };
    } catch( const JsonError &jsonerr ) {
        debugmsg( "bad invcache json:\n%s", jsonerr.c_str() );
    }
}

/*
 * save all items. Just this->items, invlet cache saved separately
 */
void inventory::json_save_items( JsonOut &json ) const
{
    json.start_array();
    for( const auto &elem : items ) {
        for( const item &elem_stack_iter : elem ) {
            elem_stack_iter.serialize( json );
        }
    }
    json.end_array();
}

void inventory::load_current_items( const JsonArray &data )
{
    // Do not restack current identities or run old-save migrations.
    clear();
    for( JsonObject entry : data ) {
        items.emplace_back();
        items.back().emplace_back( item::from_current_state( entry ) );
    }
}

void inventory::json_load_items( const JsonArray &ja )
{
    std::vector<item> batch;
    batch.reserve( ja.size() );
    for( JsonObject jo : ja ) {
        item tmp;
        tmp.deserialize( jo );
        batch.emplace_back( std::move( tmp ) );
    }
    ccb::internal::savegame_split::split_loaded_stackable_container_contents( batch );
    add_items_bulk( std::move( batch ), true, false );
}
