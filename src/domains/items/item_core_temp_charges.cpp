
#include "domains/items/item_components.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_uid.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include <algorithm>
#include <cstdlib>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/crafting/butchery.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/craft_command.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h" // for weed_msg
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/iexamine/iexamine.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/crafting/mill.h"
#include "domains/items/item_category.h"
#include "domains/items/item_group.h"
#include "domains/items/item_tname.h"
#include "domains/items/item_transformation.h"
#include "domains/items/item_wakeup.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/messages.h"
#include "domains/character/mutation.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/items/relic.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/character/trait_group.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/character/character.h"
#include "domains/items/item_thermal_ops.h"
#include "sim/map/map_world_access.h"
#include "sim/world/world_runtime.h"
#include "domains/vehicles/vehicle.h"

namespace
{
map *resolve_map( const Character *carrier, const item *item_self = nullptr )
{
    if( carrier != nullptr && carrier->world() != nullptr &&
        carrier->world()->active_map_context() != nullptr ) {
        return &carrier->world()->current_map();
    }
    if( item_self != nullptr && item_self->runtime_state().world != nullptr &&
        item_self->runtime_state().world->active_map_context() != nullptr ) {
        return &item_self->runtime_state().world->current_map();
    }
    return nullptr;
}
} // namespace


static const ammotype ammo_battery( "battery" );
static const fault_id fault_emp_reboot( "fault_emp_reboot" );
static const item_category_id item_category_container( "container" );
static const std::string flag_BLACKPOWDER_FOULING_DAMAGE( "BLACKPOWDER_FOULING_DAMAGE" );

bool ccb::domains::items::affects_fall( const item &item_self )
{
    return item_self.type ? item_self.type->fall_damage_reduction != 0 : false;
}
int ccb::domains::items::fall_damage_reduction( const item &item_self )
{
    return item_self.type->fall_damage_reduction;
}
bool ccb::domains::items::getlight( const item &item_self,  float &luminance, units::angle &width,
                                    units::angle &direction )
{
    luminance = 0;
    width = 0_degrees;
    direction = 0_degrees;
    if( item_self.runtime_state().light.luminance > 0 ) {
        luminance = static_cast<float>( item_self.runtime_state().light.luminance );
        if( item_self.runtime_state().light.width > 0 ) {  // width > 0 is a light arc
            width = units::from_degrees( item_self.runtime_state().light.width );
            direction = units::from_degrees( item_self.runtime_state().light.direction );
        }
        return true;
    } else {
        const int lumint = ccb::domains::items::getlight_emit( item_self );
        if( lumint > 0 ) {
            luminance = static_cast<float>( lumint );
            return true;
        }
    }
    return false;
}

bool ccb::domains::items::getlight( const item &item_self, const map &here, float &luminance,
                                    units::angle &width, units::angle &direction )
{
    luminance = 0;
    width = 0_degrees;
    direction = 0_degrees;
    if( item_self.runtime_state().light.luminance > 0 ) {
        luminance = static_cast<float>( item_self.runtime_state().light.luminance );
        if( item_self.runtime_state().light.width > 0 ) {  // width > 0 is a light arc
            width = units::from_degrees( item_self.runtime_state().light.width );
            direction = units::from_degrees( item_self.runtime_state().light.direction );
        }
        return true;
    } else {
        const int lumint = ccb::domains::items::getlight_emit( item_self, here );
        if( lumint > 0 ) {
            luminance = static_cast<float>( lumint );
            return true;
        }
    }
    return false;
}

