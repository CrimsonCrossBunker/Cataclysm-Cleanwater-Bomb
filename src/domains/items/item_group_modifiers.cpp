#include "domains/items/item_group.h"

#include <algorithm>
#include <iterator>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include "domains/systems/value_ptr.h"

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/debug.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/items/flag.h"
#include "domains/game/init.h"
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/worldgen/north_america.h"
#include "domains/systems/options.h"
#include "domains/items/pocket_type.h"
#include "domains/items/relic.h"
#include "domains/systems/rng.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

#include "sim/world/world_runtime.h"
#include "domains/items/item_group_internal.h"

static const fault_id fault_gun_dirt( "fault_gun_dirt" );
static const fault_id fault_gun_unlubricated( "fault_gun_unlubricated" );

Item_modifier::Item_modifier()
    : damage( 0, 0 )
    , count( 1, 1 )
      // Dirt in guns is capped unless overwritten in the itemgroup
      // most guns should not be very dirty or dirty at all
    , dirt( 0, 500 )
    , charges( -1, -1 )
    , with_ammo( 0 )
    , with_magazine( 0 )
{
}

namespace
{

int resolve_modifier_charges( const Item_modifier &mod, item &new_item,
                              const std::optional<item> &cont,
                              const ccb::sim::WorldRuntime *world )
{
    int max_capacity = -1;
    if( mod.charges.first != -1 && mod.charges.second == -1 && ( new_item.is_magazine() ||
            ccb::domains::items::uses_magazine( new_item ) ) ) {
        int max_ammo = 0;
        if( new_item.is_magazine() ) {
            if( const std::optional<ammotype> at = ccb::domains::items::ammotype_of(
                    new_item.ammo_default() ) ) {
                max_ammo = ccb::domains::items::ammo_capacity( new_item, *at, false, world );
            }
        } else if( !ccb::domains::items::magazine_default( new_item ).is_null() ) {
            // Default magazine may be a non-magazine itype, so guard the slot.
            const itype *mag = item_controller->find_template( ccb::domains::items::magazine_default(
                                   new_item ) );
            if( mag != nullptr && mag->magazine ) {
                max_ammo = mag->magazine->capacity;
            }
        }
        if( max_ammo > 0 ) {
            max_capacity = max_ammo;
        }
    }

    if( max_capacity == -1 && cont.has_value() && !cont->is_null() &&
        ( new_item.made_of( phase_id::LIQUID ) ||
          ( !new_item.is_tool() && !new_item.is_gun() && !new_item.is_magazine() ) ) ) {
        if( new_item.type->weight == 0_gram ) {
            max_capacity = ccb::domains::items::charges_per_volume( new_item,
                           ccb::domains::items::get_volume_capacity( *( cont ) ) );
        } else {
            max_capacity = std::min( ccb::domains::items::charges_per_volume( new_item,
                                     ccb::domains::items::get_volume_capacity( *( cont ) ) ),
                                     ccb::domains::items::charges_per_weight( new_item,
                                             ccb::domains::items::get_total_weight_capacity( *( cont ) ) ) );
        }
    }

    const bool charges_not_set = mod.charges.first == -1 && mod.charges.second == -1;
    int ch = -1;
    if( !charges_not_set ) {
        int charges_min = mod.charges.first == -1 ? 0 : mod.charges.first;
        int charges_max = mod.charges.second == -1 ? max_capacity : mod.charges.second;

        if( charges_min == -1 && charges_max != -1 ) {
            charges_min = 0;
        }
        if( max_capacity != -1 && ( charges_max > max_capacity || ( charges_min != 1 &&
                                    charges_max == -1 ) ) ) {
            charges_max = max_capacity;
        }
        if( charges_min > charges_max ) {
            charges_min = charges_max;
        }
        ch = charges_min == charges_max ? charges_min : ccb::sim::random::range( world,  charges_min,
                charges_max );
    } else if( cont.has_value() && !cont->is_null() && new_item.made_of( phase_id::LIQUID ) ) {
        new_item.charges = std::max( 1, max_capacity );
    }
    return ch;
}

void apply_modifier_charges( const Item_modifier &mod, item &new_item, int ch,
                             const std::string &context,
                             const ccb::sim::WorldRuntime *world )
{
    if( ch != -1 ) {
        if( new_item.count_by_charges() || new_item.made_of( phase_id::LIQUID ) ) {
            new_item.charges = std::max( 1, ch );
        } else if( new_item.is_tool() ) {
            if( !ccb::domains::items::magazine_current( new_item ) &&
                !ccb::domains::items::magazine_default( new_item ).is_null() ) {
                item mag( ccb::domains::items::magazine_default( new_item ) );
                if( !mag.ammo_default().is_null() ) {
                    mag.ammo_set( mag.ammo_default(), ch );
                }
                new_item.put_in( mag, pocket_type::MAGAZINE_WELL );
            } else if( new_item.is_magazine() ) {
                new_item.ammo_set( new_item.ammo_default(), ch );
            } else if( ccb::domains::items::magazine_current( new_item ) ) {
                new_item.ammo_set( ccb::domains::items::magazine_current( new_item )->ammo_default(), ch );
            } else {
                debugmsg( "in %s: tried to set ammo for %s which does not have ammo or a magazine",
                          context, new_item.typeId().str() );
            }
        } else if( new_item.type->can_have_charges() ) {
            new_item.charges = ch;
        }
    }

    if( ch > 0 && ( new_item.is_gun() || new_item.is_magazine() ) ) {
        itype_id ammo_id;
        if( mod.ammo ) {
            ammo_id = mod.ammo->create_single( ccb::domains::items::birthday( new_item ), world ).typeId();
        } else if( new_item.ammo_default() ) {
            ammo_id = new_item.ammo_default();
        } else if( ccb::domains::items::magazine_default( new_item ) &&
                   ccb::domains::items::magazine_default( new_item )->magazine->default_ammo ) {
            ammo_id = ccb::domains::items::magazine_default( new_item )->magazine->default_ammo;
        }
        if( ammo_id && !ammo_id.is_empty() ) {
            new_item.ammo_set( ammo_id, ch );
        } else {
            debugmsg( "tried to set ammo for %s which does not have ammo or a magazine",
                      new_item.typeId().c_str() );
        }
        if( ccb::domains::items::magazine_integral( new_item ) ) {
            if( const std::optional<ammotype> at = ccb::domains::items::ammotype_of(
                    new_item.ammo_default() ) ) {
                new_item.charges = std::min( new_item.charges,
                                             ccb::domains::items::ammo_capacity( new_item, *at, false, world ) );
            }
        } else {
            new_item.charges = 0;
        }
    }
}

void apply_modifier_magazine_and_ammo( const Item_modifier &mod, item &new_item, int ch,
                                       bool is_multi_well,
                                       const ccb::sim::WorldRuntime *world )
{
    if( !new_item.is_magazine() &&
        !ccb::domains::items::has_pocket_type( new_item, pocket_type::MAGAZINE_WELL ) ) {
        return;
    }
    bool spawn_ammo = ccb::sim::random::range( world,  0, 99 ) < mod.with_ammo && ch == -1;
    bool spawn_mag = ccb::sim::random::range( world,  0, 99 ) < mod.with_magazine &&
                     !ccb::domains::items::magazine_integral( new_item );
    if( !is_multi_well ) {
        spawn_ammo = spawn_ammo && new_item.ammo_remaining() == 0;
        spawn_mag = spawn_mag && !ccb::domains::items::magazine_current( new_item );
    }

    if( is_multi_well ) {
        // TODO(multimag): per-well ammo-chance / magazine-chance JSON keys.
        ccb::domains::items::dress_magazine_wells( new_item, spawn_mag, spawn_ammo );
    } else if( spawn_mag ) {
        item mag( ccb::domains::items::magazine_default( new_item ),
                  ccb::domains::items::birthday( new_item ) );
        if( spawn_ammo && !mag.ammo_default().is_null() ) {
            mag.ammo_set( mag.ammo_default() );
        }
        new_item.put_in( mag, pocket_type::MAGAZINE_WELL );
    } else if( spawn_ammo && !new_item.ammo_default().is_null() ) {
        if( mod.ammo ) {
            const item am = mod.ammo->create_single( ccb::domains::items::birthday( new_item ), world );
            new_item.ammo_set( am.typeId() );
        } else {
            new_item.ammo_set( new_item.ammo_default() );
        }
    }
}

void apply_modifier_contents( const Item_modifier &mod, item &new_item, const std::string &context,
                              const ccb::sim::WorldRuntime *world )
{
    Item_spawn_data::ItemList contentitems;
    mod.contents->create( contentitems, ccb::domains::items::birthday( new_item ), spawn_flags::none,
                          world );
    const bool bulk_fill = contentitems.size() > 1;
    if( bulk_fill ) {
        ccb::domains::items::begin_bulk_fill( new_item );
    }
    for( item &it : contentitems ) {
        // custom code for directly attaching pockets to MOLLE vests
        const use_function *action = new_item.get_use( "attach_molle" );
        if( action && ccb::domains::items::can_attach_as_pocket( it ) ) {
            if( const std::optional<int> capacity = action->get_actor_ptr()->molle_pocket_capacity() ) {
                const int vacancies = *capacity - new_item.get_contents().get_additional_space_used();
                if( ccb::domains::items::get_pocket_size( it ) <= vacancies ) {
                    it.set_damage( ccb::sim::random::range( world,  mod.damage.first, mod.damage.second ) );
                    ccb::domains::items::rand_degradation( it, world );
                    new_item.get_contents().add_pocket( it );
                }
            }
        } else {
            const pocket_type pk_type = ccb::internal::item_group_split::guess_pocket_for( new_item, it );
            new_item.put_in( it, pk_type );
        }
    }
    if( bulk_fill ) {
        ccb::domains::items::end_bulk_fill( new_item );
    }
    if( mod.sealed && new_item.is_comestible() ) {
        bool any_sealed = false;
        for( const item_pocket *pocket : new_item.get_contents().get_container_pockets() ) {
            if( pocket->sealable() ) {
                any_sealed = true;
                break;
            }
        }
        if( !any_sealed ) {
            debugmsg( "in %s: item %s tries to spawn sealed, but has no sealed_data to actually be sealed.",
                      context, new_item.typeId().c_str() );
        }
        ccb::domains::items::seal( new_item );
    }
}

} // namespace

