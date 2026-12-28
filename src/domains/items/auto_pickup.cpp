#include "domains/items/auto_pickup.h"

#include "domains/systems/enums.h"
#include <algorithm>
#include <functional>
#include <initializer_list>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/systems/cata_path.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/recipe_tracking.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/savegame/async_save_writer.h"
#include "domains/systems/filesystem.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/game/init.h"
#include "item.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/items/material.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/path_info.h"
#include "domains/map/point.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/game/worldfactory.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"

namespace ccb::domains::registries
{
struct auto_pickup_settings_state {
    auto_pickup::player_settings settings;
};
} // namespace ccb::domains::registries

using namespace auto_pickup;

static const ammotype ammo_battery( "battery" );

static bool check_special_rule( const std::map<material_id, int> &materials,
                                std::string_view rule );

auto_pickup::player_settings &get_auto_pickup()
{
    return DynamicDataLoader::get_instance()
           .persistent_domain_state<ccb::domains::registries::auto_pickup_settings_state>()
           .settings;
}

/**
 * The function will return `true` if the user has set all limits to a value of 0.
 * @param pickup_item item to check.
 * @return `true` if given item's weight and volume is within auto pickup user configured limits.
 */
static bool within_autopickup_limits( const item *pickup_item, const options_manager *const opts )
{
    bool valid_item = !pickup_item->has_any_flag( cata::flat_set<flag_id> { flag_ZERO_WEIGHT, flag_NO_DROP } );

    const options_manager *const effective_opts = opts != nullptr ? opts :
            DynamicDataLoader::get_instance().options();
    const int weight_limit = effective_opts != nullptr ?
                             effective_opts->get_option( "AUTO_PICKUP_WEIGHT_LIMIT" ).value_as<int>() : 0;
    const int volume_limit = effective_opts != nullptr ?
                             effective_opts->get_option( "AUTO_PICKUP_VOLUME_LIMIT" ).value_as<int>() : 0;

    bool valid_volume = pickup_item->volume() <= volume_limit * 50_ml;
    bool valid_weight = pickup_item->weight() <= weight_limit * 50_gram;

    return valid_item && ( volume_limit <= 0 || valid_volume ) && ( weight_limit <= 0 || valid_weight );
}

/**
 * @param pickup_item item to get the auto pickup rule for.
 * @return `rule_state` associated with the given item.
 */
static rule_state get_autopickup_rule( const item *pickup_item )
{
    return get_auto_pickup().check_item( *pickup_item );
}

/**
 * Drop all items from the given container that match special auto pickup rules.
 * The items will be removed from the container and dropped in the designated location.
 *
 * @param from container to drop items from.
 * @param where location on the map to drop items to.
 */
static void empty_autopickup_target( map &here, item *what, tripoint_bub_ms where )
{
    bool is_rigid = ccb::domains::items::all_pockets_rigid( *( what ) );
    for( item *entry : what->all_items_top() ) {
        const rule_state ap_rule = get_autopickup_rule( entry );
        // rigid containers want to keep as much items as possible so drop only blacklisted items
        // non-rigid containers want to drop as much items as possible so keep only whitelisted items
        if( is_rigid ? ap_rule == rule_state::BLACKLISTED : ap_rule != rule_state::WHITELISTED ) {
            // drop the items on the same tile the container is on
            here.add_item( where, what->remove_item( *entry ) );
        }
    }
}

static void record_planned_tracked_item( temp_crafting_inventory *tracked_inv,
        const item &picked, const int qty )
{
    if( tracked_inv == nullptr ) {
        return;
    }
    item planned( picked );
    if( planned.count_by_charges() && qty > 0 ) {
        planned.charges = qty;
    }
    tracked_inv->add_item_copy( planned );
}

