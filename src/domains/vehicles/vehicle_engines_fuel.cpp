#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"


#include "domains/vehicles/vehicle_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::vehicle_split;

static const bionic_id bio_jointservo( "bio_jointservo" );
static const efftype_id effect_winded( "winded" );
static const json_character_flag json_flag_MUSCLE_VEH_BOOST( "MUSCLE_VEH_BOOST" );
static const std::string flag_E_COMBUSTION( "E_COMBUSTION" );

bool ccb::domains::vehicles::fuel::is_engine_type_on( const vehicle &veh_self,  const vehicle_part &vp, const itype_id &ft )
{
    return ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) && ccb::domains::vehicles::fuel::is_engine_type( veh_self,  vp, ft );
}

bool ccb::domains::vehicles::fuel::has_engine_type( const vehicle &veh_self,  const itype_id &ft, const bool enabled )
{
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( ccb::domains::vehicles::fuel::is_engine_type( veh_self,  vp, ft ) && ( !enabled || ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) ) ) {
            return true;
        }
    }
    return false;
}

bool ccb::domains::vehicles::fuel::has_engine_type_not( const vehicle &veh_self,  const itype_id &ft, const bool enabled )
{
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( !ccb::domains::vehicles::fuel::is_engine_type( veh_self,  vp, ft ) && ( !enabled || ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) ) ) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> ccb::domains::vehicles::fuel::has_engine_conflict( const vehicle &veh_self,  const vpart_info &possible_conflict )
{
    if( !possible_conflict.engine_info ) {
        return std::nullopt; // not an engine
    }
    const std::vector<std::string> &new_excludes = possible_conflict.engine_info->exclusions;
    if( new_excludes.empty() ) {
        return std::nullopt;
    }
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        std::vector<std::string> install_excludes = vp.info().engine_info->exclusions;
        std::vector<std::string> conflicts;
        std::set_intersection( new_excludes.begin(), new_excludes.end(), install_excludes.begin(),
                               install_excludes.end(), back_inserter( conflicts ) );
        if( !conflicts.empty() ) {
            return conflicts.front();
        }
    }
    return std::nullopt;
}

bool ccb::domains::vehicles::fuel::is_engine_type( const vehicle &/*veh_self*/,  const vehicle_part &vp, const itype_id  &ft )
{
    return vp.ammo_current().is_null() ? vp.fuel_current() == ft : vp.ammo_current() == ft;
}

bool ccb::domains::vehicles::fuel::is_engine_type_combustion( const vehicle &/*veh_self*/,  const vehicle_part &vp )
{
    return vp.info().has_flag( flag_E_COMBUSTION );
}

bool ccb::domains::vehicles::fuel::is_perpetual_type( const vehicle &/*veh_self*/,  const vehicle_part &vp )
{
    return item( vp.info().fuel_type ).has_flag( flag_PERPETUAL );
}

bool ccb::domains::vehicles::fuel::is_engine_on( const vehicle &/*veh_self*/,  const vehicle_part &vp )
{
    return vp.is_available() && vp.enabled;
}

bool ccb::domains::vehicles::fuel::is_alternator_on( const vehicle &veh_self,  map &here, const vehicle_part &vp )
{
    if( vp.is_unavailable() ) {
        return false;
    }
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp_engine = veh_self.parts[p];
        if( vp_engine.mount_pos3() == vp.mount_pos3()
            && vp_engine.is_available()
            && vp_engine.enabled
            && veh_self.fuel_left( here, vp_engine.fuel_current() )
            && !vp_engine.has_fault_flag( "NO_ALTERNATOR_CHARGE" ) ) {
            return true; // the engine can drive its alternator
        }
    }
    return false;
}

void ccb::domains::vehicles::fuel::backfire( const vehicle &veh_self,  map *here, const vehicle_part &vp )
{
    // single space after the exclamation mark because it does not end the sentence
    //~ backfire sound
    const std::string text = _( "a loud BANG! from the %s" ); // NOLINT(cata-text-style);
    const tripoint_bub_ms pos = veh_self.bub_part_pos( *here, vp );
    const int volume = 40 + units::to_watt( ccb::domains::vehicles::fuel::part_vpower_w( veh_self,  *here, vp, true ) ) / 10000;
    if( here != nullptr && here->is_reality_bubble() ) { // TODO: Make sound handling map aware.
        sounds::sound( here->world() != nullptr ? here->world() : veh_self.world(), pos, volume,
                       sounds::sound_t::movement, string_format( text, vp.name() ), true,
                       "vehicle", "engine_backfire" );
    }
}

