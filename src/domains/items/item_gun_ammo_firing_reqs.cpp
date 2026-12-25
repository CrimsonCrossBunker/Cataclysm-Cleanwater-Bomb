#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdint>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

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
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_transformation.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/character/proficiency.h"
#include "domains/combat/projectile.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/safe_reference.h"
#include "domains/systems/string_formatter.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vpart_position.h"
#include "item_core_internal.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/character/character.h"
#include "domains/map/map.h"

static const std::string GUN_MODE_VAR_NAME( "item::mode" );
static const gun_mode_id gun_mode_DEFAULT( "DEFAULT" );
static const gun_mode_id gun_mode_REACH( "REACH" );
static const itype_id itype_arredondo_chute( "arredondo_chute" );
static const itype_id itype_brass_catcher( "brass_catcher" );
static const itype_id itype_hand_crossbow( "hand_crossbow" );
static const itype_id itype_stock_none( "stock_none" );
static const itype_id itype_tuned_mechanism( "tuned_mechanism" );
static const itype_id itype_waterproof_gunmod( "waterproof_gunmod" );

static int method_scale( const itype *type, const std::string &method )
{
    if( !type || method.empty() ) {
        return 1;
    }
    auto it = type->ammo_scale.find( method );
    return it == type->ammo_scale.end() ? 1 : it->second;
}

static std::string format_entry_name( const item &host, const pocket_consumption_entry &e,
                                      int qty )
{
    if( ccb::internal::item_core_split::consumption_uses_battery( host, e.pocket ) ) {
        if( host.has_flag( flag_USE_UPS ) ) {
            return n_gettext( "charge from some UPS", "charges from some UPS", qty );
        }
        if( host.has_flag( flag_USES_BIONIC_POWER ) ) {
            return _( "kJ of bionic power" );
        }
    }
    const item_pocket *p = ccb::domains::items::pocket_by_id( host,  e.pocket );
    if( p == nullptr ) {
        return e.pocket;
    }
    if( const item *mag = p->magazine_current() ) {
        if( const itype *adata = ccb::domains::items::ammo_data( *( mag ) ) ) {
            return adata->nname( qty );
        }
    }
    const pocket_data *pd = p->get_pocket_data();
    if( pd ) {
        const std::string display = pd->pocket_name.translated();
        if( !display.empty() ) {
            return display;
        }
        // is_null compares to NULL_ID ("null"); the generic optional()
        // JSON loader resets string_id fields to default-constructed
        // empty string when the JSON field is absent, which slips past
        // is_null. Treat empty the same as null so we don't deref a
        // missing itype.
        if( !pd->default_magazine.is_null() && !pd->default_magazine.is_empty() &&
            pd->default_magazine->magazine ) {
            const itype_id &default_ammo = pd->default_magazine->magazine->default_ammo;
            if( !default_ammo.is_null() && !default_ammo.is_empty() && default_ammo->ammo ) {
                return default_ammo->nname( qty );
            }
        }
    }
    std::string fallback = e.pocket;
    std::replace( fallback.begin(), fallback.end(), '_', ' ' );
    return fallback;
}

std::string ccb::domains::items::format_consumption_requirements( const item &item_self,
        const std::string &method, const gun_mode_id &mode, int uses )
{
    const int scale = method_scale( item_self.type, method );
    if( !ccb::domains::items::uses_firing_requirements( item_self ) ) {
        if( item_self.type && item_self.type->gun ) {
            const int qty = ccb::domains::items::ammo_required( item_self ) * scale * uses;
            const units::energy energy = ccb::domains::items::get_gun_energy_drain( item_self ) * scale * uses;
            std::string out = string_format( _( "%d charges" ), qty );
            if( energy > 0_kJ ) {
                out += string_format( _( ", %d kJ" ), units::to_kilojoule( energy ) );
            }
            return out;
        }
        const int qty = ccb::domains::items::ammo_required( item_self ) * scale * uses;
        return string_format( _( "%d charges" ), qty );
    }

    const std::vector<pocket_consumption_entry> *entries =
        ccb::internal::item_core_split::resolve_firing_entries( item_self, mode );
    if( entries == nullptr || entries->empty() ) {
        return std::string();
    }
    std::vector<std::string> parts;
    for( const pocket_consumption_entry &e : *entries ) {
        const int qty = ccb::domains::items::effective_qty( item_self,  e ) * scale * uses;
        if( qty <= 0 ) {
            continue;
        }
        parts.emplace_back( string_format( "%d %s", qty, format_entry_name( item_self, e, qty ) ) );
    }
    if( parts.empty() ) {
        return std::string();
    }
    std::string joined;
    bool first = true;
    for( const std::string &part : parts ) {
        if( !first ) {
            joined += " + ";
        }
        first = false;
        joined += part;
    }
    return joined;
}