bool ccb::internal::item_group_split::can_bulk_stack_single_item(
    const Single_item_creator &creator, const itype *it_type )
{
    if( it_type == nullptr || !it_type->count_by_charges() ||
        it_type->tool || it_type->gun || it_type->magazine ||
        !it_type->variants.empty() || !it_type->snippet_category.empty() ||
        it_type->expand_snippets || it_type->trait_group.is_valid() ||
        it_type->has_flag( flag_VARSIZE ) || it_type->has_flag( flag_NANOFAB_TEMPLATE ) ||
        it_type->has_flag( flag_CORPSE ) || creator.components_items || creator.artifact ) {
        return false;
    }
    if( !creator.modifier || creator.modifier->container == nullptr ) {
        if( it_type->default_container.has_value() && !it_type->default_container->is_null() ) {
            return false;
        }
    } else {
        const auto *c = dynamic_cast<const Single_item_creator *>( creator.modifier->container.get() );
        if( c == nullptr || c->type != Single_item_creator::S_NONE ) {
            return false;
        }
    }
    if( creator.modifier.has_value() ) {
        const Item_modifier &m = *creator.modifier;
        if( m.damage.first != m.damage.second || it_type->degrade_increments() != 0 ||
            m.charges.first != m.charges.second || m.ammo || m.contents ||
            !m.faults.empty() || !m.snippets.empty() || !m.variant.empty() ) {
            return false;
        }
    }
    return true;
}

