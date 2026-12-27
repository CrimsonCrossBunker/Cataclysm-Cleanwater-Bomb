#include "domains/vehicles/vehicle.h" // IWYU pragma: associated

#include "domains/systems/calendar.h"
#include "domains/systems/type_id.h"
#include "domains/vehicles/vpart_position.h"

#include <algorithm>
#include <memory>
#include <string>
#include <type_traits>

#include "domains/items/ammo.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/systems/hsv_color.h"
#include "item.h"
#include "domains/npc/npc.h"
#include "domains/items/itype.h"
#include "domains/map/mapdata.h"
#include "domains/items/pocket_type.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_electronics.h"
#include "domains/worldgen/weather.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

static const ammotype ammo_plutonium( "plutonium" );
static const itype_id itype_battery( "battery" );

static_assert( std::is_nothrow_move_constructible_v<vehicle_part>,
               "vehicle_part must be nothrow move-constructible so std::vector<vehicle_part> "
               "reallocations move parts instead of copying and regenerating item UIDs" );
static_assert( std::is_nothrow_move_assignable_v<vehicle_part>,
               "vehicle_part must be nothrow move-assignable" );

/*-----------------------------------------------------------------------------
 *                              VEHICLE_PART
 *-----------------------------------------------------------------------------*/
vehicle_part::vehicle_part()
    : vehicle_part( vpart_id::NULL_ID(), item( vpart_id::NULL_ID()->base_item ) ) { }

vehicle_part::vehicle_part( const vpart_id &type, item &&base )
    : info_( &type.obj() )
{
    set_base( std::move( base ) );
    variant = info_->variant_default;
}

vehicle_part::vehicle_part( const vpart_id &type, item &&base, std::vector<item> &installed_with )
    : info_( &type.obj() )
{
    set_base( std::move( base ) );
    variant = info_->variant_default;
    for( item &it : installed_with ) {
        if( !it.has_flag( flag_UNRECOVERABLE ) ) {
            salvageable.push_back( it );
        }
    }
}

const item &vehicle_part::get_base() const
{
    return base;
}

std::vector<item> vehicle_part::get_salvageable( time_point turn ) const
{
    std::vector<item> tmp;
    if( has_flag( vp_flag::unsalvageable_flag ) ) {
        return tmp;
    }
    if( !salvageable.empty() ) {
        return salvageable;
    }
    // Get default install component
    const requirement_data reqs = info().install_requirements();
    for( const auto &altercomps : reqs.get_components() ) {
        const item_comp &comp = altercomps.front();
        item newit( comp.type, turn );
        if( base.typeId() != comp.type && !newit.has_flag( flag_UNRECOVERABLE ) ) {
            int compcount = comp.count;
            ccb::domains::items::compress_charges_or_liquid( newit,  compcount );
            for( ; compcount > 0; compcount-- ) {
                tmp.push_back( newit );
            }
        }
    }
    return tmp;
}

void vehicle_part::set_base( item &&new_base )
{
    if( new_base.typeId() != info().base_item ) {
        debugmsg( "new base '%s' doesn't match part type '%s', this is a bug",
                  new_base.typeId().str(), info().id.str() );
        base = null_item_reference();
        return;
    }
    base = std::move( new_base );
    base.set_flag( flag_VEHICLE );
}

namespace
{
// Item-variable keys for vehicle part paint color. Stored on the base item so a
// painted part keeps its color when removed and reinstalled on another vehicle.
const std::string TINT_COLOR_VAR_NAME( "tint_color" );
const std::string TINT_COLOR_BG_VAR_NAME( "tint_color_bg" );
const std::string TINT_COLOR_FG_VAR_NAME( "tint_color_fg" );
} // namespace

