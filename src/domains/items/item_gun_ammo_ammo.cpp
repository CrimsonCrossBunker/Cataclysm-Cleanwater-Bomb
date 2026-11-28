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
#include "vehicle.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "item_core_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"

static const ammotype ammo_battery( "battery" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );

int item::shots_remaining( const map &here, const Character *carrier ) const
{
    if( uses_firing_requirements() ) {
        const gun_mode_id mode = is_gun() ? gun_get_mode_id() : gun_mode_DEFAULT;
        if( firing_mode_blocked( mode ) ) {
            return 0;
        }
        const std::vector<pocket_consumption_entry> *entries =
            ccb::internal::item_core_split::resolve_firing_entries( *this, mode );
        if( entries == nullptr || entries->empty() ) {
            return 0;
        }
        map &mut_here = const_cast<map &>( here );
        return ccb::internal::item_core_split::feasible_uses_with_external_power( *this, *entries, INT_MAX,
                mut_here, carrier );
    }
    int ret = 1000; // Arbitrary large number for things that do not require ammo.
    if( ammo_required() ) {
        ret = std::min( ammo_remaining_linked( here,  carrier ) / ammo_required(), ret );
    }
    if( get_gun_energy_drain() > 0_kJ ) {
        ret = std::min( static_cast<int>( energy_remaining( carrier ) / get_gun_energy_drain() ), ret );
    }
    return ret;
}

int item::ammo_remaining( const map &here, const std::set<ammotype> &ammo, const Character *carrier,
                          const bool include_linked ) const
{
    const bool is_tool_with_carrier = carrier != nullptr && is_tool();

    if( is_tool_with_carrier && has_flag( flag_USES_NEARBY_AMMO ) && !ammo.empty() ) {
        const temp_crafting_inventory &crafting_inventory = carrier->crafting_inventory();
        const ammotype &a = *ammo.begin();
        return crafting_inventory.charges_of( a->default_ammotype(), INT_MAX );
    }

    int ret = 0;

    // Sum ammo across every loaded MAGAZINE_WELL pocket.
    // TODO(multimag): aggregate; per-well callers use the indexed overload.
    for( const item *mag : magazines_current() ) {
        ret += mag->ammo_remaining( );
    }

    // Integral MAGAZINE pockets sitting alongside wells (multimag).
    // is_magazine() hosts are covered by the dedicated branch below.
    if( !is_magazine() ) {
        for( const item_pocket *p : get_pockets( []( const item_pocket & q ) {
        return q.is_type( pocket_type::MAGAZINE );
        } ) ) {
            for( const item *e : p->all_items_top() ) {
                if( e->has_flag( flag_CASING ) ) {
                    continue;
                }
                if( !e->is_ammo() ) {
                    continue;
                }
                if( !ammo.empty() && ammo.find( e->ammo_type() ) == ammo.end() ) {
                    continue;
                }
                ret += e->charges > 0 ? e->charges : 1;
            }
        }
    }

    // Cable connections
    if( include_linked && link_length() >= 0 &&
        link().efficiency >= ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ) {
        if( link().t_veh ) {
            ret += link().t_veh->connected_battery_power_level( here ).first;
        } else {
            const optional_vpart_position vp = here.veh_at( link().t_abs_pos );
            if( vp ) {
                ret += vp->vehicle().connected_battery_power_level( here ).first;
            }
        }
    }

    // Non ammo using item that uses charges
    if( ammo.empty() ) {
        ret += charges;
    }

    // Magazines and integral magazines on their own
    if( is_magazine() ) {
        for( const item *e : contents.all_items_top( pocket_type::MAGAZINE ) ) {
            if( e->is_ammo() ) {
                ret += e->charges;
            }
        }
    }

    // Handle non-magazines with ammo_restriction in a CONTAINER type pocket (like quivers)
    if( magazines_current().empty() && !is_magazine() && !ammo.empty() ) {
        for( const item *e : contents.all_items_top( pocket_type::CONTAINER ) ) {
            if( e->is_ammo() && ammo.find( e->ammo_type() ) != ammo.end() ) {
                ret += e->charges;
            }
        }
    }

    // UPS/bionic power can replace ammo requirement.
    // Only for tools. Guns should always use energy_drain for electricity use.
    if( is_tool_with_carrier ) {
        if( has_flag( flag_USES_BIONIC_POWER ) ) {
            ret += units::to_kilojoule( carrier->get_power_level() );
        }
        if( has_flag( flag_USE_UPS ) ) {
            ret += units::to_kilojoule( ccb::domains::character::available_ups( *(carrier) ) );
        }
    }

    return ret;
}