void Item_modifier::modify( item &new_item, const std::string &context,
                            const ccb::sim::WorldRuntime *world ) const
{
    if( new_item.is_null() ) {
        return;
    }

    new_item.set_damage( ccb::sim::random::range( world,  damage.first, damage.second ) );
    ccb::domains::items::rand_degradation( new_item, world );
    // Apply damage to any already-attached MOLLE pockets
    if( new_item.get_contents().has_added_pockets() ) {
        for( item *pocket : new_item.get_contents().get_added_pockets_mutable() ) {
            pocket->set_damage( ccb::sim::random::range( world, damage.first, damage.second ) );
            ccb::domains::items::rand_degradation( *( pocket ), world );
        }
    }
    // no need for dirt if it's a bow
    if( new_item.is_gun() && !new_item.has_flag( flag_PRIMITIVE_RANGED_WEAPON ) &&
        !new_item.has_flag( flag_NON_FOULING ) ) {
        int random_dirt = ccb::sim::random::range( world, dirt.first, dirt.second );
        if( random_dirt > 0 ) {
            new_item.set_var( "dirt", random_dirt );
            ccb::domains::items::set_fault( new_item, fault_gun_dirt, false, nullptr, true, world );
        } else if( ccb::sim::random::chance( world, 10 ) && !new_item.has_flag( flag_NEEDS_NO_LUBE ) ) {
            new_item.faults.emplace( fault_gun_unlubricated );
        }
    }

    ccb::domains::items::set_itype_variant( new_item, variant, world );

    if( !faults.empty() ) {
        for( const std::pair<fault_id, int> &f : faults ) {
            if( ccb::sim::random::ratio( world, f.second, 100 ) ) {
                ccb::domains::items::set_fault( new_item, f.first, false, nullptr, true, world );
            }
        }
    }

    if( !item_vars.empty() ) {
        for( const auto &[str, diag_val] : item_vars ) {
            new_item.set_var( str, diag_val );
        }
    }

    {
        // create container here from modifier or from default to get max charges later
        std::optional<item> cont;
        if( container != nullptr ) {
            cont = container->create_single( ccb::domains::items::birthday( new_item ), world );
        } else if( new_item.type->default_container.has_value() &&
                   !new_item.type->default_container->is_null() ) {
            cont = item( *new_item.type->default_container, ccb::domains::items::birthday( new_item ), -1,
                         world );
            if( new_item.type->default_container_variant.has_value() ) {
                ccb::domains::items::set_itype_variant( *( cont ), *new_item.type->default_container_variant,
                                                        world );
            }
        }

        int ch = resolve_modifier_charges( *this, new_item, cont, world );
        bool is_multi_well = false;
        if( new_item.is_tool() || new_item.is_gun() || new_item.is_magazine() ) {
            is_multi_well = ccb::domains::items::magazines_default( new_item ).size() > 1;
        }
        if( ch != -1 && is_multi_well ) {
            debugmsg( "in %s: 'charges' is ambiguous on multi-well item '%s'; "
                      "use per-well JSON when available",
                      context, new_item.typeId().str() );
            ch = -1;
        }

        apply_modifier_charges( *this, new_item, ch, context, world );
        apply_modifier_magazine_and_ammo( *this, new_item, ch, is_multi_well, world );

        if( cont.has_value() && !cont->is_null() ) {
            const pocket_type pk_type = ccb::internal::item_group_split::guess_pocket_for( *cont, new_item );
            cont->put_in( new_item, pk_type );
            ccb::domains::items::add_automatic_whitelist( *( cont ) );
            new_item = std::move( *cont );
            if( sealed ) {
                ccb::domains::items::seal( new_item );
            }
        }
    }

    if( contents != nullptr ) {
        apply_modifier_contents( *this, new_item, context, world );
    }

    for( const flag_id &flag : custom_flags ) {
        new_item.set_flag( flag );
    }

    if( !snippets.empty() ) {
        new_item.snip_id = random_entry( world,  snippets );
    }
}

