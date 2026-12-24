#include "domains/systems/cata_assert.h"
#include "dialogue_internal.h"
#include "sim/world/choice_session.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "sim/world/world_runtime.h"
#include "domains/map/clzones.h"
#include "domains/systems/messages.h"
#include "domains/npc/npc.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"
#include "activities/actor_defs_wait_service.h"

namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace

static const efftype_id effect_currently_busy( "currently_busy" );
static const furn_str_id furn_f_counter( "f_counter" );
static const zone_type_id zone_type_VEHICLE_SERVICE_OUTPUT( "VEHICLE_SERVICE_OUTPUT" );
static const std::string vehicle_part_repair_target = "vehicle_part_repair_target";
static const std::string vehicle_part_repair_price_multiplier =
    "vehicle_part_repair_price_multiplier";
static const std::string vehicle_full_repair_valid = "vehicle_full_repair_selection_valid";
static const std::string vehicle_full_repair_vehicle_name = "vehicle_full_repair_vehicle_name";
static const std::string vehicle_full_repair_part_count = "vehicle_full_repair_part_count";
static const std::string vehicle_full_repair_cost = "vehicle_full_repair_cost";
static const std::string vehicle_full_repair_cost_text = "vehicle_full_repair_cost_text";
static const std::string vehicle_full_repair_time = "vehicle_full_repair_time";
static const std::string vehicle_full_repair_time_text = "vehicle_full_repair_time_text";
static const std::string vehicle_full_repair_status = "vehicle_full_repair_status";
static const std::string vehicle_full_repair_snapshot = "vehicle_full_repair_snapshot";
static const std::string vehicle_part_install_price_multiplier =
    "vehicle_part_install_price_multiplier";
static const std::string vehicle_part_service_status = "vehicle_part_service_status";

using ccb::internal::dialogue_split::choose_vehicle_part_batch_sources_prompt;
using ccb::internal::dialogue_split::choose_vehicle_part_direction_prompt;
using ccb::internal::dialogue_split::choose_vehicle_part_source_prompt;
using ccb::internal::dialogue_split::choose_vehicle_part_variant_prompt;
using ccb::internal::dialogue_split::marked_vehicle_part_repair_target;
using ccb::internal::dialogue_split::notify_or_popup_funcs;
using ccb::internal::dialogue_split::vehicle_part_install_candidate;
using ccb::internal::dialogue_split::vehicle_part_repair_is_selectable;

static void clear_vehicle_full_repair_quote( npc &p )
{
    p.set_value( vehicle_full_repair_valid, 0 );
    p.set_value( vehicle_full_repair_vehicle_name, "" );
    p.set_value( vehicle_full_repair_part_count, 0 );
    p.set_value( vehicle_full_repair_cost, 0 );
    p.set_value( vehicle_full_repair_cost_text, format_money( 0 ) );
    p.set_value( vehicle_full_repair_time, 0 );
    p.set_value( vehicle_full_repair_time_text, "" );
    p.set_value( vehicle_full_repair_status, "cancelled" );
}

static std::string vehicle_part_repair_fault_snapshot( const vehicle_part &part )
{
    std::string result;
    for( const fault_id &fault : part.faults() ) {
        if( !result.empty() ) {
            result += '\n';
        }
        result += fault.str();
    }
    return result;
}

std::string talk_function::vehicle_service_state_snapshot( const vehicle &veh )
{
    std::ostringstream result;
    for( int index = 0; index < veh.part_count(); ++index ) {
        const vehicle_part &part = veh.part( index );
        if( part.removed || part.is_fake ) {
            continue;
        }
        const std::string part_id = part.info().id.str();
        const std::string faults = vehicle_part_repair_fault_snapshot( part );
        result << index << ':' << part_id.size() << ':' << part_id << ':'
               << part.mount.x() << ':' << part.mount.y() << ':' << part.damage() << ':'
               << part.degradation() << ':' << faults.size() << ':' << faults << ';';
    }
    return result.str();
}

static int vehicle_part_repair_service_cost( const vehicle_part &part,
        const double price_multiplier )
{
    if( !vehicle_part_repair_is_selectable( part ) || price_multiplier <= 0.0 ) {
        return 0;
    }
    const int pristine_value = units::to_cent( part.info().base_item->price_post );
    if( pristine_value <= 0 ) {
        return 0;
    }
    const double damage_ratio = clamp( part.damage_percent(), 0.0, 1.0 );
    double fault_value_multiplier = 1.0;
    for( const fault_id &fault : part.faults() ) {
        fault_value_multiplier *= clamp( fault->price_mod(), 0.0, 1.0 );
    }
    const double repair_ratio = damage_ratio +
                                ( 1.0 - damage_ratio ) * ( 1.0 - fault_value_multiplier );
    const double calculated_cost = std::ceil( pristine_value * repair_ratio * price_multiplier );
    return std::max( 1, static_cast<int>( std::min<double>( calculated_cost,
                                          std::numeric_limits<int>::max() ) ) );
}