namespace
{
int getlight_emit_impl( const item &item_self, const map *here )
{
    float lumint = item_self.type->light_emission;

    if( lumint == 0 ) {
        // gunmods can create light, but cache_visit_items_with() do not check items inside mod pockets
        // we will check it here
        if( item_self.is_gun() && !ccb::domains::items::gunmods( item_self ).empty() ) {
            for( const item *maybe_flashlight : ccb::domains::items::gunmods( item_self ) ) {
                if( maybe_flashlight->type->light_emission != 0 ) {
                    return getlight_emit_impl( *maybe_flashlight, here );
                }
            }
            return 0;
        }
    }

    const ccb::sim::WorldRuntime *const world =
        here != nullptr ? ccb::sim::map_world( *here ) : item_self.runtime_state().world;
    if( ccb::domains::items::ammo_required( item_self ) == 0 ||
        ( item_self.has_flag( flag_USE_UPS ) &&
          ccb::domains::items::ammo_capacity( item_self, ammo_battery, false, world ) == 0 ) ||
        item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
        return lumint;
    }
    const int ammo_left = here != nullptr
                          ? ccb::domains::items::ammo_remaining_linked( item_self, *here )
                          : item_self.ammo_remaining();
    if( ammo_left == 0 ) {
        return 0;
    }
    if( item_self.has_flag( flag_CHARGEDIM ) && item_self.is_tool() &&
        !item_self.has_flag( flag_USE_UPS ) ) {
        // check if there's a link and it has a charge rate or charge interval
        // if so, use its power supply
        if( ccb::domains::items::has_link_data( item_self ) &&
            ( ccb::domains::items::link( item_self ).charge_rate > 0 ||
              ccb::domains::items::link( item_self ).charge_interval > 0 ) ) {
            return lumint;
        }

        // If we somehow got this far without a battery/power,
        // return an illumination value of 0
        if( !ccb::domains::items::has_ammo( item_self ) ) {
            return 0;
        }

        // Falloff starts at 1/5 total charge and scales linearly from there to 0.
        const ammotype &loaded_ammo = ccb::domains::items::ammo_data( item_self )->ammo->type;
        const int cap = ccb::domains::items::ammo_capacity( item_self, loaded_ammo, false, world );
        if( cap && ammo_left < ( cap / 5 ) ) {
            lumint *= ammo_left * 5.0 / cap;
        }
    }
    return lumint;
}
} // namespace

// TODO(multimag): a multimag light-emitting tool with empty pockets will
// emit free light because this gates on ammo_required(). Fixing this needs
// a carrier-aware overload + recursive forwarding into gunmod-light path.
int ccb::domains::items::getlight_emit( const item &item_self )
{
    const ccb::sim::WorldRuntime *wr = item_self.runtime_state().world;
    if( wr == nullptr || wr->active_map_context() == nullptr ) {
        const vehicle *linked_veh = ccb::domains::items::has_link_data( item_self )
                                    ? ccb::domains::items::link( item_self ).t_veh.get()
                                    : nullptr;
        if( linked_veh != nullptr && linked_veh->world() != nullptr &&
            linked_veh->world()->active_map_context() != nullptr ) {
            wr = linked_veh->world();
        }
    }
    const map *here = ( wr != nullptr && wr->active_map_context() != nullptr )
                      ? &wr->current_map()
                      : nullptr;
    return getlight_emit_impl( item_self, here );
}

int ccb::domains::items::getlight_emit( const item &item_self, const map &here )
{
    return getlight_emit_impl( item_self, &here );
}

bool item::use_amount( const itype_id &it, int &quantity, std::list<item> &used,
                       const std::function<bool( const item & )> &filter )
{
    if( is_null() ) {
        return false;
    }
    // Remember quantity so that we can unseal self
    int old_quantity = quantity;
    std::vector<item *> removed_items;
    const std::list<item *> temp_contained_list = ccb::domains::items::all_items_ptr( *this,
            pocket_type::CONTAINER );
    std::list<item *> contained_list;
    // Reverse the list, as it's created from the top down, but we have to remove items
    // from the bottom up in order for the references to remain valid until used.
    for( item *contained : temp_contained_list ) {
        contained_list.emplace_front( contained );
    }
    for( item *contained : contained_list ) {
        if( ccb::domains::items::use_amount_internal( *( contained ),  it, quantity, used, filter ) ) {
            removed_items.push_back( contained );
        }
    }

    for( item *removed : removed_items ) {
        // Handle cases where items are removed but the pocket isn't emptied
        item *parent = this->find_parent( *removed );
        for( item_pocket *pocket : ccb::domains::items::get_standard_pockets( *( parent ) ) ) {
            if( pocket->has_item( *removed ) ) {
                pocket->unseal();
            }
        }
        this->remove_item( *removed );
    }

    if( quantity != old_quantity ) {
        on_contents_changed();
    }
    return ccb::domains::items::use_amount_internal( *this,  it, quantity, used, filter );
}