void Item_modifier::check_consistency(
    const std::string &context, std::unordered_set<std::string> *consistency_cache ) const
{
    if( ammo != nullptr ) {
        ammo->check_consistency( true, consistency_cache );
    }
    if( contents != nullptr ) {
        contents->check_consistency( true, consistency_cache );
    }
    if( container != nullptr ) {
        container->check_consistency( true, consistency_cache );
    }
    if( with_ammo < 0 || with_ammo > 100 ) {
        debugmsg( "in %s: Item modifier's ammo chance %d is out of range", context, with_ammo );
    }
    if( with_magazine < 0 || with_magazine > 100 ) {
        debugmsg( "in %s: Item modifier's magazine chance %d is out of range",
                  context, with_magazine );
    }
}

bool Item_modifier::remove_item( const itype_id &itemid )
{
    if( ammo != nullptr ) {
        if( ammo->remove_item( itemid ) ) {
            ammo.reset();
        }
    }
    if( contents != nullptr ) {
        if( contents->remove_item( itemid ) ) {
            contents.reset();
        }
    }
    if( container != nullptr ) {
        if( container->remove_item( itemid ) ) {
            container.reset();
            return true;
        }
    }
    return false;
}

void Item_modifier::replace_items( const std::unordered_map<itype_id, itype_id> &replacements )
const
{
    if( ammo ) {
        ammo->replace_items( replacements );
    }
    if( container ) {
        container->replace_items( replacements );
    }
    if( contents ) {
        contents->replace_items( replacements );
    }
}

