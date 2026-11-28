#include <algorithm>
#include <array>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stack>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "ammo.h"
#include "bodypart.h"
#include "calendar.h"
#include "character.h"
#include "character_id.h"
#include "character_martial_arts.h"
#include "coordinates.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "effect_source.h"
#include "enums.h"
#include "explosion.h"
#include "faction.h"
#include "flag.h"
#include "flat_set.h"
#include "flexbuffer_json.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "gun_mode.h"
#include "item_category.h"
#include "item_contents.h"
#include "item_factory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_uid.h"
#include "item_transformation.h"
#include "itype.h"
#include "iuse.h"
#include "iuse_actor.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map_scale_constants.h"
#include "material.h"
#include "math_defines.h"
#include "messages.h"
#include "monster.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "pocket_type.h"
#include "point.h"
#include "proficiency.h"
#include "projectile.h"
#include "requirements.h"
#include "ret_val.h"
#include "rng.h"
#include "safe_reference.h"
#include "string_formatter.h"
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "domains/character/char_progression_social_ops.h"

static const ammotype ammo_plutonium( "plutonium" );

item::reload_option::reload_option( const reload_option & ) = default;

item::reload_option &item::reload_option::operator=( const reload_option & ) = default;

item::reload_option::reload_option( const Character *who, const item_location &target,
                                    const item_location &ammo, int pocket_index ) :
    who( who ), target( target ), ammo( ammo ), pocket_index( pocket_index )
{
    if( this->target->is_ammo_belt() && this->target->type->magazine->linkage ) {
        max_qty = this->who->charges_of( * this->target->type->magazine->linkage );
    }
    qty( max_qty );
}

int item::reload_option::moves() const
{
    int mv = ammo.obtain_cost( *who, qty() ) + ccb::domains::character::item_reload_cost( *(who),  *target, *ammo, qty() );
    if( target.has_parent() ) {
        item_location parent = target.parent_item();
        if( parent->is_gun() && !target->is_gunmod() ) {
            mv += parent->get_reload_time() * 1.5;
        } else if( parent->is_tool() ) {
            mv += 100;
        }
    }
    return mv;
}