int ccb::domains::items::expected_cost_per_use( const item &item_self,  const std::string &method )
{
    const int scale = method_scale( item_self.type, method );
    if( !ccb::domains::items::uses_firing_requirements( item_self ) ) {
        // ammo_required() already routes guns to ammo_to_fire and tools to
        // charges_per_use, so it's the right scalar for both legacy paths.
        return ccb::domains::items::ammo_required( item_self ) * scale;
    }
    const std::vector<pocket_consumption_entry> *entries =
        item_self.type->firing_requirements.for_mode( gun_mode_DEFAULT );
    if( entries == nullptr ) {
        return 0;
    }
    int total = 0;
    for( const pocket_consumption_entry &e : *entries ) {
        total += ccb::domains::items::effective_qty( item_self,  e );
    }
    return total * scale;
}

int ccb::domains::items::available_cable_charges( const item &item_self,  map &here )
{
    if( !ccb::domains::items::has_link_data( item_self ) ) {
        return 0;
    }
    int64_t avail = 0;
    if( ccb::domains::items::link( item_self ).t_veh &&
        ccb::domains::items::link( item_self ).efficiency >=
        ccb::internal::item_core_split::MIN_LINK_EFFICIENCY ) {
        avail = ccb::domains::vehicles::power_grid::battery_left( *( ccb::domains::items::link(
                    item_self ).t_veh ),  here, true );
    } else if( const optional_vpart_position vp = here.veh_at( ccb::domains::items::link(
                   item_self ).t_abs_pos ) ) {
        avail = ccb::domains::vehicles::power_grid::battery_left( vp->vehicle(),  here, true );
    }
    return static_cast<int>( std::min<int64_t>( avail, INT_MAX ) );
}

int ccb::domains::items::available_ups_charges( const item &item_self,  const Character *carrier )
{
    if( !carrier || !item_self.has_flag( flag_USE_UPS ) ) {
        return 0;
    }
    return units::to_kilojoule( ccb::domains::character::available_ups( *( carrier ) ) );
}

int ccb::domains::items::available_bionic_charges( const item &item_self,
        const Character *carrier )
{
    if( !carrier || !item_self.has_flag( flag_USES_BIONIC_POWER ) ) {
        return 0;
    }
    return units::to_kilojoule( carrier->get_power_level() );
}

int ccb::domains::items::tool_uses_remaining( const item &item_self,  map &here,
        const Character *carrier )
{
    if( !ccb::domains::items::uses_firing_requirements( item_self ) ) {
        return ccb::domains::items::shots_remaining( item_self,  here, carrier );
    }
    const std::vector<pocket_consumption_entry> *entries =
        item_self.type->firing_requirements.for_mode( gun_mode_DEFAULT );
    if( entries == nullptr || entries->empty() ) {
        return 0;
    }
    const int pool = ccb::domains::items::available_cable_charges( item_self,  here )
                     + ccb::domains::items::available_ups_charges( item_self,  carrier )
                     + ccb::domains::items::available_bionic_charges( item_self,  carrier );
    return ccb::internal::item_core_split::feasible_uses( item_self, *entries, INT_MAX, pool );
}

int ccb::domains::items::tool_uses_remaining_local( const item &item_self )
{
    if( !ccb::domains::items::uses_firing_requirements( item_self ) ) {
        return 0;
    }
    const std::vector<pocket_consumption_entry> *entries =
        item_self.type->firing_requirements.for_mode( gun_mode_DEFAULT );
    if( entries == nullptr || entries->empty() ) {
        return 0;
    }
    return ccb::internal::item_core_split::feasible_uses( item_self, *entries,
            INT_MAX, /*external_pool=*/0 );
}

