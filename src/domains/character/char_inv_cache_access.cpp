#include <algorithm>
#include <climits>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/character/bionics.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/item_source.h"
#include "domains/items/item_move.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/game/world_ops.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/items/handle_liquid.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "domains/items/item_disposition.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_stack.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_unload.h"
#include "domains/systems/json.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "domains/items/pickup.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/systems/profession.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"


static const itype_id itype_apparatus( "apparatus" );
static const itype_id itype_fire( "fire" );

static void recur_internal_locations( item_location parent, std::vector<item_location> &list )
{
    for( item *it : parent->all_items_top( pocket_type::CONTAINER ) ) {
        item_location child( parent, it );
        recur_internal_locations( child, list );
    }
    list.push_back( parent );
}

std::vector<item_location> outfit::all_items_loc( Character &guy )
{
    std::vector<item_location> ret;
    for( item &worn_it : worn ) {
        item_location worn_loc( guy, &worn_it );
        std::vector<item_location> worn_internal_items;
        recur_internal_locations( worn_loc, worn_internal_items );
        ret.insert( ret.end(), worn_internal_items.begin(), worn_internal_items.end() );
    }
    return ret;
}

std::vector<item_location> Character::all_items_loc()
{
    std::vector<item_location> ret;
    item_location weap_loc( *this, &inventory_.weapon );
    std::vector<item_location> weapon_internal_items;
    recur_internal_locations( weap_loc, weapon_internal_items );
    ret.insert( ret.end(), weapon_internal_items.begin(), weapon_internal_items.end() );
    std::vector<item_location> outfit_items = inventory_.worn.all_items_loc( *this );
    ret.insert( ret.end(), outfit_items.begin(), outfit_items.end() );
    return ret;
}

std::vector<item_location> outfit::top_items_loc( Character &guy )
{
    std::vector<item_location> ret;
    ret.reserve( worn.size() );
    for( item &worn_it : worn ) {
        item_location worn_loc( guy, &worn_it );
        ret.push_back( worn_loc );
    }
    return ret;
}

std::vector<item_location> ccb::domains::character::top_items_loc( Character &char_self )
{
    return char_self.inventory_state().worn.top_items_loc( char_self );
}

item *ccb::domains::character::invlet_to_item( const Character &char_self,  const int linvlet )
{
    // Invlets may come from curses, which may also return any kind of key codes, those being
    // of type int and they can become valid, but different characters when casted to char.
    // Example: KEY_NPAGE (returned when the player presses the page-down key) is 0x152,
    // casted to char would yield 0x52, which happens to be 'R', a valid invlet.
    if( linvlet > std::numeric_limits<char>::max() || linvlet < std::numeric_limits<char>::min() ) {
        return nullptr;
    }
    const char invlet = static_cast<char>( linvlet );
    if( !( char_self.world() != nullptr && char_self.world()->controls() != nullptr ?
           char_self.world()->controls()->controlled( char_self ) : char_self.has_native_player_control() ) ) {
        DebugLog( D_WARNING, D_GAME ) << "Why do you need to call Character::invlet_to_position on npc " <<
                                      char_self.get_name();
    }
    item *invlet_item = nullptr;
    char_self.visit_items( [&invlet, &invlet_item]( item * it, item * ) {
        if( it->invlet == invlet ) {
            invlet_item = it;
            return VisitResponse::ABORT;
        }
        return VisitResponse::NEXT;
    } );
    return invlet_item;
}

int ccb::domains::character::get_item_position( const Character &char_self,  const item *it )
{
    if( char_self.inventory_state().weapon.has_item( *it ) ) {
        return -1;
    }

    std::optional<int> pos = char_self.inventory_state().worn.get_item_position( *it );
    if( pos ) {
        return Character::worn_position_to_index( *pos );
    }

    return char_self.inventory_state().inv->position_by_item( it );
}


item ccb::domains::character::reduce_charges( Character &char_self,  item *it, int quantity )
{
    if( !char_self.has_item( *it ) ) {
        debugmsg( "invalid item (name %s) for reduce_charges", it->tname() );
        return item();
    }
    if( it->charges <= quantity ) {
        return char_self.i_rem( it );
    }
    ccb::domains::items::mod_charges( *(it),  -quantity );
    item result( *it );
    result.charges = quantity;
    return result;
}