// NOLINTNEXTLINE(readability-make-member-function-const)
bool ccb::domains::items::use_amount_internal( item &item_self,  const itype_id &it, int &quantity,
        std::list<item> &used,
        const std::function<bool( const item & )> &filter )
{
    if( item_self.typeId().is_null() ) {
        return false;
    }
    if( item_self.typeId() == it && quantity > 0 && filter( item_self ) ) {
        used.push_back( item_self );
        quantity--;
        return true;
    } else {
        return false;
    }
}

bool ccb::domains::items::allow_crafting_component( const item &item_self )
{
    if( item_self.has_flag( flag_PSEUDO ) ) {
        return false;
    }

    // vehicle batteries are implemented as magazines of charge
    if( item_self.is_magazine() && item_self.ammo_types().count( ammo_battery ) ) {
        return true;
    }

    // fixes #18886 - turret installation may require items with irremovable mods
    if( item_self.is_gun() ) {
        bool valid = true;
        item_self.visit_items( [&]( const item * it, item * ) {
            if( ( &item_self ) == it ) {
                return VisitResponse::NEXT;
            }
            if( !( it->is_magazine() || ( it->is_gunmod() &&
                                          ccb::domains::items::is_irremovable( *( it ) ) ) ) ) {
                valid = false;
                return VisitResponse::ABORT;
            }
            return VisitResponse::NEXT;
        } );
        return valid;
    }

    return true;
}

void ccb::domains::items::set_item_specific_energy( item &item_self,
        const units::specific_energy &new_specific_energy )
{
    const float float_new_specific_energy = units::to_joule_per_gram( new_specific_energy );
    const float specific_heat_liquid = ccb::domains::items::get_specific_heat_liquid(
                                           item_self ); // J/g K
    const float specific_heat_solid = ccb::domains::items::get_specific_heat_solid(
                                          item_self ); // J/g K
    const float latent_heat = ccb::domains::items::get_latent_heat( item_self ); // J/g
    const float freezing_temperature = units::to_kelvin( ccb::domains::items::get_freeze_point(
                                           item_self ) );
    // Energy that the item would have if it was completely solid at freezing temperature
    const float completely_frozen_specific_energy = specific_heat_solid * freezing_temperature; // J/g
    // Energy that the item would have if it was completely liquid at freezing temperature
    const float completely_liquid_specific_energy = completely_frozen_specific_energy + latent_heat;
    float new_item_temperature = 0.0f; // K
    float freeze_percentage = 1.0f;

    if( float_new_specific_energy > completely_liquid_specific_energy ) {
        // Item is liquid
        new_item_temperature = freezing_temperature + ( float_new_specific_energy -
                               completely_liquid_specific_energy ) /
                               specific_heat_liquid;
        freeze_percentage = 0.0f;
    } else if( float_new_specific_energy < completely_frozen_specific_energy ) {
        // Item is solid
        new_item_temperature = float_new_specific_energy / specific_heat_solid;
    } else {
        // Item is partially solid
        new_item_temperature = freezing_temperature;
        freeze_percentage = ( completely_liquid_specific_energy - float_new_specific_energy ) /
                            ( completely_liquid_specific_energy - completely_frozen_specific_energy );
    }

    item_self.temperature = units::from_kelvin( new_item_temperature );
    item_self.specific_energy = new_specific_energy;
    ccb::domains::items::set_temp_flags( item_self,  item_self.temperature, freeze_percentage );
    const ccb::sim::WorldRuntime *const wr = item_self.runtime_state().world;
    ccb::domains::items::reset_temp_check(
        item_self,
        wr != nullptr ? calendar::now( wr ) :
        std::max( item_self.runtime_state().last_temp_check, item_self.runtime_state().bday ) );
}

units::specific_energy ccb::domains::items::get_specific_energy_from_temperature(
    const item &item_self,  const units::temperature
    &new_temperature )
{
    const float specific_heat_liquid = ccb::domains::items::get_specific_heat_liquid(
                                           item_self ); // J/g K
    const float specific_heat_solid = ccb::domains::items::get_specific_heat_solid(
                                          item_self ); // J/g K
    const float latent_heat = ccb::domains::items::get_latent_heat( item_self ); // J/g
    const float freezing_temperature = units::to_kelvin( ccb::domains::items::get_freeze_point(
                                           item_self ) );
    // Energy that the item would have if it was completely solid at freezing temperature
    const float completely_frozen_energy = specific_heat_solid * freezing_temperature;
    // Energy that the item would have if it was completely liquid at freezing temperature
    const float completely_liquid_energy = completely_frozen_energy + latent_heat;
    float new_specific_energy;

    if( units::to_kelvin( new_temperature ) <= freezing_temperature ) {
        new_specific_energy = specific_heat_solid * units::to_kelvin( new_temperature );
    } else {
        new_specific_energy = completely_liquid_energy + specific_heat_liquid *
                              ( units::to_kelvin( new_temperature ) - freezing_temperature );
    }
    return units::from_joule_per_gram( new_specific_energy );
}

