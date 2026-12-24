#include "domains/vehicles/vehicle_wood_gasifier.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/character.h"
#include "domains/items/flag.h"
#include "domains/items/itype.h"
#include "domains/map/field_type.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/systems/calendar.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/worldgen/weather.h"
#include "item.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

namespace
{

const itype_id itype_wood_gas( "wood_gas" );
const itype_id itype_charcoal( "charcoal" );
const material_id mat_wood( "wood" );
const material_id mat_charcoal( "charcoal" );

// Real-world Imbert / FEMA downdraft wood gasifier constants:
// - Dry wood (~15-20% moisture) LHV: ~14.7 MJ/kg, cold-gas efficiency: ~70% -> 10.29 kJ/g syngas.
// - Charcoal LHV: ~29.8 MJ/kg, cold-gas efficiency: ~78% -> 23.24 kJ/g syngas.
// - 1 unit of virtual wood_gas item = 5 kJ (~1 Nm3/1000 * 5 MJ/Nm3 producer gas LHV).
// - Cold start from 20 C to 800 C ready threshold: ~13.4 min (wood), ~7.9 min (charcoal).
// - Cooldown time constant: ~30 min so warm restarts take only a few minutes.
constexpr double wood_lhv_j_per_g = 14'700.0;
constexpr double wood_gas_efficiency = 0.70;
constexpr double charcoal_lhv_j_per_g = 29'800.0;
constexpr double charcoal_gas_efficiency = 0.78;
constexpr double wood_gas_unit_j = 5'000.0;
constexpr double hopper_wood_bulk_kg_per_l = 0.42;

constexpr double gasifier_ready_temp_c = 800.0;
constexpr double gasifier_target_temp_c = 980.0;
constexpr double wood_warmup_tau_s = 480.0;
constexpr double charcoal_warmup_tau_s = 285.0;
constexpr double gasifier_cooldown_tau_s = 1800.0;
constexpr double gasifier_idle_burn_w = 1800.0;
constexpr double gasifier_buffer_max_j = 500'000.0;

constexpr char const *var_lit = "wg_lit";
constexpr char const *var_temp_c = "wg_temp_c";
constexpr char const *var_buffer_j = "wg_buffer_j";
constexpr char const *var_last_turn = "wg_last_turn";
constexpr char const *var_ready_notified = "wg_ready_notified";
constexpr char const *var_rem_j = "wg_rem_j";

const std::string flag_gasifier( "WOOD_GASIFIER" );
const std::string flag_gas_pipe( "WOOD_GAS_PIPE" );
const std::string flag_exhaust_pipe( "EXHAUST_PIPE" );

bool is_active_part( const vehicle_part &vp )
{
    return !vp.removed && !vp.is_fake && !vp.has_flag( vp_flag::carried_flag ) && vp.is_available();
}

bool is_charcoal_item( const item &it )
{
    return it.typeId() == itype_charcoal || it.made_of( mat_charcoal );
}

bool is_wood_item( const item &it )
{
    return !is_charcoal_item( it ) && ( it.has_flag( flag_FIREWOOD ) || it.made_of( mat_wood ) );
}

double syngas_j_per_gram( const item &it )
{
    if( is_charcoal_item( it ) ) {
        return charcoal_lhv_j_per_g * charcoal_gas_efficiency;
    }
    if( is_wood_item( it ) ) {
        return wood_lhv_j_per_g * wood_gas_efficiency;
    }
    return 0.0;
}

double item_syngas_j( const item &it )
{
    const double j_per_g = syngas_j_per_gram( it );
    if( j_per_g <= 0.0 ) {
        return 0.0;
    }
    const double total_g = static_cast<double>( units::to_gram( it.weight() ) );
    const double full_j = std::max( 0.0, total_g * j_per_g );
    return it.has_var( var_rem_j ) ? std::clamp( it.get_var( var_rem_j, full_j ), 0.0,
            full_j ) : full_j;
}

double hopper_syngas_j( const vehicle_part &vp, bool *out_has_wood = nullptr,
                        bool *out_has_charcoal = nullptr )
{
    double total = 0.0;
    for( const item &it : vp.items ) {
        const double j = item_syngas_j( it );
        if( j <= 0.0 ) {
            continue;
        }
        total += j;
        if( out_has_charcoal != nullptr && is_charcoal_item( it ) ) {
            *out_has_charcoal = true;
        } else if( out_has_wood != nullptr && is_wood_item( it ) ) {
            *out_has_wood = true;
        }
    }
    return total;
}

double consume_hopper_syngas_j( vehicle_part &vp, double needed_j )
{
    double gained = 0.0;
    for( auto it = vp.items.begin(); it != vp.items.end() && needed_j > 0.0; ) {
        const double j_per_g = syngas_j_per_gram( *it );
        if( j_per_g <= 0.0 ) {
            ++it;
            continue;
        }
        const double total_g = static_cast<double>( units::to_gram( it->weight() ) );
        if( total_g <= 0.0 ) {
            ++it;
            continue;
        }
        const double avail_j = item_syngas_j( *it );
        if( avail_j <= 0.0 ) {
            it = vp.items.erase( it );
            continue;
        }
        if( it->count_by_charges() && it->charges > 0 ) {
            const double per_charge_j = ( total_g / it->charges ) * j_per_g;
            const int take_charges = std::min( it->charges,
                                               std::max( 1, static_cast<int>( std::ceil( needed_j / std::max( 1.0, per_charge_j ) ) ) ) );
            const double produced = take_charges * per_charge_j;
            gained += produced;
            needed_j -= produced;
            it->charges -= take_charges;
            if( it->charges <= 0 ) {
                it = vp.items.erase( it );
            } else {
                ++it;
            }
            continue;
        }
        const double take = std::min( needed_j, avail_j );
        gained += take;
        needed_j -= take;
        const double remain = avail_j - take;
        if( remain <= 1.0 ) {
            it = vp.items.erase( it );
        } else {
            it->set_var( var_rem_j, remain );
            ++it;
        }
    }
    return gained;
}

double ambient_celsius( const vehicle &veh_self, const map &here )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            here.world();
    if( wr != nullptr && wr->weather() != nullptr ) {
        return units::to_celsius( wr->weather()->get_temperature( veh_self.pos_bub( here ) ) );
    }
    return 20.0;
}