static int add_vehicle_repair_service_cost( const int total, const int cost )
{
    if( cost >= std::numeric_limits<int>::max() - total ) {
        return std::numeric_limits<int>::max();
    }
    return total + cost;
}

static double vehicle_part_repair_multiplier( const npc &mechanic )
{
    const diag_value *value = mechanic.maybe_get_value( vehicle_part_repair_price_multiplier );
    return value && value->is_dbl() && value->dbl() > 0.0 ? value->dbl() : 1.0;
}

static time_duration adjusted_fault_fix_time( const fault_fix &fix, const vehicle_part &part,
        const Character &mechanic )
{
    time_duration result = fix.time;
    for( const std::pair<const flag_id, float> &entry : fix.time_save_flags ) {
        if( part.get_base().has_flag( entry.first ) ) {
            result *= entry.second;
        }
    }
    for( const std::pair<const proficiency_id, float> &entry : fix.time_save_profs ) {
        if( mechanic.has_proficiency( entry.first ) ) {
            result *= entry.second;
        }
    }
    return result;
}

static time_duration vehicle_part_repair_service_time( const vehicle_part &part,
        const Character &mechanic )
{
    const vpart_info &info = part.info();
    if( part.is_broken() ) {
        return std::max( 1_seconds, info.install_time( mechanic ) );
    }

    std::map<fault_fix_id, time_duration> selected_fixes;
    for( const fault_id &fault : part.faults() ) {
        const std::set<fault_fix_id> &fixes = fault->get_fixes();
        if( fixes.empty() ) {
            return std::max( 1_seconds, info.install_time( mechanic ) );
        }

        fault_fix_id fastest_fix = fault_fix_id::NULL_ID();
        time_duration fastest_time = 0_seconds;
        for( const fault_fix_id &fix_id : fixes ) {
            const fault_fix &fix = *fix_id;
            const time_duration candidate = adjusted_fault_fix_time( fix, part, mechanic );
            if( fastest_fix.is_null() || candidate < fastest_time ) {
                fastest_fix = fix_id;
                fastest_time = candidate;
            }
        }
        selected_fixes[fastest_fix] = fastest_time;
    }

    const int damage_levels = part.get_base().damage_level();
    time_duration result = info.repair_time( mechanic ) * damage_levels;
    for( const std::pair<const fault_fix_id, time_duration> &entry : selected_fixes ) {
        result += entry.second;
    }
    return std::max( 1_seconds, result );
}

static void restore_vehicle_part_to_pristine( vehicle_part &part )
{
    item restored_base( part.get_base() );
    restored_base.faults.clear();
    restored_base.set_degradation( 0 );
    ccb::domains::items::force_set_damage( restored_base,  0 );
    part.set_base( std::move( restored_base ) );
}

struct vehicle_full_repair_order { // NOLINT(misc-use-internal-linkage)
    vehicle *veh = nullptr;
    std::vector<int> part_indices;
};

static std::vector<int> vehicle_full_repair_part_indices( const vehicle &veh )
{
    std::vector<int> result;
    for( int index = 0; index < veh.part_count(); ++index ) {
        if( vehicle_part_repair_is_selectable( veh.part( index ) ) ) {
            result.push_back( index );
        }
    }
    return result;
}

static int vehicle_full_repair_service_cost( const vehicle &veh,
        const std::vector<int> &part_indices, const double price_multiplier )
{
    int result = 0;
    for( const int index : part_indices ) {
        result = add_vehicle_repair_service_cost( result,
                 vehicle_part_repair_service_cost( veh.part( index ), price_multiplier ) );
    }
    return result;
}

