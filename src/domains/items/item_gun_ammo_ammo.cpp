#include <algorithm>
#include <climits>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/items/ammo.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_martial_arts.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/items/flag.h"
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
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "item_core_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "sim/map/map_world_access.h"
#include "domains/map/map_query_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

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

map *resolve_map( const vehicle &veh, const item *item_self = nullptr )
{
    if( veh.world() != nullptr && veh.world()->active_map_context() != nullptr ) {
        return &veh.world()->current_map();
    }
    if( item_self != nullptr && item_self->runtime_state().world != nullptr &&
        item_self->runtime_state().world->active_map_context() != nullptr ) {
        return &item_self->runtime_state().world->current_map();
    }
    return nullptr;
}
} // namespace

static const ammotype ammo_battery( "battery" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );

namespace
{
int ammo_remaining_impl( const item &item_self, const map *here, const std::set<ammotype> &ammo,
                         const Character *carrier, const bool include_linked )
{
    const bool is_tool_with_carrier = carrier != nullptr && item_self.is_tool();

    if( is_tool_with_carrier && item_self.has_flag( flag_USES_NEARBY_AMMO ) && !ammo.empty() ) {
        const temp_crafting_inventory &crafting_inventory = carrier->crafting_inventory();
        const ammotype &a = *ammo.begin();
        return crafting_inventory.charges_of( a->default_ammotype(), INT_MAX );
    }

    int ret = 0;

    // Sum ammo across every loaded MAGAZINE_WELL pocket.
    // TODO(multimag): aggregate; per-well callers use the indexed overload.
    for( const item *mag : ccb::domains::items::magazines_current( item_self ) ) {
        ret += mag->ammo_remaining( );
    }

    // Integral MAGAZINE pockets sitting alongside wells (multimag).
    // is_magazine() hosts are covered by the dedicated branch below.
    if( !item_self.is_magazine() ) {
        for( const item_pocket *p : ccb::domains::items::get_pockets( item_self,  [](
        const item_pocket & q ) {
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
    if( include_linked && here != nullptr && ccb::domains::items::link_length( item_self ) >= 0 &&
        ccb::domains::items::link( item_self ).efficiency >=
        ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ) {
        if( ccb::domains::items::link( item_self ).t_veh ) {
            ret += ccb::domains::items::link( item_self ).t_veh->connected_battery_power_level( *here ).first;
        } else {
            const optional_vpart_position vp = ccb::domains::maps::veh_at( *here,
                                               ccb::domains::items::link( item_self ).t_abs_pos );
            if( vp ) {
                ret += vp->vehicle().connected_battery_power_level( *here ).first;
            }
        }
    }

    // Non ammo using item that uses charges
    if( ammo.empty() ) {
        ret += item_self.charges;
    }

    // Magazines and integral magazines on their own
    if( item_self.is_magazine() ) {
        for( const item *e : item_self.get_contents().all_items_top( pocket_type::MAGAZINE ) ) {
            if( e->is_ammo() ) {
                ret += e->charges;
            }
        }
    }

    // Handle non-magazines with ammo_restriction in a CONTAINER type pocket (like quivers)
    if( ccb::domains::items::magazines_current( item_self ).empty() && !item_self.is_magazine() &&
        !ammo.empty() ) {
        for( const item *e : item_self.get_contents().all_items_top( pocket_type::CONTAINER ) ) {
            if( e->is_ammo() && ammo.find( e->ammo_type() ) != ammo.end() ) {
                ret += e->charges;
            }
        }
    }

    // UPS/bionic power can replace ammo requirement.
    // Only for tools. Guns should always use energy_drain for electricity use.
    if( is_tool_with_carrier ) {
        if( item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
            ret += units::to_kilojoule( carrier->get_power_level() );
        }
        if( item_self.has_flag( flag_USE_UPS ) ) {
            ret += units::to_kilojoule( ccb::domains::character::available_ups( *( carrier ) ) );
        }
    }

    if( item_self.is_gun() ) {
        const itype_id ch = ccb::domains::items::chambered_ammo_id( item_self );
        if( !ch.is_null() &&
            ( ammo.empty() || ( ch->ammo && ammo.find( ch->ammo->type ) != ammo.end() ) ) ) {
            ret += 1;
        }
    }

    return ret;
}

int shots_remaining_impl( const item &item_self, const map *here, const Character *carrier )
{
    if( ccb::domains::items::uses_firing_requirements( item_self ) ) {
        const gun_mode_id mode = item_self.is_gun() ? ccb::domains::items::gun_get_mode_id(
                                     item_self ) : gun_mode_DEFAULT;
        if( ccb::domains::items::firing_mode_blocked( item_self,  mode ) ) {
            return 0;
        }
        const std::vector<pocket_consumption_entry> *entries =
            ccb::internal::item_core_split::resolve_firing_entries( item_self, mode );
        if( entries == nullptr || entries->empty() ) {
            return 0;
        }
        if( here != nullptr ) {
            map &mut_here = const_cast<map &>( *here );
            return ccb::internal::item_core_split::feasible_uses_with_external_power( item_self, *entries,
                    INT_MAX,
                    mut_here, carrier );
        }
        const int external_pool = ccb::domains::items::available_ups_charges( item_self, carrier ) +
                                  ccb::domains::items::available_bionic_charges( item_self, carrier );
        return ccb::internal::item_core_split::feasible_uses( item_self, *entries, INT_MAX, external_pool );
    }
    int ret = 1000; // Arbitrary large number for things that do not require ammo.
    if( ccb::domains::items::ammo_required( item_self ) ) {
        ret = std::min( ammo_remaining_impl( item_self, here, item_self.ammo_types(), carrier,
                                             here != nullptr ) /
                        ccb::domains::items::ammo_required( item_self ), ret );
    }
    if( ccb::domains::items::get_gun_energy_drain( item_self ) > 0_kJ ) {
        ret = std::min( static_cast<int>( ccb::domains::items::energy_remaining( item_self,
                                          carrier ) / ccb::domains::items::get_gun_energy_drain( item_self ) ), ret );
    }
    return ret;
}
} // namespace

int ccb::domains::items::shots_remaining( const item &item_self,  const map &here,
        const Character *carrier )
{
    return shots_remaining_impl( item_self, &here, carrier );
}

int item::ammo_remaining( const map &here, const std::set<ammotype> &ammo, const Character *carrier,
                          const bool include_linked ) const
{
    return ammo_remaining_impl( *this, &here, ammo, carrier, include_linked );
}

int ccb::domains::items::ammo_remaining_linked( const item &item_self,  const map &here,
        const Character *carrier )
{
    std::set<ammotype> ammo = item_self.ammo_types();
    return item_self.ammo_remaining( here, ammo, carrier, true );
}
int item::ammo_remaining( const Character *carrier ) const
{
    std::set<ammotype> ammo = ammo_types();
    return ammo_remaining_impl( *this, nullptr, ammo, carrier, false );
}

int ccb::domains::items::ammo_remaining_linked( const item &item_self,  const map &here )
{
    return ccb::domains::items::ammo_remaining_linked( item_self,  here, nullptr );
}

int item::ammo_remaining( ) const
{
    return ammo_remaining( nullptr );
}

bool ccb::domains::items::uses_energy( const item &item_self )
{
    if( ccb::domains::items::is_vehicle_battery( item_self ) ) {
        return true;
    }
    for( const item *mag : ccb::domains::items::magazines_current( item_self ) ) {
        if( mag && ccb::domains::items::uses_energy( *( mag ) ) ) {
            return true;
        }
    }
    return item_self.has_flag( flag_USES_BIONIC_POWER ) ||
           item_self.has_flag( flag_USE_UPS ) ||
           ( item_self.is_magazine() && ccb::domains::items::ammo_capacity( item_self,  ammo_battery ) > 0 );
}

bool ccb::domains::items::is_chargeable( const item &item_self )
{
    if( !ccb::domains::items::uses_energy( item_self ) ) {
        return false;
    }
    // Bionic-powered items have ammo_capacity tied to player bionic storage,
    // so they can't actually receive charge unless they also carry a magazine.
    if( item_self.has_flag( flag_USES_BIONIC_POWER ) &&
        ccb::domains::items::magazines_current( item_self ).empty() ) {
        return false;
    }
    // Compare battery-flavored stock vs battery-flavored capacity so a
    // mixed projectile + battery multimag tool doesn't read full just
    // because its non-battery wells are loaded.
    int battery_charges = 0;
    int battery_capacity = 0;
    for( const item *mag : ccb::domains::items::magazines_current( item_self ) ) {
        if( mag && ccb::domains::items::ammo_capacity( *( mag ),  ammo_battery ) > 0 ) {
            battery_charges += mag->ammo_remaining();
            battery_capacity += ccb::domains::items::ammo_capacity( *( mag ),  ammo_battery );
        }
    }
    if( battery_capacity == 0 ) {
        battery_capacity = ccb::domains::items::ammo_capacity( item_self,  ammo_battery );
        battery_charges = item_self.ammo_remaining();
    }
    return battery_charges < battery_capacity;
}

units::energy ccb::domains::items::energy_remaining( const item &item_self,
        const Character *carrier )
{
    return ccb::domains::items::energy_remaining( item_self,  carrier, false );
}

units::energy ccb::domains::items::energy_remaining( const item &item_self,
        const Character *carrier, bool ignoreExternalSources )
{
    units::energy ret = 0_kJ;

    // Sum across every loaded MAGAZINE_WELL; mixed projectile+battery
    // multimag items would otherwise read only the first well's energy.
    for( const item *mag : ccb::domains::items::magazines_current( item_self ) ) {
        if( mag ) {
            ret += ccb::domains::items::energy_remaining( *( mag ),  carrier );
        }
    }

    if( !ignoreExternalSources ) {

        // Future energy based batteries
        if( ccb::domains::items::is_vehicle_battery( item_self ) ) {
            ret += item_self.energy;
        }

        // Power from bionic
        if( carrier != nullptr && item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
            ret += carrier->get_power_level();
        }

        // Extra power from UPS
        if( carrier != nullptr && item_self.has_flag( flag_USE_UPS ) ) {
            ret += ccb::domains::character::available_ups( *( carrier ) );
        }
    };

    // Battery(ammo) contained within
    if( item_self.is_magazine() ) {
        ret += item_self.energy;
        for( const item *e : item_self.get_contents().all_items_top( pocket_type::MAGAZINE ) ) {
            if( e->ammo_type() == ammo_battery ) {
                ret += units::from_kilojoule( static_cast<std::int64_t>( e->charges ) );
            }
        }
    }

    return ret;
}

int ccb::domains::items::remaining_ammo_capacity( const item &item_self )
{
    if( item_self.ammo_types().empty() ) {
        return 0;
    }

    // First-loaded-mag fallback; per-pocket callers use the dedicated overload.
    if( const item *mag = ccb::domains::items::magazine_current( item_self ) ) {
        return ccb::domains::items::remaining_ammo_capacity( *( mag ) );
    }

    // Integral mag: ammo_remaining() excludes MAGAZINE_WELL here.
    const itype *loaded_ammo = ccb::domains::items::ammo_data( item_self );
    if( loaded_ammo == nullptr ) {
        loaded_ammo = item::find_type( item_self.ammo_default() );
    }
    if( !loaded_ammo || !loaded_ammo->ammo ) {
        return 0;
    }
    // Clamp: a capacity-shrinking mod can leave an integral pocket overfilled.
    const int mag_only = item_self.ammo_remaining() - ccb::domains::items::chamber_ammo_count(
                             item_self );
    return std::max( 0, ccb::domains::items::ammo_capacity( item_self,
                     loaded_ammo->ammo->type ) - mag_only );
}

// Returns the MAGAZINE_WELL pocket at well_idx in contents, or nullptr if
// out of range or the pocket at that index is not a MAGAZINE_WELL.
static const item_pocket *well_pocket_at( const item &it, int well_idx )
{
    if( well_idx < 0 ) {
        return nullptr;
    }
    const std::vector<const item_pocket *> all = ccb::domains::items::get_pockets( it,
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

int ccb::domains::items::ammo_capacity( const item &item_self,  int well_idx )
{
    const item_pocket *p = well_pocket_at( item_self, well_idx );
    if( p == nullptr ) {
        return 0;
    }
    const item *mag = p->magazine_current();
    if( !mag ) {
        return 0;
    }
    const itype *adata = ccb::domains::items::ammo_data( *( mag ) );
    if( adata ) {
        return ccb::domains::items::ammo_capacity( *( mag ),  adata->ammo->type );
    }
    const itype_id default_ammo = mag->ammo_default();
    if( !default_ammo.is_null() && default_ammo->ammo ) {
        return ccb::domains::items::ammo_capacity( *( mag ),  default_ammo->ammo->type );
    }
    return 0;
}

int ccb::domains::items::remaining_ammo_capacity( const item &item_self,  int well_idx )
{
    const item_pocket *p = well_pocket_at( item_self, well_idx );
    if( p == nullptr ) {
        return 0;
    }
    const item *mag = p->magazine_current();
    return mag ? ccb::domains::items::remaining_ammo_capacity( *( mag ) ) : 0;
}

int ccb::domains::items::ammo_capacity( const item &item_self,  const ammotype &ammo,
                                        bool include_linked )
{
    return ccb::domains::items::ammo_capacity( item_self, ammo, include_linked,
            item_self.runtime_state().world );
}

int ccb::domains::items::ammo_capacity( const item &item_self,  const ammotype &ammo,
                                        bool include_linked, const ccb::sim::WorldRuntime *world )
{
    if( include_linked && ccb::domains::items::has_link_data( item_self ) ) {
        const vehicle *linked_veh = ccb::domains::items::link( item_self ).t_veh.get();
        if( linked_veh == nullptr ) {
            return 0;
        }
        map *here = ( world != nullptr && world->active_map_context() != nullptr )
                    ? &world->current_map()
                    : resolve_map( *linked_veh, &item_self );
        return here != nullptr ? linked_veh->connected_battery_power_level( *here ).second : 0;
    }

    // Route per-ammotype lookup through the matching pocket; magazine_current()
    // returns the first loaded mag regardless of ammotype and misreports here.
    if( const item_pocket *p = ccb::domains::items::pocket_for_ammo( item_self,  ammo ) ) {
        if( p->is_type( pocket_type::MAGAZINE_WELL ) ) {
            if( const item *mag = p->magazine_current() ) {
                return ccb::domains::items::ammo_capacity( *( mag ), ammo, false, world );
            }
            // Multimag hosts surface the default mag's capacity for unloaded
            // wells so item info shows the projected per-well number. Single-
            // well guns keep returning 0 so "is this loaded?" stays correct.
            if( ccb::domains::items::uses_firing_requirements( item_self ) ) {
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

    if( const item *mag = ccb::domains::items::magazine_current( item_self ) ) {
        return ccb::domains::items::ammo_capacity( *( mag ), ammo, false, world );
    }
    if( item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
        return world != nullptr ? units::to_kilojoule( world->player().get_max_power_level() ) : 0;
    }

    if( item_self.get_contents().has_pocket_type( pocket_type::MAGAZINE ) ) {
        return item_self.get_contents().ammo_capacity( ammo );
    }
    if( item_self.is_magazine() ) {
        return item_self.type->magazine->capacity;
    }
    return 0;
}

int ccb::domains::items::ammo_required( const item &item_self )
{
    if( item_self.is_gun() ) {
        if( item_self.type->gun->ammo.empty() ) {
            return 0;
        } else {
            int modifier = 0;
            float multiplier = 1.0f;
            for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
                modifier += mod->type->gunmod->ammo_to_fire_modifier;
                multiplier *= mod->type->gunmod->ammo_to_fire_multiplier;
            }
            return ( item_self.type->gun->ammo_to_fire * multiplier ) + modifier;
        }
    }

    return item_self.type->charges_to_use();
}

item &ccb::domains::items::first_ammo( item &item_self )
{
    return item_self.get_contents().first_ammo();
}

const item &ccb::domains::items::first_ammo( const item &item_self )
{
    return item_self.get_contents().first_ammo();
}

bool ccb::domains::items::ammo_sufficient( const item &item_self,  const Character *carrier,
        int qty )
{
    const map *here = resolve_map( carrier, &item_self );

    if( item_self.count_by_charges() ) {
        return ammo_remaining_impl( item_self, here, item_self.ammo_types(), carrier,
                                    here != nullptr ) >= qty;
    }

    if( item_self.is_comestible() ) {
        return true;
    }

    return shots_remaining_impl( item_self, here, carrier ) >= qty;
}

bool ccb::domains::items::ammo_sufficient( const item &item_self,  const Character *carrier,
        const std::string &method, int qty )
{
    auto iter = item_self.type->ammo_scale.find( method );
    if( iter != item_self.type->ammo_scale.end() ) {
        qty *= iter->second;
    }

    return ccb::domains::items::ammo_sufficient( item_self,  carrier, qty );
}

int ccb::domains::items::ammo_consume( item &item_self,  int qty, const tripoint_bub_ms &pos,
                                       Character *carrier )
{
    return ccb::domains::items::ammo_consume( item_self, qty, resolve_map( carrier, &item_self ), pos,
            carrier );
}

int ccb::domains::items::ammo_consume( item &item_self,  int qty, map &here,
                                       const tripoint_bub_ms &pos, Character *carrier )
{
    return ccb::domains::items::ammo_consume( item_self, qty, &here, pos, carrier );
}

static int consume_chamber_round( item &item_self, int qty, Character *carrier,
                                  bool &consumed_from_chamber )
{
    if( !item_self.is_gun() || qty <= 0 || !ccb::domains::items::has_chamber_round( item_self ) ) {
        return qty;
    }
    const itype_id spent = ccb::domains::items::chambered_ammo_id( item_self );
    ccb::domains::items::set_chambered_ammo( item_self, itype_id::NULL_ID() );
    if( ccb::domains::items::is_manual_bolt_action( item_self ) ) {
        ccb::domains::items::set_spent_chamber_casing( item_self, spent );
    }
    consumed_from_chamber = true;
    if( carrier != nullptr ) {
        carrier->invalidate_weight_carried_cache();
    }
    return qty - 1;
}

static int consume_magazine_pockets_offline( item &item_self, int qty, const tripoint_bub_ms &pos )
{
    for( item_pocket *pocket : ccb::domains::items::get_pockets( item_self, [](
    const item_pocket & p ) {
    return p.is_type( pocket_type::MAGAZINE_WELL ) || p.is_type( pocket_type::MAGAZINE );
    } ) ) {
        if( qty <= 0 ) {
            break;
        }
        if( pocket->is_type( pocket_type::MAGAZINE_WELL ) ) {
            item *mag = pocket->magazine_current();
            if( mag == nullptr ) {
                continue;
            }
            const int res = ccb::domains::items::ammo_consume( *mag, qty, nullptr, pos, nullptr );
            if( res && mag->ammo_remaining() == 0 && mag->has_flag( flag_MAG_DESTROY ) ) {
                pocket->remove_item( *mag );
            }
            qty -= res;
        } else {
            qty -= pocket->ammo_consume( qty );
        }
    }
    return qty;
}

int ccb::domains::items::ammo_consume( item &item_self,  int qty, map *here,
                                       const tripoint_bub_ms &pos, Character *carrier )
{
    if( qty < 0 ) {
        debugmsg( "Cannot consume negative quantity of ammo for %s", item_self.tname() );
        return 0;
    }
    if( ccb::domains::items::uses_firing_requirements( item_self ) ) {
        debugmsg( "ammo_consume(%d) called on multimag item %s; caller must use "
                  "consume_shots / consume_tool_uses instead", qty, item_self.tname() );
        return 0;
    }
    const int wanted_qty = qty;
    const bool is_tool_with_carrier = carrier != nullptr && item_self.is_tool();

    if( is_tool_with_carrier && item_self.has_flag( flag_USES_NEARBY_AMMO ) ) {
        const ammotype ammo = item_self.ammo_type();
        if( !ammo.is_null() ) {
            const temp_crafting_inventory &carrier_inventory = carrier->crafting_inventory( here );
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
    if( here != nullptr && ccb::domains::items::has_link_data( item_self ) ) {
        if( ccb::domains::items::link( item_self ).t_veh &&
            ccb::domains::items::link( item_self ).efficiency >=
            ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ) {
            qty = ccb::domains::vehicles::power_grid::discharge_battery( *( ccb::domains::items::link(
                        item_self ).t_veh ),  *here, qty, true );
        } else {
            const optional_vpart_position vp = ccb::domains::maps::veh_at( *here,
                                               ccb::domains::items::link( item_self ).t_abs_pos );
            if( vp ) {
                qty = ccb::domains::vehicles::power_grid::discharge_battery( vp->vehicle(),  *here, qty, true );
            }
        }
    }

    // Consume a chambered round before drawing from the magazine or integral pocket.
    bool consumed_from_chamber = false;
    qty = consume_chamber_round( item_self, qty, carrier, consumed_from_chamber );

    // Consume charges loaded in the item or its magazines
    if( qty > 0 && ( item_self.is_magazine() || ccb::domains::items::uses_magazine( item_self ) ) ) {
        if( here != nullptr ||
            !ccb::domains::items::has_pocket_type( item_self, pocket_type::MAGAZINE_WELL ) ) {
            qty -= item_self.get_contents().ammo_consume( qty, here, pos );
        } else {
            qty = consume_magazine_pockets_offline( item_self, qty, pos );
        }
        const ccb::sim::WorldRuntime *const world =
            here != nullptr ? ccb::sim::map_world( *here ) : item_self.runtime_state().world;
        if( ccb::domains::items::ammo_capacity( item_self, ammo_battery, false, world ) == 0 &&
            carrier != nullptr ) {
            carrier->invalidate_weight_carried_cache();
        }
    }
    if( consumed_from_chamber && ccb::domains::items::can_auto_feed_chamber( item_self ) ) {
        if( !ccb::domains::items::feed_chamber_from_magazine( item_self, here, pos, carrier ) ) {
            ccb::domains::items::eject_empty_magazine_if_needed(
                item_self, here, pos, carrier, true );
            if( ccb::domains::items::has_bolt_hold_open( item_self ) ) {
                ccb::domains::items::set_bolt_locked_open( item_self, true );
            }
        }
    } else if( ( consumed_from_chamber && !ccb::domains::items::has_chamber_round( item_self ) ) ||
               ( ccb::domains::items::is_open_bolt_in_current_mode( item_self ) &&
                 item_self.ammo_remaining() == 0 ) ) {
        ccb::domains::items::eject_empty_magazine_if_needed(
            item_self, here, pos, carrier, true );
    }

    // Dirty fix: activating a container of meds leads here, and used to use up all of the charges.
    if( item_self.is_medication() && item_self.charges > 1 ) {
        int charg_used = std::min( item_self.charges, qty );
        item_self.charges -= charg_used;
        qty -= charg_used;
    }

    // Some weird internal non-item charges (used by grenades)
    if( item_self.is_tool() && item_self.type->tool->ammo_id.empty() ) {
        int charg_used = std::min( item_self.charges, qty );
        item_self.charges -= charg_used;
        qty -= charg_used;
    }

    bool is_off_grid_powered = item_self.has_flag( flag_USE_UPS ) ||
                               item_self.has_flag( flag_USES_BIONIC_POWER );

    // Modded tools can consume UPS/bionic energy instead of ammo.
    // Guns handle energy in energy_consume()
    if( is_tool_with_carrier && is_off_grid_powered ) {
        units::energy wanted_energy = units::from_kilojoule( static_cast<std::int64_t>( qty ) );

        if( item_self.has_flag( flag_USE_UPS ) ) {
            wanted_energy -= ccb::domains::character::consume_ups( *( carrier ),  wanted_energy );
        }

        if( item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
            units::energy bio_used = std::min( carrier->get_power_level(), wanted_energy );
            ccb::domains::character::mod_power_level( *( carrier ),  -bio_used );
            wanted_energy -= bio_used;
        }

        // It is possible for this to cause rounding error due to different precision of energy
        // But that can happen only if there was not enough ammo and you shouldn't be able to use without sufficient ammo
        qty = units::to_kilojoule( wanted_energy );
    }
    return wanted_qty - qty;
}

units::energy ccb::domains::items::energy_consume( item &item_self,  units::energy qty,
        const tripoint_bub_ms &pos,
        Character *carrier,
        float fuel_efficiency )
{
    return ccb::domains::items::energy_consume( item_self, qty, resolve_map( carrier, &item_self ), pos,
            carrier,
            fuel_efficiency );
}

units::energy ccb::domains::items::energy_consume( item &item_self,  units::energy qty, map *here,
        const tripoint_bub_ms &pos,
        Character *carrier,
        float fuel_efficiency )
{
    if( qty < 0_kJ ) {
        debugmsg( "Cannot consume negative quantity of energy for %s", item_self.tname() );
        return 0_kJ;
    }

    const units::energy wanted_energy = qty;

    // Consume battery(ammo) and other fuel (if allowed)
    if( ccb::domains::items::is_battery( item_self ) || fuel_efficiency >= 0 ) {
        int consumed_kj = item_self.get_contents().ammo_consume( units::to_kilojoule( qty ), here, pos,
                          fuel_efficiency );
        qty -= units::from_kilojoule( static_cast<std::int64_t>( consumed_kj ) );
        // Either we're out of juice or truncating the value above means we didn't drain quite enough.
        // In the latter case at least this will bump up energy enough to satisfy the remainder,
        // if not it will drain the item all the way.
        // TODO: reconsider what happens with fuel burning, right now this stashes
        // the remainder of energy from burning the fuel in the item in question,
        // which potentially allows it to burn less fuel next time.
        // Do we want an implicit 1kJ battery in the generator to smooth things out?
        if( qty > item_self.energy ) {
            int64_t residual_drain = item_self.get_contents().ammo_consume( 1, here, pos, fuel_efficiency );
            item_self.energy += units::from_kilojoule( residual_drain );
        }
        if( qty > item_self.energy ) {
            qty -= item_self.energy;
            item_self.energy = 0_J;
        } else {
            item_self.energy -= qty;
            qty = 0_J;
        }
    }

    // Consume energy from contained magazine
    for( item *mag : ccb::domains::items::magazines_current( item_self ) ) {
        qty -= ccb::domains::items::energy_consume( *( mag ),  qty, here, pos, carrier );
        if( qty == 0_kJ ) {
            break;
        }
    }

    // Consume UPS energy from various sources
    if( carrier != nullptr && item_self.has_flag( flag_USE_UPS ) ) {
        qty -= ccb::domains::character::consume_ups( *( carrier ),  qty );
    }

    // Consume bio energy
    if( carrier != nullptr && item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
        units::energy bio_used = std::min( carrier->get_power_level(), qty );
        ccb::domains::character::mod_power_level( *( carrier ),  -bio_used );
        qty -= bio_used;
    }

    return wanted_energy - qty;
}

int ccb::domains::items::activation_consume( item &item_self,  int qty, const tripoint_bub_ms &pos,
        Character *carrier )
{
    if( ccb::domains::items::uses_firing_requirements( item_self ) ) {
        if( map *here = resolve_map( carrier, &item_self ) ) {
            return ccb::domains::items::consume_tool_uses( item_self,  qty, *here, pos, carrier );
        }
        debugmsg( "activation_consume: %s requires map context", item_self.tname() );
        return 0;
    }
    return ccb::domains::items::ammo_consume( item_self,
            qty * ccb::domains::items::ammo_required( item_self ), pos, carrier );
}