bool part_has_fuel_or_buffer( const vehicle_part &vp )
{
    return vp.get_base().get_var( var_buffer_j, 0.0 ) > 0.0 || hopper_syngas_j( vp ) > 0.0;
}

bool is_gasifier_ready( const vehicle_part &vp )
{
    const item &base = vp.get_base();
    return base.get_var( var_lit, 0.0 ) > 0.5 &&
           base.get_var( var_temp_c, 20.0 ) >= gasifier_ready_temp_c &&
           part_has_fuel_or_buffer( vp );
}

std::vector<int> collect_gasifier_indices( const vehicle &veh_self )
{
    std::vector<int> res;
    for( int i = 0; i < veh_self.part_count(); ++i ) {
        const vehicle_part &vp = veh_self.parts[i];
        if( is_active_part( vp ) && vp.info().has_flag( flag_gasifier ) ) {
            res.push_back( i );
        }
    }
    return res;
}

bool bfs_reaches_engine( const vehicle &veh_self, int gasifier_idx, int engine_idx )
{
    if( gasifier_idx < 0 || engine_idx < 0 ) {
        return false;
    }
    const vehicle_part &source = veh_self.parts[gasifier_idx];
    const vehicle_part &target = veh_self.parts[engine_idx];
    if( source.mount_level != target.mount_level ) {
        return false;
    }
    if( ccb::domains::vehicles::gasifier::pipe_sections_touch( veh_self, source, target ) ) {
        return true;
    }
    std::vector<int> pipes;
    std::set<int> visited;
    std::queue<int> pending;
    for( int i = 0; i < veh_self.part_count(); ++i ) {
        const vehicle_part &vp = veh_self.parts[i];
        if( !is_active_part( vp ) || vp.mount_level != source.mount_level ||
            !vp.info().has_flag( flag_gas_pipe ) ) {
            continue;
        }
        pipes.push_back( i );
        if( ccb::domains::vehicles::gasifier::pipe_sections_touch( veh_self, source, vp ) ) {
            visited.insert( i );
            pending.push( i );
        }
    }
    while( !pending.empty() ) {
        const int cur = pending.front();
        pending.pop();
        if( ccb::domains::vehicles::gasifier::pipe_sections_touch( veh_self, veh_self.parts[cur],
                target ) ) {
            return true;
        }
        for( const int next : pipes ) {
            if( visited.count( next ) ) {
                continue;
            }
            if( ccb::domains::vehicles::gasifier::pipe_sections_touch(
                    veh_self, veh_self.parts[cur], veh_self.parts[next] ) ) {
                visited.insert( next );
                pending.push( next );
            }
        }
    }
    return false;
}

