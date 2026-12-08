#include "domains/vehicles/vehicle.h" // IWYU pragma: associated

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/items/gun_mode.h"
#include "item.h"
#include "domains/items/item_contents.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/items/pocket_type.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"

namespace
{

map &turret_runtime_map( const vehicle *veh )
{
    const ccb::sim::WorldRuntime *const wr = veh != nullptr ? veh->world() : nullptr;
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    return wr->current_map();
}

} // namespace

static const ammo_effect_str_id ammo_effect_BOUNCE( "BOUNCE" );

static const efftype_id effect_on_roof( "on_roof" );

static const itype_id fuel_type_battery( "battery" );

static const skill_id skill_gun( "gun" );

std::vector<vehicle_part *> ccb::domains::vehicles::interaction::turrets( vehicle &veh_self )
{
    std::vector<vehicle_part *> res;

    for( int index : veh_self.turret_locations ) {
        vehicle_part &e = veh_self.parts[index];
        if( !e.is_broken() && e.is_turret() ) {
            res.push_back( &e );
        }
    }
    return res;
}

turret_data ccb::domains::vehicles::interaction::turret_query( vehicle &veh_self,  vehicle_part &pt )
{
    if( !pt.is_turret() || pt.removed || pt.is_broken() ) {
        return turret_data();
    }
    return turret_data( (&veh_self), &pt );
}

turret_data ccb::domains::vehicles::interaction::turret_query( vehicle &veh_self,  map *here, const tripoint_bub_ms &pos )
{
    return ccb::domains::vehicles::interaction::turret_query( veh_self,  here->get_abs( pos ) );
}

turret_data ccb::domains::vehicles::interaction::turret_query( vehicle &veh_self,  const tripoint_abs_ms &pos )
{
    const std::vector<vehicle_part *> res = veh_self.get_parts_at( pos, "TURRET", part_status_flag::any );
    return !res.empty() ? ccb::domains::vehicles::interaction::turret_query( veh_self,  *res.front() ) : turret_data();
}

std::string turret_data::name() const
{
    return part->name();
}

item_location turret_data::base()
{
    return item_location( vehicle_cursor( *veh, veh->index_of_part( part ) ), &part->base );
}

item_location turret_data::base() const
{
    return item_location( vehicle_cursor( *veh, veh->index_of_part( part ) ), &part->base );
}

bool turret_data::uses_vehicle_tanks_or_batteries() const
{
    const vpart_info &vpi = part->info();
    return vpi.has_flag( "USE_TANKS" ) ||
           vpi.has_flag( "USE_BATTERIES" );
}

int turret_data::ammo_remaining() const
{
    map &here = turret_runtime_map( veh );

    if( !veh || !part ) {
        return 0;
    }
    if( uses_vehicle_tanks_or_batteries() ) {
        return veh->fuel_left( here, ammo_current() );
    }
    return part->base.ammo_remaining( );
}

int turret_data::ammo_capacity( const ammotype &ammo ) const
{
    if( !veh || !part || uses_vehicle_tanks_or_batteries() ) {
        return 0;
    }
    return ccb::domains::items::ammo_capacity( part->base, ammo, false, veh->world() );
}

const itype *turret_data::ammo_data() const
{
    if( !veh || !part ) {
        return nullptr;
    }
    if( ccb::domains::items::uses_firing_requirements( part->base ) ) {
        // Same prep-on-temp-copy pattern as range() so callers always see the
        // post-prep ammo identity, not the empty pre-fire pocket state.
        item gun_copy( part->base );
        const gun_mode_id mode = ccb::domains::items::gun_get_mode_id( gun_copy );
        vehicle::prepare_multimag_pockets( *veh, turret_runtime_map( veh ), gun_copy, mode,
                                           ammo_current() );
        return ccb::domains::items::ammo_data( gun_copy );
    }
    if( uses_vehicle_tanks_or_batteries() ) {
        return !ammo_current().is_null() ? item::find_type( ammo_current() ) : nullptr;
    }
    return ccb::domains::items::ammo_data( part->base );
}