int ccb::domains::items::feasible_tool_uses( const item &item_self,  int external_pool )
{
    if( !ccb::domains::items::uses_firing_requirements( item_self ) ) {
        return 0;
    }
    const std::vector<pocket_consumption_entry> *entries =
        item_self.type->firing_requirements.for_mode( gun_mode_DEFAULT );
    if( entries == nullptr || entries->empty() ) {
        return 0;
    }
    return ccb::internal::item_core_split::feasible_uses( item_self, *entries, INT_MAX, std::max( 0,
            external_pool ) );
}

int ccb::domains::items::consume_shots( item &item_self,  const gun_mode_id &mode, int shots,
                                        map &here,
                                        const tripoint_bub_ms &pos, Character *carrier )
{
    if( shots <= 0 ) {
        return 0;
    }
    if( ccb::domains::items::firing_mode_blocked( item_self,  mode ) ) {
        const gun_mode gm = ccb::domains::items::gun_get_mode( item_self,  mode );
        if( gm && gm.target != ( &item_self ) ) {
            debugmsg( "multimag: aux-gunmod mode %s fired on host %s is unsupported "
                      "(would mis-bill parent pockets)", mode.str(), item_self.tname() );
        }
        return 0;
    }
    if( ccb::domains::items::uses_firing_requirements( item_self ) ) {
        const std::vector<pocket_consumption_entry> *entries =
            ccb::internal::item_core_split::resolve_firing_entries( item_self, mode );
        if( entries == nullptr || entries->empty() ) {
            debugmsg( "consume_shots: %s has no firing_requirements entries for mode %s",
                      item_self.tname(), mode.str() );
            return 0;
        }
        return ccb::internal::item_core_split::multimag_drain( item_self, *entries, shots, here, pos,
                carrier );
    }
    // Legacy path: ammo_consume + energy_consume per shot.
    const int required_ammo = ccb::domains::items::ammo_required( item_self ) * shots;
    const units::energy required_energy = ccb::domains::items::get_gun_energy_drain(
            item_self ) * shots;
    if( required_ammo > 0 ) {
        const int consumed_ammo = ccb::domains::items::ammo_consume( item_self,  required_ammo, here, pos,
                                  carrier );
        if( consumed_ammo != required_ammo ) {
            return 0;
        }
    }
    if( required_energy > 0_kJ ) {
        const units::energy drained = ccb::domains::items::energy_consume( item_self,  required_energy,
                                      &here, pos, carrier );
        if( drained < required_energy ) {
            return 0;
        }
    }
    return shots;
}

int ccb::domains::items::consume_tool_uses( item &item_self,  int uses, map &here,
        const tripoint_bub_ms &pos,
        Character *carrier )
{
    if( uses <= 0 ) {
        return 0;
    }
    if( ccb::domains::items::uses_firing_requirements( item_self ) ) {
        const std::vector<pocket_consumption_entry> *entries =
            item_self.type->firing_requirements.for_mode( gun_mode_DEFAULT );
        if( entries == nullptr || entries->empty() ) {
            debugmsg( "consume_tool_uses: %s has no DEFAULT firing_requirements entries",
                      item_self.tname() );
            return 0;
        }
        return ccb::internal::item_core_split::multimag_drain( item_self, *entries, uses, here, pos,
                carrier );
    }
    // Legacy path: ammo_consume(charges_to_use * uses).
    const int per_use = item_self.type ? item_self.type->charges_to_use() : 0;
    if( per_use <= 0 ) {
        return uses;
    }
    const int required = per_use * uses;
    const int consumed = ccb::domains::items::ammo_consume( item_self,  required, here, pos, carrier );
    if( consumed != required ) {
        return consumed / per_use;
    }
    return uses;
}

int ccb::domains::items::consume_one_shot( item &item_self,  map &here, const tripoint_bub_ms &pos,
        Character *carrier )
{
    const gun_mode_id mode = item_self.is_gun() ? ccb::domains::items::gun_get_mode_id(
                                 item_self ) : gun_mode_DEFAULT;
    return ccb::domains::items::consume_shots( item_self,  mode, 1, here, pos, carrier );
}