Item_group::Item_group( Type t, int probability, int ammo_chance, int magazine_chance,
                        const std::string &context, holiday event )
    : Item_spawn_data( probability, context, event )
    , type( t )
    , with_ammo( ammo_chance )
    , with_magazine( magazine_chance )
    , sum_prob( 0 )
{
    if( probability <= 0 || ( t != Type::G_DISTRIBUTION && probability > 100 ) ) {
        debugmsg( "Probability %d out of range", probability );
    }
    if( ammo_chance < 0 || ammo_chance > 100 ) {
        debugmsg( "Ammo chance %d is out of range.", ammo_chance );
    }
    if( magazine_chance < 0 || magazine_chance > 100 ) {
        debugmsg( "Magazine chance %d is out of range.", magazine_chance );
    }
}

void Item_group::add_item_entry( const itype_id &itemid, int probability,
                                 const std::string &variant )
{
    std::string entry_context = "item " + itemid.str() + " within " + context();
    std::unique_ptr<Single_item_creator> added = std::make_unique<Single_item_creator>(
                itemid.str(), Single_item_creator::S_ITEM, probability, entry_context );
    if( !variant.empty() ) {
        added->modifier.emplace();
        added->modifier->variant = variant;
    }
    add_entry( std::move( added ) );
}

void Item_group::add_group_entry( const item_group_id &groupid, int probability )
{
    add_entry( std::make_unique<Single_item_creator>(
                   groupid.str(), Single_item_creator::S_ITEM_GROUP, probability,
                   "item_group id " + groupid.str() ) );
}

