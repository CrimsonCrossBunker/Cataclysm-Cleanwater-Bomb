#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <list>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_category.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_uid.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"

static const ammotype ammo_plutonium( "plutonium" );

ccb::domains::items::ItemReloadOption::ItemReloadOption( const ItemReloadOption & ) = default;

ccb::domains::items::ItemReloadOption &ccb::domains::items::ItemReloadOption::operator=
( const ItemReloadOption & ) = default;

ccb::domains::items::ItemReloadOption::ItemReloadOption( const Character *who,
        const item_location &target,
        const item_location &ammo, int pocket_index ) :
    who( who ), target( target ), ammo( ammo ), pocket_index( pocket_index )
{
    if( ccb::domains::items::is_ammo_belt( *( this->target ) ) &&
        this->target->type->magazine->linkage ) {
        max_qty = this->who->charges_of( * this->target->type->magazine->linkage );
    }
    qty( max_qty );
}

int ccb::domains::items::ItemReloadOption::moves() const
{
    int mv = ammo.obtain_cost( *who, qty() ) + ccb::domains::character::item_reload_cost( *( who ),
             *target, *ammo, qty() );
    if( target.has_parent() ) {
        item_location parent = target.parent_item();
        if( parent->is_gun() && !target->is_gunmod() ) {
            mv += ccb::domains::items::get_reload_time( *( parent ) ) * 1.5;
        } else if( parent->is_tool() ) {
            mv += 100;
        }
    }
    return mv;
}

void ccb::domains::items::ItemReloadOption::qty( int val )
{
    item_pocket *integral_pocket = nullptr;
    if( pocket_index >= 0 ) {
        // MAGAZINE_WELL targeted reload swaps one magazine. Integral
        // MAGAZINE targeted reload loads loose ammo and follows the
        // general capacity math below, scoped to that pocket so sibling
        // wells do not poison the count on multimag hosts.
        const std::vector<item_pocket *> pockets = ccb::domains::items::get_pockets( *( target ),
        []( const item_pocket & ) {
            return true;
        } );
        if( pocket_index < static_cast<int>( pockets.size() ) &&
            pockets[pocket_index]->is_type( pocket_type::MAGAZINE ) ) {
            integral_pocket = pockets[pocket_index];
        } else {
            qty_ = 1;
            return;
        }
    }

    bool ammo_in_container = ccb::domains::items::is_ammo_container( *( ammo ) );
    bool ammo_in_liquid_container = ccb::domains::items::is_watertight_container( *( ammo ) );
    item &ammo_obj = ( ammo_in_container || ammo_in_liquid_container ) ?
                     // this is probably not the right way to do this. there is no guarantee whatsoever that ammo_obj will be an ammo
                     *ammo->get_contents().all_items_top( pocket_type::CONTAINER ).front() : *ammo;

    if( ( ammo_in_container && !ammo_obj.is_ammo() ) ||
        ( ammo_in_liquid_container && !ammo_obj.made_of( phase_id::LIQUID ) ) ) {
        debugmsg( "Invalid reload option: %s", ammo_obj.tname() );
        return;
    }

    // Checking ammo capacity implicitly limits guns with removable magazines to capacity 0.
    // This gets rounded up to 1 later.
    const bool is_clip = ammo->has_flag( flag_SPEEDLOADER ) ||
                         ammo->has_flag( flag_SPEEDLOADER_CLIP );
    const item &cap_ammo = ( is_clip && ammo_obj.ammo_remaining() > 0 )
                           ? ccb::domains::items::loaded_ammo( ammo_obj )
                           : ammo_obj;
    const bool cap_is_ammo = !cap_ammo.is_null() && cap_ammo.is_ammo();
    int remaining_capacity;
    if( integral_pocket != nullptr ) {
        remaining_capacity = cap_is_ammo
                             ? integral_pocket->remaining_ammo_capacity( cap_ammo.ammo_type() )
                             : 0;
        if( target->is_gun() && cap_is_ammo && ccb::domains::items::supports_chamber( *target ) ) {
            remaining_capacity += ccb::domains::items::chamber_topoff_allowance(
                                      *target, remaining_capacity );
        }
    } else {
        if( target->is_gun() && !ccb::domains::items::magazine_integral( *target ) &&
            cap_is_ammo && ccb::domains::items::supports_chamber( *target ) ) {
            qty_ = 1;
            return;
        }
        remaining_capacity = ccb::domains::items::is_watertight_container( *( target ) ) ?
                             ccb::domains::items::get_remaining_capacity_for_liquid( *( target ),  ammo_obj, true ) :
                             ccb::domains::items::remaining_ammo_capacity( *( target ) );
        if( target->is_gun() && cap_is_ammo && ccb::domains::items::supports_chamber( *( target ) ) ) {
            remaining_capacity += ccb::domains::items::chamber_topoff_allowance(
                                      *target, remaining_capacity );
        }
    }
    if( cap_is_ammo && cap_ammo.type->ammo ) {
        if( cap_ammo.ammo_type() == ammo_plutonium ) {
            remaining_capacity = remaining_capacity / PLUTONIUM_CHARGES +
                                 ( remaining_capacity % PLUTONIUM_CHARGES != 0 );
        }
    }

    bool ammo_by_charges = ammo_obj.is_ammo() || ammo_in_liquid_container;
    int available_ammo;
    if( is_clip ) {
        available_ammo = ammo_obj.ammo_remaining( );
    } else {
        available_ammo = ammo_by_charges ? ammo_obj.charges : ammo_obj.count();
    }
    // constrain by available ammo, target capacity and other external factors (max_qty)
    // @ref max_qty is currently set when reloading ammo belts and limits to available linkages
    qty_ = std::min( { val, available_ammo, remaining_capacity, max_qty } );

    // always expect to reload at least one charge
    qty_ = std::max( qty_, 1 );

}