itype_id turret_data::ammo_current() const
{
    auto opts = ammo_options();
    if( opts.count( part->ammo_pref ) ) {
        return part->ammo_pref;
    }
    if( opts.count( part->info().default_ammo ) ) {
        return part->info().default_ammo;
    }
    if( opts.count( part->base.ammo_default() ) ) {
        return part->base.ammo_default();
    }
    return opts.empty() ? itype_id::NULL_ID() : *opts.begin();
}

std::set<itype_id> turret_data::ammo_options() const
{
    std::set<itype_id> opts;

    if( !veh || !part ) {
        return opts;
    }

    if( ccb::domains::items::uses_firing_requirements( part->base ) ) {
        // Battery pockets are not user-selectable and never enumerated.
        const item &gun = part->base;
        // TODO(multimag): base itype firing_requirements only; gunmod-owned
        // modes (mode_firing_requirements) are not resolved for turrets.
        const std::vector<pocket_consumption_entry> *entries =
            gun.type->firing_requirements.for_mode( ccb::domains::items::gun_get_mode_id( gun ) );
        if( entries == nullptr ) {
            return opts;
        }
        for( const pocket_consumption_entry &pce : *entries ) {
            const item_pocket *pkt = ccb::domains::items::pocket_by_id( gun,  pce.pocket );
            if( pkt == nullptr ) {
                continue;
            }
            const pocket_data *pdat = pkt->get_pocket_data();
            if( pdat == nullptr ) {
                continue;
            }
            if( ccb::domains::items::pocket_accepts_battery( gun,  pkt ) ) {
                continue;
            }
            if( pdat->type == pocket_type::MAGAZINE ) {
                for( const std::pair<const ammotype, int> &ar : pdat->ammo_restriction ) {
                    for( const vpart_reference &tvp :
                         veh->get_avail_parts( vpart_bitflags::VPFLAG_FLUIDTANK ) ) {
                        const itype_id &tank_ammo = tvp.part().ammo_current();
                        if( tank_ammo.is_null() || !tank_ammo->ammo ) {
                            continue;
                        }
                        if( tank_ammo->ammo->type == ar.first ) {
                            opts.insert( tank_ammo );
                        }
                    }
                }
            } else if( pdat->type == pocket_type::MAGAZINE_WELL ) {
                const itype_id loaded = ccb::domains::items::ammo_data( gun ) ? ccb::domains::items::ammo_data( gun )->get_id() : itype_id::NULL_ID();
                if( !loaded.is_null() ) {
                    opts.insert( loaded );
                }
            }
        }
        return opts;
    }

    if( !uses_vehicle_tanks_or_batteries() ) {
        if( !part->base.ammo_current().is_null() ) {
            opts.insert( part->base.ammo_current() );
        }

    } else {
        for( const auto &e : veh->fuels_left( ) ) {
            const itype *fuel = item::find_type( e.first );
            if( fuel->ammo && part->base.ammo_types().count( fuel->ammo->type ) &&
                e.second >= ccb::domains::items::ammo_required( part->base ) ) {

                opts.insert( fuel->get_id() );
            }
        }
    }

    return opts;
}

bool turret_data::ammo_select( const itype_id &ammo )
{
    if( !ammo_options().count( ammo ) ) {
        return false;
    }

    part->ammo_pref = ammo;
    return true;
}