// engines & alternators all have power.
// engines provide, whilst alternators consume.
units::power ccb::domains::vehicles::fuel::part_vpower_w( const vehicle &veh_self,  map &here, const vehicle_part &vp,
                                     const bool at_full_hp )
{
    const vpart_info &vpi = vp.info();
    const int vp_index = veh_self.index_of_part( &vp );
    units::power pwr = vpi.power;
    if( vpi.has_flag( VPFLAG_ENGINE ) ) {
        if( vpi.fuel_type == fuel_type_animal ) {
            int factor = 0;
            if( const monster *mon = veh_self.get_monster( here, vp_index ); mon &&
                mon->has_effect( effect_harnessed ) ) {
                factor += mon->get_size() - 1;
                factor *= mon->get_speed();
                factor *= mon->get_mountable_weight_ratio();
            }
            pwr = 15_W * factor;
        } else if( vpi.fuel_type == fuel_type_muscle ) {
            if( const Character *muscle_user = veh_self.get_passenger( vp_index ) ) {
                // Calculate virtual strength bonus from cycling proficiency
                float muscle_veh_boost_bonus = 0;
                const float athlete_form_bonus = ccb::domains::character::get_proficiency_bonus( *(muscle_user),  "athlete",
                    proficiency_bonus_type::strength );
                if( ccb::domains::character::has_trait_flag( *(muscle_user),  json_flag_MUSCLE_VEH_BOOST ) ) {
                    muscle_veh_boost_bonus = 8;
                }
                ///\EFFECT_STR increases power produced for MUSCLE_* vehicles
                const float muscle_multiplier = muscle_user->get_str() - 8 + athlete_form_bonus +
                                                muscle_veh_boost_bonus;
                const float weary_multiplier = ccb::domains::character::exertion_adjusted_move_multiplier( *(muscle_user) );
                const float engine_multiplier = vpi.engine_info->muscle_power_factor;
                pwr += units::from_watt( muscle_multiplier * weary_multiplier * engine_multiplier );
            }
        } else if( vpi.fuel_type == fuel_type_wind ) {
            /// wind-powered vehicles have differing power depending on wind direction
            if( veh_self.world() != nullptr && veh_self.world()->weather() != nullptr ) {
                const weather_manager &weather = *veh_self.world()->weather();
                const double raddir = ( ( weather.winddirection + 180 ) % 360 ) * ( M_PI / 180 );
                const rl_vec2d windvec( std::sin( raddir ), -std::cos( raddir ) );
                // wind_dir is angle against movement vector
                const double dot = windvec.dot_product( ccb::domains::vehicles::kinematics::face_vec( veh_self ) );
                const units::power windeffectint = units::from_watt( weather.windspeed * dot * 200 );
                pwr = std::max( 1_W, pwr + windeffectint );
            }
        }
    }

    if( pwr < 0_W ) {
        return pwr; // Consumers always draw full power, even if broken
    }
    if( at_full_hp ) {
        return pwr; // Assume full hp
    }
    // Damaged engines give less power, but some engines handle it better
    // dpf is 0 for engines that scale power linearly with damage and
    // provides a floor otherwise
    if( vpi.has_flag( VPFLAG_ENGINE ) ) {
        const float dpf = vpi.engine_info->damaged_power_factor;
        pwr *= dpf + ( ( 1.0f - dpf ) * vp.health_percent() );
    }
    return pwr;
}