std::vector<item *> Character::inv_dump()
{
    std::vector<item *> ret;
    if( is_armed() && can_drop( inventory_.weapon ).success() ) {
        ret.push_back( &inventory_.weapon );
    }
    inventory_.worn.inv_dump( ret );
    inventory_.inv->dump( ret );
    return ret;
}

std::vector<const item *> Character::inv_dump() const
{
    std::vector<const item *> ret;
    if( is_armed() && can_drop( inventory_.weapon ).success() ) {
        ret.push_back( &inventory_.weapon );
    }
    inventory_.worn.inv_dump( ret );
    inventory_.inv->dump( ret );
    return ret;
}



void ccb::domains::character::cache_visit_items_with( Character &char_self,  const itype_id &type,
                                        const std::function<void( item_location & )> &do_func )
{
    ccb::domains::character::cache_visit_items_with( char_self,  "HAS TYPE " + type.str(), type, {}, nullptr, do_func );
}

void ccb::domains::character::cache_visit_items_with( Character &char_self,  const flag_id &type_flag,
                                        const std::function<void( item_location & )> &do_func )
{
    ccb::domains::character::cache_visit_items_with( char_self,  "HAS FLAG " + type_flag.str(), {}, type_flag, nullptr, do_func );
}

void ccb::domains::character::cache_visit_items_with( Character &char_self,  const std::string &key, bool( item::*filter_func )() const,
                                        const std::function<void( item_location & )> &do_func )
{
    ccb::domains::character::cache_visit_items_with( char_self,  key, {}, {}, filter_func, do_func );
}

void ccb::domains::character::cache_visit_items_with( Character &char_self,  const std::string &key, const itype_id &type,
                                        const flag_id &type_flag, bool( item::*filter_func )() const,
                                        const std::function<void( item_location & )> &do_func )
{
    // If the cache already exists, use it. Remove all invalid item references.
    auto found_cache = char_self.inventory_state().inv_search_caches.find( key );
    if( found_cache != char_self.inventory_state().inv_search_caches.end() ) {
        char_self.inventory_state().inv_search_caches[key].items.erase( std::remove_if( char_self.inventory_state().inv_search_caches[key].items.begin(),
        char_self.inventory_state().inv_search_caches[key].items.end(), [&do_func]( item_location & it ) {
            if( it ) {
                do_func( it );
                return false;
            }
            return true;
        } ), char_self.inventory_state().inv_search_caches[key].items.end() );
        return;
    } else {
        // Otherwise, add a new cache and populate with all appropriate items in the inventory. Empty lists are still created.
        char_self.inventory_state().inv_search_caches[key].type = type;
        char_self.inventory_state().inv_search_caches[key].type_flag = type_flag;
        char_self.inventory_state().inv_search_caches[key].filter_func = filter_func;
        char_self.visit_items( [&]( item * it, item * ) {
            if( ( !type.is_valid() || it->typeId() == type ) &&
                ( !type_flag.is_valid() || it->type->has_flag( type_flag ) ) &&
                ( filter_func == nullptr || ( it->*filter_func )() ) ) {

                item_location cache_loc = form_loc_recursive( char_self, *it );
                char_self.inventory_state().inv_search_caches[key].items.push_back( cache_loc );
                do_func( cache_loc );
            }
            return VisitResponse::NEXT;
        } );
    }
}

void ccb::domains::character::cache_visit_items_with( const Character &char_self,  const itype_id &type,
                                        const std::function<void( const item_location & )> &do_func )
{
    ccb::domains::character::cache_visit_items_with( char_self,  "HAS TYPE " + type.str(), type, {}, nullptr, do_func );
}

void ccb::domains::character::cache_visit_items_with( const Character &char_self,  const flag_id &type_flag,
                                        const std::function<void( const item_location & )> &do_func )
{
    ccb::domains::character::cache_visit_items_with( char_self,  "HAS FLAG " + type_flag.str(), {}, type_flag, nullptr, do_func );
}

