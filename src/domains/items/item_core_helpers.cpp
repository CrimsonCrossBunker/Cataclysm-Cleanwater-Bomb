#include "item_core_internal.h"

#include <algorithm>
#include <charconv>
#include <climits>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const bionic_id bio_ups( "bio_ups" );
static const gun_mode_id gun_mode_BURST( "BURST" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );

namespace ccb::internal::item_core_split
{

int count_valid_recipes( const std::string_view csv )
{
    // Match get_saved_recipes() semantics: deduplicate via set so a malformed
    // CSV like ",balclava,balclava," returns 1, not 2.
    std::set<recipe_id> seen;
    for( const std::string &rid_str : string_split( csv, ',' ) ) {
        const recipe_id rid( rid_str );
        if( !rid.is_empty() && rid.is_valid() ) {
            seen.emplace( rid );
        }
    }
    return static_cast<int>( seen.size() );
}

std::map<itype_id, std::vector<deferred_material_weight_adjustment>> &
        pending_material_weight_adjustments()
{
    static std::map<itype_id, std::vector<deferred_material_weight_adjustment>> adjustments;
    return adjustments;
}

item_blacklist_t &shared_item_blacklist()
{
    static item_blacklist_t instance;
    return instance;
}

void clear_item_blacklist()
{
    shared_item_blacklist().clear();
}

std::optional<std::reference_wrapper<const itype>> find_template_list_const(
            const itype_id &it_id )

{
    generic_factory<itype> &factory = item_controller->get_generic_factory();
    if( factory.is_valid( it_id ) ) {
        return factory.obj( it_id );
    }
    return std::nullopt;
}

std::optional<std::reference_wrapper<itype>> find_template_list_mod( const itype_id &it_id )
{
    std::optional<std::reference_wrapper<const itype>> it = find_template_list_const( it_id );
    if( it.has_value() ) {
        return const_cast<itype &>( it->get() );
    }
    return std::nullopt;
}

bool template_list_contains( const itype_id &it_id )
{
    return find_template_list_const( it_id ).has_value();
}

bool is_physical( const itype &type )
{
    return !type.has_flag( flag_AURA ) &&
           !type.has_flag( flag_CORPSE ) &&
           !type.has_flag( flag_IRREMOVABLE ) &&
           !type.has_flag( flag_NO_DROP ) &&
           !type.has_flag( flag_NO_UNWIELD ) &&
           !type.has_flag( flag_PERSONAL ) &&
           !type.has_flag( flag_PSEUDO ) &&
           !type.has_flag( flag_ZERO_WEIGHT );
}

void load_throw_correction( const JsonObject &jo,
                            std::optional<throw_correction_data> &correction )
{
    if( !jo.has_member( "throw_correction_data" ) ) {
        return;
    }
    const JsonValue value = jo.get_member( "throw_correction_data" );
    if( value.test_null() ) {
        correction.reset();
        return;
    }
    if( !correction ) {
        correction.emplace();
    }
    correction->deserialize( value.get_object() );
}

// Resolve firing entries for a mode. Base-gun modes are required to have
// explicit entries (see Item_factory::check_definitions), so a missing
// entry here means the mode came from a gunmod (mode_modifier) and
// inherits DEFAULT cost.
const std::vector<pocket_consumption_entry> *resolve_firing_entries(
    const item &host, const gun_mode_id &mode )
{
    const firing_requirement_set &set = host.type->firing_requirements;
    // Cost comes from the item owning the winning mode-def: a gunmod owning a
    // mode supplies its cost, else inherits host DEFAULT. host[M] is read only
    // for host-owned modes, so a same-id override never splits def from cost.
    bool mod_owns = false;
    if( host.is_gun() ) {
        for( const item *mod : ccb::domains::items::gunmods( host ) ) {
            if( mod->type == nullptr || !mod->type->gunmod ) {
                continue;
            }
            if( !mod->type->gunmod->mode_modifier.count( mode ) ) {
                continue;
            }
            // mode_modifier owns the mode; gunmod->firing_requirements (key
            // "mode_firing_requirements") carries its per-pocket cost.
            const firing_requirement_set &ms = mod->type->gunmod->firing_requirements;
            const std::vector<pocket_consumption_entry> *me = ms.for_mode( mode );
            if( me != nullptr && !me->empty() ) {
                return me;
            }
            mod_owns = true; // owns the mode but gave no cost: inherit host DEFAULT
            break;
        }
    }
    if( !mod_owns ) {
        const std::vector<pocket_consumption_entry> *entries = set.for_mode( mode );
        if( entries != nullptr && !entries->empty() ) {
            return entries;
        }
        if( host.type->gun && host.type->gun->modes.count( mode ) ) {
            return nullptr; // base gun mode without explicit entry: validation failure
        }
    }
    return set.for_mode( gun_mode_DEFAULT );
}

bool consumption_uses_battery( const item &host, const std::string &pocket_id )
{
    if( const item_pocket *pocket = ccb::domains::items::pocket_by_id( host,  pocket_id ) ) {
        return ccb::domains::items::pocket_accepts_battery( host,  pocket );
    }
    if( host.is_tool() && ( host.has_flag( flag_USE_UPS ) ||
                            host.has_flag( flag_USES_BIONIC_POWER ) ) ) {
        for( const pocket_data &definition : host.type->pockets ) {
            if( definition.pocket_id == pocket_id ) {
                const item_pocket base_pocket( &definition );
                return ccb::domains::items::pocket_accepts_battery( host,  &base_pocket );
            }
        }
    }
    return false;
}

// Per-mode feasibility for multimag. Local pocket stock is non-fungible
// across pocket ids; only the external pool (cable + UPS + bionic) is
// shared, and it's usable only by battery-flavored entries.
int feasible_uses( const item &host,
                   const std::vector<pocket_consumption_entry> &entries,
                   int requested, int external_pool )
{
    int n_max = INT_MAX;
    struct battery_entry {
        int qty;
        int stock;
    };
    std::vector<battery_entry> battery;
    for( const pocket_consumption_entry &e : entries ) {
        const int q = ccb::domains::items::effective_qty( host,  e );
        if( q <= 0 ) {
            continue;
        }
        const int local = ccb::domains::items::ammo_remaining_in_pocket( host,  e.pocket );
        if( consumption_uses_battery( host, e.pocket ) ) {
            battery.push_back( { q, local } );
        } else {
            n_max = std::min( n_max, local / q );
        }
    }

    if( battery.empty() ) {
        return std::min( requested, n_max );
    }

    // Pool need(n) = sum_{i past breakpoint} (n*qty_i - stock_i) is
    // piecewise linear; walk breakpoints in ascending stock_i / qty_i order.
    std::sort( battery.begin(), battery.end(),
    []( const battery_entry & a, const battery_entry & b ) {
        return static_cast<int64_t>( a.stock ) * b.qty <
               static_cast<int64_t>( b.stock ) * a.qty;
    } );

    int qty_sum_past = 0;
    int stock_sum_past = 0;
    int n = 0;
    bool exhausted = false;
    for( const battery_entry &b : battery ) {
        const int n_break = b.stock / b.qty;
        if( qty_sum_past > 0 ) {
            const int n_max_segment =
                ( external_pool + stock_sum_past ) / qty_sum_past;
            if( n_max_segment < n_break ) {
                n = std::max( n, n_max_segment );
                exhausted = true;
                break;
            }
            n = std::max( n, n_break );
        } else {
            n = std::max( n, n_break );
        }
        qty_sum_past += b.qty;
        stock_sum_past += b.stock;
    }
    if( !exhausted && qty_sum_past > 0 ) {
        const int n_after = ( external_pool + stock_sum_past ) / qty_sum_past;
        n = std::max( n, n_after );
    }
    return std::min( { requested, n_max, n } );
}

static bool uses_firing_requirement_external_power( const item &host )
{
    return ccb::domains::items::uses_firing_requirements( host ) &&
           host.has_flag( flag_FIRING_EXT_POWER ) &&
           ccb::domains::items::get_gun_energy_drain( host ) > 0_kJ;
}

static units::energy firing_requirement_external_power_available( const item &host,
        const Character *carrier )
{
    if( carrier == nullptr || !uses_firing_requirement_external_power( host ) ) {
        return 0_kJ;
    }
    units::energy available = 0_kJ;
    if( host.has_flag( flag_USE_UPS ) ) {
        available += ccb::domains::character::available_ups( *( carrier ) );
    }
    if( host.has_flag( flag_USES_BIONIC_POWER ) && !( host.has_flag( flag_USE_UPS ) &&
            ccb::domains::character::has_active_bionic( *( carrier ),  bio_ups ) ) ) {
        available += carrier->get_power_level();
    }
    return available;
}

static int ceil_kilojoules( const units::energy energy )
{
    const int64_t joules = units::to_joule( energy );
    if( joules <= 0 ) {
        return 0;
    }
    return static_cast<int>( ( joules + 999 ) / 1000 );
}

namespace
{
struct external_power_reservation {
    int ups_kj = 0;
    int bionic_kj = 0;
};

struct dps_comp_data {
    mtype_id mon_id;
    bool display;
    bool evaluate;
};
} // namespace

static external_power_reservation reserve_firing_requirement_external_power(
    const item &host, const Character *carrier, int uses )
{
    external_power_reservation reservation;
    if( carrier == nullptr || uses <= 0 || !uses_firing_requirement_external_power( host ) ) {
        return reservation;
    }
    int remaining = ceil_kilojoules( ccb::domains::items::get_gun_energy_drain( host ) * uses );
    if( host.has_flag( flag_USE_UPS ) ) {
        reservation.ups_kj = static_cast<int>( std::min<int64_t>(
                remaining, units::to_kilojoule( ccb::domains::character::available_ups( *( carrier ) ) ) ) );
        remaining -= reservation.ups_kj;
    }
    if( host.has_flag( flag_USES_BIONIC_POWER ) ) {
        reservation.bionic_kj = static_cast<int>( std::min<int64_t>(
                                    remaining, units::to_kilojoule( carrier->get_power_level() ) ) );
    }
    return reservation;
}

static bool consume_firing_requirement_external_power( item &host, Character *carrier, int uses )
{
    if( uses <= 0 || !uses_firing_requirement_external_power( host ) ) {
        return true;
    }
    if( carrier == nullptr ) {
        return false;
    }
    units::energy qty = ccb::domains::items::get_gun_energy_drain( host ) * uses;
    if( host.has_flag( flag_USE_UPS ) ) {
        qty -= ccb::domains::character::consume_ups( *( carrier ),  qty );
    }
    if( host.has_flag( flag_USES_BIONIC_POWER ) ) {
        const units::energy bio_used = std::min( carrier->get_power_level(), qty );
        ccb::domains::character::mod_power_level( *( carrier ),  -bio_used );
        qty -= bio_used;
    }
    return qty == 0_kJ;
}

int feasible_uses_with_external_power(
    const item &host, const std::vector<pocket_consumption_entry> &entries,
    int requested, map &here, const Character *carrier )
{
    const int cable = ccb::domains::items::available_cable_charges( host,  here );
    const int ups = ccb::domains::items::available_ups_charges( host,  carrier );
    const int bionic = ccb::domains::items::available_bionic_charges( host,  carrier );
    if( !uses_firing_requirement_external_power( host ) ) {
        return feasible_uses( host, entries, requested, cable + ups + bionic );
    }
    if( carrier == nullptr ) {
        return 0;
    }
    const units::energy drain = ccb::domains::items::get_gun_energy_drain( host );
    if( drain <= 0_kJ ) {
        return feasible_uses( host, entries, requested, cable + ups + bionic );
    }
    const int energy_limited = static_cast<int>(
                                   firing_requirement_external_power_available( host, carrier ) / drain );
    int low = 0;
    int high = std::min( requested, energy_limited );
    while( low < high ) {
        const int mid = low + ( high - low + 1 ) / 2;
        const external_power_reservation reservation =
            reserve_firing_requirement_external_power( host, carrier, mid );
        const int pool = cable + std::max( 0, ups - reservation.ups_kj ) +
                         std::max( 0, bionic - reservation.bionic_kj );
        if( feasible_uses( host, entries, mid, pool ) >= mid ) {
            low = mid;
        } else {
            high = mid - 1;
        }
    }
    return low;
}

// Multimag drain in cable -> local -> UPS -> bionic order; applies
// external deltas exactly once. Returns shots / uses actually consumed.
// TODO(multimag): cable-before-local order can misallocate when 2+ battery
// pockets share cable and have mixed local stocks. Drain local first per
// pocket, then bill external for the residual.
int multimag_drain( item &host, const std::vector<pocket_consumption_entry> &entries,
                    int requested, map &here, const tripoint_bub_ms &pos,
                    Character *carrier )
{
    const int cable_initial = ccb::domains::items::available_cable_charges( host,  here );
    const int ups_initial = ccb::domains::items::available_ups_charges( host,  carrier );
    const int bionic_initial = ccb::domains::items::available_bionic_charges( host,  carrier );

    const int allowed = feasible_uses_with_external_power( host, entries, requested, here, carrier );
    if( allowed <= 0 ) {
        return 0;
    }
    const external_power_reservation reservation =
        reserve_firing_requirement_external_power( host, carrier, allowed );

    int cable_left = cable_initial;
    int ups_left = std::max( 0, ups_initial - reservation.ups_kj );
    int bionic_left = std::max( 0, bionic_initial - reservation.bionic_kj );

    for( const pocket_consumption_entry &e : entries ) {
        int qty = ccb::domains::items::effective_qty( host,  e ) * allowed;
        if( qty <= 0 ) {
            continue;
        }
        const bool battery = consumption_uses_battery( host, e.pocket );
        if( battery ) {
            const int from_cable = std::min( qty, cable_left );
            cable_left -= from_cable;
            qty        -= from_cable;
        }
        if( qty > 0 ) {
            const int from_local = ccb::domains::items::ammo_consume_in_pocket( host,  e.pocket, qty, here,
                                   pos );
            qty -= from_local;
        }
        if( battery && qty > 0 ) {
            const int from_ups = std::min( qty, ups_left );
            ups_left -= from_ups;
            qty      -= from_ups;
            const int from_bionic = std::min( qty, bionic_left );
            bionic_left -= from_bionic;
            qty         -= from_bionic;
        }
        if( qty > 0 ) {
            debugmsg( "consume_shots: shortfall on pocket %s after feasibility check (%s)",
                      e.pocket, host.tname() );
        }
    }

    const int cable_used = cable_initial - cable_left;
    const int ups_used = ups_initial - reservation.ups_kj - ups_left;
    const int bionic_used = bionic_initial - reservation.bionic_kj - bionic_left;
    if( cable_used > 0 && ccb::domains::items::has_link_data( host ) ) {
        if( ccb::domains::items::link( host ).t_veh &&
            ccb::domains::items::link( host ).efficiency >= MIN_LINK_EFFICIENCY ) {
            ccb::domains::vehicles::power_grid::discharge_battery( *( ccb::domains::items::link( host ).t_veh ),
                    here, cable_used, true );
        } else if( const optional_vpart_position vp = here.veh_at( ccb::domains::items::link(
                       host ).t_abs_pos ) ) {
            ccb::domains::vehicles::power_grid::discharge_battery( vp->vehicle(),  here, cable_used, true );
        }
    }
    if( carrier ) {
        if( ups_used > 0 ) {
            ccb::domains::character::consume_ups( *( carrier ),
                                                  units::from_kilojoule( static_cast<int64_t>( ups_used ) ) );
        }
        if( bionic_used > 0 ) {
            ccb::domains::character::mod_power_level( *( carrier ),
                    -units::from_kilojoule( static_cast<int64_t>( bionic_used ) ) );
        }
    }
    if( !consume_firing_requirement_external_power( host, carrier, allowed ) ) {
        debugmsg( "consume_shots: shortfall on external energy after feasibility check (%s)",
                  host.tname() );
    }
    return allowed;
}

int gun_modes_reader::read_rpm( const JsonValue &value )
{
    const std::string text = value.get_string();
    const char *const end = text.data() + text.size();
    int rpm = 0;
    const std::from_chars_result parsed = std::from_chars( text.data(), end, rpm );
    if( parsed.ec != std::errc() || parsed.ptr != end || rpm <= 0 ) {
        value.throw_error( "RPM must be a string containing a positive integer" );
    }
    return rpm;
}

std::pair<gun_mode_id, gun_modifier_data> gun_modes_reader::get_next( const JsonValue &val ) const
{
    if( val.test_array() ) {
        JsonArray arr = val.get_array();
        int arr_size = arr.size();
        if( !( arr_size == 3 || arr_size == 4 ) ) {
            arr.throw_error(
                "gun mode must be [id, name, quantity or RPM string, optional flags] "
                "or [\"brust-rpm\", RPM string, quantity, optional flags]" );
        }
        std::set<std::string> flags;
        // flags can be an array of strings or a single flag string
        if( arr_size == 4 ) {
            const JsonValue &flag_opt = arr[3];
            if( flag_opt.test_array() ) {
                for( const JsonValue &flag_val : flag_opt.get_array() ) {
                    flags.insert( flag_val );
                }
            } else {
                flags.insert( arr[3].get_string() );
            }
        }
        const std::string id = arr[0].get_string();
        const bool fixed_quantity = flags.count( "MELEE" ) || flags.count( "VOLLEY" );
        const JsonValue rate = arr[2];
        if( id == "brust-rpm" ) {
            if( fixed_quantity ) {
                arr[3].throw_error( "brust-rpm cannot use MELEE or VOLLEY flags" );
            }
            const int rpm = read_rpm( arr[1] );
            const int qty = rate.get_int_exact();
            if( qty < 2 ) {
                rate.throw_error( "brust-rpm requires a burst of at least two rounds" );
            }
            return { gun_mode_BURST, gun_modifier_data( to_translation( "burst" ), qty, flags, rpm ) };
        }

        translation gmd_name;
        gmd_name.deserialize( arr[1] );
        int qty = 0;
        int rpm = 0;
        if( rate.test_string() ) {
            if( fixed_quantity ) {
                rate.throw_error( "MELEE and VOLLEY modes require an integer quantity" );
            }
            rpm = read_rpm( rate );
        } else {
            qty = rate.get_int();
            if( !fixed_quantity && qty > 1 ) {
                if( id == gun_mode_BURST.str() ) {
                    rpm = 900;
                } else {
                    constexpr int legacy_rpm_per_round = 300;
                    if( qty > std::numeric_limits<int>::max() / legacy_rpm_per_round ) {
                        rate.throw_error( "legacy firing mode quantity is too large to convert to RPM" );
                    }
                    rpm = qty * legacy_rpm_per_round;
                    qty = 0;
                }
            }
        }
        return { gun_mode_id( id ), gun_modifier_data( gmd_name, qty, flags, rpm ) };
    } else {
        val.throw_error( "gun modes must be an array of arrays" );
    }
    return std::pair<gun_mode_id, gun_modifier_data>( gun_mode_id::NULL_ID(), gun_modifier_data() );
}

} // namespace ccb::internal::item_core_split