RGBColorPair vehicle_part::get_color( const bool ignore_default ) const
{
    // Color is read straight from the base item variables (the single source of
    // truth), so it stays correct across save/load and part transfers with no
    // cache to refresh.
    if( base.has_var( TINT_COLOR_VAR_NAME ) ) {
        const ccb::sim::WorldRuntime *const base_world = base.runtime_state().world;
        const RGBColor primary = RGBColor::from_hex( base.get_var( TINT_COLOR_VAR_NAME ), base_world );
        const RGBColor bg = base.has_var( TINT_COLOR_BG_VAR_NAME )
                            ? RGBColor::from_hex( base.get_var( TINT_COLOR_BG_VAR_NAME ), base_world )
                            : primary;
        const RGBColor fg = base.has_var( TINT_COLOR_FG_VAR_NAME )
                            ? RGBColor::from_hex( base.get_var( TINT_COLOR_FG_VAR_NAME ), base_world )
                            : primary;
        return RGBColorPair{ bg, fg };
    }
    if( ignore_default ) {
        return RGBColorPair{};
    }
    const RGBColor def = curses_color_to_RGB( info().color );
    return RGBColorPair{ def, def };
}

bool vehicle_part::has_custom_color() const
{
    return base.has_var( TINT_COLOR_VAR_NAME );
}

void vehicle_part::set_color( const RGBColor &bg, const RGBColor &fg )
{
    // Parts flagged NO_PAINT (windows, lights, wheels, …) keep their own art.
    if( info().has_flag( "NO_PAINT" ) ) {
        return;
    }
    base.set_var( TINT_COLOR_VAR_NAME, fg.to_hex() );
    if( bg != fg ) {
        base.set_var( TINT_COLOR_BG_VAR_NAME, bg.to_hex() );
        base.set_var( TINT_COLOR_FG_VAR_NAME, fg.to_hex() );
    } else {
        ccb::domains::items::remove_var( base,  TINT_COLOR_BG_VAR_NAME );
        ccb::domains::items::remove_var( base,  TINT_COLOR_FG_VAR_NAME );
    }
}

std::string vehicle_part::name( bool with_prefix ) const
{
    std::string res;
    if( debug_mode ) {
        res += string_format( "(dam %d,deg %d)", base.damage_level( true ), base.degradation() );
    }
    if( with_prefix ) {
        res += ccb::domains::items::damage_indicator( base ) + ccb::domains::items::degradation_symbol(
                   base ) + " ";
        if( !base.type->degrade_increments() ) {
            res += " "; // aligns names when printing degrading and non-degrading parts with prefixes
        }
    }
    if( ccb::domains::items::is_wheel( base ) ) {
        res += string_format( _( "%d\" " ), base.type->wheel->diameter );
    }
    res += info().name();
    // animal carrier
    if( base.has_var( "contained_name" ) ) {
        res += string_format( _( " holding %s" ), base.get_var( "contained_name" ) );
    }
    // furniture tiedown
    if( base.has_var( "tied_down_furniture" ) ) {
        furn_str_id stored_furniture( base.get_var( "tied_down_furniture" ) );
        if( stored_furniture.is_valid() ) {
            res += string_format( _( " holding %s" ), stored_furniture->name() );
        } else {
            // no debugmsg or else it will trigger every frame, essentially forcing (i)gnore error to exit the menu at all
            //~Invalid here means it doesn't refer to a real furn_str_id, i.e. something is wrong with the game. This is not a state the player should normally encounter.
            res += _( " holding invalid furniture" );
        }
    }
    for( const fault_id &f : base.faults ) {
        const std::string prefix = f->item_prefix();
        if( !prefix.empty() ) {
            res += " (" + prefix + ")";
            break;
        }
    }
    if( health_percent() < floating_leak_threshold() && info().has_flag( VPFLAG_FLOATS ) &&
        !info().has_flag( VPFLAG_NO_LEAK ) ) {
        res += _( " (leaking)" );
    }
    if( is_leaking() ) {
        res += _( " (draining)" );
    }

    for( const fault_id &f : faults() ) {
        res += string_format( " (%s)", f->item_suffix() );
    }

    if( debug_mode ) {
        res += "{" + variant + "}";
    }
    return res;
}