static void maybe_collapse_autopickup_container(
    const item_location &from, item *container_item, const options_manager *opts,
    bool pick_all_items, bool force_pick_container, bool any_whitelisted,
    std::vector<std::pair<item_location, int>> &result )
{
    if( !( pick_all_items || force_pick_container ) ) {
        return;
    }
    const rule_state pickup_state = get_autopickup_rule( container_item );
    if( pickup_state == rule_state::BLACKLISTED || !any_whitelisted ||
        ( container_item->is_corpse() && pickup_state != rule_state::WHITELISTED ) ) {
        return;
    }
    bool all_batteries = true;
    const bool powered_container =
        ccb::domains::items::ammo_capacity( *container_item, ammo_battery );
    if( powered_container ) {
        all_batteries = std::all_of( result.begin(), result.end(),
        []( const std::pair<item_location, int> &entry ) {
            return ccb::domains::items::is_battery( *entry.first.get_item() );
        } );
    }
    const bool batteries_from_tool = powered_container && all_batteries;
    if( within_autopickup_limits( container_item, opts ) && !batteries_from_tool ) {
        result.clear();
        result.emplace_back( from, 0 );
    } else if( force_pick_container ) {
        result.clear();
    }
}

static std::vector<std::pair<item_location, int>> get_autopickup_items(
            map &here, item_location &from, const bool include_rules,
            Character *const player, temp_crafting_inventory *const tracked_inv )
{
    item *container_item = from.get_item();
    // items sealed in containers should never be unsealed by auto pickup
    bool force_pick_container = ccb::domains::items::any_pockets_sealed( *container_item );
    bool pick_all_items = true;

    std::vector<std::pair<item_location, int>> result;
    // do not auto pickup owned containers or items
    const options_manager *const opts = here.world() != nullptr ? here.world()->options() :
                                        DynamicDataLoader::get_instance().options();
    if( ( opts == nullptr || !opts->get_option( "AUTO_PICKUP_OWNED" ).value_as<bool>() ) &&
        here.world() != nullptr && container_item->is_owned_by( here.world()->player() ) ) {
        return result;
    }
    std::list<item *> contents = container_item->all_items_top();
    result.reserve( contents.size() );

    bool any_whitelisted = false;
    for( item *item_entry : contents ) {
        if( craft_reservation::contains_reserved( here.world(), *item_entry ) ) {
            pick_all_items = false;
            continue;
        }
        const rule_state raw_state = get_autopickup_rule( item_entry );
        const rule_state pickup_state = raw_state == rule_state::BLACKLISTED ?
                                        rule_state::BLACKLISTED :
                                        ( include_rules ? raw_state : rule_state::NONE );
        if( pickup_state == rule_state::WHITELISTED ) {
            if( !within_autopickup_limits( item_entry, opts ) ) {
                pick_all_items = false;
                continue;
            }
            any_whitelisted = true;
            if( !force_pick_container ) {
                if( item_entry->is_container() ) {
                    empty_autopickup_target( here, item_entry, from.pos_bub( here ) );
                } else if( item_entry->made_of_from_type( phase_id::LIQUID ) ) {
                    force_pick_container = true;
                    break;
                }
                record_planned_tracked_item( tracked_inv, *item_entry, 0 );
                result.emplace_back( item_location( from, item_entry ), 0 );
            }
            continue;
        }
        if( pickup_state != rule_state::BLACKLISTED && !force_pick_container &&
            tracked_inv != nullptr && player != nullptr ) {
            const int tracked_qty = ccb::domains::crafting::tracked_autopickup_quantity(
                                        *player, *tracked_inv, *item_entry );
            if( tracked_qty > 0 ) {
                pick_all_items = false;
                record_planned_tracked_item( tracked_inv, *item_entry, tracked_qty );
                const int it_count = item_entry->count_by_charges() ? tracked_qty : 0;
                result.emplace_back( item_location( from, item_entry ), it_count );
                continue;
            }
        }
        if( !force_pick_container && item_entry->is_container() &&
            !ccb::domains::items::is_container_empty( *item_entry ) ) {
            item_location location( from, item_entry );
            auto result_nested = get_autopickup_items( here, location, include_rules,
                                 player, tracked_inv );
            if( result_nested.size() != 1 || result_nested[0].first != location ) {
                pick_all_items = false;
            }
            result.insert( result.end(), result_nested.begin(), result_nested.end() );
        } else {
            pick_all_items = false;
        }
    }
    if( !contents.empty() ) {
        maybe_collapse_autopickup_container( from, container_item, opts, pick_all_items,
                                             force_pick_container, any_whitelisted, result );
    }
    return result;
}