bool gasifier_reaches_any_gas_engine( const vehicle &veh_self, int gasifier_idx )
{
    for( const int e : veh_self.engines ) {
        const vehicle_part &eng = veh_self.parts[e];
        if( is_active_part( eng ) && ccb::domains::vehicles::gasifier::is_wood_gas_engine( eng ) &&
            bfs_reaches_engine( veh_self, gasifier_idx, e ) ) {
            return true;
        }
    }
    return false;
}

int estimate_warmup_minutes( double temp_c, double ambient_c, bool charcoal_only )
{
    if( temp_c >= gasifier_ready_temp_c ) {
        return 0;
    }
    const double span = gasifier_target_temp_c - temp_c;
    const double target_span = gasifier_target_temp_c - gasifier_ready_temp_c;
    const double tau = charcoal_only ? charcoal_warmup_tau_s : wood_warmup_tau_s;
    const double cold_bonus = std::max( 0.0, ambient_c < 20.0 ? ( 20.0 - ambient_c ) * 3.0 : 0.0 );
    const double sec = std::log( std::max( 1.0, span ) / std::max( 1.0,
                                 target_span ) ) * tau + cold_bonus;
    return std::max( 1, static_cast<int>( std::ceil( sec / 60.0 ) ) );
}

bool is_client_mode( const ccb::sim::WorldRuntime *wr )
{
    return wr != nullptr && wr->mp_hooks() != nullptr && wr->mp_hooks()->is_client_mode( *wr );
}

} // namespace