std::set<ammo_effect_str_id> turret_data::ammo_effects() const
{
    if( !veh || !part ) {
        return std::set<ammo_effect_str_id>();
    }
    if( ccb::domains::items::uses_firing_requirements( part->base ) ) {
        // Auto-fire reads ammo_effects() to size AoE before firing. Vehicle-
        // bound pockets are empty until prep loads them, so prep on a temp
        // copy and read effects from the resulting ammo_data.
        item gun_copy( part->base );
        const gun_mode_id mode = ccb::domains::items::gun_get_mode_id( gun_copy );
        vehicle::prepare_multimag_pockets( *veh, turret_runtime_map( veh ), gun_copy, mode,
                                           ammo_current() );
        auto res = ccb::domains::items::ammo_effects( gun_copy );
        if( const itype *ad = ccb::domains::items::ammo_data( gun_copy ) ) {
            res.insert( ad->ammo->ammo_effects.begin(), ad->ammo->ammo_effects.end() );
        }
        return res;
    }
    auto res = ccb::domains::items::ammo_effects( part->base );
    if( uses_vehicle_tanks_or_batteries() && ammo_data() ) {
        res.insert( ammo_data()->ammo->ammo_effects.begin(), ammo_data()->ammo->ammo_effects.end() );
    }
    return res;
}

int turret_data::range() const
{
    if( !veh || !part ) {
        return 0;
    }
    if( ccb::domains::items::uses_firing_requirements( part->base ) ) {
        // Vehicle-bound pockets are empty pre-fire, so reading range off
        // part->base.ammo_data() would miss the ammo bonus entirely. Prep a
        // temp copy so range reflects what the firing path will actually load.
        item gun_copy( part->base );
        const gun_mode_id mode = ccb::domains::items::gun_get_mode_id( gun_copy );
        vehicle::prepare_multimag_pockets( *veh, turret_runtime_map( veh ), gun_copy, mode,
                                           ammo_current() );
        int res = ccb::domains::items::gun_range( gun_copy );
        if( const itype *ad = ccb::domains::items::ammo_data( gun_copy ) ) {
            res += ad->ammo->range;
        }
        return res;
    }
    int res = ccb::domains::items::gun_range( part->base );
    if( uses_vehicle_tanks_or_batteries() && ammo_data() ) {
        res += ammo_data()->ammo->range;
    }
    return res;
}

bool turret_data::in_range( const tripoint_abs_ms &target ) const
{
    if( !veh || !part ) {
        return false;
    }
    int range = ccb::domains::vehicles::interaction::turret_query( *(veh),  *part ).range();
    int dist = rl_dist( veh->abs_part_pos( *part ), target );
    return range >= dist;
}

bool turret_data::can_reload() const
{
    if( !veh || !part ) {
        return false;
    }
    if( ccb::domains::items::uses_firing_requirements( part->base ) ) {
        return ccb::domains::items::is_reloadable( part->base );
    }
    if( uses_vehicle_tanks_or_batteries() ) {
        return false;
    }
    if( !ccb::domains::items::magazine_integral( part->base ) ) {
        // always allow changing of magazines
        return true;
    }
    if( part->base.ammo_remaining( ) == 0 ) {
        return true;
    }
    return ccb::domains::items::remaining_ammo_capacity( part->base ) > 0;
}

bool turret_data::can_unload() const
{
    if( !veh || !part ) {
        return false;
    }
    if( ccb::domains::items::uses_firing_requirements( part->base ) ) {
        // Multimag aggregate: any loaded mag in any well, or any loose ammo
        // in any direct MAGAZINE pocket. magazine_current() returns only the
        // first well's mag and would miss the second well.
        return !ccb::domains::items::magazines_current( part->base ).empty() || part->base.ammo_remaining() > 0;
    }
    if( uses_vehicle_tanks_or_batteries() ) {
        return false;
    }
    return part->base.ammo_remaining( ) || ccb::domains::items::magazine_current( part->base );
}

