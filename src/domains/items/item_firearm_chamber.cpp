#include "domains/items/item_firearm_ops.h"

#include <algorithm>
#include <string>

#include "domains/character/character.h"
#include "domains/combat/ranged.h"
#include "domains/items/fault.h"
#include "domains/items/flag.h"
#include "domains/items/gun_mode.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_reload.h"
#include "domains/items/itype.h"
#include "domains/items/pocket_type.h"
#include "domains/map/map.h"
#include "domains/systems/color.h"
#include "domains/systems/messages.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "item.h"

namespace
{
constexpr const char *CHAMBER_AMMO_VAR = "firearm_chamber_ammo";
constexpr const char *CHAMBER_SPENT_VAR = "firearm_chamber_spent";
constexpr const char *BOLT_LOCKED_OPEN_VAR = "firearm_bolt_locked_open";
constexpr const char *HAMMER_COCKED_VAR = "firearm_hammer_cocked";

const ammotype ammo_battery( "battery" );
const fault_id fault_gun_chamber_spent( "fault_gun_chamber_spent" );
const flag_id json_flag_BOLT_ACTION( "BOLT_ACTION" );
const flag_id json_flag_DAO( "DAO" );
const flag_id json_flag_DA_SA( "DA_SA" );
const flag_id json_flag_LEVER_ACTION( "LEVER_ACTION" );
const flag_id json_flag_PUMP_ACTION( "PUMP_ACTION" );
const flag_id json_flag_SINGLE_ACTION( "SINGLE_ACTION" );
const skill_id skill_gun( "gun" );
const skill_id skill_launcher( "launcher" );

itype_id read_valid_ammo_var( const item &gun, const char *key )
{
    if( !gun.is_gun() ) {
        return itype_id::NULL_ID();
    }
    const std::string raw = gun.get_var( key );
    if( raw.empty() ) {
        return itype_id::NULL_ID();
    }
    const itype_id id( raw );
    if( !item_controller->has_template( id ) ) {
        return itype_id::NULL_ID();
    }
    const itype *tmpl = item_controller->find_template( id );
    return ( tmpl != nullptr && tmpl->ammo ) ? id : itype_id::NULL_ID();
}

int default_bolt_cycle_moves( const item &gun )
{
    if( gun.has_flag( json_flag_BOLT_ACTION ) ) {
        return 160;
    }
    if( gun.has_flag( json_flag_PUMP_ACTION ) ) {
        return 120;
    }
    if( gun.has_flag( json_flag_SINGLE_ACTION ) ) {
        return 100;
    }
    if( gun.has_flag( json_flag_LEVER_ACTION ) ) {
        return 80;
    }
    return 80;
}

int consume_one_from_magazine( item &gun, map *here, const tripoint_bub_ms &pos,
                               Character *carrier, itype_id &out_ammo )
{
    out_ammo = itype_id::NULL_ID();
    item *mag = ccb::domains::items::magazine_current( gun );
    if( mag != nullptr ) {
        if( mag->ammo_remaining() <= 0 ) {
            return 0;
        }
        const itype *adata = ccb::domains::items::ammo_data( *mag );
        if( adata == nullptr ) {
            return 0;
        }
        out_ammo = adata->get_id();
        const int consumed = ccb::domains::items::ammo_consume( *mag, 1, here, pos, nullptr );
        if( consumed > 0 && mag->ammo_remaining() == 0 ) {
            ccb::domains::items::eject_empty_magazine_if_needed(
                gun, here, pos, carrier, false );
        }
        return consumed;
    }
    for( item_pocket *pocket : ccb::domains::items::get_pockets( gun, []( const item_pocket & p ) {
    return p.is_type( pocket_type::MAGAZINE );
    } ) ) {
        for( const item *e : pocket->all_items_top() ) {
            if( e->has_flag( flag_CASING ) || !e->is_ammo() || e->charges <= 0 ) {
                continue;
            }
            out_ammo = e->typeId();
            return pocket->ammo_consume( 1 );
        }
    }
    return 0;
}
} // namespace