int ccb::domains::items::effective_qty( const item &item_self,  const pocket_consumption_entry &e )
{
    const item_pocket *p = ccb::domains::items::pocket_by_id( item_self,  e.pocket );
    const bool is_primary = ccb::domains::items::pocket_is_primary_ammo( item_self,  p );
    const bool is_battery = ccb::internal::item_core_split::consumption_uses_battery( item_self,
                            e.pocket );

    float multiplier = 1.0f;
    int modifier_int = 0;
    units::energy modifier_energy = 0_kJ;
    if( item_self.is_gun() ) {
        for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
            if( !mod->type || !mod->type->gunmod ) {
                continue;
            }
            if( is_primary ) {
                multiplier *= mod->type->gunmod->ammo_to_fire_multiplier;
                modifier_int += mod->type->gunmod->ammo_to_fire_modifier;
            } else if( is_battery ) {
                multiplier *= mod->type->gunmod->energy_drain_multiplier;
                modifier_energy += mod->type->gunmod->energy_drain_modifier;
            }
        }
    }

    double scaled = static_cast<double>( e.qty ) * multiplier
                    + static_cast<double>( modifier_int )
                    + units::to_kilojoule( modifier_energy );

    // Explicit per-pocket overrides from installed mods (gunmod or toolmod, both
    // through the mod slot). Order-independent: the smallest `set` replaces the
    // resolved value, then the product of all `multiply` scales it.
    bool has_set = false;
    int min_set = 0;
    float mod_multiply = 1.0f;
    for( const item *mod : ccb::domains::items::mods( item_self ) ) {
        if( !mod->type || !mod->type->mod ) {
            continue;
        }
        for( const pocket_consumption_mod &cm : mod->type->mod->consumption_mods ) {
            if( cm.pocket != e.pocket ) {
                continue;
            }
            if( cm.set ) {
                min_set = has_set ? std::min( min_set, *cm.set ) : *cm.set;
                has_set = true;
            }
            mod_multiply *= cm.multiply;
        }
    }
    if( has_set ) {
        scaled = min_set;
    }
    scaled *= mod_multiply;

    if( scaled <= 0.0 ) {
        return 0;
    }
    if( scaled < 1.0 ) {
        return 1;
    }
    return static_cast<int>( scaled );
}

std::vector<item *> ccb::domains::items::gunmods( item &item_self )
{
    return item_self.get_contents().gunmods();
}

std::vector<const item *> ccb::domains::items::gunmods( const item &item_self )
{
    return item_self.get_contents().gunmods();
}

std::vector<const item *> ccb::domains::items::mods( const item &item_self )
{
    return item_self.get_contents().mods();
}

std::vector<const item *> ccb::domains::items::cables( const item &item_self )
{
    return item_self.get_contents().cables();
}

item *ccb::domains::items::gunmod_find( item &item_self,  const itype_id &mod )
{
    std::vector<item *> mods = ccb::domains::items::gunmods( item_self );
    auto it = std::find_if( mods.begin(), mods.end(), [&mod]( item * e ) {
        return e->typeId() == mod;
    } );
    return it != mods.end() ? *it : nullptr;
}

const item *ccb::domains::items::gunmod_find( const item &item_self,  const itype_id &mod )
{
    return ccb::domains::items::gunmod_find( *( const_cast<item *>( ( &item_self ) ) ),  mod );
}

item *ccb::domains::items::gunmod_find_by_flag( item &item_self,  const flag_id &flag )
{
    std::vector<item *> mods = ccb::domains::items::gunmods( item_self );
    auto it = std::find_if( mods.begin(), mods.end(), [&flag]( item * e ) {
        return e->has_flag( flag );
    } );
    return it != mods.end() ? *it : nullptr;
}