std::vector<multimag_display_pocket> turret_data::multimag_display_state() const
{
    std::vector<multimag_display_pocket> out;
    if( !veh || !part ) {
        return out;
    }
    const item &gun = part->base;
    if( !ccb::domains::items::uses_firing_requirements( gun ) ) {
        return out;
    }
    const gun_mode_id mode = ccb::domains::items::gun_get_mode_id( gun );
    // TODO(multimag): base itype firing_requirements only; gunmod-owned modes
    // (mode_firing_requirements) are not resolved for turrets.
    const std::vector<pocket_consumption_entry> *entries =
        gun.type->firing_requirements.for_mode( mode );
    if( entries == nullptr ) {
        return out;
    }
    item gun_copy( gun );
    const std::map<std::string, multimag_pocket_state> bindings =
        vehicle::prepare_multimag_pockets( *veh, turret_runtime_map( veh ), gun_copy, mode,
                                           ammo_current() );
    for( const pocket_consumption_entry &pce : *entries ) {
        multimag_display_pocket dp;
        dp.pocket_id = pce.pocket;
        dp.per_use_qty = pce.qty;
        dp.local_qty = ccb::domains::items::ammo_remaining_in_pocket( gun,  pce.pocket );
        dp.effective_qty = ccb::domains::items::ammo_remaining_in_pocket( gun_copy,  pce.pocket );
        dp.vehicle_bound = bindings.count( pce.pocket ) > 0;
        if( const item_pocket *pkt = ccb::domains::items::pocket_by_id( gun_copy,  pce.pocket ) ) {
            for( const item *it : pkt->all_items_top() ) {
                if( !it ) {
                    continue;
                }
                if( const itype *ad = ccb::domains::items::ammo_data( *(it) ) ) {
                    dp.ammo_itype = ad->get_id();
                    break;
                }
                if( !it->typeId().is_null() ) {
                    dp.ammo_itype = it->typeId();
                }
            }
        }
        out.push_back( std::move( dp ) );
    }
    return out;
}

turret_data::status turret_data::query() const
{
    map &here = turret_runtime_map( veh );

    if( !veh || !part ) {
        return status::invalid;
    }

    const item &gun = part->base;

    if( ccb::domains::items::uses_firing_requirements( gun ) ) {
        // Temp-copy the gun, prep vehicle-backed pockets, then ask the same
        // mode-aware feasibility the firing path will use. Vehicle is never
        // mutated by prepare_multimag_pockets (only the temp gun is loaded).
        item gun_copy( gun );
        const gun_mode_id mode = ccb::domains::items::gun_get_mode_id( gun_copy );
        vehicle::prepare_multimag_pockets( *veh, here, gun_copy, mode, ammo_current() );
        return ccb::domains::items::shots_remaining( gun_copy,  here, nullptr ) >= 1
               ? status::ready : status::no_ammo;
    }

    if( uses_vehicle_tanks_or_batteries() ) {
        if( veh->fuel_left( here, ammo_current() ) < ccb::domains::items::ammo_required( gun ) ) {
            return status::no_ammo;
        }
    } else {
        if( ccb::domains::items::ammo_required( gun ) &&
            gun.ammo_remaining( ) < ccb::domains::items::ammo_required( gun ) ) {
            return status::no_ammo;
        }
    }

    const int shots = ccb::domains::items::gun_current_mode( gun ).shots_available( calendar::now(
                          here.world() ) );
    const units::energy energy_drain = ccb::domains::items::get_gun_energy_drain( gun ) * shots;
    if( energy_drain > units::from_kilojoule( veh->fuel_left( here, fuel_type_battery ) ) ) {
        return status::no_power;
    }

    return status::ready;
}

void turret_data::prepare_fire( Character &you, int sweep_rounds )
{
    map &here = turret_runtime_map( veh );

    // prevent turrets from shooting their own vehicles
    you.add_effect( effect_on_roof, 1_turns );

    // turrets are subject only to recoil_vehicle()
    cached_recoil = you.body_state().recoil;
    you.body_state().recoil = 0;

    item &gun = part->base;
    if( ccb::domains::items::uses_firing_requirements( gun ) ) {
        const gun_mode_id mode = ccb::domains::items::gun_get_mode_id( gun );
        mm_bindings_ = vehicle::prepare_multimag_pockets( *veh, here, gun, mode,
                       ammo_current() );
        return;
    }

    // set fuel tank fluid as ammo, if appropriate
    if( uses_vehicle_tanks_or_batteries() ) {
        gun_mode mode = ccb::domains::items::gun_current_mode( *( base() ) );
        const int qty = ccb::domains::items::ammo_required( *( mode ) );
        const int fuel_left = veh->fuel_left( here, ammo_current() );
        const int64_t requested = static_cast<int64_t>( qty ) *
                                  ( sweep_rounds > 0 ? sweep_rounds : mode.shots_available( calendar::now(
                                              you.world() != nullptr ? you.world() : here.world() ) ) );
        mode->ammo_set( ammo_current(), static_cast<int>( std::min<int64_t>( requested, fuel_left ) ) );
    }
}