namespace ccb::domains::vehicles::gasifier
{

const itype_id &wood_gas_id()
{
    return itype_wood_gas;
}

bool is_wood_gas_fuel( const itype_id &ft )
{
    return ft == itype_wood_gas;
}

bool is_wood_gas_engine( const vehicle_part &vp )
{
    if( !vp.info().engine_info || !vp.info().has_flag( "E_COMBUSTION" ) ||
        vp.info().has_flag( "E_DIESEL_FUEL" ) || vp.info().engine_info->turbine ) {
        return false;
    }
    const auto &opts = vp.info().engine_info->fuel_opts;
    return std::find( opts.begin(), opts.end(), itype_wood_gas ) != opts.end();
}

bool is_gasifier_charcoal_item( const item &it )
{
    return is_charcoal_item( it );
}

bool is_gasifier_fuel_item( const item &it )
{
    return is_charcoal_item( it ) || is_wood_item( it );
}

bool pipe_sections_touch( const vehicle &veh_self, const vehicle_part &a, const vehicle_part &b )
{
    const point_rel_ms delta = b.mount - a.mount;
    const point sa = a.info().sub_size;
    const point sb = b.info().sub_size;
    const int reach = veh_self.is_subtile() ?
                      ( std::max( sa.x, sa.y ) + std::max( sb.x, sb.y ) ) / 2 : 1;
    return std::abs( delta.x() ) + std::abs( delta.y() ) <= reach;
}

std::pair<int, double> find_required_exhaust_part( const vehicle &veh_self, int engine )
{
    std::vector<int> pipes;
    std::set<int> visited;
    std::queue<int> pending;
    for( int i = 0; i < veh_self.part_count(); ++i ) {
        const vehicle_part &vp = veh_self.parts[i];
        if( is_active_part( vp ) && vp.mount_level == veh_self.parts[engine].mount_level &&
            vp.info().has_flag( flag_exhaust_pipe ) ) {
            pipes.push_back( i );
            if( vp.mount == veh_self.parts[engine].mount ) {
                visited.insert( i );
                pending.push( i );
            }
        }
    }
    int outlet = -1;
    double attenuation = 1.0;
    int leak = -1;
    int leak_distance = -1;
    while( !pending.empty() ) {
        const int current = pending.front();
        pending.pop();
        const vehicle_part &vp = veh_self.parts[current];
        const point_rel_ms from_engine = vp.mount - veh_self.parts[engine].mount;
        const int dist = std::abs( from_engine.x() ) + std::abs( from_engine.y() );
        if( dist > leak_distance ) {
            leak_distance = dist;
            leak = current;
        }
        for( const int muffler : veh_self.mufflers ) {
            const vehicle_part &silencer = veh_self.parts[muffler];
            if( is_active_part( silencer ) && silencer.mount_pos3() == vp.mount_pos3() ) {
                const double m = 1.0 - ( 1.0 - silencer.info().bonus / 100.0 ) * silencer.health_percent();
                if( outlet < 0 || m < attenuation ) {
                    outlet = muffler;
                    attenuation = m;
                }
            }
        }
        for( const int next : pipes ) {
            if( !visited.count( next ) && pipe_sections_touch( veh_self, vp, veh_self.parts[next] ) ) {
                visited.insert( next );
                pending.push( next );
            }
        }
    }
    return outlet >= 0 ? std::make_pair( outlet, attenuation ) : std::make_pair( leak, 1.0 );
}

bool is_engine_piped_to_gasifier( const vehicle &veh_self, const vehicle_part &engine_vp )
{
    if( !is_wood_gas_engine( engine_vp ) ) {
        return false;
    }
    const int engine_idx = veh_self.index_of_part( &engine_vp );
    for( const int idx : collect_gasifier_indices( veh_self ) ) {
        if( bfs_reaches_engine( veh_self, idx, engine_idx ) ) {
            return true;
        }
    }
    return false;
}

int64_t wood_gas_fuel_left( const vehicle &veh_self )
{
    double total_j = 0.0;
    for( const int idx : collect_gasifier_indices( veh_self ) ) {
        const vehicle_part &vp = veh_self.parts[idx];
        if( !is_gasifier_ready( vp ) || !gasifier_reaches_any_gas_engine( veh_self, idx ) ) {
            continue;
        }
        total_j += vp.get_base().get_var( var_buffer_j, 0.0 ) + hopper_syngas_j( vp );
    }
    return static_cast<int64_t>( std::floor( total_j / wood_gas_unit_j ) );
}

int64_t wood_gas_fuel_left_for_engine( const vehicle &veh_self, const vehicle_part &engine_vp )
{
    if( !is_wood_gas_engine( engine_vp ) ) {
        return 0;
    }
    const int engine_idx = veh_self.index_of_part( &engine_vp );
    double total_j = 0.0;
    for( const int idx : collect_gasifier_indices( veh_self ) ) {
        const vehicle_part &vp = veh_self.parts[idx];
        if( is_gasifier_ready( vp ) && bfs_reaches_engine( veh_self, idx, engine_idx ) ) {
            total_j += vp.get_base().get_var( var_buffer_j, 0.0 ) + hopper_syngas_j( vp );
        }
    }
    return static_cast<int64_t>( std::floor( total_j / wood_gas_unit_j ) );
}

int64_t wood_gas_fuel_capacity( const vehicle &veh_self )
{
    double total_j = 0.0;
    for( const int idx : collect_gasifier_indices( veh_self ) ) {
        const double liters = static_cast<double>( units::to_liter( veh_self.parts[idx].info().size ) );
        const double max_grams = liters * hopper_wood_bulk_kg_per_l * 1000.0;
        total_j += max_grams * wood_lhv_j_per_g * wood_gas_efficiency + gasifier_buffer_max_j;
    }
    return static_cast<int64_t>( std::floor( total_j / wood_gas_unit_j ) );
}

units::energy drain_wood_gas_energy( vehicle &veh_self, units::energy wanted_energy )
{
    double remaining_j = static_cast<double>( units::to_joule( wanted_energy ) );
    if( remaining_j <= 0.0 ) {
        return 0_J;
    }
    double drained_j = 0.0;
    for( const int idx : collect_gasifier_indices( veh_self ) ) {
        if( remaining_j <= 0.0 ) {
            break;
        }
        vehicle_part &vp = veh_self.parts[idx];
        if( !is_gasifier_ready( vp ) || !gasifier_reaches_any_gas_engine( veh_self, idx ) ) {
            continue;
        }
        item_location base = veh_self.part_base( idx );
        if( !base ) {
            continue;
        }
        double buffer_j = base->get_var( var_buffer_j, 0.0 );
        const double from_buf = std::min( remaining_j, buffer_j );
        buffer_j -= from_buf;
        drained_j += from_buf;
        remaining_j -= from_buf;
        if( remaining_j > 0.0 ) {
            const double drawn = consume_hopper_syngas_j( vp, remaining_j );
            drained_j += drawn;
            remaining_j -= drawn;
        }
        if( buffer_j < gasifier_buffer_max_j * 0.5 ) {
            buffer_j += consume_hopper_syngas_j( vp, gasifier_buffer_max_j - buffer_j );
        }
        base->set_var( var_buffer_j, buffer_j );
    }
    return units::from_joule( static_cast<std::int64_t>( std::llround( drained_j ) ) );
}

void update_wood_gasifiers( vehicle &veh_self, map &here, bool on_map )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            here.world();
    if( is_client_mode( wr ) ) {
        return;
    }
    const auto indices = collect_gasifier_indices( veh_self );
    if( indices.empty() ) {
        return;
    }
    const int64_t now_s = to_turns<int64_t>( calendar::now( wr ) - calendar::turn_zero );
    const double ambient_c = ambient_celsius( veh_self, here );
    for( const int idx : indices ) {
        vehicle_part &vp = veh_self.parts[idx];
        item_location base = veh_self.part_base( idx );
        if( !base ) {
            continue;
        }
        const int64_t last_s = static_cast<int64_t>( base->get_var( var_last_turn,
                               static_cast<double>( now_s ) ) );
        const double dt = static_cast<double>( std::max<int64_t>( 0, now_s - last_s ) );
        base->set_var( var_last_turn, static_cast<double>( now_s ) );
        if( dt <= 0.0 ) {
            continue;
        }
        bool lit = base->get_var( var_lit, 0.0 ) > 0.5;
        double temp_c = base->get_var( var_temp_c, ambient_c );
        bool has_wood = false;
        bool has_charcoal = false;
        const double hopper_j = hopper_syngas_j( vp, &has_wood, &has_charcoal );
        double buffer_j = base->get_var( var_buffer_j, 0.0 );
        if( lit && hopper_j <= 0.0 && buffer_j <= 0.0 ) {
            lit = false;
            base->set_var( var_lit, 0.0 );
            base->set_var( var_ready_notified, 0.0 );
            add_msg_if_player_sees( wr, veh_self.bub_part_pos( here, vp ),
                                    _( "The %s's wood gasifier runs out of fuel and dies out." ), veh_self.name );
        }
        if( lit ) {
            const double burn_j = gasifier_idle_burn_w * dt;
            double spent_j = std::min( buffer_j, burn_j );
            buffer_j -= spent_j;
            if( spent_j < burn_j ) {
                consume_hopper_syngas_j( vp, burn_j - spent_j );
            }
            const bool charcoal_only = has_charcoal && !has_wood;
            const double tau = charcoal_only ? charcoal_warmup_tau_s : wood_warmup_tau_s;
            temp_c += ( gasifier_target_temp_c - temp_c ) * ( -std::expm1( -dt / tau ) );
            if( temp_c >= gasifier_ready_temp_c && buffer_j < gasifier_buffer_max_j ) {
                buffer_j += consume_hopper_syngas_j( vp, gasifier_buffer_max_j - buffer_j );
            }
            if( temp_c >= gasifier_ready_temp_c && base->get_var( var_ready_notified, 0.0 ) < 0.5 ) {
                base->set_var( var_ready_notified, 1.0 );
                add_msg_if_player_sees( wr, veh_self.bub_part_pos( here, vp ),
                                        _( "The %s's wood gasifier flare burns steady and blue!  It is ready to run the engine." ),
                                        veh_self.name );
            }
            if( on_map && ccb::sim::random::chance( wr, temp_c < gasifier_ready_temp_c ? 6 : 20 ) ) {
                ccb::domains::maps::mod_field_intensity( here, veh_self.bub_part_pos( here, vp ), fd_smoke, 1 );
            }
        } else {
            temp_c += ( ambient_c - temp_c ) * ( -std::expm1( -dt / gasifier_cooldown_tau_s ) );
            if( temp_c < gasifier_ready_temp_c ) {
                base->set_var( var_ready_notified, 0.0 );
            }
        }
        base->set_var( var_temp_c, temp_c );
        base->set_var( var_buffer_j, buffer_j );
    }
}