int vehicle_part::hp() const
{
    const int dur = info().durability;
    if( base.max_damage() > 0 ) {
        return dur - dur * damage_percent();
    } else {
        return dur;
    }
}

int vehicle_part::damage() const
{
    return base.damage();
}

int vehicle_part::degradation() const
{
    return base.degradation();
}

int vehicle_part::max_damage() const
{
    return base.max_damage();
}

int vehicle_part::damage_level() const
{
    return base.damage_level();
}

bool vehicle_part::is_repairable() const
{
    return !is_broken() && ccb::domains::items::repairable_levels( base ) > 0 && info().is_repairable();
}

double vehicle_part::health_percent() const
{
    return 1.0 - damage_percent();
}

double vehicle_part::floating_leak_threshold() const
{
    return 0.5;
}

double vehicle_part::damage_percent() const
{
    const int dmg_max = max_damage();
    return dmg_max > 0 ? static_cast<double>( damage() ) / dmg_max : 0.0;
}

/** parts are considered broken at zero health */
bool vehicle_part::is_broken() const
{
    // A base item with no damage range (max_damage()==0) has no notion of being
    // broken via damage; without this guard it would read as broken at 0 damage.
    return base.max_damage() > 0 && base.damage() >= base.max_damage();
}

bool vehicle_part::is_cleaner_on() const
{
    const bool is_cleaner = info().has_flag( VPFLAG_AUTOCLAVE ) ||
                            info().has_flag( VPFLAG_DISHWASHER ) ||
                            info().has_flag( VPFLAG_WASHING_MACHINE );
    return is_cleaner && enabled;
}

bool vehicle_part::is_unavailable( const bool carried ) const
{
    return is_broken() || ( has_flag( vp_flag::carried_flag ) && carried );
}

bool vehicle_part::is_available( const bool carried ) const
{
    return !is_unavailable( carried );
}

itype_id vehicle_part::fuel_current() const
{
    if( !ammo_pref.is_null() ) {
        return ammo_pref;
    }
    return info().fuel_type;
}

bool vehicle_part::fuel_set( const itype_id &fuel )
{
    if( is_engine() ) {
        for( const itype_id &avail : info().engine_info->fuel_opts ) {
            if( fuel == avail ) {
                ammo_pref = fuel;
                return true;
            }
        }
    }
    return false;
}

itype_id vehicle_part::ammo_current() const
{
    if( is_battery() ) {
        return itype_battery;
    }

    if( is_tank() && !base.empty() ) {
        return ccb::domains::items::legacy_front( base ).typeId();
    }

    if( is_fuel_store( false ) || is_turret() ) {
        return base.ammo_current() != itype_id::NULL_ID() ? base.ammo_current() : base.ammo_default();
    }

    return itype_id::NULL_ID();
}

int vehicle_part::ammo_capacity( const ammotype &ammo ) const
{
    if( is_tank() ) {
        if( !base.empty() && ccb::domains::items::legacy_front( base ).ammo_type() == ammo ) {
            return item_capacity( ccb::domains::items::legacy_front( base ).typeId() );
        }
        if( ammo.is_null() || !ammo.is_valid() ) {
            return 0;
        }
        const itype_id &default_ammo = ammo->default_ammotype();
        return !default_ammo.is_null() && default_ammo.is_valid() ?
               item_capacity( default_ammo ) : 0;
    }

    if( is_fuel_store( false ) || is_turret() ) {
        return ccb::domains::items::ammo_capacity( base, ammo, false, base.runtime_state().world );
    }

    return 0;
}

int vehicle_part::item_capacity( const itype_id &stuffing_id ) const
{
    const itype *stuffing = item::find_type( stuffing_id );
    if( stuffing->ammo && !is_tank() ) {
        return ammo_capacity( stuffing->ammo->type );
    }

    int max_amount_volume = 0;
    int max_amount_weight = stuffing->weight == 0_gram ? INT_MAX :
                            static_cast<int>( ccb::domains::items::get_total_weight_capacity( base ) / stuffing->weight );

    if( stuffing->count_by_charges() ) {
        max_amount_volume = stuffing->charges_per_volume( ccb::domains::items::get_volume_capacity(
                base ) );
    } else {
        max_amount_volume = ccb::domains::items::get_volume_capacity( base ) / stuffing->volume;
    }

    return std::min( max_amount_volume, max_amount_weight );
}