int item::ammo_remaining_linked( const map &here, const Character *carrier ) const
{
    std::set<ammotype> ammo = ammo_types();
    return ammo_remaining( here, ammo, carrier, true );
}
int item::ammo_remaining( const Character *carrier ) const
{
    std::set<ammotype> ammo = ammo_types();
    return ammo_remaining( get_map(), ammo, carrier, false ); // get_map() is a dummy parameter here.
}

int item::ammo_remaining_linked( const map &here ) const
{
    return ammo_remaining_linked( here, nullptr );
}

int item::ammo_remaining( ) const
{
    return ammo_remaining( nullptr );
}

bool item::uses_energy() const
{
    if( is_vehicle_battery() ) {
        return true;
    }
    for( const item *mag : magazines_current() ) {
        if( mag && mag->uses_energy() ) {
            return true;
        }
    }
    return has_flag( flag_USES_BIONIC_POWER ) ||
           has_flag( flag_USE_UPS ) ||
           ( is_magazine() && ammo_capacity( ammo_battery ) > 0 );
}

bool item::is_chargeable() const
{
    if( !uses_energy() ) {
        return false;
    }
    // Bionic-powered items have ammo_capacity tied to player bionic storage,
    // so they can't actually receive charge unless they also carry a magazine.
    if( has_flag( flag_USES_BIONIC_POWER ) && magazines_current().empty() ) {
        return false;
    }
    // Compare battery-flavored stock vs battery-flavored capacity so a
    // mixed projectile + battery multimag tool doesn't read full just
    // because its non-battery wells are loaded.
    int battery_charges = 0;
    int battery_capacity = 0;
    for( const item *mag : magazines_current() ) {
        if( mag && mag->ammo_capacity( ammo_battery ) > 0 ) {
            battery_charges += mag->ammo_remaining();
            battery_capacity += mag->ammo_capacity( ammo_battery );
        }
    }
    if( battery_capacity == 0 ) {
        battery_capacity = ammo_capacity( ammo_battery );
        battery_charges = ammo_remaining();
    }
    return battery_charges < battery_capacity;
}

units::energy item::energy_remaining( const Character *carrier ) const
{
    return energy_remaining( carrier, false );
}

units::energy item::energy_remaining( const Character *carrier, bool ignoreExternalSources ) const
{
    units::energy ret = 0_kJ;

    // Sum across every loaded MAGAZINE_WELL; mixed projectile+battery
    // multimag items would otherwise read only the first well's energy.
    for( const item *mag : magazines_current() ) {
        if( mag ) {
            ret += mag->energy_remaining( carrier );
        }
    }

    if( !ignoreExternalSources ) {

        // Future energy based batteries
        if( is_vehicle_battery() ) {
            ret += energy;
        }

        // Power from bionic
        if( carrier != nullptr && has_flag( flag_USES_BIONIC_POWER ) ) {
            ret += carrier->get_power_level();
        }

        // Extra power from UPS
        if( carrier != nullptr && has_flag( flag_USE_UPS ) ) {
            ret += ccb::domains::character::available_ups( *(carrier) );
        }
    };

    // Battery(ammo) contained within
    if( is_magazine() ) {
        ret += energy;
        for( const item *e : contents.all_items_top( pocket_type::MAGAZINE ) ) {
            if( e->ammo_type() == ammo_battery ) {
                ret += units::from_kilojoule( static_cast<std::int64_t>( e->charges ) );
            }
        }
    }

    return ret;
}