bool light_wood_gasifier( vehicle &veh_self, map &here, Character &who )
{
    const auto indices = collect_gasifier_indices( veh_self );
    if( indices.empty() ) {
        who.add_msg_if_player( m_info, _( "This %s has no working wood gasifier." ), veh_self.name );
        return false;
    }
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            here.world();
    const int64_t now_s = to_turns<int64_t>( calendar::now( wr ) - calendar::turn_zero );
    const double ambient_c = ambient_celsius( veh_self, here );
    bool any_lit = false;
    for( const int idx : indices ) {
        vehicle_part &vp = veh_self.parts[idx];
        item_location base = veh_self.part_base( idx );
        if( !base || base->get_var( var_lit, 0.0 ) > 0.5 ) {
            continue;
        }
        bool has_wood = false;
        bool has_charcoal = false;
        if( hopper_syngas_j( vp, &has_wood, &has_charcoal ) <= 0.0 &&
            base->get_var( var_buffer_j, 0.0 ) <= 0.0 ) {
            continue;
        }
        base->set_var( var_lit, 1.0 );
        base->set_var( var_last_turn, static_cast<double>( now_s ) );
        const double temp_c = base->get_var( var_temp_c, ambient_c );
        base->set_var( var_temp_c, temp_c );
        const int eta_min = estimate_warmup_minutes( temp_c, ambient_c, has_charcoal && !has_wood );
        if( eta_min > 0 ) {
            who.add_msg_if_player( m_good,
                                   _( "You light the %s's wood gasifier and engage the draft blower (warming up, ~%d min to 800 C)." ),
                                   veh_self.name, eta_min );
        } else {
            who.add_msg_if_player( m_good,
                                   _( "You relight the %s's hot wood gasifier.  It is ready immediately." ), veh_self.name );
        }
        any_lit = true;
    }
    if( !any_lit ) {
        who.add_msg_if_player( m_info,
                               _( "Load dry wood or charcoal into the %s's wood gasifier hopper first (or it is already lit)." ),
                               veh_self.name );
    }
    return any_lit;
}