void turret_data::post_fire( map *here, Character &you, int shots )
{
    // remove any temporary recoil adjustments
    you.remove_effect( effect_on_roof );
    you.body_state().recoil = cached_recoil;

    gun_mode mode = ccb::domains::items::gun_current_mode( *(base()) );

    // Clears item's MAGAZINE_WELL pockets, this gets rid of e.g. flamethrower's
    // "pressurized tanks", or chemoelectric cartridges etc that are left over after firing.
    static const auto clear_mag_wells = []( item & it ) {
        std::vector<item_pocket *> magazine_wells = it.get_contents().get_pockets(
        []( const item_pocket & pocket ) {
            return pocket.is_type( pocket_type::MAGAZINE_WELL );
        } );
        for( item_pocket *pocket : magazine_wells ) {
            pocket->clear_items();
        }
    };

    item &gun = part->base;
    if( ccb::domains::items::uses_firing_requirements( gun ) ) {
        // Bill bound pockets, clear only those so player-loaded pockets keep residue.
        vehicle::drain_back_multimag( *veh, *here, gun, mm_bindings_ );
        for( const auto &b : mm_bindings_ ) {
            if( item_pocket *pkt = ccb::domains::items::pocket_by_id( gun,  b.first ) ) {
                pkt->clear_items();
            }
        }
        mm_bindings_.clear();
        return;
    }

    // handle draining of vehicle tanks or batteries, if applicable
    if( uses_vehicle_tanks_or_batteries() ) {
        ccb::domains::vehicles::fuel::drain( *(veh),  here, ammo_current(), ccb::domains::items::ammo_required( *(mode) ) * shots );
        ccb::domains::items::ammo_unset( *(mode) );

        clear_mag_wells( *base() );
    }

    ccb::domains::vehicles::fuel::drain( *(veh),  here, fuel_type_battery, units::to_kilojoule( ccb::domains::items::get_gun_energy_drain( *(mode) ) * shots ) );
}

int turret_data::fire( Character &c, map *here, const tripoint_bub_ms &target,
                       const firearm_sweep *sweep, bool automatic )
{
    if( !veh || !part ) {
        return 0;
    }
    const gun_mode mode = ccb::domains::items::gun_current_mode( *( base() ) );
    const time_point now = calendar::now( c.world() != nullptr ? c.world() :
                                          ( here != nullptr ? here->world() : nullptr ) );
    if( !mode || mode.shots_available( now ) <= 0 ) {
        return 0;
    }

    int limit = 0;
    if( sweep ) {
        if( !mode.full_auto() || !in_range( here->get_abs( sweep->start ) ) ||
            !in_range( here->get_abs( sweep->end ) ) ) {
            return 0;
        }
        limit = sweep->rounds( c.pos_bub( *here ), mode.rpm );
        if( automatic ) {
            limit = std::min( limit, mode.shots_available( now ) );
        }
        const auto battery = units::from_kilojoule( veh->fuel_left( *here, fuel_type_battery ) );
        const units::energy drain = ccb::domains::items::get_gun_energy_drain( *(mode) );
        while( limit > 0 && drain * limit > battery ) {
            --limit;
        }
        if( limit == 0 ) {
            return 0;
        }
    }

    prepare_fire( c, limit );
    if( sweep && automatic ) {
        mode.start_firing( now );
    }
    const int shots = sweep ? ccb::domains::character::fire_gun_sweep( c,  *here, *sweep, mode, limit, automatic ) :
                      c.fire_gun( *here, target, mode );
    post_fire( here, c, shots );
    return shots;
}