static drop_locations select_items_on_map(
    map &here, const std::vector<item_stack::iterator> &from,
    const tripoint_bub_ms &location, const bool include_rules )
{
    bool picking_up_itype_id = true;
    itype_id picking_up_last_itype_id = itype_id::NULL_ID();
    drop_locations result;
    const map_cursor map_location = map_cursor( here, location );
    const options_manager *const opts = here.world() != nullptr ? here.world()->options() :
                                        DynamicDataLoader::get_instance().options();
    Character *const player = here.world() != nullptr ? &here.world()->player() : nullptr;
    std::optional<temp_crafting_inventory> tracked_inv;
    if( player != nullptr &&
        ccb::domains::crafting::has_autopickup_tracked_recipes( *player ) ) {
        tracked_inv.emplace();
        tracked_inv->add_all_ref( *player );
    }

    for( const item_stack::iterator &stack : from ) {
        item *item_entry = &*stack;

        if( item_entry->typeId() != picking_up_last_itype_id ) {
            picking_up_itype_id = false;
            picking_up_last_itype_id = item_entry->typeId();
        } else if( !picking_up_itype_id ) {
            continue;
        }

        if( ( opts == nullptr || !opts->get_option( "AUTO_PICKUP_OWNED" ).value_as<bool>() ) &&
            here.world() != nullptr && item_entry->is_owned_by( here.world()->player() ) ) {
            continue;
        }
        if( item_entry->made_of( phase_id::LIQUID ) ) {
            continue;
        }
        if( craft_reservation::contains_reserved( here.world(), *item_entry ) ) {
            continue;
        }
        const rule_state raw_state = get_autopickup_rule( item_entry );
        const rule_state pickup_state = raw_state == rule_state::BLACKLISTED ?
                                        rule_state::BLACKLISTED :
                                        ( include_rules ? raw_state : rule_state::NONE );
        const bool is_container = item_entry->is_container() &&
                                  !ccb::domains::items::empty_container( *item_entry );

        if( pickup_state == rule_state::WHITELISTED ) {
            if( item_entry->is_container() ) {
                empty_autopickup_target( here, item_entry, location );
            }
            if( !within_autopickup_limits( item_entry, opts ) ) {
                continue;
            }
            record_planned_tracked_item( tracked_inv ? &*tracked_inv : nullptr, *item_entry, 0 );
            picking_up_itype_id = true;
            result.emplace_back( item_location( map_location, item_entry ), 0 );
            continue;
        }
        if( pickup_state != rule_state::BLACKLISTED && tracked_inv.has_value() ) {
            const int tracked_qty = ccb::domains::crafting::tracked_autopickup_quantity(
                                        *player, *tracked_inv, *item_entry );
            if( tracked_qty > 0 ) {
                record_planned_tracked_item( &*tracked_inv, *item_entry, tracked_qty );
                const int it_count = item_entry->count_by_charges() ? tracked_qty : 0;
                picking_up_itype_id = true;
                result.emplace_back( item_location( map_location, item_entry ), it_count );
                continue;
            }
        }
        if( is_container || ccb::domains::items::ammo_capacity( *item_entry, ammo_battery ) ) {
            picking_up_itype_id = true;
            item_location container_location( map_location, item_entry );
            for( const auto &add_item : get_autopickup_items(
                     here, container_location, include_rules, player,
                     tracked_inv ? &*tracked_inv : nullptr ) ) {
                result.push_back( add_item );
            }
        } else {
            picking_up_itype_id = false;
        }
    }
    return result;
}

drop_locations auto_pickup::select_items(
    map &here, const std::vector<item_stack::iterator> &from,
    const tripoint_bub_ms &location, const bool include_rules )
{
    return select_items_on_map( here, from, location, include_rules );
}

std::vector<std::string> rule::matching_item_names() const
{
    std::vector<std::string> matches;
    if( sRule.empty() ) {
        return matches;
    }

    for( const itype *e : item_controller->all() ) {
        const std::string sItemName = e->nname( 1 );
        if( !check_special_rule( e->materials, sRule ) && !wildcard_match( sItemName, sRule ) ) {
            continue;
        }
        matches.push_back( sItemName );
    }
    return matches;
}

bool player_settings::has_rule( const item *it )
{
    const std::string &name = it->tname( 1 );
    for( auto_pickup::rule &elem : character_rules ) {
        if( name.length() == elem.sRule.length() && ci_find_substr( name, elem.sRule ) != -1 ) {
            return true;
        }
    }
    return false;
}