static std::optional<vehicle_full_repair_order> valid_vehicle_full_repair_order( npc &mechanic )
{
    vehicle *veh = marked_vehicle_part_repair_target( target_map( mechanic ) );
    const diag_value *cost_value = mechanic.maybe_get_value( vehicle_full_repair_cost );
    const int cost = cost_value && cost_value->is_dbl() ? static_cast<int>( cost_value->dbl() ) : 0;
    const diag_value *count_value = mechanic.maybe_get_value( vehicle_full_repair_part_count );
    const diag_value *snapshot = veh ? veh->maybe_get_value( vehicle_full_repair_snapshot ) : nullptr;
    if( veh == nullptr || cost <= 0 || count_value == nullptr || !count_value->is_dbl() ||
        snapshot == nullptr || !snapshot->is_str() ||
        snapshot->str() != talk_function::vehicle_service_state_snapshot( *veh ) ) {
        return std::nullopt;
    }

    std::vector<int> part_indices = vehicle_full_repair_part_indices( *veh );
    if( static_cast<int>( part_indices.size() ) != static_cast<int>( count_value->dbl() ) ||
        vehicle_full_repair_service_cost( *veh, part_indices,
                                          vehicle_part_repair_multiplier( mechanic ) ) != cost ) {
        return std::nullopt;
    }
    return vehicle_full_repair_order{ veh, std::move( part_indices ) };
}

static void refund_vehicle_full_repair( npc &mechanic, const std::string &status )
{
    const diag_value *cost_value = mechanic.maybe_get_value( vehicle_full_repair_cost );
    const int cost = cost_value && cost_value->is_dbl() ? static_cast<int>( cost_value->dbl() ) : 0;
    if( cost > 0 ) {
        mechanic.op_of_u.owed += cost;
    }
    if( vehicle *veh = marked_vehicle_part_repair_target( target_map( mechanic ) ) ) {
        veh->remove_value( vehicle_full_repair_snapshot );
    }
    clear_vehicle_full_repair_quote( mechanic );
    mechanic.set_value( vehicle_full_repair_status, status );
    mechanic.remove_effect( effect_currently_busy );
}

void talk_function::quote_vehicle_full_repair( npc &p )
{
    clear_vehicle_full_repair_quote( p );
    vehicle *veh = marked_vehicle_part_repair_target( target_map( p ) );
    if( veh == nullptr ) {
        p.set_value( vehicle_full_repair_status, "no_vehicle" );
        return;
    }

    veh->remove_value( vehicle_full_repair_snapshot );
    const std::vector<int> part_indices = vehicle_full_repair_part_indices( *veh );
    p.set_value( vehicle_full_repair_vehicle_name, veh->name );
    p.set_value( vehicle_full_repair_part_count, static_cast<int>( part_indices.size() ) );
    if( part_indices.empty() ) {
        p.set_value( vehicle_full_repair_status, "no_repairs" );
        return;
    }

    const int cost = vehicle_full_repair_service_cost( *veh, part_indices,
                     vehicle_part_repair_multiplier( p ) );
    if( cost <= 0 ) {
        p.set_value( vehicle_full_repair_status, "no_value" );
        return;
    }

    constexpr time_duration maximum_repair_time = 3_hours;
    time_duration repair_time = 0_seconds;
    for( const int index : part_indices ) {
        repair_time = std::min( maximum_repair_time,
                                repair_time + std::min( maximum_repair_time,
                                        vehicle_part_repair_service_time( veh->part( index ), p ) ) );
    }
    veh->set_value( vehicle_full_repair_snapshot,
                    talk_function::vehicle_service_state_snapshot( *veh ) );
    p.set_value( vehicle_full_repair_valid, 1 );
    p.set_value( vehicle_full_repair_cost, cost );
    p.set_value( vehicle_full_repair_cost_text, format_money( cost ) );
    p.set_value( vehicle_full_repair_time, to_turns<int>( repair_time ) );
    p.set_value( vehicle_full_repair_time_text, to_string_approx( p.world(), repair_time ) );
    p.set_value( vehicle_full_repair_status, "quoted" );
}

void talk_function::start_vehicle_full_repair( npc &p )
{
    const std::optional<vehicle_full_repair_order> order = valid_vehicle_full_repair_order( p );
    const diag_value *time_value = p.maybe_get_value( vehicle_full_repair_time );
    if( !order || time_value == nullptr || !time_value->is_dbl() || time_value->dbl() <= 0 ) {
        refund_vehicle_full_repair( p, "invalidated" );
        ccb::sim::messages::push( p.world(),  m_bad,
                                  _( "The vehicle changed before refurbishment could begin.  %s credits you for the payment." ),
                                  p.get_name() );
        return;
    }
    const time_duration repair_time = time_duration::from_turns( static_cast<int>
                                      ( time_value->dbl() ) );
    ( p.world() != nullptr &&
      p.world()->primary_avatar() != nullptr ? p.world()->player() : p ).assign_activity(
          vehicle_part_repair_service_activity_actor(
              repair_time, p.getID(), true ) );
    p.add_effect( effect_currently_busy, repair_time );
    p.set_value( vehicle_full_repair_status, "repairing" );
    ccb::sim::messages::push( p.world(),  m_info, _( "%s begins refurbishing the entire vehicle." ),
                              p.get_name() );
}