int ccb::domains::items::casings_count( const item &item_self )
{
    int res = 0;

    ccb::domains::items::casings_handle( *( const_cast<item *>( ( &item_self ) ) ),  [&res]( item & ) {
        ++res;
        return false;
    } );

    return res;
}

void ccb::domains::items::casings_handle( item &item_self,
        const std::function<bool( item & )> &func )
{
    if( !item_self.is_gun() && !item_self.is_tool() ) {
        return;
    }
    item_self.get_contents().casings_handle( func );
}

namespace
{

void remove_reload_ammo( Character *who, item_location &ammo, const item &source_item,
                         int64_t *removed_preview )
{
    if( who ) {
        ammo.remove_item();
    } else if( removed_preview ) {
        *removed_preview = source_item.uid().get_value();
    }
}

void unwrap_reload_speedloader( item_location &ammo, item *&preview_ammo )
{
    item &src = preview_ammo ? *preview_ammo : *ammo;
    if( src.has_flag( flag_SPEEDLOADER ) || src.has_flag( flag_SPEEDLOADER_CLIP ) ) {
        if( preview_ammo ) {
            preview_ammo = &ccb::domains::items::first_ammo( *preview_ammo );
        } else {
            ammo = item_location( ammo, &ccb::domains::items::first_ammo( *ammo ) );
        }
    }
}

void eject_spent_chamber_casing( item &target, Character *who )
{
    if( !target.is_gun() || !ccb::domains::items::has_spent_chamber_casing( target ) ) {
        return;
    }
    const itype_id spent = ccb::domains::items::spent_chamber_ammo_id( target );
    ccb::domains::items::set_spent_chamber_casing( target, itype_id::NULL_ID() );
    if( who && !spent.is_null() && spent->ammo && spent->ammo->casing ) {
        item casing( *spent->ammo->casing );
        who->i_add_or_drop( casing );
    }
}

bool reload_integral_magazine_pocket( item &target, item_pocket *target_pocket, Character *who,
                                      item_location &ammo, int qty, item *&preview_ammo,
                                      int64_t *removed_preview, bool ammo_from_map )
{
    const auto source = [&]() -> item & {
        return preview_ammo ? *preview_ammo :*ammo;
    };
    const ammotype loose_type = source().ammo_type();
    const int mag_limit = target_pocket->remaining_ammo_capacity( loose_type );
    const bool use_chamber = target.is_gun() && ccb::domains::items::supports_chamber( target );
    const int ch_space = use_chamber ? ccb::domains::items::chamber_topoff_allowance(
                             target, mag_limit ) : 0;
    if( mag_limit + ch_space <= 0 ) {
        return false;
    }
    const int allowed = std::min( { qty, source().charges, mag_limit + ch_space } );
    if( allowed <= 0 ) {
        return false;
    }
    if( use_chamber ) {
        eject_spent_chamber_casing( target, who );
    }
    const int mag_take = std::min( allowed, mag_limit );
    if( mag_take > 0 ) {
        item item_copy( source() );
        item_copy.charges = mag_take;
        ret_val<item *> ins = target_pocket->insert_item( item_copy );
        if( !ins.success() ) {
            return false;
        }
        source().charges -= mag_take;
    }
    bool loaded_chamber = false;
    if( use_chamber && allowed > mag_take && source().charges > 0 &&
        ccb::domains::items::load_round_into_chamber( target, source().typeId() ) ) {
        source().charges -= 1;
        loaded_chamber = true;
    }
    if( mag_take <= 0 && !loaded_chamber ) {
        return false;
    }
    if( source().charges == 0 ) {
        remove_reload_ammo( who, ammo, source(), removed_preview );
    }
    if( ammo_from_map ) {
        who->invalidate_weight_carried_cache();
    }
    return true;
}

bool reload_targeted_pocket( item &target, Character *who, item_location &ammo, int qty,
                             int pocket_index, item *&preview_ammo, int64_t *removed_preview )
{
    const auto source = [&]() -> item & {
        return preview_ammo ? *preview_ammo :*ammo;
    };
    std::vector<item_pocket *> all_pockets = ccb::domains::items::get_pockets( target,
    []( const item_pocket & ) {
        return true;
    } );
    if( pocket_index >= static_cast<int>( all_pockets.size() ) ) {
        if( who ) {
            debugmsg( "reload: pocket_index %d out of range on %s", pocket_index, target.tname() );
        }
        return false;
    }
    item_pocket *target_pocket = all_pockets[pocket_index];
    const bool integral_magazine = target_pocket->is_type( pocket_type::MAGAZINE );
    if( !target_pocket->is_type( pocket_type::MAGAZINE_WELL ) && !integral_magazine ) {
        if( who ) {
            debugmsg( "reload: pocket_index %d on %s is not a MAGAZINE_WELL or MAGAZINE",
                      pocket_index, target.tname() );
        }
        return false;
    }
    if( integral_magazine ) {
        // Eject casings before the compatibility gate; a spent shell
        // fills the pocket and would make can_reload_with refuse.
        ccb::domains::items::casings_handle( target, [who]( item & e ) {
            return !who || who->i_add_or_drop( e );
        } );
    }
    const bool chamber_loose = !integral_magazine && target.is_gun() && source().is_ammo() &&
                               ccb::domains::items::chamber_reload_space( target ) > 0 &&
                               target.ammo_types().count( source().ammo_type() ) != 0;
    const bool pocket_ok = integral_magazine
                           ? ccb::domains::items::can_reload_integral_with_chamber(
                               target, *target_pocket, source(), true )
                           : ( target_pocket->can_reload_with( source(), true ) || chamber_loose );
    if( !pocket_ok ) {
        return false;
    }
    const bool ammo_from_map = who && !ammo.held_by( *who );
    unwrap_reload_speedloader( ammo, preview_ammo );

    if( integral_magazine ) {
        return reload_integral_magazine_pocket( target, target_pocket, who, ammo, qty,
                                                preview_ammo, removed_preview, ammo_from_map );
    }
    if( chamber_loose ) {
        eject_spent_chamber_casing( target, who );
        if( !ccb::domains::items::load_round_into_chamber( target, source().typeId() ) ) {
            return false;
        }
        source().charges -= 1;
        if( source().charges == 0 ) {
            remove_reload_ammo( who, ammo, source(), removed_preview );
        }
        if( ammo_from_map ) {
            who->invalidate_weight_carried_cache();
        }
        return true;
    }

    std::optional<item> magazine_removed;
    bool allow_wield = false;
    if( !target_pocket->empty() ) {
        item *existing = target_pocket->magazine_current();
        if( existing != nullptr ) {
            allow_wield = ( who && !who->is_wielding( source() ) && !who->is_wielding( target ) );
            magazine_removed = *existing;
            target_pocket->remove_item( *existing );
        }
    }

    ret_val<item *> ins = target_pocket->insert_item( source() );
    if( !ins.success() ) {
        // Restore the ejected magazine on failure.
        if( magazine_removed.has_value() ) {
            target_pocket->insert_item( *magazine_removed );
        }
        return false;
    }
    remove_reload_ammo( who, ammo, source(), removed_preview );
    if( ammo_from_map ) {
        who->invalidate_weight_carried_cache();
    }
    ccb::domains::items::release_bolt_on_reload( target, who );
    if( who && magazine_removed.has_value() ) {
        who->i_add( *magazine_removed, true, nullptr, nullptr, true, allow_wield );
    }
    return true;
}

// A null actor applies only the item contents transition to caller-owned copies.
// Character, map and source-location effects stay in the authoritative path.
bool reload_contents( item &target, Character *who, item_location ammo, int qty, int pocket_index,
                      item *preview_ammo, int64_t *removed_preview = nullptr )
{
    if( qty <= 0 ) {
        debugmsg( "Tried to reload zero or less charges" );
        return false;
    }
    if( !ammo ) {
        debugmsg( "Tried to reload using non-existent ammo" );
        return false;
    }
    // Targeted reload: MAGAZINE_WELL swap, or loose ammo into integral MAGAZINE.
    if( pocket_index >= 0 ) {
        return reload_targeted_pocket( target, who, ammo, qty, pocket_index, preview_ammo,
                                       removed_preview );
    }

    const auto source = [&]() -> item & {
        return preview_ammo ? *preview_ammo :*ammo;
    };

    if( !ccb::domains::items::can_reload_with( target, source(), true ) ) {
        return false;
    }
    bool ammo_from_map = who && !ammo.held_by( *who );
    unwrap_reload_speedloader( ammo, preview_ammo );

    const ccb::sim::WorldRuntime *const wr =
        who != nullptr ? who->world() : target.runtime_state().world;
    // limit quantity of ammo loaded to remaining capacity
    int limit = 0;
    if( ccb::domains::items::is_watertight_container( target ) &&
        source().made_of_from_type( phase_id::LIQUID ) ) {
        limit = ccb::domains::items::get_remaining_capacity_for_liquid( target, source() );
    } else if( source().is_ammo() ) {
        const int mag_only = target.ammo_remaining() -
                             ( target.is_gun() ? ccb::domains::items::chamber_ammo_count( target ) : 0 );
        limit = std::max( 0, ccb::domains::items::ammo_capacity( target, source().ammo_type(), false, wr ) -
                          mag_only );
        if( target.is_gun() && ccb::domains::items::supports_chamber( target ) ) {
            limit += ccb::domains::items::chamber_topoff_allowance( target, limit );
        }
    }

    if( source().ammo_type() == ammo_plutonium ) {
        limit = limit / PLUTONIUM_CHARGES + ( limit % PLUTONIUM_CHARGES != 0 );
    }

    qty = std::min( qty, limit );

    ccb::domains::items::casings_handle( target, [who]( item & e ) {
        return !who || who->i_add_or_drop( e );
    } );
    if( target.is_gun() && ccb::domains::items::has_spent_chamber_casing( target ) ) {
        eject_spent_chamber_casing( target, who );
    }

    if( target.is_gun() && source().is_ammo() && ccb::domains::items::supports_chamber( target ) &&
        ccb::domains::items::uses_magazine( target ) ) {
        if( ccb::domains::items::load_round_into_chamber( target, source().typeId() ) ) {
            source().charges -= 1;
            if( source().charges == 0 ) {
                remove_reload_ammo( who, ammo, source(), removed_preview );
            }
            if( ammo_from_map ) {
                who->invalidate_weight_carried_cache();
            }
            return true;
        }
        return false;
    }

    if( target.is_magazine() ) {
        qty = std::min( qty, source().charges );

        if( who && ccb::domains::items::is_ammo_belt( target ) && target.type->magazine->linkage ) {
            if( !ccb::domains::character::use_charges_if_avail( *who, *target.type->magazine->linkage, qty ) ) {
                debugmsg( "insufficient linkages available when reloading ammo belt" );
            }
        }

        const int mag_cap = ccb::domains::items::ammo_capacity( target, source().ammo_type(), false, wr );
        const int mag_only = target.ammo_remaining() -
                             ( target.is_gun() ? ccb::domains::items::chamber_ammo_count( target ) : 0 );
        const int mag_qty = target.is_gun() && ccb::domains::items::supports_chamber( target )
                            ? std::min( qty, std::max( 0, mag_cap - mag_only ) )
                            : qty;
        if( mag_qty > 0 ) {
            item item_copy( source() );
            source().charges -= mag_qty;

            if( source().ammo_type() == ammo_plutonium ) {
                // any excess is wasted rather than overfilling the item
                item_copy.charges = std::min( mag_qty * PLUTONIUM_CHARGES, mag_cap );
                ccb::domains::items::mark_internal_plutonium_fuel( item_copy );
            } else {
                item_copy.charges = mag_qty;
            }

            target.put_in( item_copy, pocket_type::MAGAZINE );
        }
        if( target.is_gun() && qty > mag_qty && source().charges > 0 &&
            ccb::domains::items::supports_chamber( target ) &&
            ccb::domains::items::load_round_into_chamber( target, source().typeId() ) ) {
            source().charges -= 1;
        }

    } else if( ccb::domains::items::is_watertight_container( target ) &&
               source().made_of_from_type( phase_id::LIQUID ) ) {
        item contents( source() );
        ccb::domains::items::fill_with( target, contents, qty );
        if( who && ammo.has_parent() ) {
            ccb::domains::items::contained_where( *ammo.parent_item(), source() )->on_contents_changed();
        }
        source().charges -= qty;
    } else {
        std::optional<item> magazine_removed;
        bool allow_wield = false;
        // if we already have a magazine loaded prompt to eject it
        if( ccb::domains::items::magazine_current( target ) ) {
            // we don't want to replace wielded `ammo` with ejected magazine
            // as it will invalidate `ammo`. Also keep wielding the item being reloaded.
            allow_wield = ( who && !who->is_wielding( source() ) && !who->is_wielding( target ) );
            // Defer placing the magazine into inventory until new magazine is installed.
            magazine_removed = *ccb::domains::items::magazine_current( target );
            target.remove_item( *ccb::domains::items::magazine_current( target ) );
        }

        target.put_in( source(), pocket_type::MAGAZINE_WELL );
        remove_reload_ammo( who, ammo, source(), removed_preview );
        if( ammo_from_map ) {
            who->invalidate_weight_carried_cache();
        }
        ccb::domains::items::release_bolt_on_reload( target, who );
        if( who && magazine_removed.has_value() ) {
            who->i_add( *magazine_removed, true, nullptr, nullptr, true, allow_wield );
        }
        return true;
    }

    if( source().charges == 0 ) {
        remove_reload_ammo( who, ammo, source(), removed_preview );
    }
    if( ammo_from_map ) {
        who->invalidate_weight_carried_cache();
    }
    return true;
}

item *reload_copy_item( const item &original, item &copy, const item &wanted )
{
    if( &original == &wanted ) {
        return &copy;
    }
    const auto source_children = original.all_items_top();
    const auto copy_children = copy.all_items_top();
    auto to = copy_children.begin();
    for( const item *from : source_children ) {
        if( to == copy_children.end() ) {
            return nullptr;
        }
        if( item *found = reload_copy_item( *from, **to, wanted ) ) {
            return found;
        }
        ++to;
    }
    return nullptr;
}

void update_reload_copy( item &root, int64_t removed )
{
    for( item *child : root.all_items_top() ) {
        if( child->uid().get_value() == removed ) {
            root.remove_item( *child );
        } else {
            update_reload_copy( *child, removed );
        }
    }
    root.on_contents_changed();
}

// nullopt means the target is not in this subtree.
std::optional<bool> reload_copy_capacity( const item &root, int64_t target )
{
    if( root.uid().get_value() == target ) {
        return true;
    }
    for( const item_pocket *pocket : ccb::domains::items::get_pockets( root,  [](
    const item_pocket & ) {
    return true;
} ) ) {
        for( const item *child : pocket->all_items_top() ) {
            if( const auto capacity = reload_copy_capacity( *child, target ) ) {
                return *capacity && pocket->remaining_volume() >= 0_ml &&
                       pocket->remaining_weight() >= 0_gram;
            }
        }
    }
    return std::nullopt;
}

} // namespace