void ccb::domains::items::set_item_temperature( item &item_self,
        units::temperature new_temperature )
{
    const float freezing_temperature = units::to_kelvin( ccb::domains::items::get_freeze_point(
                                           item_self ) );
    const float specific_heat_solid = ccb::domains::items::get_specific_heat_solid(
                                          item_self ); // J/g K
    const float latent_heat = ccb::domains::items::get_latent_heat( item_self ); // J/g

    units::specific_energy new_specific_energy =
        ccb::domains::items::get_specific_energy_from_temperature( item_self,
                new_temperature );
    float freeze_percentage = 0.0f;

    item_self.temperature = new_temperature;
    item_self.specific_energy = new_specific_energy ;

    // Energy that the item would have if it was completely solid at freezing temperature
    const float completely_frozen_specific_energy = specific_heat_solid * freezing_temperature;
    // Energy that the item would have if it was completely liquid at freezing temperature
    const float completely_liquid_specific_energy = completely_frozen_specific_energy + latent_heat;

    if( units::to_joule_per_gram( new_specific_energy ) < completely_frozen_specific_energy ) {
        // Item is solid
        freeze_percentage = 1;
    } else {
        // Item is partially solid
        freeze_percentage = ( completely_liquid_specific_energy - units::to_joule_per_gram(
                                  new_specific_energy ) ) /
                            ( completely_liquid_specific_energy - completely_frozen_specific_energy );
    }
    ccb::domains::items::set_temp_flags( item_self,  new_temperature, freeze_percentage );
    const ccb::sim::WorldRuntime *const wr = item_self.runtime_state().world;
    ccb::domains::items::reset_temp_check(
        item_self,
        wr != nullptr ? calendar::now( wr ) :
        std::max( item_self.runtime_state().last_temp_check, item_self.runtime_state().bday ) );
}

void ccb::domains::items::set_countdown( item &item_self,  int num_turns )
{
    if( num_turns < 0 ) {
        debugmsg( "Tried to set a negative countdown value %d.", num_turns );
        return;
    }
    if( !item_self.ammo_types().empty() ) {
        debugmsg( "Tried to set countdown on an item with ammo." );
        return;
    }
    item_self.charges = num_turns;
}