void talk_function::finish_vehicle_full_repair( npc &p )
{
    const std::optional<vehicle_full_repair_order> order = valid_vehicle_full_repair_order( p );
    if( !order ) {
        refund_vehicle_full_repair( p, "invalidated" );
        ccb::sim::messages::push( p.world(),  m_bad,
                                  _( "The vehicle changed while refurbishment was underway.  %s credits you for the payment." ),
                                  p.get_name() );
        return;
    }

    const std::string vehicle_name = order->veh->name;
    const int part_count = static_cast<int>( order->part_indices.size() );
    order->veh->remove_value( vehicle_full_repair_snapshot );
    for( const int index : order->part_indices ) {
        restore_vehicle_part_to_pristine( order->veh->part( index ) );
    }
    order->veh->refresh();
    clear_vehicle_full_repair_quote( p );
    p.set_value( vehicle_full_repair_status, "complete" );
    p.remove_effect( effect_currently_busy );
    ccb::sim::messages::push( p.world(),  m_good,
                              _( "%1$s completely refurbishes the %2$s, restoring %3$d parts." ),
                              p.get_name(), vehicle_name, part_count );
}

void talk_function::cancel_vehicle_full_repair( npc &p )
{
    refund_vehicle_full_repair( p, "cancelled" );
    ccb::sim::messages::push( p.world(),  m_info,
                              _( "%s stops refurbishing the vehicle and credits you for the payment." ),
                              p.get_name() );
}

static double vehicle_part_install_multiplier( const npc &mechanic )
{
    const diag_value *value = mechanic.maybe_get_value( vehicle_part_install_price_multiplier );
    return value && value->is_dbl() && value->dbl() > 0.0 ? value->dbl() : 1.0;
}

static double vehicle_part_service_skill_factor( const std::map<skill_id, int> &skills )
{
    int highest_skill = 0;
    for( const std::pair<const skill_id, int> &skill_requirement : skills ) {
        highest_skill = std::max( highest_skill, skill_requirement.second );
    }
    const int extra_skill_count = std::max( 0, static_cast<int>( skills.size() ) - 1 );
    return 1.0 + 0.10 * highest_skill + 0.05 * extra_skill_count;
}

static int ceil_cents_to_dollar( const double cents )
{
    if( cents <= 0.0 ) {
        return 0;
    }
    const double capped = std::min<double>( cents, std::numeric_limits<int>::max() - 99 );
    const int rounded_cents = static_cast<int>( std::ceil( capped ) );
    return ( ( rounded_cents + 99 ) / 100 ) * 100;
}

static int vehicle_part_service_labor_cost( const std::map<skill_id, int> &skills,
        const time_duration &service_time, const double multiplier )
{
    if( multiplier <= 0.0 ) {
        return 0;
    }
    const double base_labor = std::max( 200.0, to_hours<double>( service_time ) * 1200.0 );
    const double calculated = base_labor * vehicle_part_service_skill_factor( skills ) * multiplier;
    return ceil_cents_to_dollar( calculated );
}

static std::vector<vehicle_part_install_candidate> vehicle_part_sources(
    Character &player_character, npc &mechanic, const vpart_info &part,
    const time_duration &install_time, const trade_item_locations &trade_items )
{
    std::vector<vehicle_part_install_candidate> candidates;
    const int labor_cost = vehicle_part_service_labor_cost(
                               part.install_skills, install_time,
                               vehicle_part_install_multiplier( mechanic ) );
    const auto append_candidates = [&]( const std::vector<item_location> &locations,
    const bool supplied_by_mechanic ) {
        for( const item_location &location : locations ) {
            if( !location || location->typeId() != part.base_item ) {
                continue;
            }
            const int item_cost = supplied_by_mechanic ? std::max( 0,
                                  npc_trading::trading_price( player_character, mechanic,
            { location, 1 } ) ) : 0;
            candidates.push_back( { location, supplied_by_mechanic, item_cost, labor_cost,
                                    add_vehicle_repair_service_cost( item_cost, labor_cost ) } );
        }
    };
    append_candidates( trade_items.you, false );
    append_candidates( trade_items.trader, true );
    return candidates;
}