void Item_group::add_entry( std::unique_ptr<Item_spawn_data> ptr )
{
    cata_assert( ptr.get() != nullptr );
    if( ptr->get_probability( true ) <= 0 ) {
        return;
    }
    if( type == G_COLLECTION ) {
        ptr->set_probability( std::min( 100, ptr->get_probability( true ) ) );
    }
    sum_prob += ptr->get_probability( true );

    // Make the ammo and magazine probabilities from the outer entity apply to the nested entity:
    // If ptr is an Item_group, it already inherited its parent's ammo/magazine chances in its constructor.
    ptr->inherit_ammo_mag_chances( with_ammo, with_magazine );
    items.push_back( std::move( ptr ) );
    cached_cum_prob.clear();
}

std::size_t Item_group::entry_count() const
{
    return items.size();
}

void Item_group::truncate_entries( const std::size_t retained_entries )
{
    cata_assert( retained_entries <= items.size() );
    items.resize( retained_entries );
    sum_prob = 0;
    for( const std::unique_ptr<Item_spawn_data> &entry : items ) {
        sum_prob += entry->get_probability( true );
    }
    cached_cum_prob.clear();
}

std::size_t Item_group::create( Item_spawn_data::ItemList &list,
                                const time_point &birthday, RecursionList &rec, spawn_flags flags,
                                const ccb::sim::WorldRuntime *world ) const
{
    std::size_t prev_list_size = list.size();
    const bool safe_bulk = container_item.has_value() || rec.size() == 1;
    if( type == G_COLLECTION ) {
        const bool allow_bulk = safe_bulk && ( items.size() == 1 || !container_item.has_value() );
        for( const auto &elem : items ) {
            if( !( flags & spawn_flags::maximized ) &&
                ccb::sim::random::range( world, 0, 99 ) >= elem->get_probability( false ) ) {
                continue;
            }
            if( allow_bulk ) {
                if( const auto *sc = dynamic_cast<const Single_item_creator *>( elem.get() );
                    sc != nullptr && sc->type == Single_item_creator::S_ITEM ) {
                    ccb::internal::item_group_split::create_single_item_entry(
                        *sc, list, birthday, rec, flags, true, world );
                    continue;
                }
            }
            elem->create( list, birthday, rec, flags, world );
        }
    } else if( type == G_DISTRIBUTION ) {
        if( const Item_spawn_data *elem = pick_distribution_entry( world ) ) {
            if( safe_bulk ) {
                if( const auto *sc = dynamic_cast<const Single_item_creator *>( elem );
                    sc != nullptr && sc->type == Single_item_creator::S_ITEM ) {
                    ccb::internal::item_group_split::create_single_item_entry(
                        *sc, list, birthday, rec, flags, true, world );
                } else {
                    elem->create( list, birthday, rec, flags, world );
                }
            } else {
                elem->create( list, birthday, rec, flags, world );
            }
        }
    }
    const std::size_t items_created = list.size() - prev_list_size;
    ccb::internal::item_group_split::put_into_container( list, items_created, container_item,
            container_item_variant, sealed, birthday,
            on_overflow, context(), world );

    return list.size() - prev_list_size;
}

item Item_group::create_single( const time_point &birthday, RecursionList &rec,
                                const ccb::sim::WorldRuntime *world ) const
{
    if( type == G_COLLECTION ) {
        for( const auto &elem : items ) {
            if( ccb::sim::random::range( world, 0, 99 ) >= elem->get_probability( false ) ) {
                continue;
            }
            return elem->create_single( birthday, rec, world );
        }
    } else if( type == G_DISTRIBUTION ) {
        if( const Item_spawn_data *elem = pick_distribution_entry( world ) ) {
            return elem->create_single( birthday, rec, world );
        }
    }
    return item( itype_id::NULL_ID(), birthday );
}