namespace ccb::domains::items
{

bool is_open_bolt( const item &gun )
{
    return gun.is_gun() && gun.type->gun->open_bolt;
}

bool is_open_bolt_in_current_mode( const item &gun )
{
    if( !gun.is_gun() ) {
        return false;
    }
    const islot_gun &g = *gun.type->gun;
    if( g.open_bolt ) {
        return true;
    }
    if( !g.open_bolt_auto ) {
        return false;
    }
    const gun_mode mode = gun_current_mode( gun );
    return mode && mode.target == &gun && !mode.melee() &&
           ( mode.full_auto() || ( mode.fixed_burst() && mode.qty > 1 ) );
}

int chamber_capacity( const item &gun )
{
    if( !gun.is_gun() ) {
        return 0;
    }
    const islot_gun &g = *gun.type->gun;
    if( g.open_bolt || g.ammo.empty() || g.ammo.count( ammo_battery ) != 0 ||
        g.ammo_to_fire != 1 || uses_firing_requirements( gun ) ||
        gun.has_flag( flag_NO_RELOAD ) || gun.has_flag( flag_RELOAD_AND_SHOOT ) ||
        gun.has_flag( flag_VEHICLE ) ) {
        return 0;
    }
    if( g.chamber_capacity >= 0 ) {
        return std::min( 1, g.chamber_capacity );
    }
    if( g.skill_used == skill_launcher || g.energy_drain > 0_kJ ) {
        return 0;
    }
    return uses_magazine( gun ) ? 1 : 0;
}

bool supports_chamber( const item &gun )
{
    return chamber_capacity( gun ) > 0;
}

bool is_manual_bolt_action( const item &gun )
{
    return gun.is_gun() &&
           ( gun.has_flag( json_flag_BOLT_ACTION ) ||
             gun.has_flag( json_flag_PUMP_ACTION ) ||
             gun.has_flag( json_flag_LEVER_ACTION ) ) &&
           !is_open_bolt( gun ) && supports_chamber( gun );
}

itype_id chambered_ammo_id( const item &gun )
{
    return read_valid_ammo_var( gun, CHAMBER_AMMO_VAR );
}

itype_id spent_chamber_ammo_id( const item &gun )
{
    return read_valid_ammo_var( gun, CHAMBER_SPENT_VAR );
}

bool has_chamber_round( const item &gun )
{
    return !chambered_ammo_id( gun ).is_null();
}

bool has_spent_chamber_casing( const item &gun )
{
    return !spent_chamber_ammo_id( gun ).is_null();
}

int chamber_ammo_count( const item &gun )
{
    return has_chamber_round( gun ) ? 1 : 0;
}

int chamber_free_capacity( const item &gun )
{
    return ( supports_chamber( gun ) && !has_chamber_round( gun ) &&
             !has_spent_chamber_casing( gun ) ) ? 1 : 0;
}

int chamber_reload_space( const item &gun )
{
    if( !supports_chamber( gun ) ) {
        return 0;
    }
    return chamber_free_capacity( gun ) + ( has_spent_chamber_casing( gun ) ? 1 : 0 );
}

bool reload_fills_chamber( const item &gun )
{
    return gun.is_gun() && gun.type->gun->reload_fills_chamber;
}

bool ejects_clip_on_last_shot( const item &gun )
{
    return gun.is_gun() && gun.type->gun->clip_eject == "on_last_shot";
}

bool can_auto_feed_chamber( const item &gun )
{
    return gun.is_gun() && !is_manual_bolt_action( gun ) &&
           !is_open_bolt_in_current_mode( gun ) &&
           !ccb::domains::items::has_fault( gun, fault_gun_chamber_spent );
}

bool eject_empty_magazine_if_needed( item &gun, map *here, const tripoint_bub_ms &pos,
                                     Character *carrier, bool on_last_shot )
{
    if( !gun.is_gun() ) {
        return false;
    }
    if( !on_last_shot && ejects_clip_on_last_shot( gun ) ) {
        return false;
    }
    for( item_pocket *pocket : get_pockets( gun, []( const item_pocket & p ) {
    return p.is_type( pocket_type::MAGAZINE_WELL );
    } ) ) {
        item *mag = pocket->magazine_current();
        if( mag == nullptr || mag->ammo_remaining() > 0 ) {
            continue;
        }
        if( mag->has_flag( flag_MAG_DESTROY ) ) {
            pocket->remove_item( *mag );
            if( carrier != nullptr ) {
                carrier->invalidate_weight_carried_cache();
            }
            return true;
        }
        if( mag->has_flag( flag_MAG_EJECT ) ) {
            if( here == nullptr && carrier == nullptr ) {
                return false;
            }
            const std::string mag_name = mag->tname();
            if( here != nullptr ) {
                here->add_item( pos, *mag );
                const islot_gun &g = *gun.type->gun;
                if( g.clip_eject_noise_volume > 0 ) {
                    sounds::sound( here->world(), pos, g.clip_eject_noise_volume,
                                   sounds::sound_t::movement, g.clip_eject_noise.translated() );
                }
                if( here->is_reality_bubble() && !g.clip_eject_sound.empty() &&
                    sfx::has_exact_variant_sound( here->world(), "fire_gun", g.clip_eject_sound ) ) {
                    sfx::play_variant_sound( here->world(), "fire_gun", g.clip_eject_sound,
                                             sfx::get_heard_volume( here->world(), pos ),
                                             sfx::get_heard_angle( here->world(), pos ) );
                }
            } else {
                carrier->i_add_or_drop( *mag );
            }
            pocket->remove_item( *mag );
            if( carrier != nullptr ) {
                carrier->invalidate_weight_carried_cache();
                carrier->add_msg_if_player(
                    m_info,
                    on_last_shot ? _( "The empty %s ejects from your %s." ) :
                    _( "The empty %s falls out of your %s." ),
                    mag_name, gun.tname() );
            }
            return true;
        }
    }
    return false;
}

bool has_bolt_hold_open( const item &gun )
{
    return gun.is_gun() && gun.type->gun->bolt_hold_open && !is_open_bolt( gun ) &&
           supports_chamber( gun ) && !is_manual_bolt_action( gun );
}

bool is_bolt_locked_open( const item &gun )
{
    return has_bolt_hold_open( gun ) && gun.get_var( BOLT_LOCKED_OPEN_VAR ) == "1";
}

void set_bolt_locked_open( item &gun, bool locked )
{
    if( locked && has_bolt_hold_open( gun ) ) {
        gun.set_var( BOLT_LOCKED_OPEN_VAR, "1" );
    } else {
        gun.erase_var( BOLT_LOCKED_OPEN_VAR );
    }
}

int chamber_topoff_allowance( const item &gun, int mag_remaining_cap )
{
    if( !supports_chamber( gun ) ) {
        return 0;
    }
    if( mag_remaining_cap <= 0 || reload_fills_chamber( gun ) ) {
        return chamber_reload_space( gun );
    }
    return 0;
}

bool can_reload_integral_with_chamber( const item &gun, const item_pocket &pocket,
                                       const item &ammo, bool now )
{
    if( pocket.can_reload_with( ammo, now ) ) {
        return true;
    }
    if( !gun.is_gun() || !pocket.is_type( pocket_type::MAGAZINE ) || !supports_chamber( gun ) ) {
        return false;
    }
    const int ch_space = chamber_reload_space( gun );
    if( now && ch_space <= 0 ) {
        return false;
    }
    if( ammo.is_ammo() ) {
        return pocket.is_compatible( ammo ).success();
    }
    const bool is_speedloader = ammo.has_flag( flag_SPEEDLOADER );
    const bool is_clip = ammo.has_flag( flag_SPEEDLOADER_CLIP );
    if( !is_speedloader && !is_clip ) {
        return false;
    }
    if( !pocket.allows_speedloader( ammo.typeId() ) || ammo.ammo_remaining() <= 0 ) {
        return false;
    }
    const item &clip_ammo = loaded_ammo( ammo );
    if( clip_ammo.is_null() || !pocket.is_compatible( clip_ammo ).success() ) {
        return false;
    }
    if( !now ) {
        return true;
    }
    const int total_free = pocket.remaining_ammo_capacity( clip_ammo.ammo_type() ) + ch_space;
    return is_clip ? ( total_free > 0 ) : ( total_free >= ammo.ammo_remaining() );
}

void set_chambered_ammo( item &gun, const itype_id &ammo_id )
{
    if( ammo_id.is_null() ) {
        gun.erase_var( CHAMBER_AMMO_VAR );
        return;
    }
    gun.erase_var( CHAMBER_SPENT_VAR );
    gun.erase_var( BOLT_LOCKED_OPEN_VAR );
    gun.set_var( CHAMBER_AMMO_VAR, ammo_id.str() );
}

void set_spent_chamber_casing( item &gun, const itype_id &ammo_id )
{
    if( ammo_id.is_null() ) {
        gun.erase_var( CHAMBER_SPENT_VAR );
        return;
    }
    gun.erase_var( CHAMBER_AMMO_VAR );
    gun.erase_var( BOLT_LOCKED_OPEN_VAR );
    gun.set_var( CHAMBER_SPENT_VAR, ammo_id.str() );
}

void clear_chamber( item &gun )
{
    gun.erase_var( CHAMBER_AMMO_VAR );
    gun.erase_var( CHAMBER_SPENT_VAR );
    gun.erase_var( BOLT_LOCKED_OPEN_VAR );
}

bool load_round_into_chamber( item &gun, const itype_id &ammo_id )
{
    if( ammo_id.is_null() || chamber_free_capacity( gun ) <= 0 ) {
        return false;
    }
    set_chambered_ammo( gun, ammo_id );
    return true;
}

bool feed_chamber_from_magazine( item &gun, map *here, const tripoint_bub_ms &pos,
                                 Character *carrier )
{
    if( chamber_free_capacity( gun ) <= 0 ) {
        return false;
    }
    itype_id fed = itype_id::NULL_ID();
    if( consume_one_from_magazine( gun, here, pos, carrier, fed ) != 1 || fed.is_null() ) {
        return false;
    }
    set_chambered_ammo( gun, fed );
    if( uses_auto_cock_hammer( gun ) ) {
        set_hammer_cocked( gun, true );
    }
    if( carrier != nullptr ) {
        carrier->invalidate_weight_carried_cache();
    }
    return true;
}

bool release_bolt_lock( item &gun, map *here, const tripoint_bub_ms &pos, Character *carrier )
{
    if( !is_bolt_locked_open( gun ) ) {
        return false;
    }
    // Keep the bolt locked open if the inserted magazine is empty.
    return feed_chamber_from_magazine( gun, here, pos, carrier );
}

void release_bolt_on_reload( item &gun, Character *who )
{
    if( release_bolt_lock( gun, nullptr, tripoint_bub_ms::zero, who ) && who != nullptr ) {
        who->add_msg_if_player( m_info,
                                _( "You release the bolt on your %s, chambering a round." ),
                                gun.tname() );
    }
}

int bolt_cycle_moves( const Character &who, const item &gun )
{
    if( !gun.is_gun() ) {
        return 0;
    }
    const islot_gun &g = *gun.type->gun;
    const float base = static_cast<float>( g.bolt_cycle_time > 0 ? g.bolt_cycle_time :
                                           default_bolt_cycle_moves( gun ) );
    const float operation_skill =
        std::min( who.get_skill_level( skill_gun ) + who.get_skill_level( g.skill_used ), 10.f );
    const float factor = 1.f - ( 0.05f * operation_skill );
    return std::max( 10, static_cast<int>( base * factor ) );
}

bool is_hammer_cocked( const item &gun )
{
    return gun.is_gun() && !gun.is_gunmod() && gun.get_var( HAMMER_COCKED_VAR ) == "1";
}

void set_hammer_cocked( item &gun, bool cocked )
{
    if( !gun.is_gun() || gun.is_gunmod() ) {
        return;
    }
    if( cocked ) {
        gun.set_var( HAMMER_COCKED_VAR, "1" );
    } else {
        gun.erase_var( HAMMER_COCKED_VAR );
    }
}

bool is_single_action_mode( const item &gun )
{
    if( !gun.is_gun() || gun.is_gunmod() ) {
        return false;
    }
    if( gun.has_flag( json_flag_SINGLE_ACTION ) ) {
        return true;
    }
    if( !gun.has_flag( json_flag_DA_SA ) ) {
        return false;
    }
    const gun_mode mode = gun_current_mode( gun );
    return mode && mode.target == &gun && mode.flags.count( "SA_MODE" ) > 0;
}

bool is_double_action_shot( const item &gun )
{
    if( !gun.is_gun() || gun.is_gunmod() ) {
        return false;
    }
    if( gun.has_flag( json_flag_DAO ) ) {
        return true;
    }
    return gun.has_flag( json_flag_DA_SA ) && !is_single_action_mode( gun ) &&
           !is_hammer_cocked( gun );
}

bool requires_manual_hammer_cock( const item &gun )
{
    return gun.is_gun() && !gun.is_gunmod() && !gun.has_flag( json_flag_DAO ) &&
           is_single_action_mode( gun );
}

bool uses_auto_cock_hammer( const item &gun )
{
    return gun.is_gun() && !gun.is_gunmod() &&
           ( gun.has_flag( json_flag_SINGLE_ACTION ) || gun.has_flag( json_flag_DA_SA ) ) &&
           supports_chamber( gun ) && !is_manual_bolt_action( gun );
}

int hammer_cock_moves( const Character &who, const item &gun )
{
    if( !gun.is_gun() ) {
        return 0;
    }
    const islot_gun &g = *gun.type->gun;
    const int fallback = supports_chamber( gun ) ? 60 : 75;
    const float base = static_cast<float>( g.hammer_cock_time > 0 ? g.hammer_cock_time : fallback );
    const float operation_skill =
        std::min( who.get_skill_level( skill_gun ) + who.get_skill_level( g.skill_used ), 10.f );
    const float factor = 1.f - ( 0.05f * operation_skill );
    return std::max( 10, static_cast<int>( base * factor ) );
}

int da_dispersion_penalty( const item &gun, const Character *shooter )
{
    if( !gun.is_gun() || gun.is_gunmod() ) {
        return 0;
    }
    const islot_gun &g = *gun.type->gun;
    const int fallback = supports_chamber( gun ) ? 55 : 90;
    const int base = g.da_dispersion_penalty > 0 ? g.da_dispersion_penalty : fallback;
    if( shooter == nullptr ) {
        return base;
    }
    const float avg_skill = std::min(
                                0.5f * ( shooter->get_skill_level( skill_gun ) +
                                         shooter->get_skill_level( g.skill_used ) ), 10.f );
    return std::max( 0, static_cast<int>( base * ( 1.f - 0.04f * avg_skill ) ) );
}

std::string format_chamber_ammo_display( const item &gun, int mag_ammo, int mag_cap,
        const std::string &ammo_label )
{
    const bool spent = has_spent_chamber_casing( gun );
    const bool chambered = has_chamber_round( gun );
    const bool locked_open = !spent && !chambered && is_bolt_locked_open( gun );
    const std::string ch_str = spent ? "×" : ( chambered ? "1" : "0" );
    const std::string suffix = ammo_label.empty() ? "" : " " + ammo_label;
    const bool has_mag = magazine_current( gun ) != nullptr || magazine_integral( gun );
    if( !has_mag ) {
        const nc_color col = spent ? c_yellow : ( chambered ? c_light_green :
                             ( locked_open ? c_light_cyan : c_light_red ) );
        return string_format( " (%s%s)",
                              colorize( string_format( "%s+%s", _( "no mag" ), ch_str ), col ),
                              suffix );
    }
    const int total = mag_ammo + ( chambered ? 1 : 0 );
    nc_color col = c_light_green;
    if( locked_open && total == 0 ) {
        col = c_light_cyan;
    } else if( total == 0 ) {
        col = c_light_red;
    } else if( spent ) {
        col = c_yellow;
    } else if( mag_cap > 0 && mag_ammo == mag_cap ) {
        col = c_white;
    } else if( mag_cap > 0 ) {
        const double ratio = static_cast<double>( mag_ammo ) / static_cast<double>( mag_cap );
        if( ratio < 1.0 / 3.0 ) {
            col = c_red;
        } else if( ratio < 2.0 / 3.0 ) {
            col = c_yellow;
        }
    }
    if( locked_open && total > 0 ) {
        const std::string tail = mag_cap > 0 ? string_format( "/%d", mag_cap ) : "";
        return string_format( " (%s%s%s%s)",
                              colorize( string_format( "%d+", mag_ammo ), col ),
                              colorize( ch_str, c_light_cyan ),
                              tail.empty() ? "" : colorize( tail, col ),
                              suffix );
    }
    const std::string body = mag_cap > 0
                             ? string_format( "%d+%s/%d", mag_ammo, ch_str, mag_cap )
                             : string_format( "%d+%s", mag_ammo, ch_str );
    return string_format( " (%s%s)", colorize( body, col ), suffix );
}

} // namespace ccb::domains::items