static std::optional<tripoint_abs_ms> vehicle_service_output_position( map &here,
        const npc &mechanic )
{
    ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : mechanic.world();
    cata_assert( rt != nullptr && rt->zones() != nullptr );
    const std::unordered_set<tripoint_abs_ms> candidates = rt->zones()->get_near(
                zone_type_VEHICLE_SERVICE_OUTPUT, mechanic.pos_abs(), MAX_VIEW_DISTANCE, nullptr,
                mechanic.get_fac_id() );
    std::optional<tripoint_abs_ms> result;
    size_t result_item_count = std::numeric_limits<size_t>::max();
    for( const tripoint_abs_ms &candidate : candidates ) {
        const tripoint_bub_ms local = here.get_bub( candidate );
        if( !here.inbounds( local ) || here.furn( local ) != furn_f_counter ) {
            continue;
        }
        const size_t item_count = here.i_at( local ).size();
        if( !result || item_count < result_item_count ) {
            result = candidate;
            result_item_count = item_count;
        }
    }
    return result;
}

static bool vehicle_service_output_is_valid( map &here, const npc &mechanic,
        const tripoint_abs_ms &output )
{
    const tripoint_bub_ms local = here.get_bub( output );
    ccb::sim::WorldRuntime *const rt = here.world() != nullptr ? here.world() : mechanic.world();
    return here.inbounds( local ) && here.furn( local ) == furn_f_counter &&
           rt != nullptr && rt->zones() != nullptr &&
           rt->zones()->has( zone_type_VEHICLE_SERVICE_OUTPUT, output, mechanic.get_fac_id() );
}