int64_t vehicle::fuel_left( map &here, const itype_id &ftype,
                            const std::function<bool( const vehicle_part & )> &filter ) const
{
    int64_t fl = 0;
    if( ftype == fuel_type_battery ) {
        for( const std::pair<const vehicle *const, float> &pair : ccb::domains::vehicles::power_grid::search_connected_vehicles( *this,  here ) ) {
            const vehicle &veh = *pair.first;
            const float loss = pair.second;
            for( const int part_idx : veh.batteries ) {
                const vehicle_part &vp = veh.parts[part_idx];
                if( vp.ammo_current() != fuel_type_battery || !filter( vp ) ) {
                    continue;
                }
                fl += vp.ammo_remaining( ) * ( 1.0f - loss );
            }
        }
        return fl;
    }

    for( const int i : fuel_containers ) {
        const vehicle_part &part = parts[i];
        if( part.ammo_current() != ftype ||
            // don't count frozen liquid
            ( !part.base.empty() && part.is_tank() &&
              ccb::domains::items::legacy_front( part.base ).made_of( phase_id::SOLID ) ) || !filter( part ) ||
            part.has_flag( vp_flag::carried_flag ) ) {
            continue;
        }
        fl += part.ammo_remaining( );
    }

    //muscle engines have infinite fuel
    if( ftype == fuel_type_muscle ) {
        Character *driver = get_driver( here );
        if( !driver || driver->is_dead_state() ) {
            return fl;
        }
        const optional_vpart_position vp = here.veh_at( driver->pos_bub() );

        //if the engine in the tile is a muscle engine, and someone is ready to control this vehicle
        if( vp && &vp->vehicle() == this ) {
            const int p = avail_part_with_feature( vp->part_index(), VPFLAG_ENGINE );
            if( p >= 0 ) {
                const vehicle_part &vp = parts[p];
                const vpart_info &vpi = vp.info();
                if( vp.enabled && vpi.fuel_type == fuel_type_muscle ) {
                    // intact limbs allow using muscle engines from working
                    if( ( vpi.has_flag( "MUSCLE_LEGS" ) && driver->get_working_leg_count() >= 2 ) ||
                        ( vpi.has_flag( "MUSCLE_ARMS" ) && ccb::domains::character::has_two_arms_lifting( *(driver) ) ) ) {
                        fl += 10;
                    }
                }
            }
        }
        // As do any other engine flagged as perpetual
    } else if( item( ftype ).has_flag( flag_PERPETUAL ) ) {
        fl += 10;
    }

    return fl;
}

int ccb::domains::vehicles::fuel::engine_fuel_left( const vehicle &veh_self,  map &here, const vehicle_part &vp )
{
    return veh_self.fuel_left( here, vp.fuel_current() );
}

int vehicle::fuel_capacity( map &here, const itype_id &ftype ) const
{
    if( ftype == fuel_type_battery ) { // batteries get special treatment due to power cables
        int64_t capacity = 0;
        for( const std::pair<const vehicle *const, float> &pair : ccb::domains::vehicles::power_grid::search_connected_vehicles( *this,  here ) ) {
            const vehicle &veh = *pair.first;
            for( const int part_idx : veh.batteries ) {
                const vehicle_part &vp = veh.parts[part_idx];
                capacity += vp.ammo_capacity( fuel_type_battery->ammo->type );
            }
        }
        return capacity;
    }
    const vehicle_part_range vpr = get_all_parts();
    return std::accumulate( vpr.begin(), vpr.end(), int64_t { 0 },
    [&ftype]( const int64_t &lhs, const vpart_reference & rhs ) {
        if( rhs.part().ammo_current() == ftype && ftype->ammo &&
            !rhs.part().has_flag( vp_flag::carried_flag ) ) {
            return lhs + rhs.part().ammo_capacity( ftype->ammo->type );
        }
        return lhs;
    } );
}

int ccb::domains::vehicles::fuel::drain( vehicle &veh_self,  map &here, const itype_id &ftype, int amount,
                    const std::function<bool( vehicle_part & )> &filter,
                    bool apply_loss )
{
    return ccb::domains::vehicles::fuel::drain( veh_self,  &here, ftype, amount, filter, apply_loss );
}

int ccb::domains::vehicles::fuel::drain( vehicle &veh_self,  map *here, const itype_id &ftype, int amount,
                    const std::function<bool( vehicle_part & )> &filter,
                    bool apply_loss )
{
    if( ftype == fuel_type_battery ) {
        // Batteries get special handling to take advantage of jumper
        // cables -- discharge_battery knows how to recurse properly
        // (including taking cable power loss into account).
        int remnant = ccb::domains::vehicles::power_grid::discharge_battery( veh_self,  *here, amount, apply_loss );

        // discharge_battery returns amount of charges that were not
        // found anywhere in the power network, whereas this function
        // returns amount of charges consumed; simple subtraction.
        return amount - remnant;
    }

    int drained = 0;
    for( vehicle_part &p : veh_self.parts ) {
        if( !filter( p ) ) {
            continue;
        }
        if( amount <= 0 ) {
            break;
        }
        if( p.ammo_current() == ftype ) {
            int qty = p.ammo_consume( amount, here, here->get_bub( veh_self.abs_part_pos( p ) ) );
            drained += qty;
            amount -= qty;
        }
    }

    ccb::domains::vehicles::kinematics::invalidate_mass( veh_self );
    return drained;
}