void ccb::domains::character::cache_visit_items_with( const Character &char_self,  const std::string &key, bool( item::*filter_func )() const,
                                        const std::function<void( const item_location & )> &do_func )
{
    ccb::domains::character::cache_visit_items_with( char_self,  key, {}, {}, filter_func, do_func );
}

void ccb::domains::character::cache_visit_items_with( const Character &char_self,  const std::string &key, const itype_id &type,
                                        const flag_id &type_flag, bool( item::*filter_func )() const,
                                        const std::function<void( const item_location & )> &do_func )
{
    // If the cache already exists, use it. Remove all invalid item references.
    auto found_cache = char_self.inventory_state().inv_search_caches.find( key );
    if( found_cache != char_self.inventory_state().inv_search_caches.end() ) {
        char_self.inventory_state().inv_search_caches[key].items.erase( std::remove_if( char_self.inventory_state().inv_search_caches[key].items.begin(),
        char_self.inventory_state().inv_search_caches[key].items.end(), [&do_func]( const item_location & it ) {
            if( it ) {
                do_func( it );
                return false;
            }
            return true;
        } ), char_self.inventory_state().inv_search_caches[key].items.end() );
        return;
    } else {
        // Otherwise, add a new cache and populate with all appropriate items in the inventory. Empty lists are still created.
        char_self.inventory_state().inv_search_caches[key].type = type;
        char_self.inventory_state().inv_search_caches[key].type_flag = type_flag;
        char_self.inventory_state().inv_search_caches[key].filter_func = filter_func;
        char_self.visit_items( [&]( item * it, item * ) {
            if( ( !type.is_valid() || it->typeId() == type ) &&
                ( !type_flag.is_valid() || it->type->has_flag( type_flag ) ) &&
                ( filter_func == nullptr || ( it->*filter_func )() ) ) {

                item_location cache_loc = form_loc_recursive( *const_cast<Character *>( (&char_self) ), *it );
                char_self.inventory_state().inv_search_caches[key].items.push_back( cache_loc );
                do_func( cache_loc );
            }
            return VisitResponse::NEXT;
        } );
    }
}

bool Character::cache_has_item_with( const itype_id &type,
                                     const std::function<bool( const item & )> &check_func ) const
{
    return cache_has_item_with( "HAS TYPE " + type.str(), type, {}, nullptr, check_func );
}

bool Character::cache_has_item_with( const flag_id &type_flag,
                                     const std::function<bool( const item & )> &check_func ) const
{
    return cache_has_item_with( "HAS FLAG " + type_flag.str(), {}, type_flag, nullptr, check_func );
}

bool Character::cache_has_item_with( const std::string &key, bool( item::*filter_func )() const,
                                     const std::function<bool( const item & )> &check_func ) const
{
    return cache_has_item_with( key, {}, {}, filter_func, check_func );
}

bool Character::cache_has_item_with( const std::string &key, const itype_id &type,
                                     const flag_id &type_flag, bool( item::*filter_func )() const,
                                     const std::function<bool( const item & )> &check_func ) const
{
    bool aborted = false;

    // If the cache already exists, use it. Stop iterating if the check_func ever returns true. Remove any invalid item references encountered.
    auto found_cache = inventory_.inv_search_caches.find( key );
    if( found_cache != inventory_.inv_search_caches.end() ) {
        for( auto iter = found_cache->second.items.begin();
             iter != found_cache->second.items.end(); ) {
            if( *iter ) {
                if( check_func( **iter ) ) {
                    aborted = true;
                    break;
                }
                ++iter;
            } else {
                iter = inventory_.inv_search_caches[found_cache->first].items.erase( iter );
            }
        }
    } else {
        // Otherwise, add a new cache and populate with all appropriate items in the inventory. Empty lists are still created.
        inventory_.inv_search_caches[key].type = type;
        inventory_.inv_search_caches[key].type_flag = type_flag;
        inventory_.inv_search_caches[key].filter_func = filter_func;
        visit_items( [&]( item * it, item * ) {
            if( ( !type.is_valid() || it->typeId() == type ) &&
                ( !type_flag.is_valid() || it->type->has_flag( type_flag ) ) &&
                ( filter_func == nullptr || ( it->*filter_func )() ) ) {

                item_location cache_loc = form_loc_recursive( *const_cast<Character *>( this ), *it );
                inventory_.inv_search_caches[key].items.push_back( cache_loc );
                // If check_func returns true, stop running it but keep populating the cache.
                if( !aborted && check_func( *it ) ) {
                    aborted = true;
                }
            }
            return VisitResponse::NEXT;
        } );
    }
    return aborted;
}