int vehicle_part::ammo_remaining( ) const
{
    if( is_tank() ) {
        return base.empty() ? 0 : ccb::domains::items::legacy_front( base ).charges;
    }
    if( is_fuel_store( false ) || is_turret() ) {
        return base.ammo_remaining( );
    }

    return 0;
}

int vehicle_part::remaining_ammo_capacity() const
{
    return ccb::domains::items::remaining_ammo_capacity( base );
}

int vehicle_part::ammo_set( const itype_id &ammo, int qty, time_point turn )
{
    // We often check if ammo is set to see if tank is empty, if qty == 0 don't set ammo
    if( is_tank() && qty != 0 ) {
        const itype *ammo_itype = item::find_type( ammo );
        if( ammo_itype && ammo_itype->phase >= phase_id::LIQUID ) {
            ccb::domains::items::clear_items( base );
            const int limit = item_capacity( ammo );
            // assuming "ammo" isn't really going into a magazine as this is a vehicle part
            const int amount = qty > 0 ? std::min( qty, limit ) : limit;
            base.put_in( item( ammo, turn, amount ), pocket_type::CONTAINER );
            return amount;
        }
    }

    if( is_turret() ) {
        if( base.is_magazine() ) {
            return base.ammo_set( ammo, qty ).ammo_remaining( );
        }
        itype_id mag_type = ccb::domains::items::magazine_default( base );
        if( mag_type ) {
            item mag( mag_type );
            mag.ammo_set( ammo, qty );
            base.put_in( mag, pocket_type::MAGAZINE_WELL );
            return base.ammo_remaining( );
        }
    }

    if( is_fuel_store() ) {
        const itype *ammo_itype = item::find_type( ammo );
        if( !ammo_itype || !ammo_itype->ammo ) {
            return -1;
        }
        base.ammo_set( ammo, qty >= 0 ? qty : ammo_capacity( ammo_itype->ammo->type ) );
        if( ammo_itype->ammo->type == ammo_plutonium ) {
            for( item *fuel : base.all_items_top() ) {
                if( fuel->ammo_type() == ammo_plutonium ) {
                    ccb::domains::items::mark_internal_plutonium_fuel( *fuel );
                }
            }
        }
        return base.ammo_remaining();
    }

    return -1;
}

void vehicle_part::ammo_unset()
{
    if( is_tank() ) {
        ccb::domains::items::clear_items( base );
    } else if( is_fuel_store() ) {
        ccb::domains::items::ammo_unset( base );
    }
}

std::string vehicle_part::carried_name() const
{
    return carried_stack.empty()
           ? std::string()
           : carried_stack.top().veh_name;
}

int vehicle_part::contact_area() const
{
    int contact_area = 1;

    const std::optional<vpslot_wheel> &wi = info_->wheel_info;

    if( wi.has_value() ) {
        contact_area = wi.value().contact_area;
    }

    for( const fault_id &ft : faults() ) {
        contact_area *= ft.obj().contact_area_mod();
    }

    return std::max( 1, contact_area );
}

float vehicle_part::rolling_resistance() const
{
    float rolling_resistance = 1.f;

    const std::optional<vpslot_wheel> &wi = info_->wheel_info;

    if( wi.has_value() ) {
        rolling_resistance = wi.value().rolling_resistance;
    }

    for( const fault_id &ft : faults() ) {
        rolling_resistance *= ft.obj().rolling_resistance_mod();
    }

    return rolling_resistance;
}

int vehicle_part::move_penalty() const
{
    int move_penalty = 0;

    for( const fault_id &ft : faults() ) {
        move_penalty += ft.obj().vehicle_move_penalty_mod();
    }

    return move_penalty;
}