void ccb::domains::vehicles::interaction::turrets_aim_and_fire_single( vehicle &veh_self )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr ) {
        return;
    }
    Character &who = wr->u();
    use_vehicle_turrets( who, turret_runtime_map( &veh_self ), veh_self, who.pos_abs(), "aim_single" );
}

bool ccb::domains::vehicles::interaction::turrets_aim_and_fire_all_manual( vehicle &veh_self,  bool show_msg )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr ) {
        return false;
    }
    Character &who = wr->u();
    return use_vehicle_turrets( who, turret_runtime_map( &veh_self ), veh_self, who.pos_abs(),
                                "aim_manual", show_msg );
}

void ccb::domains::vehicles::interaction::turrets_override_automatic_aim( vehicle &veh_self )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr ) {
        return;
    }
    Character &who = wr->u();
    use_vehicle_turrets( who, turret_runtime_map( &veh_self ), veh_self, who.pos_abs(), "aim_auto" );
}

void ccb::domains::vehicles::interaction::turrets_set_targeting( vehicle &veh_self )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr ) {
        return;
    }
    Character &who = wr->u();
    use_vehicle_turrets( who, turret_runtime_map( &veh_self ), veh_self, who.pos_abs(), "targeting" );
}

void ccb::domains::vehicles::interaction::turrets_set_mode( vehicle &veh_self )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world();
    if( wr == nullptr || wr->primary_avatar() == nullptr ) {
        return;
    }
    Character &who = wr->u();
    use_vehicle_turrets( who, turret_runtime_map( &veh_self ), veh_self, who.pos_abs(), "mode" );
}

npc &vehicle_part::get_targeting_npc( vehicle &veh )
{
    map &here = turret_runtime_map( &veh );
    ccb::sim::WorldRuntime *const target_wr = veh.world() != nullptr ? veh.world() : here.world();

    // Make a fake NPC to represent the targeting system
    if( !cpu.brain ) {
        cpu.brain = std::make_unique<npc>();
        npc &brain = *cpu.brain;
        brain.bind_world( target_wr );
        brain.set_body();
        brain.set_fake( true );
        // turrets are subject only to recoil_vehicle()
        brain.body_state().recoil = 0;
        // These might all be affected by vehicle part damage, weather effects, etc.
        brain.set_str_base( 16 );
        brain.set_dex_base( 8 );
        brain.set_per_base( 12 );
        // Assume vehicle turrets are friendly to the player.
        brain.set_attitude( NPCATT_FOLLOW );
        brain.set_fac( veh.get_owner() );
        brain.set_skill_level( skill_gun, 4 );
        brain.identity().name = string_format( _( "The %s turret" ), get_base().tname( 1 ) );
        brain.set_skill_level( ccb::domains::items::gun_skill( get_base() ), 8 );
    } else if( cpu.brain->world() == nullptr && target_wr != nullptr ) {
        cpu.brain->bind_world( target_wr );
    }
    cpu.brain->setpos( here, veh.bub_part_pos( here, *this ) );
    ccb::domains::character::recalc_sight_limits( *(cpu.brain) );
    return *cpu.brain;
}