namespace ccb::internal::dialogue_split
{

vehicle *marked_vehicle_part_repair_target( map &here )
{
    Character &player_character = here.world()->u();
    for( wrapped_vehicle &wrapped : here.get_vehicles() ) {
        vehicle &veh = *wrapped.v;
        const diag_value *marker = veh.maybe_get_value( vehicle_part_repair_target );
        if( marker && marker->is_str() && marker->str() == "yes" &&
            veh.is_owned_by( player_character ) &&
            !veh.player_in_control( here, player_character ) ) {
            return &veh;
        }
    }
    return nullptr;
}

bool vehicle_part_repair_is_selectable( const vehicle_part &part )
{
    return !part.removed && !part.is_fake && part.max_damage() > 0 &&
           ( part.damage() > 0 || part.degradation() > 0 || !part.faults().empty() );
}

void execute_vehicle_part_repair_service( map &here, npc &p, Character &player_character,
        vehicle &veh, const std::string &vehicle_snapshot, int part_index )
{
    if( part_index < 0 || part_index >= veh.part_count() ) {
        p.set_value( vehicle_part_service_status, "invalidated" );
        return;
    }
    const vehicle_part &part = veh.part( part_index );
    const int cost = vehicle_part_repair_service_cost( part,
                     vehicle_part_repair_multiplier( p ) );
    if( cost <= 0 ) {
        p.set_value( vehicle_part_service_status, "no_value" );
        notify_or_popup_funcs( here.world(), "npctalk_funcs::select_vehicle_part_service",
                               _( "The selected repair has no payable post-Cataclysm value." ) );
        return;
    }
    const time_duration repair_time = vehicle_part_repair_service_time( part, p );
    const ccb::protocol::ChoiceAnswer *const repair_ans = ccb::sim::ChoiceSession::query_active( (
                here.world() ),
            ccb::protocol::ChoiceSpec::confirm(
                "npctalk_funcs::repair_vehicle_part",
                string_format( _( "Repair the %1$s's %2$s to pristine condition for %3$s?  "
                                  "Estimated time: %4$s." ), veh.name, part.name(), format_money( cost ),
                               to_string_approx( here.world(), repair_time ) ) ) );
    if( !repair_ans || repair_ans->cancelled || !repair_ans->confirmed ) {
        return;
    }
    if( !npc_trading::pay_npc( p, cost ) ) {
        p.set_value( vehicle_part_service_status, "payment_cancelled" );
        return;
    }
    const bool order_valid = marked_vehicle_part_repair_target( here ) == &veh &&
                             talk_function::vehicle_service_state_snapshot( veh ) == vehicle_snapshot &&
                             part_index < veh.part_count() &&
                             vehicle_part_repair_is_selectable( veh.part( part_index ) ) &&
                             vehicle_part_repair_service_cost( veh.part( part_index ),
                                     vehicle_part_repair_multiplier( p ) ) == cost;
    if( !order_valid ) {
        p.op_of_u.owed += cost;
        p.set_value( vehicle_part_service_status, "invalidated" );
        ccb::sim::messages::push( player_character.world(),  m_bad,
                                  _( "The repair order changed during checkout.  %s credits the full payment." ),
                                  p.get_name() );
        return;
    }
    player_character.assign_activity( vehicle_part_repair_service_activity_actor(
                                          repair_time, p.getID(), veh.pos_abs(), vehicle_snapshot,
                                          part_index, cost ) );
    p.add_effect( effect_currently_busy, repair_time );
    p.set_value( vehicle_part_service_status, "repairing" );
    ccb::sim::messages::push( player_character.world(), m_info,
                              _( "%1$s begins repairing the %2$s's %3$s." ),
                              p.get_name(), veh.name, part.name() );
}

void execute_vehicle_part_remove_service( map &here, npc &p, Character &player_character,
        vehicle &veh, const std::string &vehicle_snapshot, int part_index )
{
    if( part_index < 0 || part_index >= veh.part_count() ||
        vehicle_service_removal_denial( veh, part_index ) ) {
        p.set_value( vehicle_part_service_status, "invalidated" );
        notify_or_popup_funcs( here.world(), "npctalk_funcs::select_vehicle_part_service",
                               _( "The selected vehicle part cannot be removed by the mechanic." ) );
        return;
    }
    const std::optional<tripoint_abs_ms> output = vehicle_service_output_position( here, p );
    if( !output ) {
        p.set_value( vehicle_part_service_status, "no_output" );
        notify_or_popup_funcs( here.world(), "npctalk_funcs::select_vehicle_part_service",
                               _( "No valid vehicle service output zone is available for the removed items." ) );
        return;
    }
    const vehicle_part &part = veh.part( part_index );
    const vpart_info &part_info = part.info();
    const time_duration removal_time = std::max( 1_seconds, part_info.removal_time( p ) );
    const int cost = vehicle_part_service_labor_cost(
                         part_info.removal_skills, removal_time,
                         vehicle_part_install_multiplier( p ) );
    const bool disable_flyable = ccb::domains::vehicles::kinematics::would_removal_prevent_flyable( veh,
                                 part, player_character );
    if( disable_flyable ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
                    here.world() ),
                ccb::protocol::ChoiceSpec::confirm(
                    "npctalk_funcs::remove_vehicle_part_flyable",
                    _( "Removing this part will make the vehicle no longer flightworthy.  Continue?" ) ) );
        if( !ans || ans->cancelled || !ans->confirmed ) {
            return;
        }
    }
    if( veh.part_count_real() <= 1 ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
                    here.world() ),
                ccb::protocol::ChoiceSpec::confirm(
                    "npctalk_funcs::remove_vehicle_part_final",
                    _( "Removing this final part will completely dismantle the vehicle.  Continue?" ) ) );
        if( !ans || ans->cancelled || !ans->confirmed ) {
            return;
        }
    }
    const ccb::protocol::ChoiceAnswer *const remove_ans = ccb::sim::ChoiceSession::query_active( (
                here.world() ),
            ccb::protocol::ChoiceSpec::confirm(
                "npctalk_funcs::remove_vehicle_part",
                string_format( _( "Remove the %1$s from the %2$s for %3$s?  All recovered items will be "
                                  "placed on the front counter.  Estimated time: %4$s." ),
                               part.name(), veh.name, format_money( cost ),
                               to_string_approx( here.world(), removal_time ) ) ) );
    if( !remove_ans || remove_ans->cancelled || !remove_ans->confirmed ) {
        return;
    }
    if( cost > 0 && !npc_trading::pay_npc( p, cost ) ) {
        p.set_value( vehicle_part_service_status, "payment_cancelled" );
        return;
    }
    const bool order_valid = marked_vehicle_part_repair_target( here ) == &veh &&
                             talk_function::vehicle_service_state_snapshot( veh ) == vehicle_snapshot &&
                             part_index < veh.part_count() &&
                             !vehicle_service_removal_denial( veh, part_index ) &&
                             vehicle_service_output_is_valid( here, p, *output );
    if( !order_valid ) {
        p.op_of_u.owed += cost;
        p.set_value( vehicle_part_service_status, "invalidated" );
        ccb::sim::messages::push( player_character.world(),  m_bad,
                                  _( "The removal order changed during checkout.  %s credits the full payment." ),
                                  p.get_name() );
        return;
    }
    player_character.assign_activity( vehicle_part_remove_service_activity_actor(
                                          removal_time, p.getID(), veh.pos_abs(), vehicle_snapshot,
                                          part_index, cost, *output, disable_flyable ) );
    p.add_effect( effect_currently_busy, removal_time );
    p.set_value( vehicle_part_service_status, "removing" );
    ccb::sim::messages::push( player_character.world(), m_info,
                              _( "%1$s begins removing the %2$s from the %3$s." ),
                              p.get_name(), part.name(), veh.name );
}