bool ccb::domains::items::reload( item &item_self,  Character &u, item_location ammo, int qty,
                                  int pocket_index )
{
    return reload_contents( item_self, &u, std::move( ammo ), qty, pocket_index, nullptr );
}

std::optional<item> preview_reload( const item &target, item_location ammo, int qty,
                                    int pocket_index )
{
    if( !ammo || qty <= 0 ) {
        return std::nullopt;
    }
    item loaded = target;
    item source = *ammo;
    if( !reload_contents( loaded, nullptr, std::move( ammo ), qty, pocket_index, &source ) ) {
        return std::nullopt;
    }
    return loaded;
}

bool reload_would_fit( const item_location &target, item_location ammo, int qty,
                       int pocket_index )
{
    if( !target || !ammo || qty <= 0 ) {
        return false;
    }
    if( !target.has_parent() ) {
        return true;
    }
    item_location ancestor = target;
    while( ancestor.has_parent() ) {
        ancestor = ancestor.parent_item();
    }
    item contents = *ancestor;
    item *loaded = reload_copy_item( *ancestor, contents, *target );
    item external_ammo = *ammo;
    item *source = reload_copy_item( *ancestor, contents, *ammo );
    if( !source ) {
        source = &external_ammo;
    }
    const int64_t target_uid = loaded ? loaded->uid().get_value() : 0;
    int64_t removed = 0;
    if( !loaded || !reload_contents( *loaded, nullptr, ammo, qty, pocket_index, source, &removed ) ) {
        return false;
    }
    update_reload_copy( contents, removed );
    return reload_copy_capacity( contents, target_uid ).value_or( false );
}