int ccb::domains::vehicles::interaction::automatic_fire_turret( vehicle &veh_self,  vehicle_part &pt )
{
    map &here = turret_runtime_map( &veh_self );

    turret_data gun = ccb::domains::vehicles::interaction::turret_query( veh_self,  pt );

    int shots = 0;

    if( gun.query() != turret_data::status::ready ) {
        return shots;
    }

    // An automatic turret will not fire if the gun is too hot.
    double overheat_modifier = 0;
    float overheat_multiplier = 1.0f;
    for( const item *mod : ccb::domains::items::gunmods( *(gun.base()) ) ) {
        overheat_modifier += mod->type->gunmod->overheat_threshold_modifier;
        overheat_multiplier *= mod->type->gunmod->overheat_threshold_multiplier;
    }
    double heat = gun.base()->get_var( "gun_heat", 0.0 );
    double threshold = std::max( ( gun.base()->type->gun->overheat_threshold * overheat_multiplier ) +
                                 overheat_modifier, 5.0 );

    // Heat is too hot, do not fire. The warning chime will have just started sounding.
    if( heat > threshold * 0.6 ) {
        return shots;
    }

    // The position of the vehicle part.
    tripoint_bub_ms pos = veh_self.bub_part_pos( here, pt );

    // Create the targeting computer's npc
    npc &cpu = pt.get_targeting_npc( veh_self );

    int area = max_aoe_size( gun.ammo_effects() );
    if( area > 0 ) {
        // Pad a bit for less friendly fire
        area += area == 1 ? 1 : 2;
    }

    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    Character *const player_character =
        ( wr != nullptr && wr->primary_character() != nullptr ) ? &wr->player() : nullptr;
    const bool u_see = player_character != nullptr && player_character->sees( here, pos );
    const bool u_hear = player_character != nullptr && !player_character->is_deaf();
    // The current target of the turret.
    auto &target = pt.target;
    const bool automatic_target = target.first == target.second;
    if( target.first == target.second ) {
        // Manual target not set, find one automatically.
        // BEWARE: Calling turret_data.fire on tripoint min coordinates starts a crash
        //      triggered at `trajectory.insert( trajectory.begin(), source )` at ranged.cpp:236
        pt.reset_target( here.get_abs( pos ) );
        int boo_hoo;

        // TODO: calculate chance to hit and cap range based upon this
        int max_range = 20;
        int range = std::min( gun.range(), max_range );
        Creature *auto_target = cpu.auto_find_hostile_target( range, boo_hoo, area );
        if( auto_target == nullptr ) {
            if( boo_hoo ) {
                cpu.get_name() = string_format( pgettext( "vehicle turret", "The %s" ), pt.name() );
                // check if the player can see or hear then print chooses a message accordingly
                if( u_see && u_hear ) {
                    ccb::sim::messages::push( wr,  m_warning,
                                              n_gettext( "%s points in your direction and emits an IFF warning beep.",
                                                         "%s points in your direction and emits %d annoyed sounding beeps.",
                                                         boo_hoo ),
                                              cpu.get_name(), boo_hoo );
                } else if( !u_see && u_hear ) {
                    ccb::sim::messages::push( wr,  m_warning,
                                              n_gettext( "You hear a warning beep.",
                                                         "You hear %d annoyed sounding beeps.",
                                                         boo_hoo ), boo_hoo );
                } else if( u_see && !u_hear ) {
                    ccb::sim::messages::push( wr,  m_warning, _( "%s points in your direction." ),
                                              cpu.get_name() );
                }
            }
            return shots;
        }

        target.second = auto_target->pos_abs();

    } else {
        // Target is already set, make sure we didn't move after aiming (it's a bug if we did).
        if( pos != here.get_bub( target.first ) ) {
            target.second = target.first;
            debugmsg( "%s moved after aiming but before it could fire.", cpu.get_name() );
            return shots;
        }
    }

    // Get the turret's target and reset it
    tripoint_bub_ms targ( here.get_bub( target.second ) );
    pt.reset_target( here.get_abs( pos ) );

    const gun_mode mode = ccb::domains::items::gun_current_mode( *( gun.base() ) );
    const auto sweep = automatic_target && mode && mode.full_auto() && area == 0 &&
                       !gun.ammo_effects().count( ammo_effect_BOUNCE )
                       ? find_firearm_sweep( cpu, here, targ, gun.range(), mode.rpm,
                               mode.shots_available( calendar::now( here.world() != nullptr ? here.world() : veh_self.world() ) ) )
                       : std::nullopt;
    shots = gun.fire( cpu, &here, targ, sweep ? &*sweep : nullptr, true );

    if( shots && u_see ) {
        add_msg_if_player_sees( here.world() != nullptr ? here.world() : veh_self.world(),
                                targ, _( "The %1$s fires its %2$s!" ), veh_self.name, pt.name() );
    }

    return shots;
}