void item::reload_option::qty( int val )
{
    item_pocket *integral_pocket = nullptr;
    if( pocket_index >= 0 ) {
        // MAGAZINE_WELL targeted reload swaps one magazine. Integral
        // MAGAZINE targeted reload loads loose ammo and follows the
        // general capacity math below, scoped to that pocket so sibling
        // wells do not poison the count on multimag hosts.
        const std::vector<item_pocket *> pockets = target->get_pockets(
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

    bool ammo_in_container = ammo->is_ammo_container();
    bool ammo_in_liquid_container = ammo->is_watertight_container();
    item &ammo_obj = ( ammo_in_container || ammo_in_liquid_container ) ?
                     // this is probably not the right way to do this. there is no guarantee whatsoever that ammo_obj will be an ammo
                     *ammo->contents.all_items_top( pocket_type::CONTAINER ).front() : *ammo;

    if( ( ammo_in_container && !ammo_obj.is_ammo() ) ||
        ( ammo_in_liquid_container && !ammo_obj.made_of( phase_id::LIQUID ) ) ) {
        debugmsg( "Invalid reload option: %s", ammo_obj.tname() );
        return;
    }

    // Checking ammo capacity implicitly limits guns with removable magazines to capacity 0.
    // This gets rounded up to 1 later.
    int remaining_capacity;
    if( integral_pocket != nullptr ) {
        remaining_capacity = ammo_obj.is_ammo()
                             ? integral_pocket->remaining_ammo_capacity( ammo_obj.ammo_type() )
                             : 0;
    } else {
        remaining_capacity = target->is_watertight_container() ?
                             target->get_remaining_capacity_for_liquid( ammo_obj, true ) :
                             target->remaining_ammo_capacity();
    }
    if( ammo_obj.type->ammo ) {
        if( ammo_obj.ammo_type() == ammo_plutonium ) {
            remaining_capacity = remaining_capacity / PLUTONIUM_CHARGES +
                                 ( remaining_capacity % PLUTONIUM_CHARGES != 0 );
        }
    }

    bool ammo_by_charges = ammo_obj.is_ammo() || ammo_in_liquid_container;
    int available_ammo;
    if( ammo->has_flag( flag_SPEEDLOADER ) || ammo->has_flag( flag_SPEEDLOADER_CLIP ) ) {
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

int item::casings_count() const
{
    int res = 0;

    const_cast<item *>( this )->casings_handle( [&res]( item & ) {
        ++res;
        return false;
    } );

    return res;
}

void item::casings_handle( const std::function<bool( item & )> &func )
{
    if( !is_gun() && !is_tool() ) {
        return;
    }
    contents.casings_handle( func );
}

namespace
{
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
    const auto source = [&]() -> item & {
        return preview_ammo ? *preview_ammo :*ammo;
    };
    const auto remove_ammo = [&]() {
        if( who ) {
            ammo.remove_item();
        } else if( removed_preview ) {
            *removed_preview = source().uid().get_value();
        }
    };
    const auto unwrap_speedloader = [&]() {
        if( source().has_flag( flag_SPEEDLOADER ) || source().has_flag( flag_SPEEDLOADER_CLIP ) ) {
            if( preview_ammo ) {
                preview_ammo = &preview_ammo->first_ammo();
            } else {
                ammo = item_location( ammo, &ammo->first_ammo() );
            }
        }
    };

    // Targeted reload: MAGAZINE_WELL swap, or loose ammo into integral MAGAZINE.
    if( pocket_index >= 0 ) {
        std::vector<item_pocket *> all_pockets = target.get_pockets(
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
            target.casings_handle( [who]( item & e ) {
                return !who || who->i_add_or_drop( e );
            } );
        }
        if( !target_pocket->can_reload_with( source(), true ) ) {
            return false;
        }
        const bool ammo_from_map = who && !ammo.held_by( *who );
        unwrap_speedloader();

        if( integral_magazine ) {
            const ammotype loose_type = source().ammo_type();
            const int limit = target_pocket->remaining_ammo_capacity( loose_type );
            if( limit <= 0 ) {
                return false;
            }
            const int take = std::min( { qty, source().charges, limit } );
            if( take <= 0 ) {
                return false;
            }
            item item_copy( source() );
            item_copy.charges = take;
            ret_val<item *> ins = target_pocket->insert_item( item_copy );
            if( !ins.success() ) {
                return false;
            }
            source().charges -= take;
            if( source().charges == 0 ) {
                remove_ammo();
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
        remove_ammo();
        if( ammo_from_map ) {
            who->invalidate_weight_carried_cache();
        }
        if( who && magazine_removed.has_value() ) {
            who->i_add( *magazine_removed, true, nullptr, nullptr, true, allow_wield );
        }
        return true;
    }

    if( !target.can_reload_with( source(), true ) ) {
        return false;
    }
    bool ammo_from_map = who && !ammo.held_by( *who );
    unwrap_speedloader();

    // limit quantity of ammo loaded to remaining capacity
    int limit = 0;
    if( target.is_watertight_container() && source().made_of_from_type( phase_id::LIQUID ) ) {
        limit = target.get_remaining_capacity_for_liquid( source() );
    } else if( source().is_ammo() ) {
        limit = target.ammo_capacity( source().ammo_type() ) - target.ammo_remaining( );
    }

    if( source().ammo_type() == ammo_plutonium ) {
        limit = limit / PLUTONIUM_CHARGES + ( limit % PLUTONIUM_CHARGES != 0 );
    }

    qty = std::min( qty, limit );

    target.casings_handle( [who]( item & e ) {
        return !who || who->i_add_or_drop( e );
    } );

    if( target.is_magazine() ) {
        qty = std::min( qty, source().charges );

        if( who && target.is_ammo_belt() && target.type->magazine->linkage ) {
            if( !ccb::domains::character::use_charges_if_avail( *(who),  *target.type->magazine->linkage, qty ) ) {
                debugmsg( "insufficient linkages available when reloading ammo belt" );
            }
        }

        item item_copy( source() );
        source().charges -= qty;

        if( source().ammo_type() == ammo_plutonium ) {
            // any excess is wasted rather than overfilling the item
            item_copy.charges = std::min( qty * PLUTONIUM_CHARGES, target.ammo_capacity( ammo_plutonium ) );
            item_copy.mark_internal_plutonium_fuel();
        } else {
            item_copy.charges = qty;
        }

        target.put_in( item_copy, pocket_type::MAGAZINE );

    } else if( target.is_watertight_container() && source().made_of_from_type( phase_id::LIQUID ) ) {
        item contents( source() );
        target.fill_with( contents, qty );
        if( who && ammo.has_parent() ) {
            ammo.parent_item()->contained_where( source() )->on_contents_changed();
        }
        source().charges -= qty;
    } else {
        std::optional<item> magazine_removed;
        bool allow_wield = false;
        // if we already have a magazine loaded prompt to eject it
        if( target.magazine_current() ) {
            // we don't want to replace wielded `ammo` with ejected magazine
            // as it will invalidate `ammo`. Also keep wielding the item being reloaded.
            allow_wield = ( who && !who->is_wielding( source() ) && !who->is_wielding( target ) );
            // Defer placing the magazine into inventory until new magazine is installed.
            magazine_removed = *target.magazine_current();
            target.remove_item( *target.magazine_current() );
        }

        target.put_in( source(), pocket_type::MAGAZINE_WELL );
        remove_ammo();
        if( ammo_from_map ) {
            who->invalidate_weight_carried_cache();
        }
        if( who && magazine_removed.has_value() ) {
            who->i_add( *magazine_removed, true, nullptr, nullptr, true, allow_wield );
        }
        return true;
    }

    if( source().charges == 0 ) {
        remove_ammo();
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
    for( const item_pocket *pocket : root.get_pockets( []( const item_pocket & ) {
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

bool item::reload( Character &u, item_location ammo, int qty, int pocket_index )
{
    return reload_contents( *this, &u, std::move( ammo ), qty, pocket_index, nullptr );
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

bool item::detonate( const tripoint_bub_ms &p, std::vector<item> &drops )
{
    const Creature *source = get_player_character().get_faction()->id == owner
                             ? &get_player_character()
                             : nullptr;
    if( type->explosion.power >= 0 ) {
        explosion_handler::explosion( source, p, type->explosion );
        return true;
    } else if( type->ammo && ( type->ammo->special_cookoff || type->ammo->cookoff ) ) {
        int charges_remaining = charges;
        const int rounds_exploded = rng( 1, charges_remaining / 2 );
        if( type->ammo->special_cookoff ) {
            // If it has a special effect just trigger it.
            apply_ammo_effects( nullptr, p, type->ammo->ammo_effects, 1 );
        }
        if( type->ammo->cookoff ) {
            // If ammo type can burn, then create an explosion proportional to quantity.
            float power = 3.0f * std::pow( rounds_exploded / 25.0f, 0.25f );
            explosion_handler::explosion( nullptr, p, power, 0.0f, false, 0 );
        }
        charges_remaining -= rounds_exploded;
        if( charges_remaining > 0 ) {
            item temp_item = *this;
            temp_item.charges = charges_remaining;
            drops.push_back( temp_item );
        }

        return true;
    }

    return false;
}