std::optional<std::vector<size_t>> reload_item_path( const item &root, const item &child )
{
    if( &root == &child ) {
        return std::vector<size_t> {};
    }
    size_t index = 0;
    for( const item *candidate : root.all_items_top() ) {
        if( auto path = reload_item_path( *candidate, child ) ) {
            path->insert( path->begin(), index );
            return path;
        }
        ++index;
    }
    return std::nullopt;
}

item_location reload_item_at( item_location root, const std::vector<size_t> &path )
{
    for( size_t index : path ) {
        if( !root ) {
            return {};
        }
        const auto children = root->all_items_top();
        if( index >= children.size() ) {
            return {};
        }
        root = item_location( root, *std::next( children.begin(), index ) );
    }
    return root;
}

bool ccb::domains::items::detonate( item &item_self,  const tripoint_bub_ms &p,
                                    std::vector<item> &drops )
{
    return ccb::domains::items::detonate( item_self, p, drops,
                                          item_self.runtime_state().world );
}

bool ccb::domains::items::detonate( item &item_self,  const tripoint_bub_ms &p,
                                    std::vector<item> &drops, const ccb::sim::WorldRuntime *world )
{
    const Creature *source = nullptr;
    if( world != nullptr && world->primary_avatar() != nullptr ) {
        Character &player_character = world->player();
        if( player_character.get_faction()->id == item_self.runtime_state().owner ) {
            source = &player_character;
        }
    }
    map *const here = ( world != nullptr && world->active_map_context() != nullptr )
                      ? &world->current_map() : nullptr;
    if( item_self.type->explosion.power >= 0 ) {
        explosion_handler::explosion( source, here, p, item_self.type->explosion );
        return true;
    } else if( item_self.type->ammo && ( item_self.type->ammo->special_cookoff ||
                                         item_self.type->ammo->cookoff ) ) {
        int charges_remaining = item_self.charges;
        const int rounds_exploded = ccb::sim::random::range( world, 1,
                                    charges_remaining / 2 );
        if( item_self.type->ammo->special_cookoff ) {
            // If it has a special effect just trigger it.
            apply_ammo_effects( world, nullptr, p, item_self.type->ammo->ammo_effects, 1 );
        }
        if( item_self.type->ammo->cookoff ) {
            // If ammo type can burn, then create an explosion proportional to quantity.
            float power = 3.0f * std::pow( rounds_exploded / 25.0f, 0.25f );
            explosion_handler::explosion( nullptr, here, p, power, 0.0f, false, 0 );
        }
        charges_remaining -= rounds_exploded;
        if( charges_remaining > 0 ) {
            item temp_item = item_self;
            temp_item.charges = charges_remaining;
            drops.push_back( temp_item );
        }

        return true;
    }

    return false;
}