bool extinguish_wood_gasifier( vehicle &veh_self, map &here, Character &who )
{
    ( void )here;
    bool any_off = false;
    for( const int idx : collect_gasifier_indices( veh_self ) ) {
        item_location base = veh_self.part_base( idx );
        if( !base || base->get_var( var_lit, 0.0 ) < 0.5 ) {
            continue;
        }
        base->set_var( var_lit, 0.0 );
        base->set_var( var_ready_notified, 0.0 );
        any_off = true;
    }
    if( any_off ) {
        who.add_msg_if_player( m_info,
                               _( "You shut the %s's wood gasifier air intake and let the hearth cool down." ),
                               veh_self.name );
    } else {
        who.add_msg_if_player( m_info, _( "The %s's wood gasifier is already out." ), veh_self.name );
    }
    return any_off;
}

void report_wood_gasifier_status( const vehicle &veh_self, map &here, Character &who )
{
    const auto indices = collect_gasifier_indices( veh_self );
    if( indices.empty() ) {
        who.add_msg_if_player( m_info, _( "This %s has no working wood gasifier." ), veh_self.name );
        return;
    }
    const double ambient_c = ambient_celsius( veh_self, here );
    for( const int idx : indices ) {
        const vehicle_part &vp = veh_self.parts[idx];
        const item &base = vp.get_base();
        const bool lit = base.get_var( var_lit, 0.0 ) > 0.5;
        const double temp_c = base.get_var( var_temp_c, ambient_c );
        bool has_wood = false;
        bool has_charcoal = false;
        const double hopper_j = hopper_syngas_j( vp, &has_wood, &has_charcoal );
        const double buffer_j = base.get_var( var_buffer_j, 0.0 );
        const bool piped = gasifier_reaches_any_gas_engine( veh_self, idx );
        const double equiv_l = ( hopper_j + buffer_j ) / 34'200'000.0;
        const std::string state = !lit ? _( "off" ) :
                                  temp_c >= gasifier_ready_temp_c ? _( "ready" ) :
                                  string_format( _( "warming up (~%d min)" ),
                                          estimate_warmup_minutes( temp_c, ambient_c, has_charcoal && !has_wood ) );
        who.add_msg_if_player( m_info,
                               _( "Wood gasifier: %1$s | %2$.0f C / 800 C | pipe: %3$s | fuel: ~%4$.1f L gasoline equiv" ),
                               state, temp_c, piped ? _( "connected" ) : _( "DISCONNECTED" ), equiv_l );
    }
}