int ccb::domains::vehicles::fuel::drain( vehicle &veh_self,  map &here, const int index, int amount, bool apply_loss )
{
    if( index < 0 || index >= static_cast<int>( veh_self.parts.size() ) ) {
        debugmsg( "Tried to drain an invalid part index: %d", index );
        return 0;
    }
    vehicle_part &pt = veh_self.parts[index];
    if( pt.ammo_current() == fuel_type_battery ) {
        //return_true< vehicle_part &> is needed because apply_loss needs to be last arg
        //to not break existing code, but C++ requires you also invoke all optional
        //arguments to the left of any invoked. make sure to change this if the default for
        //filters in the function above ever changes
        return ccb::domains::vehicles::fuel::drain( veh_self,  here, fuel_type_battery, amount, return_true< vehicle_part &>, apply_loss );
    }
    if( !pt.is_tank() || !pt.ammo_remaining( ) ) {
        debugmsg( "Tried to drain something without any liquid: %s amount: %d ammo: %d",
                  pt.name(), amount, pt.ammo_remaining( ) );
        return 0;
    }

    const int drained = pt.ammo_consume( amount, &here, veh_self.bub_part_pos( here, pt ) );
    ccb::domains::vehicles::kinematics::invalidate_mass( veh_self );
    return drained;
}

units::power ccb::domains::vehicles::fuel::basic_consumption( const vehicle &veh_self,  map &here, const itype_id &ftype )
{
    units::power fcon = 0_W;
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( !ccb::domains::vehicles::fuel::is_engine_type_on( veh_self,  vp, ftype ) ) {
            continue;
        }
        if( vp.ammo_current() == fuel_type_battery && ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp ) >= 0_W ) {
            fcon -= ccb::domains::vehicles::power_grid::part_epower( veh_self,  vp ); // Electric engine - use epower instead
        } else if( !ccb::domains::vehicles::fuel::is_perpetual_type( veh_self,  vp ) ) {
            fcon += ccb::domains::vehicles::fuel::part_vpower_w( veh_self,  here,  vp );
            if( vp.has_fault_flag( "DOUBLE_FUEL_CONSUMPTION" ) ) {
                fcon *= 2;
            }
        }
    }
    return fcon;
}

int ccb::domains::vehicles::fuel::consumption_per_hour( const vehicle &veh_self,  const itype_id &ftype, units::energy fuel_per_s )
{
    item fuel = item( ftype );
    if( fuel_per_s == 0_J || fuel.has_flag( flag_PERPETUAL ) || !veh_self.engine_on ) {
        return 0;
    }

    units::energy energy_per_h = fuel_per_s * 3600;
    units::energy energy_per_liter = ccb::domains::items::get_base_material( fuel ).get_fuel_data().energy;

    return -1000 * energy_per_h / energy_per_liter;
}

units::power ccb::domains::vehicles::kinematics::total_power( const vehicle &veh_self,  map &here, const bool fueled, const bool safe )
{
    units::power pwr = 0_W;
    int count = 0;

    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) && ( !fueled || ccb::domains::vehicles::fuel::engine_fuel_left( veh_self,  here, vp ) ) ) {
            int m2c = safe ? vp.info().engine_info->m2c : 100;
            if( vp.has_fault_flag( "REDUCE_ENG_POWER" ) ) {
                m2c *= 0.6;
            }
            pwr += ccb::domains::vehicles::fuel::part_vpower_w( veh_self,  here, vp ) * m2c / 100;
            count++;
        }
    }

    for( const int p : veh_self.alternators ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( ccb::domains::vehicles::fuel::is_alternator_on( veh_self,  here, vp ) ) {
            pwr += ccb::domains::vehicles::fuel::part_vpower_w( veh_self,  here, vp ); // alternators have negative power
        }
    }
    pwr = std::max( 0_W, pwr );

    if( count > 1 ) {
        pwr = pwr * 4 / ( 4 + count - 1 );
    }
    return pwr;
}

units::power ccb::domains::vehicles::fuel::engine_fuel_usage( const vehicle &veh_self,  const vehicle_part &vp )
{
    if( !ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) || ccb::domains::vehicles::fuel::is_perpetual_type( veh_self,  vp ) ) {
        return 0_W;
    }
    units::power usage = vp.info().energy_consumption;
    usage = veh_self.enchantment_cache.modify_value( enchant_vals::mod::FUEL_USAGE, usage );
    if( vp.has_fault_flag( "DOUBLE_FUEL_CONSUMPTION" ) ) {
        return usage * 2;
    }
    return usage;
}