int item::remaining_ammo_capacity() const
{
    if( ammo_types().empty() ) {
        return 0;
    }

    // First-loaded-mag fallback; per-pocket callers use the dedicated overload.
    if( const item *mag = magazine_current() ) {
        return mag->remaining_ammo_capacity();
    }

    // Integral mag: ammo_remaining() excludes MAGAZINE_WELL here.
    const itype *loaded_ammo = ammo_data();
    if( loaded_ammo == nullptr ) {
        loaded_ammo = item::find_type( ammo_default() );
    }
    if( !loaded_ammo || !loaded_ammo->ammo ) {
        return 0;
    }
    // Clamp: a capacity-shrinking mod can leave an integral pocket overfilled.
    return std::max( 0, ammo_capacity( loaded_ammo->ammo->type ) - ammo_remaining( ) );
}

// Returns the MAGAZINE_WELL pocket at well_idx in contents, or nullptr if
// out of range or the pocket at that index is not a MAGAZINE_WELL.
static const item_pocket *well_pocket_at( const item &it, int well_idx )
{
    if( well_idx < 0 ) {
        return nullptr;
    }
    const std::vector<const item_pocket *> all = it.get_pockets(
    []( const item_pocket & ) {
        return true;
    } );
    if( well_idx >= static_cast<int>( all.size() ) ) {
        return nullptr;
    }
    const item_pocket *p = all[well_idx];
    if( !p->is_type( pocket_type::MAGAZINE_WELL ) ) {
        return nullptr;
    }
    return p;
}

int item::ammo_remaining( int well_idx ) const
{
    const item_pocket *p = well_pocket_at( *this, well_idx );
    if( p == nullptr ) {
        return 0;
    }
    const item *mag = p->magazine_current();
    return mag ? mag->ammo_remaining() : 0;
}

int item::ammo_capacity( int well_idx ) const
{
    const item_pocket *p = well_pocket_at( *this, well_idx );
    if( p == nullptr ) {
        return 0;
    }
    const item *mag = p->magazine_current();
    if( !mag ) {
        return 0;
    }
    const itype *adata = mag->ammo_data();
    if( adata ) {
        return mag->ammo_capacity( adata->ammo->type );
    }
    const itype_id default_ammo = mag->ammo_default();
    if( !default_ammo.is_null() && default_ammo->ammo ) {
        return mag->ammo_capacity( default_ammo->ammo->type );
    }
    return 0;
}

int item::remaining_ammo_capacity( int well_idx ) const
{
    const item_pocket *p = well_pocket_at( *this, well_idx );
    if( p == nullptr ) {
        return 0;
    }
    const item *mag = p->magazine_current();
    return mag ? mag->remaining_ammo_capacity() : 0;
}

int item::ammo_capacity( const ammotype &ammo, bool include_linked ) const
{
    map &here = get_map();

    if( include_linked && has_link_data() ) {
        return link().t_veh ? link().t_veh->connected_battery_power_level( here ).second : 0;
    }

    // Route per-ammotype lookup through the matching pocket; magazine_current()
    // returns the first loaded mag regardless of ammotype and misreports here.
    if( const item_pocket *p = pocket_for_ammo( ammo ) ) {
        if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
            if( const item *mag = p->magazine_current() ) {
                return mag->ammo_capacity( ammo );
            }
            // Multimag hosts surface the default mag's capacity for unloaded
            // wells so item info shows the projected per-well number. Single-
            // well guns keep returning 0 so "is this loaded?" stays correct.
            if( uses_firing_requirements() ) {
                const itype_id default_mag = p->magazine_default();
                if( !default_mag.is_null() && default_mag->magazine ) {
                    return default_mag->magazine->capacity;
                }
            }
        } else {
            const auto &restrictions = p->get_pocket_data()
                                       ? p->get_pocket_data()->ammo_restriction
                                       : std::map<ammotype, int> {};
            if( restrictions.find( ammo ) != restrictions.end() ) {
                // pocket-level applies any installed capacity_mods scaling
                return p->ammo_capacity( ammo );
            }
        }
    }

    if( const item *mag = magazine_current() ) {
        return mag->ammo_capacity( ammo );
    }
    if( has_flag( flag_USES_BIONIC_POWER ) ) {
        return units::to_kilojoule( get_player_character().get_max_power_level() );
    }

    if( contents.has_pocket_type( pocket_type::MAGAZINE ) ) {
        return contents.ammo_capacity( ammo );
    }
    if( is_magazine() ) {
        return type->magazine->capacity;
    }
    return 0;
}