static bool checkout_vehicle_part_service_payment(
    npc &p, const std::vector<vehicle_part_install_candidate> &candidates, const int total_cost )
{
    std::vector<item *> protected_trade_items;
    std::unordered_set<item *> protected_trade_item_set;
    const auto protect_item = [&]( item * protected_item ) {
        if( protected_trade_item_set.insert( protected_item ).second &&
            !protected_item->has_var( VAR_TRADE_IGNORE ) ) {
            protected_item->set_var( VAR_TRADE_IGNORE, 1 );
            protected_trade_items.push_back( protected_item );
        }
    };
    const auto protect_location_tree = [&]( item_location protected_location ) {
        while( protected_location ) {
            protect_item( &*protected_location );
            for( item *contained : ccb::domains::items::all_items_ptr( *( protected_location ) ) ) {
                protect_item( contained );
            }
            if( protected_location.where() != item_location::type::container ) {
                break;
            }
            protected_location = protected_location.parent_item();
        }
    };
    for( const vehicle_part_install_candidate &candidate : candidates ) {
        protect_location_tree( candidate.location );
    }
    const bool paid = total_cost <= 0 || npc_trading::pay_npc( p, total_cost );
    for( item *protected_item : protected_trade_items ) {
        protected_item->erase_var( VAR_TRADE_IGNORE );
    }
    if( !paid ) {
        p.set_value( vehicle_part_service_status, "payment_cancelled" );
    }
    return paid;
}

static bool confirm_vehicle_part_install_warnings(
    Character &player_character, const vehicle &veh, const vpart_info &part,
    const std::vector<vehicle_part_install_candidate> &candidates,
    const std::vector<vehicle_part_install_service_entry> &entries,
    const bool batch, const int total_cost, const time_duration total_time,
    bool &disable_flyable )
{
    if( ccb::domains::vehicles::topology::is_foldable( veh ) && !part.folded_volume ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
                    player_character.world() ),             ccb::protocol::ChoiceSpec::confirm(
                    "npctalk_funcs::install_vehicle_part_unfoldable",
                    _( "Installing this part will make the vehicle unfoldable.  Continue?" ) ) );
        if( !ans || ans->cancelled || !ans->confirmed ) {
            return false;
        }
    }
    disable_flyable = ccb::domains::vehicles::kinematics::would_install_prevent_flyable(
                          veh, part, player_character );
    if( disable_flyable ) {
        const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active( (
                    player_character.world() ),             ccb::protocol::ChoiceSpec::confirm(
                    "npctalk_funcs::install_vehicle_part_flyable",
                    _( "Installing this part will make the vehicle no longer flightworthy.  Continue?" ) ) );
        if( !ans || ans->cancelled || !ans->confirmed ) {
            return false;
        }
    }
    const std::string confirmation =
        batch ?
        string_format( _( "Install %1$d copies of %2$s in the selected area of the %3$s "
                          "for %4$s?  Estimated total time: %5$s." ),
                       entries.size(), part.name(), veh.name, format_money( total_cost ),
                       to_string_approx( player_character.world(), total_time ) ) :
        string_format( _( "Install %1$s into the %2$s for %3$s?  Estimated time: %4$s." ),
                       candidates.front().location->tname(), veh.name, format_money( total_cost ),
                       to_string_approx( player_character.world(), total_time ) );
    const ccb::protocol::ChoiceAnswer *const install_ans = ccb::sim::ChoiceSession::query_active(
                player_character.world(),
                ccb::protocol::ChoiceSpec::confirm( "npctalk_funcs::install_vehicle_part", confirmation ) );
    return install_ans && !install_ans->cancelled && install_ans->confirmed;
}