bool item::use_charges( const itype_id &what, int &qty, std::list<item> &used,
                        const tripoint_bub_ms &pos, const std::function<bool( const item & )> &filter,
                        Character *carrier, bool in_tools )
{
    std::vector<item *> del;

    visit_items(
    [this, &what, &qty, &used, &pos, &del, &filter, &carrier, &in_tools]( item * e, item * parent ) {
        if( qty == 0 ) {
            // found sufficient charges
            return VisitResponse::ABORT;
        }

        if( !filter( *e ) ) {
            // A reserved item hides its whole subtree, matching how the inventory guards
            // prune roots.  Other filters keep descending.
            return craft_reservation::contains_reserved(
                       carrier != nullptr ? carrier->world() : runtime_state().world, *e )
                   ? VisitResponse::SKIP
                   : VisitResponse::NEXT;
        }

        // Items that are both tools (or guns) and count_by_charges (e.g. stackable
        // TOOL components such as cotton_patchwork, glass_shard, nylon) are
        // consumed by quantity as material and must take the count_by_charges
        // split branch below. Otherwise they fall into the TOOL branch, where
        // ammo_consume mutates e->charges in place, so the copy in `used` records
        // the remaining charges instead of the amount consumed, leaves behind
        // 0-charge stacks, and triggers spurious retry over-consumption. Items
        // that are not count_by_charges continue to take the TOOL/gun path.
        // Explicit in_tools requests also consume loaded magazines and belts,
        // matching the stock counted by has_charges().
        if( ( e->is_tool() || e->is_gun() || ( in_tools && e->is_magazine() ) ) &&
            !e->count_by_charges() ) {
            if( e->typeId() == what || ( in_tools && e->ammo_current() == what ) ) {
                int n = 0;
                if( ccb::domains::items::uses_firing_requirements( *( e ) ) ) {
                    // Translate raw charges to uses; hard-fail on
                    // non-divisible to surface mis-baselined recipes.
                    const int factor = e->type ? e->type->legacy_charges_per_use_factor : 1;
                    if( factor < 1 || qty % factor != 0 ) {
                        debugmsg( "use_charges: %s requested %d charges with "
                                  "legacy_charges_per_use_factor %d (not a multiple); "
                                  "recipe / caller needs to be re-baselined to uses",
                                  e->tname(), qty, factor );
                        return VisitResponse::NEXT;
                    }
                    const int wanted_uses = qty / factor;
                    const item *const world_hint = e->runtime_state().world != nullptr ? e : this;
                    if( map *here = resolve_map( carrier, world_hint ) ) {
                        const int got_uses = ccb::domains::items::consume_tool_uses( *( e ), wanted_uses,
                                             *here, pos, carrier );
                        n = got_uses * factor;
                    } else {
                        debugmsg( "use_charges: %s requires map context to consume tool uses", e->tname() );
                    }
                } else {
                    const item *const world_hint = e->runtime_state().world != nullptr ? e : this;
                    n = ccb::domains::items::ammo_consume( *( e ), qty,
                                                           resolve_map( carrier, world_hint ), pos, carrier );
                }

                if( n > 0 ) {
                    item temp( *e );
                    used.push_back( temp );
                    qty -= n;
                    return VisitResponse::SKIP;
                }
            }
            return VisitResponse::NEXT;

        } else if( e->count_by_charges() ) {
            if( e->typeId() == what ) {
                // if can supply excess charges split required off leaving remainder in-situ
                item obj = e->split( qty );
                if( parent ) {
                    ccb::domains::items::contained_where( *( parent ),  *e )->on_contents_changed();
                    parent->on_contents_changed();
                }
                if( !obj.is_null() ) {
                    used.push_back( obj );
                    qty = 0;
                    return VisitResponse::ABORT;
                }

                qty -= e->charges;
                used.push_back( *e );
                del.push_back( e );
            }
            // items counted by charges are not themselves expected to be containers
            return VisitResponse::SKIP;
        }

        // recurse through any nested containers
        return VisitResponse::NEXT;
    } );

    bool destroy = false;
    for( item *e : del ) {
        if( e == this ) {
            destroy = true; // cannot remove ourselves...
        } else {
            remove_item( *e );
        }
    }

    return destroy;
}

void ccb::domains::items::set_snippet( item &item_self,  const snippet_id &id )
{
    if( item_self.is_null() ) {
        return;
    }
    if( !id.is_valid() ) {
        debugmsg( "there's no snippet with id %s", id.str() );
        return;
    }
    item_self.snip_id = id;
}

namespace
{
const item_category null_category;
} // namespace

const item_category &ccb::domains::items::get_category_shallow( const item &item_self )
{
    return item_self.type->category_force.is_valid() ? item_self.type->category_force.obj() :
           null_category;
}

const item_category &ccb::domains::items::get_category_of_contents( const item &item_self,
        int depth, int maxdepth,
        const time_point &now )
{
    if( depth < maxdepth && item_self.type->category_force == item_category_container ) {
        if( item_self.runtime_state().cached_category.timestamp == now ) {
            return item_self.runtime_state().cached_category.id.obj();
        }
        ++depth;
        if( item::aggregate_t const aggi = ccb::domains::items::aggregated_contents( item_self,  depth,
                                           maxdepth ); aggi ) {
            item_category const &cat = ccb::domains::items::get_category_of_contents( *( aggi.header ),  depth,
                                       maxdepth, now );
            item_self.runtime_state().cached_category = { cat.get_id(), now };
            return cat;
        }
        item_category const &cat = ccb::domains::items::get_category_shallow( item_self );
        item_self.runtime_state().cached_category = { cat.get_id(), now };
        return cat;
    }
    return ccb::domains::items::get_category_shallow( item_self );
}

bool ccb::domains::items::is_smokable( const item &item_self )
{
    return item_self.is_comestible() &&
           item_self.get_comestible()->smoking_result != itype_id::NULL_ID();
}