bool Character::has_item_with_flag( const flag_id &flag, bool need_charges ) const
{
    return has_item_with( [&flag, &need_charges, this]( const item & it ) {
        return it.has_flag( flag ) && ( !need_charges || !it.is_tool() ||
                                        it.type->tool->max_charges == 0 || it.ammo_remaining( this ) > 0 );
    } );
}

bool ccb::domains::character::cache_has_item_with_flag( const Character &char_self,  const flag_id &type_flag, bool need_charges )
{
    return char_self.cache_has_item_with( "HAS FLAG " + type_flag.str(), {}, type_flag, nullptr,
    [&char_self, &need_charges]( const item & it ) {
        return !need_charges || !it.is_tool() || it.type->tool->max_charges == 0 ||
               it.ammo_remaining( (&char_self) ) > 0;
    } );
}

std::vector<item_location> ccb::domains::character::cache_get_items_with( Character &char_self,  const itype_id &type,
        const std::function<bool( item_location & )> &do_and_check_func )
{
    return ccb::domains::character::cache_get_items_with( char_self,  "HAS TYPE " + type.str(), type, {}, nullptr, do_and_check_func );
}

std::vector<item_location> ccb::domains::character::cache_get_items_with( Character &char_self,  const flag_id &type_flag,
        const std::function<bool( item_location & )> &do_and_check_func )
{
    return ccb::domains::character::cache_get_items_with( char_self,  "HAS FLAG " + type_flag.str(), {}, type_flag, nullptr,
                                 do_and_check_func );
}

std::vector<item_location> ccb::domains::character::cache_get_items_with( Character &char_self,  const std::string &key,
        bool( item::*filter_func )() const,
        const std::function<bool( item_location & )> &do_and_check_func )
{
    return ccb::domains::character::cache_get_items_with( char_self,  key, {}, {}, filter_func, do_and_check_func );
}

std::vector<item_location> ccb::domains::character::cache_get_items_with( Character &char_self,  const std::string &key,
        const itype_id &type,
        const flag_id &type_flag, bool( item::*filter_func )() const,
        const std::function<bool( item_location & )> &do_and_check_func )
{
    std::vector<item_location> ret;
    ccb::domains::character::cache_visit_items_with( char_self,  key, type, type_flag, filter_func, [&ret,
    &do_and_check_func]( item_location & it ) {
        if( do_and_check_func( it ) ) {
            ret.push_back( it );
        }
    } );
    return ret;
}

std::vector<item_location> ccb::domains::character::cache_get_items_with( const Character &char_self,  const itype_id &type,
        const std::function<bool( const item_location & )> &check_func )
{
    return ccb::domains::character::cache_get_items_with( char_self,  "HAS TYPE " + type.str(), type, {}, nullptr, check_func );
}

std::vector<item_location> ccb::domains::character::cache_get_items_with( const Character &char_self,  const flag_id &type_flag,
        const std::function<bool( const item_location & )> &check_func )
{
    return ccb::domains::character::cache_get_items_with( char_self,  "HAS FLAG " + type_flag.str(), {}, type_flag, nullptr, check_func );
}

std::vector<item_location> ccb::domains::character::cache_get_items_with( const Character &char_self,  const std::string &key,
        bool( item::*filter_func )() const,
        const std::function<bool( const item_location & )> &check_func )
{
    return ccb::domains::character::cache_get_items_with( char_self,  key, {}, {}, filter_func, check_func );
}