std::map < itype_id, units::power > vehicle::fuel_usage() const
{
    std::map < itype_id, units::power > ret;
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( ccb::domains::vehicles::fuel::is_perpetual_type( *this,  vp ) ) {
            continue;
        }
        ret[vp.fuel_current()] += ccb::domains::vehicles::fuel::engine_fuel_usage( *this,  vp );
    }
    return ret;
}

units::energy ccb::domains::vehicles::fuel::drain_energy( vehicle &veh_self,  const itype_id &ftype, units::energy wanted_energy )
{
    units::energy drained = 0_J;
    for( vehicle_part &p : veh_self.parts ) {
        if( wanted_energy <= 0_J ) {
            break;
        }

        units::energy consumed = p.consume_energy( ftype, wanted_energy );
        drained += consumed;
        wanted_energy -= consumed;
    }

    ccb::domains::vehicles::kinematics::invalidate_mass( veh_self );
    return drained;
}

void ccb::domains::vehicles::fuel::consume_fuel( vehicle &veh_self,  map &here, int load, bool idling )
{
    double st = ccb::domains::vehicles::kinematics::strain( veh_self,  here );
    for( const auto &fuel_pr : veh_self.fuel_usage() ) {
        const itype_id &ft = fuel_pr.first;
        if( idling && ft == fuel_type_battery ) {
            continue;
        }

        units::energy to_consume = fuel_pr.second * 1_seconds;
        to_consume *= load * ( 1 + st * st * 100 ) / 1000;
        auto inserted = veh_self.fuel_used_last_turn.insert( { ft, 0_J } );
        inserted.first->second += to_consume;
        // Only a fraction of a charge can carry over.  Unserved demand after
        // running out of fuel must not be collected when the engine is refilled.
        // Clamp old saved remainders too, before consuming the new fuel supply.
        const units::energy minimum_remainder = std::min( 0_J, 1_J - ccb::domains::items::fuel_energy( item( ft ) ) );
        units::energy remainder = std::max( veh_self.fuel_remainder[ ft ], minimum_remainder );
        to_consume -= remainder;

        if( to_consume > 0_J ) {
            veh_self.fuel_remainder[ ft ] = std::max( ccb::domains::vehicles::fuel::drain_energy( veh_self,  ft, to_consume ) - to_consume,
                                             minimum_remainder );
        } else {
            veh_self.fuel_remainder[ ft ] = -to_consume;
        }
    }
    // Only process muscle power and training things when moving.
    if( idling ) {
        return;
    }
    Character *driver = vehicle_operator( veh_self, here );
    if( !driver ) {
        return;
    }
    const character_action_guard driver_lifetime( *driver );
    const safe_reference < vehicle > vehicle_lifetime = veh_self.get_safe_reference();
    bool boating = veh_self.in_deep_water;

    // if engine is under load, player is actively piloting a vehicle, so train appropriate vehicle proficiency
    if( load > 0 ) {
        practice_pilot_proficiencies( *driver, boating );
        if( !driver_lifetime || !vehicle_lifetime ) {
            return;
        }
        if( veh_self.is_flying_in_air() ) {
            std::vector < proficiency_id > training;
            for( const int index : veh_self.control_req_parts ) {
                const auto &proficiencies = veh_self.parts[index].info().control_air.proficiencies;
                training.insert( training.end(), proficiencies.begin(), proficiencies.end() );
            }
            for( const proficiency_id &prof : training ) {
                if( !driver->has_proficiency( prof ) ) {
                    driver->practice_proficiency( prof, 1_seconds );
                    if( !driver_lifetime || !vehicle_lifetime ) {
                        return;
                    }
                }
            }
        }
    }

    // Remote operation never supplies muscle power from an off-vehicle body.
    if( driver != veh_self.get_driver( here ) ) {
        return;
    }
    if( load > 0 && veh_self.fuel_left( here, fuel_type_muscle ) > 0 &&
        driver->has_effect( effect_winded ) ) {
        veh_self.cruise_velocity = 0;
        if( veh_self.velocity == 0 ) {
            veh_self.stop( here );
        }
    }
    // we want this to update the activity level whenever we're using muscle power to move
    if( load > 0 && veh_self.fuel_left( here, fuel_type_muscle ) > 0 ) {
        ccb::domains::character::set_activity_level( *(driver),  ACTIVE_EXERCISE );
        //do this as a function of current load
        // But only if the player is actually there!
        int eff_load = load / 10;
        int mod = 4 * st; // strain
        const int base_staminaRegen = static_cast < int >
                                      ( options_manager::get_option<float>( veh_self.world() != nullptr ?
                                              veh_self.world()->options() : nullptr,
                                              "PLAYER_BASE_STAMINA_REGEN_RATE" ) );
        const int actual_staminaRegen = static_cast < int >( base_staminaRegen *
            ccb::domains::character::get_cardiofit( *(driver) ) / ccb::domains::character::get_cardio_acc_base( *(driver) ) );
        int base_burn = actual_staminaRegen - 3;
        base_burn = std::max( eff_load / 3, base_burn );
        //charge bionics when using muscle engine
        // FIXME: stop initializing new items every time this runs.
        // Can't make it static, itype can change if we quit to menu and load a different set of mods...
        const item muscle( fuel_type_muscle );
        for( const bionic_id &bid : ccb::domains::character::get_bionic_fueled_with_muscle( *(driver) ) ) {
            if( ccb::domains::character::has_active_bionic( *(driver),  bid ) ) { // active power gen
                // more pedaling = more power
                ccb::domains::character::mod_power_level( *(driver),  ccb::domains::items::fuel_energy( muscle ) *
                                         bid->fuel_efficiency *
                                         load / 1000 );
                mod += eff_load / 5;
            } else { // passive power gen
                ccb::domains::character::mod_power_level( *(driver),  ccb::domains::items::fuel_energy( muscle ) *
                                         bid->passive_fuel_efficiency *
                                         load / 1000 );
                mod += eff_load / 10;
            }
        }
        // decreased stamina burn scalable with load
        if( ccb::domains::character::has_active_bionic( *(driver),  bio_jointservo ) ) {
            ccb::domains::character::mod_power_level( *(driver),  units::from_kilojoule( static_cast < std::int64_t >( -std::max(
                        eff_load / 20, 1 ) ) ) );
            mod -= std::max( eff_load / 5, 5 );
        }

        driver->mod_stamina( -( base_burn + mod ) );
        add_msg_debug( debugmode::DF_VEHICLE, "Load: %d", load );
        add_msg_debug( debugmode::DF_VEHICLE, "Mod: %d", mod );
        add_msg_debug( debugmode::DF_VEHICLE, "Burn: %d", -( base_burn + mod ) );

        // character is actively powering a muscle engine, so train cycling proficiency
        practice_athletic_proficiency( *driver );
    }
}