int item::ammo_required() const
{
    if( is_gun() ) {
        if( type->gun->ammo.empty() ) {
            return 0;
        } else {
            int modifier = 0;
            float multiplier = 1.0f;
            for( const item *mod : gunmods() ) {
                modifier += mod->type->gunmod->ammo_to_fire_modifier;
                multiplier *= mod->type->gunmod->ammo_to_fire_multiplier;
            }
            return ( type->gun->ammo_to_fire * multiplier ) + modifier;
        }
    }

    return type->charges_to_use();
}

item &item::first_ammo()
{
    return contents.first_ammo();
}

const item &item::first_ammo() const
{
    return contents.first_ammo();
}

bool item::ammo_sufficient( const Character *carrier, int qty ) const
{
    map &here = get_map();

    if( count_by_charges() ) {
        return ammo_remaining_linked( here, carrier ) >= qty;
    }

    if( is_comestible() ) {
        return true;
    }

    return shots_remaining( here, carrier ) >= qty;
}

bool item::ammo_sufficient( const Character *carrier, const std::string &method, int qty ) const
{
    auto iter = type->ammo_scale.find( method );
    if( iter != type->ammo_scale.end() ) {
        qty *= iter->second;
    }

    return ammo_sufficient( carrier, qty );
}

int item::ammo_consume( int qty, const tripoint_bub_ms &pos, Character *carrier )
{
    return item::ammo_consume( qty, get_map(), pos, carrier );
}

int item::ammo_consume( int qty, map &here, const tripoint_bub_ms &pos, Character *carrier )
{
    if( qty < 0 ) {
        debugmsg( "Cannot consume negative quantity of ammo for %s", tname() );
        return 0;
    }
    if( uses_firing_requirements() ) {
        debugmsg( "ammo_consume(%d) called on multimag item %s; caller must use "
                  "consume_shots / consume_tool_uses instead", qty, tname() );
        return 0;
    }
    const int wanted_qty = qty;
    const bool is_tool_with_carrier = carrier != nullptr && is_tool();

    if( is_tool_with_carrier && has_flag( flag_USES_NEARBY_AMMO ) ) {
        const ammotype ammo = ammo_type();
        if( !ammo.is_null() ) {
            const temp_crafting_inventory &carrier_inventory = carrier->crafting_inventory( &here );
            itype_id ammo_type = ammo->default_ammotype();
            const int charges_avalable = carrier_inventory.charges_of( ammo_type, INT_MAX );

            qty = std::min( wanted_qty, charges_avalable );

            std::vector<item_comp> components;
            components.emplace_back( ammo_type, qty );
            carrier->consume_items( components, 1 );
            return wanted_qty - qty;
        }
    }

    // Consume power from appliances/vehicles connected with cables
    if( has_link_data() ) {
        if( link().t_veh && link().efficiency >= ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ) {
            qty = link().t_veh->discharge_battery( here, qty, true );
        } else {
            const optional_vpart_position vp = here.veh_at( link().t_abs_pos );
            if( vp ) {
                qty = vp->vehicle().discharge_battery( here, qty, true );
            }
        }
    }

    // Consume charges loaded in the item or its magazines
    if( is_magazine() || uses_magazine() ) {
        qty -= contents.ammo_consume( qty, &here, pos );
        if( ammo_capacity( ammo_battery ) == 0 && carrier != nullptr ) {
            carrier->invalidate_weight_carried_cache();
        }
    }

    // Dirty fix: activating a container of meds leads here, and used to use up all of the charges.
    if( is_medication() && charges > 1 ) {
        int charg_used = std::min( charges, qty );
        charges -= charg_used;
        qty -= charg_used;
    }

    // Some weird internal non-item charges (used by grenades)
    if( is_tool() && type->tool->ammo_id.empty() ) {
        int charg_used = std::min( charges, qty );
        charges -= charg_used;
        qty -= charg_used;
    }

    bool is_off_grid_powered = has_flag( flag_USE_UPS ) || has_flag( flag_USES_BIONIC_POWER );

    // Modded tools can consume UPS/bionic energy instead of ammo.
    // Guns handle energy in energy_consume()
    if( is_tool_with_carrier && is_off_grid_powered ) {
        units::energy wanted_energy = units::from_kilojoule( static_cast<std::int64_t>( qty ) );

        if( has_flag( flag_USE_UPS ) ) {
            wanted_energy -= ccb::domains::character::consume_ups( *(carrier),  wanted_energy );
        }

        if( has_flag( flag_USES_BIONIC_POWER ) ) {
            units::energy bio_used = std::min( carrier->get_power_level(), wanted_energy );
            ccb::domains::character::mod_power_level( *(carrier),  -bio_used );
            wanted_energy -= bio_used;
        }

        // It is possible for this to cause rounding error due to different precision of energy
        // But that can happen only if there was not enough ammo and you shouldn't be able to use without sufficient ammo
        qty = units::to_kilojoule( wanted_energy );
    }
    return wanted_qty - qty;
}