std::string wood_gas_start_failure_reason( const vehicle &veh_self, map &here,
        const vehicle_part &engine_vp )
{
    if( !is_wood_gas_engine( engine_vp ) ) {
        return {};
    }
    const auto indices = collect_gasifier_indices( veh_self );
    if( indices.empty() ) {
        return {};
    }
    const int engine_idx = veh_self.index_of_part( &engine_vp );
    bool any_piped = false;
    bool any_lit = false;
    bool any_fuel = false;
    double best_temp = -999.0;
    bool best_charcoal = false;
    for( const int idx : indices ) {
        if( !bfs_reaches_engine( veh_self, idx, engine_idx ) ) {
            continue;
        }
        any_piped = true;
        const vehicle_part &vp = veh_self.parts[idx];
        const item &base = vp.get_base();
        bool has_wood = false;
        bool has_charcoal = false;
        const double fuel_j = hopper_syngas_j( vp, &has_wood, &has_charcoal ) +
                              base.get_var( var_buffer_j, 0.0 );
        if( fuel_j > 0.0 ) {
            any_fuel = true;
        }
        if( base.get_var( var_lit, 0.0 ) > 0.5 ) {
            any_lit = true;
            const double t = base.get_var( var_temp_c, ambient_celsius( veh_self, here ) );
            if( t > best_temp ) {
                best_temp = t;
                best_charcoal = has_charcoal && !has_wood;
            }
        }
    }
    if( !any_piped ) {
        return string_format( _( "The %s's wood gasifier is not connected to the %s by wood gas pipes." ),
                              veh_self.name, engine_vp.name() );
    }
    if( !any_fuel ) {
        return string_format( _( "The %s's wood gasifier hopper is empty.  Load dry wood or charcoal." ),
                              veh_self.name );
    }
    if( !any_lit ) {
        return string_format( _( "The %s's wood gasifier is cold.  Light it first from the vehicle menu." ),
                              veh_self.name );
    }
    if( best_temp < gasifier_ready_temp_c ) {
        const int eta_min = estimate_warmup_minutes( best_temp, ambient_celsius( veh_self, here ),
                            best_charcoal );
        return string_format( _( "The %s's wood gasifier is warming up (%.0f C / 800 C, ~%d min left)." ),
                              veh_self.name, best_temp, eta_min );
    }
    return {};
}

} // namespace ccb::domains::vehicles::gasifier