bool item_ptr_compare_by_charges( const item *left, const item *right )
{
    if( left->empty() ) {
        return false;
    } else if( right->empty() ) {
        return true;
    } else {
        return right->only_item().charges < left->only_item().charges;
    }
}

bool item_compare_by_charges( const item &left, const item &right )
{
    return item_ptr_compare_by_charges( &left, &right );
}

static const std::string USED_BY_IDS( "USED_BY_IDS" );
bool ccb::domains::items::already_used_by_player( const item &item_self,  const Character &p )
{
    const auto it = item_self.tags_state().item_vars.find( USED_BY_IDS );
    if( it == item_self.tags_state().item_vars.end() ) {
        return false;
    }
    // USED_BY_IDS always starts *and* ends with a ';', the search string
    // ';<id>;' matches at most one part of USED_BY_IDS, and only when exactly that
    // id has been added.
    const std::string needle = string_format( ";%d;", p.getID().get_value() );
    return it->second.str().find( needle ) != std::string::npos;
}

void ccb::domains::items::mark_as_used_by_player( item &item_self,  const Character &p )
{
    std::string used_by_ids = item_self.get_value( USED_BY_IDS ).str();
    if( used_by_ids.empty() ) {
        // *always* start with a ';'
        used_by_ids = ";";
    }
    // and always end with a ';'
    used_by_ids += string_format( "%d;", p.getID().get_value() );
    item_self.set_var( USED_BY_IDS, used_by_ids );
}

std::string ccb::domains::items::components_to_string( const item &item_self )
{
    using t_count_map = std::map<std::string, int>;
    t_count_map counts;
    for( const item_components::type_vector_pair &tvp : item_self.components ) {
        for( const item &it : tvp.second ) {
            if( !it.has_flag( flag_BYPRODUCT ) ) {
                const std::string name = it.display_name();
                counts[name]++;
            }
        }
    }
    return enumerate_as_string( counts,
    []( const std::pair<std::string, int> &entry ) {
        return entry.second != 1
               ? string_format( pgettext( "components count", "%d x %s" ), entry.second, entry.first )
               : entry.first;
    }, enumeration_conjunction::none );
}

uint64_t ccb::domains::items::make_component_hash( const item &item_self )
{
    std::string concatenated_ids;
    for( const item_components::type_vector_pair &tvp : item_self.components ) {
        for( size_t i = 0; i < tvp.second.size(); ++i ) {
            concatenated_ids += tvp.first.str();
        }
    }

    std::hash<std::string> hasher;
    return hasher( concatenated_ids );
}

bool ccb::domains::items::needs_processing( const item &item_self )
{
    return ccb::domains::items::processing_speed( item_self ) != item::NO_PROCESSING;
}

namespace
{
bool has_processing_item_vars( const item &item_self )
{
    const auto &tags = item_self.tags_state();
    if( !tags.has_item_vars_ ) {
        return false;
    }
    const auto &vars = *tags.item_vars;
    return vars.size() > 1 ||
           ( vars.size() == 1 && vars.find( "magazine_converted" ) == vars.end() );
}
} // namespace

bool ccb::domains::items::has_processing_work( const item &item_self )
{
    return item_self.active || item_self.ethereal || item_self.wetness > 0 ||
           ccb::domains::items::has_link_data( item_self ) || item_self.relic_data ||
           has_processing_item_vars( item_self ) || !item_self.faults.empty() ||
           !item_self.get_contents().empty_with_no_mods();
}

int ccb::domains::items::processing_speed( const item &item_self )
{
    if( item_self.is_corpse() || item_self.is_comestible() ) {
        return to_turns<int>( 10_minutes );
    }

    if( item_self.active || item_self.ethereal || item_self.wetness ||
        ccb::domains::items::has_link_data( item_self ) ||
        item_self.has_flag( flag_RADIO_ACTIVATION ) ||
        ccb::domains::items::has_relic_recharge( item_self ) ||
        ccb::domains::items::has_fault_flag( item_self,  flag_BLACKPOWDER_FOULING_DAMAGE ) ||
        item_self.get_var( "gun_heat", 0 ) > 0 ||
        ccb::domains::items::has_fault( item_self,  fault_emp_reboot ) ) {
        // Unless otherwise indicated, update every turn.
        return 1;
    }

    return item::NO_PROCESSING;
}