void player_settings::add_rule( const item *it, bool include )
{
    character_rules.push_back( rule( it->tname( 1, false ), true, !include ) );
    create_rule( it );
}

void player_settings::remove_rule( const item *it )
{
    const std::string sRule = it->tname( 1, false );
    for( rule_list::iterator candidate = character_rules.begin();
         candidate != character_rules.end(); ++candidate ) {
        if( sRule.length() == candidate->sRule.length() &&
            ci_find_substr( sRule, candidate->sRule ) != -1 ) {
            character_rules.erase( candidate );
            invalidate();
            break;
        }
    }
}

bool player_settings::empty() const
{
    return global_rules.empty() && character_rules.empty();
}

bool check_special_rule( const std::map<material_id, int> &materials, std::string_view rule )
{
    char type = ' ';
    std::vector<std::string> filter;
    if( rule.size() >= 2 && rule[1] == ':' ) {
        type = rule[0];
        filter = string_split( rule.substr( 2 ), ',' );
    }

    if( filter.empty() || materials.empty() ) {
        return false;
    }

    if( type == 'm' ) {
        return std::any_of( materials.begin(),
        materials.end(), [&filter]( const std::pair<material_id, int> &mat ) {
            return std::any_of( filter.begin(), filter.end(), [&mat]( std::string_view search ) {
                return lcmatch( mat.first->name(), search );
            } );
        } );

    } else if( type == 'M' ) {
        return std::all_of( materials.begin(),
        materials.end(), [&filter]( const std::pair<material_id, int> &mat ) {
            return std::any_of( filter.begin(), filter.end(), [&mat]( std::string_view search ) {
                return lcmatch( mat.first->name(), search );
            } );
        } );
    }

    return false;
}

//Special case. Required for NPC harvest auto pickup. Ignores material rules.
void npc_settings::create_rule( const std::string &to_match )
{
    rules.create_rule( map_items, to_match );
}

void rule_list::create_rule( cache &map_items, const std::string &to_match )
{
    for( const rule &elem : *this ) {
        if( elem.sRule.empty() || !elem.bActive || !wildcard_match( to_match, elem.sRule ) ) {
            continue;
        }

        map_items[ to_match ] = elem.bExclude ? rule_state::BLACKLISTED : rule_state::WHITELISTED;
    }
}

rule_state player_settings::check_item( const item &it )
{
    const std::string item_name = it.tname( 1, false );
    const rule_state cached_state = base_settings::check_item( item_name );

    // NONE = uncached OR cached unmatched.
    if( cached_state != rule_state::NONE || map_items.find( item_name ) != map_items.end() ) {
        return cached_state;
    }

    create_rule( &it );
    return map_items.try_emplace( item_name, rule_state::NONE ).first->second;
}

void player_settings::create_rule( const item *it )
{
    // TODO: change it to be a reference
    global_rules.create_rule( map_items, *it );
    character_rules.create_rule( map_items, *it );
}

void rule_list::create_rule( cache &map_items, const item &it )
{
    const std::string to_match = it.tname( 1, false );

    for( const rule &elem : *this ) {
        if( elem.sRule.empty() || !elem.bActive ) {
            continue;
        }
        if( !check_special_rule( it.made_of(), elem.sRule ) &&
            !wildcard_match( to_match, elem.sRule ) ) {
            continue;
        }

        map_items[ to_match ] = elem.bExclude ? rule_state::BLACKLISTED : rule_state::WHITELISTED;
    }
}

void player_settings::refresh_map_items( cache &map_items ) const
{
    //process include/exclude in order of rules, global first, then character specific
    //if a specific item is being added, all the rules need to be checked now
    //may have some performance issues since exclusion needs to check all items also
    global_rules.refresh_map_items( map_items );
    character_rules.refresh_map_items( map_items );
}