ret_val<void> ccb::domains::items::is_gunmod_compatible( const item &item_self,  const item &mod )
{
    if( !mod.is_gunmod() ) {
        debugmsg( "Tried checking compatibility of non-gunmod" );
        return ret_val<void>::make_failure();
    }
    static const gun_type_type pistol_gun_type( translate_marker_context( "gun_type_type", "pistol" ) );

    if( !item_self.is_gun() ) {
        return ret_val<void>::make_failure( _( "isn't a weapon" ) );

    } else if( item_self.is_gunmod() ) {
        return ret_val<void>::make_failure( _( "is a gunmod and cannot be modded" ) );

    } else if( ccb::domains::items::gunmod_find( item_self,  mod.typeId() ) ) {
        return ret_val<void>::make_failure( _( "already has a %s" ), mod.tname( 1 ) );

    } else if( !ccb::domains::items::get_mod_locations( item_self ).count(
                   mod.type->gunmod->location ) ) {
        return ret_val<void>::make_failure( _( "doesn't have a slot for this mod" ) );

    } else if( ccb::domains::items::get_free_mod_locations( item_self,
               mod.type->gunmod->location ) <= 0 ) {
        return ret_val<void>::make_failure( _( "doesn't have enough room for another %s mod" ),
                                            mod.type->gunmod->location.name() );

    } else if( !mod.type->gunmod->usable.count( ccb::domains::items::gun_type( item_self ) ) &&
               !mod.type->gunmod->usable.count( gun_type_type( item_self.typeId().str() ) ) ) {
        return ret_val<void>::make_failure( _( "cannot have a %s" ), mod.tname() );

    } else if( item_self.typeId() == itype_hand_crossbow &&
               !mod.type->gunmod->usable.count( pistol_gun_type ) ) {
        return ret_val<void>::make_failure( _( "isn't big enough to use that mod" ) );

    } else if( ( mod.type->gunmod->location.str() == "underbarrel" ||
                 mod.type->gunmod->location.str() == "bipod" ) &&
               !mod.has_flag( flag_PUMP_RAIL_COMPATIBLE ) && item_self.has_flag( flag_PUMP_RAIL ) ) {
        return ret_val<void>::make_failure( _( "can only accept small mods on that slot" ) );

    } else if( mod.typeId() == itype_waterproof_gunmod && item_self.has_flag( flag_WATERPROOF_GUN ) ) {
        return ret_val<void>::make_failure( _( "is already waterproof" ) );

    } else if( mod.typeId() == itype_tuned_mechanism && item_self.has_flag( flag_NEVER_JAMS ) ) {
        return ret_val<void>::make_failure( _( "is already eminently reliable" ) );

    } else if( mod.typeId() == itype_brass_catcher && item_self.has_flag( flag_RELOAD_EJECT ) ) {
        return ret_val<void>::make_failure( _( "cannot have a brass catcher" ) );

    } else if( ( mod.type->gunmod->location.name() == "magazine" ||
                 mod.type->gunmod->location.name() == "mechanism" ||
                 mod.type->gunmod->location.name() == "loading port" ||
                 mod.type->gunmod->location.name() == "bore" ) &&
               ( item_self.ammo_remaining( ) > 0 || ccb::domains::items::magazine_current( item_self ) ) ) {
        return ret_val<void>::make_failure( _( "must be unloaded before installing this mod" ) );

    } else if( ccb::domains::items::gunmod_find( item_self,  itype_stock_none ) &&
               mod.type->gunmod->location.name() == "stock accessory" ) {
        return ret_val<void>::make_failure( _( "doesn't have a stock to attach this mod" ) );

    } else if( mod.typeId() == itype_arredondo_chute ) {
        return ret_val<void>::make_failure( _( "chute needs modification before attaching" ) );

        // Acceptable_ammo check is kinda weird now, if it is passed, checks after it will be ignored.
        // Moved it here as a workaround.
    } else if( !mod.type->mod->acceptable_ammo.empty() ) {
        bool compat_ammo = false;
        for( const ammotype &at : mod.type->mod->acceptable_ammo ) {
            if( item_self.ammo_types( false ).count( at ) ) {
                compat_ammo = true;
            }
        }
        if( !compat_ammo ) {
            return ret_val<void>::make_failure(
                       _( "%1$s cannot be used on item with no compatible ammo types" ), mod.tname( 1 ) );
        }
    }

    for( const gunmod_location &slot : mod.type->gunmod->blacklist_slot ) {
        if( ccb::domains::items::get_mod_locations( item_self ).count( slot ) ) {
            return ret_val<void>::make_failure( _( "cannot be installed on a weapon with a \"%s\"" ),
                                                slot.name() );
        }
    }

    for( const itype_id &testmod : mod.type->gunmod->blacklist_mod ) {
        if( ccb::domains::items::gunmod_find( item_self,  testmod ) ) {
            return ret_val<void>::make_failure( _( "cannot be installed on a weapon with a \"%s\"" ),
                                                ( testmod->nname( 1 ) ) );
        }
    }

    return ret_val<void>::make_success();
}