std::vector<item_location> ccb::domains::character::cache_get_items_with( const Character &char_self,  const std::string &key,
        const itype_id &type, const flag_id &type_flag, bool( item::*filter_func )() const,
        const std::function<bool( const item_location & )> &check_func )
{
    std::vector<item_location> ret;
    ccb::domains::character::cache_visit_items_with( char_self,  key, type, type_flag, filter_func, [&ret,
    &check_func]( const item_location & it ) {
        if( check_func( it ) ) {
            ret.push_back( it );
        }
    } );
    return ret;
}

void ccb::domains::character::add_to_inv_search_caches( const Character &char_self,  item &it )
{
    for( auto &cache : char_self.inventory_state().inv_search_caches ) {
        if( ( cache.second.type.is_valid() && it.typeId() != cache.second.type ) ||
            ( cache.second.type_flag.is_valid() && !it.type->has_flag( cache.second.type_flag ) ) ||
            ( cache.second.filter_func && !( it.*cache.second.filter_func )() ) ) {
            continue;
        }

        // If item is already in the cache, remove it so it can be re-added in its current state.
        for( auto iter = cache.second.items.begin(); iter != cache.second.items.end(); ) {
            if( *iter && iter->get_item() == &it ) {
                iter = char_self.inventory_state().inv_search_caches[cache.first].items.erase( iter );
            } else {
                ++iter;
            }
        }

        item_location cache_loc = form_loc_recursive( *const_cast<Character *>( (&char_self) ), it );
        cache.second.items.push_back( cache_loc );
    }
}

void ccb::domains::character::clear_inventory_search_cache( Character &char_self )
{
    char_self.inventory_state().inv_search_caches.clear();
}

bool Character::has_charges( const itype_id &it, int quantity,
                             const std::function<bool( const item & )> &filter ) const
{
    if( it == itype_fire || it == itype_apparatus ) {
        return ccb::domains::character::has_fire( *this,  quantity );
    }
    return charges_of( it, quantity, filter ) == quantity;
}

item ccb::domains::character::find_firestarter_with_charges( const Character &char_self,  const int quantity )
{
    item ret;
    char_self.cache_has_item_with( flag_FIRESTARTER, [&]( const item & it ) {
        if( !it.typeId()->can_have_charges() ) {
            const use_function *usef = it.type->get_use( "firestarter" );
            if( usef != nullptr && usef->get_actor_ptr() != nullptr &&
                usef->get_actor_ptr()->is_firestarter() ) {
                map &here = char_self.active_map();
                if( usef->get_actor_ptr()->can_use( char_self, it, &here, tripoint_bub_ms::zero ).success() ) {
                    ret = it;
                    return true;
                }
            }
        } else if( ccb::domains::items::ammo_sufficient( it,  (&char_self), quantity ) ) {
            ret = it;
            return true;
        }
        return false;
    } );
    return ret;
}

bool ccb::domains::character::has_fire( const Character &char_self,  const int quantity )
{
    // TODO: Replace this with a "tool produces fire" flag.
    const map &here = char_self.active_map();

    if( ccb::domains::maps::has_nearby_fire( here,  char_self.pos_bub() ) ) {
        return true;
    }
    if( char_self.cache_has_item_with( flag_FIRE ) ) {
        return true;
    }
    if( !ccb::domains::character::find_firestarter_with_charges( char_self,  quantity ).is_null() ) {
        return true;
    }
    if( char_self.allows_ai_molotov_fire_source() ) {
        // HACK: Allow AI NPCs to use their Molotovs; players need a real fire source.
        return true;
    }

    return false;
}

void ccb::domains::character::on_worn_item_washed( Character &char_self,  const item &it )
{
    if( char_self.is_worn( it ) ) {
        char_self.mind().morale->on_worn_item_washed( char_self, it );
    }
}

void ccb::domains::character::on_item_wear( Character &char_self,  const item &it )
{
    char_self.invalidate_inventory_validity_cache();
    ccb::domains::character::invalidate_leak_level_cache( char_self );
    char_self.mind().morale->on_item_wear( char_self, it );
}