void rule_list::refresh_map_items( cache &map_items ) const
{
    for( const rule &elem : *this ) {
        if( elem.sRule.empty() || !elem.bActive ) {
            continue;
        }

        if( !elem.bExclude ) {
            //Check include patterns against all itemfactory items
            for( const itype *e : item_controller->all() ) {
                const std::string &cur_item = e->nname( 1 );

                if( !check_special_rule( e->materials, elem.sRule ) && !wildcard_match( cur_item, elem.sRule ) ) {
                    continue;
                }

                map_items[ cur_item ] = rule_state::WHITELISTED;
                map_items.temp_items[ cur_item ] = e;
            }
        } else {
            //only re-exclude items from the existing mapping for now
            //new exclusions will process during pickup attempts
            for( auto &map_item : map_items ) {
                if( !check_special_rule( map_items.temp_items[ map_item.first ]->materials, elem.sRule ) &&
                    !wildcard_match( map_item.first, elem.sRule ) ) {
                    continue;
                }

                map_items[ map_item.first ] = rule_state::BLACKLISTED;
            }
        }
    }
}

rule_state base_settings::check_item( const std::string &sItemName ) const
{
    if( !map_items.ready ) {
        recreate();
    }

    const auto iter = map_items.find( sItemName );
    if( iter != map_items.end() ) {
        return iter->second;
    }

    return rule_state::NONE;
}

void player_settings::clear_character_rules()
{
    character_rules.clear();
    invalidate();
}

bool player_settings::save_character( const ccb::sim::WorldRuntime *const world )
{
    return save( world, true );
}

bool player_settings::save_global()
{
    return save( nullptr, false );
}

bool player_settings::save( const ccb::sim::WorldRuntime *const world, const bool bCharacter )
{
    cata_path savefile = PATH_INFO::autopickup();

    if( bCharacter ) {
        savefile = PATH_INFO::player_base_save_path( world ) + ".apu.json";

        const cata_path player_save = PATH_INFO::player_base_save_path( world ) + ".sav";
        const cata_path player_save_zzip = player_save + zzip_suffix;
        //Character not saved yet.
        if( !file_exist( player_save ) && !file_exist( player_save_zzip ) &&
            !ccb::domains::savegame::has_pending_async_save_path(
                world, player_save.get_unrelative_path() ) &&
            !ccb::domains::savegame::has_pending_async_save_path(
                world, player_save_zzip.get_unrelative_path() ) ) {
            return true;
        }
    }

    return write_to_file( savefile, [&]( std::ostream & fout ) {
        JsonOut jout( fout, true );
        ( bCharacter ? character_rules : global_rules ).serialize( jout );
    }, _( "auto pickup configuration" ) );
}

void player_settings::load_character( const ccb::sim::WorldRuntime *const world )
{
    load( world, true );
}

void player_settings::load_global()
{
    load( nullptr, false );
}

void player_settings::load( const ccb::sim::WorldRuntime *const world, const bool bCharacter )
{
    cata_path sFile = PATH_INFO::autopickup();
    if( bCharacter ) {
        sFile = PATH_INFO::player_base_save_path( world ) + ".apu.json";
    }

    read_from_file_optional_json( sFile, [&]( const JsonValue & jv ) {
        ( bCharacter ? character_rules : global_rules ).deserialize( jv );
    } ) ;

    invalidate();
}

void rule::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "rule", sRule );
    jsout.member( "active", bActive );
    jsout.member( "exclude", bExclude );
    jsout.end_object();
}

void rule_list::serialize( JsonOut &jsout ) const
{
    jsout.start_array();
    for( const rule &elem : *this ) {
        elem.serialize( jsout );
    }
    jsout.end_array();
}

void rule::deserialize( const JsonObject &jo )
{
    sRule = jo.get_string( "rule" );
    bActive = jo.get_bool( "active" );
    bExclude = jo.get_bool( "exclude" );
}

void rule_list::deserialize( const JsonArray &ja )
{
    clear();

    for( JsonObject jo : ja ) {
        rule tmp;
        tmp.deserialize( jo );
        push_back( tmp );
    }
}

void npc_settings::serialize( JsonOut &jsout ) const
{
    rules.serialize( jsout );
}

void npc_settings::deserialize( const JsonArray &ja )
{
    rules.deserialize( ja );
}

void npc_settings::refresh_map_items( cache &map_items ) const
{
    rules.refresh_map_items( map_items );
}

bool npc_settings::empty() const
{
    return rules.empty();
}

void base_settings::recreate() const
{
    map_items.clear();
    map_items.temp_items.clear();
    refresh_map_items( map_items );
    map_items.ready = true;
    map_items.temp_items.clear();
}

void base_settings::invalidate()
{
    map_items.ready = false;
}