units::energy item::energy_consume( units::energy qty, const tripoint_bub_ms &pos,
                                    Character *carrier,
                                    float fuel_efficiency )
{
    return item::energy_consume( qty, &get_map(), pos, carrier, fuel_efficiency );
}

units::energy item::energy_consume( units::energy qty, map *here, const tripoint_bub_ms &pos,
                                    Character *carrier,
                                    float fuel_efficiency )
{
    if( qty < 0_kJ ) {
        debugmsg( "Cannot consume negative quantity of energy for %s", tname() );
        return 0_kJ;
    }

    const units::energy wanted_energy = qty;

    // Consume battery(ammo) and other fuel (if allowed)
    if( is_battery() || fuel_efficiency >= 0 ) {
        int consumed_kj = contents.ammo_consume( units::to_kilojoule( qty ), here, pos, fuel_efficiency );
        qty -= units::from_kilojoule( static_cast<std::int64_t>( consumed_kj ) );
        // Either we're out of juice or truncating the value above means we didn't drain quite enough.
        // In the latter case at least this will bump up energy enough to satisfy the remainder,
        // if not it will drain the item all the way.
        // TODO: reconsider what happens with fuel burning, right now this stashes
        // the remainder of energy from burning the fuel in the item in question,
        // which potentially allows it to burn less fuel next time.
        // Do we want an implicit 1kJ battery in the generator to smooth things out?
        if( qty > energy ) {
            int64_t residual_drain = contents.ammo_consume( 1, here, pos, fuel_efficiency );
            energy += units::from_kilojoule( residual_drain );
        }
        if( qty > energy ) {
            qty -= energy;
            energy = 0_J;
        } else {
            energy -= qty;
            qty = 0_J;
        }
    }

    // Consume energy from contained magazine
    for( item *mag : magazines_current() ) {
        qty -= mag->energy_consume( qty, here, pos, carrier );
        if( qty == 0_kJ ) {
            break;
        }
    }

    // Consume UPS energy from various sources
    if( carrier != nullptr && has_flag( flag_USE_UPS ) ) {
        qty -= ccb::domains::character::consume_ups( *(carrier),  qty );
    }

    // Consume bio energy
    if( carrier != nullptr && has_flag( flag_USES_BIONIC_POWER ) ) {
        units::energy bio_used = std::min( carrier->get_power_level(), qty );
        ccb::domains::character::mod_power_level( *(carrier),  -bio_used );
        qty -= bio_used;
    }

    return wanted_energy - qty;
}

int item::activation_consume( int qty, const tripoint_bub_ms &pos, Character *carrier )
{
    if( uses_firing_requirements() ) {
        return consume_tool_uses( qty, get_map(), pos, carrier );
    }
    return ammo_consume( qty * ammo_required(), pos, carrier );
}