static const std::string gun_rpm_turn_var = "gun_rpm_fired_turn";

int gun_mode::shots_available( time_point when ) const
{
    if( !target || melee() ) {
        return 0;
    }
    if( !full_auto() ) {
        return qty;
    }
    const int64_t second = to_seconds<int64_t>( when - calendar::turn_zero );
    if( target->get_var( gun_rpm_turn_var, std::numeric_limits<double>::lowest() ) == second ) {
        return 0;
    }
    constexpr int seconds_per_minute = to_seconds<int>( 1_minutes );
    const int64_t phase = ( second % seconds_per_minute + seconds_per_minute ) % seconds_per_minute;
    // Count whole shots in this second without rounding away fractional shots per second.
    return static_cast<int>( ( phase + 1 ) * rpm / seconds_per_minute -
                             phase * rpm / seconds_per_minute );
}

int gun_mode::start_firing( time_point when ) const
{
    const int shots = shots_available( when );
    if( full_auto() && shots > 0 ) {
        target->set_var( gun_rpm_turn_var, to_seconds<double>( when - calendar::turn_zero ) );
    }
    return shots;
}

std::string gun_mode::firing_label( const std::string &name ) const
{
    if( fixed_burst() ) {
        return string_format( _( "%s (%d rounds at %d RPM)" ), name, qty, rpm );
    }
    if( full_auto() ) {
        return string_format( _( "%s (%d RPM)" ), name, rpm );
    }
    return string_format( "%s (%d)", name, qty );
}

std::map<gun_mode_id, gun_mode> ccb::domains::items::gun_all_modes( const item &item_self )
{
    std::map<gun_mode_id, gun_mode> res;

    if( !item_self.is_gun() && !item_self.is_gunmod() ) {
        return res;
    }

    std::vector<const item *> opts = ccb::domains::items::gunmods( item_self );
    opts.push_back( ( &item_self ) );

    for( const item *e : opts ) {

        // handle base item plus any auxiliary gunmods
        if( e->is_gun() ) {
            for( const std::pair<const gun_mode_id, gun_modifier_data> &m : e->type->gun->modes ) {
                // prefix attached gunmods, e.g. M203_DEFAULT to avoid index key collisions
                std::string prefix = e->is_gunmod() ? ( std::string( e->typeId() ) += "_" ) : "";
                std::transform( prefix.begin(), prefix.end(), prefix.begin(),
                                static_cast<int( * )( int )>( toupper ) );

                const int qty = m.second.qty();

                res.emplace( gun_mode_id( prefix + m.first.str() ), gun_mode( m.second.name(),
                             const_cast<item *>( e ),
                             qty, m.second.flags(), m.second.rpm() ) );
            }

            // non-auxiliary gunmods may provide additional modes for the base item
        } else if( e->is_gunmod() ) {
            for( const std::pair<const gun_mode_id, gun_modifier_data> &m : e->type->gunmod->mode_modifier ) {
                //checks for melee gunmod, points to gunmod
                if( m.first == gun_mode_REACH ) {
                    res.emplace( m.first, gun_mode { m.second.name(), const_cast<item *>( e ),
                                                     m.second.qty(), m.second.flags(), m.second.rpm() } );
                    //otherwise points to the parent gun, not the gunmod
                } else {
                    res.emplace( m.first, gun_mode { m.second.name(), const_cast<item *>( ( &item_self ) ),
                                                     m.second.qty(), m.second.flags(), m.second.rpm() } );
                }
            }
        }
    }

    // hide_modes is a global, id-based kill switch applied to the final merged
    // set: a hidden id is removed regardless of which item contributed it.
    for( const item *e : ccb::domains::items::gunmods( item_self ) ) {
        if( e->type != nullptr && e->type->gunmod ) {
            for( const gun_mode_id &h : e->type->gunmod->hide_modes ) {
                res.erase( h );
            }
        }
    }

    static const flag_id json_flag_DA_SA( "DA_SA" );
    static const gun_mode_id gun_mode_SA( "SA" );
    if( item_self.is_gun() && !item_self.is_gunmod() && item_self.has_flag( json_flag_DA_SA ) &&
        !res.count( gun_mode_SA ) ) {
        const auto def_it = res.find( gun_mode_DEFAULT );
        if( def_it != res.end() && def_it->second.target == &item_self &&
            !def_it->second.melee() && def_it->second.rpm == 0 && def_it->second.qty == 1 ) {
            const bool da_cocked = ccb::domains::items::is_hammer_cocked( item_self );
            def_it->second = gun_mode( to_translation( da_cocked ? "DA/SA (cocked)" : "double-action" ),
                                       const_cast<item *>( &item_self ), 1, { "DA_MODE" }, 0 );
        }
        res.emplace( gun_mode_SA, gun_mode( to_translation( "single-action" ),
                                            const_cast<item *>( &item_self ), 1, { "SA_MODE" }, 0 ) );
    }

    return res;
}