void ccb::domains::character::on_item_takeoff( Character &char_self,  const item &it )
{
    char_self.invalidate_inventory_validity_cache();
    char_self.invalidate_weight_carried_cache();
    ccb::domains::character::invalidate_leak_level_cache( char_self );
    char_self.mind().morale->on_item_takeoff( char_self, it );
}

void ccb::domains::character::on_item_acquire( Character &char_self,  const item &it )
{
    bool check_for_zoom = char_self.world() != nullptr &&
                          char_self.world()->primary_character() == &char_self;
    bool update_overmap_seen = false;

    it.visit_items( [&char_self, &check_for_zoom, &update_overmap_seen]( item * cont_it, item * ) {
        ccb::domains::character::add_to_inv_search_caches( char_self,  *cont_it );
        if( check_for_zoom && !update_overmap_seen && cont_it->has_flag( flag_ZOOM ) ) {
            update_overmap_seen = true;
        }
        return VisitResponse::NEXT;
    } );

    char_self.invalidate_weight_carried_cache();

    if( update_overmap_seen && char_self.world() != nullptr ) {
        ccb::domains::game::update_overmap_seen( *char_self.world() );
    }
}

item &ccb::domains::character::best_unreserved_item_with_quality( Character &char_self,  const quality_id &qid )
{
    int max_lvl_found = INT_MIN;
    std::vector<item *> items = char_self.items_with( [qid, &max_lvl_found, &char_self]( const item & it ) {
        if( !craft_reservation::usable_by_automation( char_self.world(), it ) ) {
            return false;
        }
        // same metric has_unreserved_quality plans with, so the two can't disagree
        const int qlvl = provider_quality_level( it, qid, (&char_self), false );
        if( qlvl > max_lvl_found ) {
            max_lvl_found = qlvl;
            return true;
        }
        return false;
    } );
    if( max_lvl_found > INT_MIN ) {
        return *items.back();
    }
    return null_item_reference();
}

item &ccb::domains::character::best_item_with_quality( Character &char_self,  const quality_id &qid )
{
    int max_lvl_found = INT_MIN;
    std::vector<item *> items = char_self.items_with( [qid, &max_lvl_found]( const item & it ) {
        int qlvl = ccb::domains::items::get_quality_nonrecursive( it,  qid );
        if( qlvl > max_lvl_found ) {
            max_lvl_found = qlvl;
            return true;
        }
        return false;
    } );
    if( max_lvl_found > INT_MIN ) {
        return *items.back();
    }
    return null_item_reference();
}

const item &ccb::domains::character::best_item_with_quality( const Character &char_self,  const quality_id &qid )
{
    int max_lvl_found = INT_MIN;
    std::vector<const item *> items = char_self.items_with( [qid, &max_lvl_found]( const item & it ) {
        int qlvl = ccb::domains::items::get_quality_nonrecursive( it,  qid );
        if( qlvl > max_lvl_found ) {
            max_lvl_found = qlvl;
            return true;
        }
        return false;
    } );
    if( max_lvl_found > INT_MIN ) {
        return *items.back();
    }
    return null_item_reference();
}

void ccb::domains::character::reassign_item( Character &char_self,  item &it, int invlet )
{
    bool remove_old = true;
    if( invlet ) {
        item *prev = ccb::domains::character::invlet_to_item( char_self,  invlet );
        if( prev != nullptr ) {
            remove_old = it.typeId() != prev->typeId();
            char_self.inventory_state().inv->reassign_item( *prev, it.invlet, remove_old );
        }
    }

    if( !invlet || inv_chars.valid( invlet ) ) {
        const auto iter = char_self.inventory_state().inv->assigned_invlet.find( it.invlet );
        bool found = iter != char_self.inventory_state().inv->assigned_invlet.end();
        if( found ) {
            char_self.inventory_state().inv->assigned_invlet.erase( iter );
        }
        if( invlet && ( !found || it.invlet != invlet ) ) {
            char_self.inventory_state().inv->assigned_invlet[invlet] = it.typeId();
        }
        char_self.inventory_state().inv->reassign_item( it, invlet, remove_old );
    }
}