bool vehicle::start_engine( map &here, vehicle_part &vp, bool turn_on )
{
    if( vp.enabled == turn_on ) {
        return false;
    }
    bool res = false;
    if( turn_on ) {
        vp.enabled = true;
        // prevent starting of the faulty engines
        if( !start_engine( here, vp ) ) {
            vp.enabled = false;
        } else {
            res = true;
        }
    } else {
        vp.enabled = false;
        res = true;
    }
    return res;
}

bool ccb::domains::vehicles::power_grid::has_available_electric_engine( vehicle &veh_self )
{
    for( const int p : veh_self.engines ) {
        const vehicle_part &vp = veh_self.parts[p];
        if( ccb::domains::vehicles::fuel::is_engine_type( veh_self,  vp, fuel_type_battery ) && ( vp.is_available() || vp.enabled ) ) {
            return true;
        }
    }
    return false;
}

std::pair < int, double > ccb::domains::vehicles::fuel::get_exhaust_part( const vehicle &veh_self )
{
    double muffle = 1.0;
    double m = 0.0;
    int exhaust_part = -1;
    for( int part : veh_self.mufflers ) {
        const vehicle_part &vp = veh_self.parts[ part ];
        m = 1.0 - ( 1.0 - vp.info().bonus / 100.0 ) * vp.health_percent();
        if( m < muffle ) {
            muffle = m;
            exhaust_part = part;
        }
    }
    return std::make_pair( exhaust_part, muffle );
}

tripoint_bub_ms ccb::domains::vehicles::fuel::exhaust_dest( const vehicle &veh_self,  map *here, int part )
{
    point_rel_ms p = veh_self.parts[part].mount;
    // Move back from engine/muffler until we find an open space
    while( veh_self.relative_parts.find( p ) != veh_self.relative_parts.end() ) {
        p.x() += ( veh_self.velocity < 0 ? 1 : -1 );
    }
    point_rel_ms q = ccb::domains::vehicles::topology::coord_translate( veh_self,  p );
    return veh_self.pos_bub( *here ) + tripoint_rel_ms( q, 0 );
}