const Item_spawn_data *Item_group::pick_distribution_entry(
    const ccb::sim::WorldRuntime *world ) const
{
    if( sum_prob <= 0 || items.empty() ) {
        return nullptr;
    }
    // Lazy cumulative-probability table for binary-search picks.
    if( cached_cum_prob.size() != items.size() ) {
        cached_cum_prob.clear();
        cached_cum_prob.reserve( items.size() );
        int acc = 0;
        for( const std::unique_ptr<Item_spawn_data> &elem : items ) {
            acc += elem->get_probability( true );
            cached_cum_prob.push_back( acc );
        }
    }
    const int picked = ccb::sim::random::range( world,  1, sum_prob );
    const auto it = std::lower_bound( cached_cum_prob.begin(), cached_cum_prob.end(), picked );
    if( it == cached_cum_prob.end() ) {
        return nullptr;
    }
    const Item_spawn_data *elem = items[std::distance( cached_cum_prob.begin(), it )].get();
    // Event-based entries reserve their slot in sum_prob even when inactive:
    // a pick that lands on one yields no spawn rather than falling through.
    if( elem->is_event_based() && elem->get_probability( false ) == 0 ) {
        return nullptr;
    }
    return elem;
}

void Item_group::check_consistency(
    bool actually_spawn, std::unordered_set<std::string> *consistency_cache ) const
{
    // if type is collection, then spawning itself automatically spawnes all entries,
    // thus no need to spawn them individually.
    for( const auto &elem : items ) {
        // Assuming every entry needs to be spawned.
        elem->check_consistency( true, consistency_cache );
    }
    // If this group has no container, no need to spawn it as a whole as every entry has been spawned.
    Item_spawn_data::check_consistency( container_item ? actually_spawn : false, consistency_cache );
}

int Item_spawn_data::get_probability( bool skip_event_check ) const
{
    // Use probability as normal
    if( skip_event_check || event == holiday::none ) {
        return probability;
    }

    // Item spawn is event-based, but option is disabled
    std::string opt = options_manager::get_option<std::string>(
                          DynamicDataLoader::get_instance().options(), "EVENT_SPAWNS" );
    if( opt != "items" && opt != "both" ) {
        return 0;
    }

    // Use probability if the current holiday matches the item's spawn event
    if( event == get_holiday_from_time() ) {
        return probability;
    }

    // Not currently the item's holiday
    return 0;
}

bool Item_group::remove_item( const itype_id &itemid )
{
    for( prop_list::iterator a = items.begin(); a != items.end(); ) {
        if( ( *a )->remove_item( itemid ) ) {
            sum_prob -= ( *a )->get_probability( true );
            a = items.erase( a );
            cached_cum_prob.clear();
        } else {
            ++a;
        }
    }
    if( container_item && ( *container_item == itemid ) ) {
        container_item = std::nullopt;
        on_overflow = overflow_behaviour::none;
    }
    return items.empty();
}

void Item_group::replace_items( const std::unordered_map<itype_id, itype_id> &replacements )
{
    for( const std::unique_ptr<Item_spawn_data> &elem : items ) {
        elem->replace_items( replacements );
    }
}

bool Item_group::has_item( const itype_id &itemid ) const
{
    for( const std::unique_ptr<Item_spawn_data> &elem : items ) {
        if( elem->has_item( itemid ) ) {
            return true;
        }
    }
    return false;
}

std::set<const itype *> Item_group::every_item() const
{
    std::set<const itype *> result;
    for( const auto &spawn_data : items ) {
        std::set<const itype *> these_items = spawn_data->every_item();
        result.insert( these_items.begin(), these_items.end() );
    }
    return result;
}

std::map<const itype *, std::pair<int, int>> Item_group::every_item_min_max() const
{
    std::map<const itype *, std::pair<int, int>> result;
    for( const auto &spawn_data : items ) {
        std::map<const itype *, std::pair<int, int>> item_entries = spawn_data->every_item_min_max();
        for( const auto &item_entry : item_entries ) {
            const auto existing_item_entry = result.find( item_entry.first );
            if( existing_item_entry != result.end() ) {
                existing_item_entry->second.first += item_entry.second.first;
                existing_item_entry->second.second += item_entry.second.second;
            } else {
                result.insert( item_entry );
            }
        }
    }
    return result;
}