void execute_vehicle_part_install_service( map &here, npc &p, Character &player_character,
        vehicle &veh, const std::string &vehicle_snapshot,
        const trade_item_locations &trade_items, const vpart_id &part_id, bool batch,
        const point_rel_ms &mount, const std::vector<point_rel_ms> &batch_mounts,
        int mount_level )
{
    const vpart_info &part = part_id.obj();
    const time_duration install_time = std::max( 1_seconds, part.install_time( p ) );
    std::vector<point_rel_ms> mounts = batch ? batch_mounts : std::vector<point_rel_ms> { mount };
    if( mounts.empty() ) {
        return;
    }
    const std::vector<vehicle_part_install_candidate> sources = vehicle_part_sources(
                player_character, p, part, install_time, trade_items );
    std::vector<vehicle_part_install_candidate> candidates;
    if( batch ) {
        candidates = choose_vehicle_part_batch_sources_prompt(
                         here.world(), sources, mounts.size() );
    } else if( const std::optional<vehicle_part_install_candidate> candidate =
                   choose_vehicle_part_source_prompt( here.world(), sources, install_time ) ) {
        candidates.push_back( *candidate );
    }
    if( candidates.empty() ) {
        return;
    }
    mounts.resize( candidates.size() );
    if( to_turns<int64_t>( install_time ) >
        std::numeric_limits<int>::max() / 100 / static_cast<int64_t>( candidates.size() ) ) {
        notify_or_popup_funcs( here.world(), "npctalk_funcs::select_vehicle_part_service",
                               _( "The installation would take too long.  Choose a smaller area." ) );
        return;
    }
    const time_duration total_time = install_time * static_cast<int>( candidates.size() );
    int64_t sum_cost = 0;
    std::vector<vehicle_part_install_service_entry> entries;
    for( size_t index = 0; index < candidates.size(); ++index ) {
        const vehicle_part_install_candidate &candidate = candidates[index];
        sum_cost += candidate.total_cost;
        entries.push_back( { mounts[index], *candidate.location, candidate.supplied_by_mechanic,
                             candidate.total_cost, mount_level } );
    }
    if( sum_cost > std::numeric_limits<int>::max() ||
        static_cast<int64_t>( p.op_of_u.owed ) - sum_cost < std::numeric_limits<int>::min() ) {
        notify_or_popup_funcs( here.world(), "npctalk_funcs::select_vehicle_part_service",
                               _( "The total price is too high.  Choose a smaller area." ) );
        return;
    }
    if( !vehicle_part_install_service_activity_actor::can_install_order(
            here, veh, part_id, entries ) ) {
        notify_or_popup_funcs( here.world(), "npctalk_funcs::select_vehicle_part_service",
                               _( "These parts cannot all be installed together as one order.  "
                                  "Choose a smaller area or a different part." ) );
        return;
    }
    const int total_cost = static_cast<int>( sum_cost );
    const std::optional<std::string> variant =
        choose_vehicle_part_variant_prompt( here.world(), part );
    if( !variant ) {
        return;
    }
    const std::optional<int> direction = choose_vehicle_part_direction_prompt(
            here, veh, tripoint_rel_ms( mount, mount_level ), part );
    if( !direction ) {
        return;
    }
    bool disable_flyable = false;
    if( !confirm_vehicle_part_install_warnings( player_character, veh, part, candidates, entries,
            batch, total_cost, total_time, disable_flyable ) ) {
        return;
    }
    if( !checkout_vehicle_part_service_payment( p, candidates, total_cost ) ) {
        return;
    }

    const bool valid_sources = std::all_of( candidates.begin(), candidates.end(),
    [&part]( const vehicle_part_install_candidate & candidate ) {
        return candidate.location && candidate.location->typeId() == part.base_item;
    } );
    const bool order_valid = valid_sources &&
                             marked_vehicle_part_repair_target( here ) == &veh &&
                             talk_function::vehicle_service_state_snapshot( veh ) == vehicle_snapshot &&
                             vehicle_part_install_service_activity_actor::can_install_order(
                                 here, veh, part_id, entries );
    if( !order_valid ) {
        if( total_cost > 0 ) {
            p.op_of_u.owed += total_cost;
        }
        p.set_value( vehicle_part_service_status, "invalidated" );
        ccb::sim::messages::push( player_character.world(),  m_bad,
                                  _( "The installation order changed during checkout.  %s credits the full payment." ),
                                  p.get_name() );
        return;
    }
    for( size_t index = 0; index < candidates.size(); ++index ) {
        item &reserved_part = entries[index].reserved_part;
        reserved_part = *candidates[index].location;
        candidates[index].location.remove_item();
        reserved_part.erase_var( VAR_TRADE_IGNORE );
        reserved_part.set_owner( player_character );
    }
    player_character.assign_activity( vehicle_part_install_service_activity_actor(
                                          total_time, p.getID(), veh.pos_abs(), vehicle_snapshot, part_id, std::move( entries ),
                                          *variant, *direction, disable_flyable ) );
    p.add_effect( effect_currently_busy, total_time );
    p.set_value( vehicle_part_service_status, "installing" );
    ccb::sim::messages::push( player_character.world(), m_info,
                              _( "%1$s begins installing %2$d × %3$s into the %4$s." ),
                              p.get_name(), candidates.size(), part.name(), veh.name );
}
} // namespace ccb::internal::dialogue_split