gun_mode ccb::domains::items::gun_get_mode( const item &item_self,  const gun_mode_id &mode )
{
    if( item_self.is_gun() ) {
        for( const std::pair<const gun_mode_id, gun_mode> &e : ccb::domains::items::gun_all_modes(
                 item_self ) ) {
            if( e.first == mode ) {
                return e.second;
            }
        }
    }
    return gun_mode();
}

gun_mode ccb::domains::items::gun_current_mode( const item &item_self )
{
    return ccb::domains::items::gun_get_mode( item_self,
            ccb::domains::items::gun_get_mode_id( item_self ) );
}

gun_mode_id ccb::domains::items::gun_get_mode_id( const item &item_self )
{
    if( !item_self.is_gun() || item_self.is_gunmod() ) {
        return gun_mode_id();
    }
    return gun_mode_id( item_self.get_var( GUN_MODE_VAR_NAME, "DEFAULT" ) );
}

bool ccb::domains::items::firing_mode_blocked( const item &item_self,  const gun_mode_id &mode )
{
    if( !item_self.is_gun() ) {
        return false;
    }
    // A mode a gunmod hides must not fire even when other modes survive.
    for( const item *mod : ccb::domains::items::gunmods( item_self ) ) {
        if( mod->type && mod->type->gunmod && mod->type->gunmod->hide_modes.count( mode ) ) {
            return true;
        }
    }
    const std::map<gun_mode_id, gun_mode> modes = ccb::domains::items::gun_all_modes( item_self );
    if( modes.empty() ) {
        return true; // every mode hidden by a gunmod: gun is unfireable
    }
    // Aux gunmod modes target the aux item, not this host; billing them here
    // would drain the parent's pockets, so block.
    const auto it = modes.find( mode );
    if( it != modes.end() && it->second.target != ( &item_self ) &&
        ccb::domains::items::uses_firing_requirements( item_self ) ) {
        return true;
    }
    return false;
}

bool ccb::domains::items::gun_set_mode( item &item_self,  const gun_mode_id &mode )
{
    if( !item_self.is_gun() || item_self.is_gunmod() ||
        !ccb::domains::items::gun_all_modes( item_self ).count( mode ) ) {
        return false;
    }
    item_self.set_var( GUN_MODE_VAR_NAME, mode.str() );
    return true;
}

void ccb::domains::items::gun_cycle_mode( item &item_self )
{
    if( !item_self.is_gun() || item_self.is_gunmod() ) {
        return;
    }

    const gun_mode_id cur = ccb::domains::items::gun_get_mode_id( item_self );
    const std::map<gun_mode_id, gun_mode> modes = ccb::domains::items::gun_all_modes( item_self );
    if( modes.empty() ) {
        return; // every mode hidden: nothing to cycle to
    }

    for( auto iter = modes.begin(); iter != modes.end(); ++iter ) {
        if( iter->first == cur ) {
            if( std::next( iter ) == modes.end() ) {
                break;
            }
            ccb::domains::items::gun_set_mode( item_self,  std::next( iter )->first );
            return;
        }
    }
    ccb::domains::items::gun_set_mode( item_self,  modes.begin()->first );
}
