#include "domains/vehicles/vehicle_wood_gasifier.h"

#include <algorithm>
#include <string>
#include <vector>

#include "domains/character/char_bionics_ops.h"
#include "domains/character/character.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_location.h"
#include "domains/map/map.h"
#include "domains/systems/messages.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle.h"
#include "domains/vehicles/vehicle_part.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "item.h"
#include "sim/world/choice_session.h"
#include "sim/world/world_runtime.h"

namespace
{

const std::string flag_gasifier( "WOOD_GASIFIER" );
const itype_id itype_battery( "battery" );
constexpr double ready_temp_c = 800.0;
constexpr double target_temp_c = 980.0;

std::string query_gasifier_choice( ccb::sim::WorldRuntime *rt, std::string choice_id,
                                   std::string prompt,
                                   const std::vector<ccb::protocol::ChoiceOption> &options )
{
    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                rt, ccb::protocol::ChoiceSpec::select_one(
                    std::move( choice_id ), std::move( prompt ), options, true ) );
    if( ans == nullptr || ans->cancelled ) {
        return {};
    }
    if( ans->selected_index.has_value() ) {
        const int idx = *ans->selected_index;
        if( idx >= 0 && static_cast<size_t>( idx ) < options.size() && options[idx].enabled ) {
            return options[idx].id;
        }
    }
    if( !ans->selected_id.empty() ) {
        for( const ccb::protocol::ChoiceOption &opt : options ) {
            if( opt.id == ans->selected_id && opt.enabled ) {
                return opt.id;
            }
        }
    }
    return {};
}

struct fuel_candidate {
    enum class source_kind { inventory, ground, vehicle_cargo };
    source_kind kind = source_kind::inventory;
    const item *ptr = nullptr;
    tripoint_bub_ms tile;
    int cargo_part_idx = -1;
    std::string label;
};

int find_primary_gasifier( const vehicle &veh_self, const map &here, const tripoint_bub_ms &pos )
{
    int fallback = -1;
    for( int i = 0; i < veh_self.part_count(); ++i ) {
        const vehicle_part &vp = veh_self.parts[i];
        if( vp.removed || vp.is_fake || vp.has_flag( vp_flag::carried_flag ) || !vp.is_available() ||
            !vp.info().has_flag( flag_gasifier ) ) {
            continue;
        }
        if( veh_self.bub_part_pos( here, vp ) == pos ) {
            return i;
        }
        if( fallback < 0 ) {
            fallback = i;
        }
    }
    return fallback;
}

double current_ambient_c( const vehicle &veh_self, const map &here )
{
    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            here.world();
    if( wr != nullptr && wr->weather() != nullptr ) {
        return units::to_celsius( wr->weather()->get_temperature( veh_self.pos_bub( here ) ) );
    }
    return 20.0;
}

units::volume hopper_used_volume( const vehicle_part &vp )
{
    units::volume used = 0_ml;
    for( const item &it : vp.items ) {
        used += it.volume();
    }
    return used;
}

std::vector<fuel_candidate> collect_fuel_candidates( Character &who, map &here,
        vehicle &veh_self, int gasifier_idx, const tripoint_bub_ms &anchor )
{
    std::vector<fuel_candidate> out;
    for( const item *it : who.items_with( ccb::domains::vehicles::gasifier::is_gasifier_fuel_item ) ) {
        out.push_back( { fuel_candidate::source_kind::inventory, it, who.pos_bub( here ), -1,
                         string_format( _( "%s (inventory)" ), it->display_name() ) } );
    }
    for( const tripoint_bub_ms &tile : here.points_in_radius( anchor, 1 ) ) {
        for( const item &it : here.i_at( tile ) ) {
            if( ccb::domains::vehicles::gasifier::is_gasifier_fuel_item( it ) ) {
                out.push_back( { fuel_candidate::source_kind::ground, &it, tile, -1,
                                 string_format( _( "%s (ground)" ), it.display_name() ) } );
            }
        }
    }
    for( int i = 0; i < veh_self.part_count(); ++i ) {
        if( i == gasifier_idx ) {
            continue;
        }
        const vehicle_part &vp = veh_self.parts[i];
        if( vp.removed || vp.is_fake || !vp.info().has_flag( VPFLAG_CARGO ) ) {
            continue;
        }
        const tripoint_bub_ms part_pos = veh_self.bub_part_pos( here, vp );
        if( rl_dist( part_pos, anchor ) > 2 && rl_dist( part_pos, who.pos_bub( here ) ) > 2 ) {
            continue;
        }
        for( const item &it : vp.items ) {
            if( ccb::domains::vehicles::gasifier::is_gasifier_fuel_item( it ) ) {
                out.push_back( { fuel_candidate::source_kind::vehicle_cargo, &it, part_pos, i,
                                 string_format( _( "%s (%s)" ), it.display_name(), vp.name() ) } );
            }
        }
    }
    return out;
}

bool move_candidate_into_hopper( Character &who, map &here, vehicle &veh_self,
                                 int gasifier_idx, const fuel_candidate &cand,
                                 std::string *out_name = nullptr )
{
    vehicle_part &hopper = veh_self.parts[gasifier_idx];
    const units::volume free_vol = hopper.info().size - hopper_used_volume( hopper );
    if( cand.ptr == nullptr || cand.ptr->volume() > free_vol ) {
        return false;
    }
    item moved;
    if( cand.kind == fuel_candidate::source_kind::inventory ) {
        moved = who.i_rem( cand.ptr );
    } else if( cand.kind == fuel_candidate::source_kind::ground ) {
        map_stack stack = here.i_at( cand.tile );
        auto it = std::find_if( stack.begin(), stack.end(), [&]( const item & entry ) {
            return &entry == cand.ptr;
        } );
        if( it == stack.end() ) {
            return false;
        }
        moved = *it;
        stack.erase( it );
    } else {
        vehicle_part &src = veh_self.parts[cand.cargo_part_idx];
        auto it = std::find_if( src.items.begin(), src.items.end(), [&]( const item & entry ) {
            return &entry == cand.ptr;
        } );
        if( it == src.items.end() ) {
            return false;
        }
        moved = *it;
        src.items.erase( it );
    }
    if( moved.is_null() ) {
        return false;
    }
    if( out_name != nullptr ) {
        *out_name = moved.tname();
    }
    hopper.items.insert( moved );
    return true;
}

void prompt_add_fuel( Character &who, map &here, vehicle &veh_self, int gasifier_idx,
                      const tripoint_bub_ms &anchor )
{
    const auto cands = collect_fuel_candidates( who, here, veh_self, gasifier_idx, anchor );
    if( cands.empty() ) {
        who.add_msg_if_player( m_info,
                               _( "No dry wood or charcoal found in your inventory or nearby cargo/ground." ) );
        return;
    }
    std::vector<ccb::protocol::ChoiceOption> opts;
    opts.push_back( { "load_all", _( "Load all fitting wood and charcoal" ), true } );
    for( size_t i = 0; i < cands.size(); ++i ) {
        opts.push_back( { std::to_string( i ), cands[i].label, true } );
    }
    const std::string chosen = query_gasifier_choice(
                                   who.world(), "wood_gasifier::add_fuel",
                                   _( "Add fuel to wood gasifier" ), opts );
    if( chosen.empty() ) {
        return;
    }
    if( chosen == "load_all" ) {
        int loaded = 0;
        for( const fuel_candidate &cand : cands ) {
            if( move_candidate_into_hopper( who, here, veh_self, gasifier_idx, cand ) ) {
                ++loaded;
            }
        }
        if( loaded > 0 ) {
            who.add_msg_if_player( m_good,
                                   _( "You load %d fuel items into the wood gasifier hopper." ),
                                   loaded );
        } else {
            who.add_msg_if_player( m_info, _( "The wood gasifier hopper is full." ) );
        }
        return;
    }
    std::string moved_name;
    const size_t idx = static_cast<size_t>( std::stoul( chosen ) );
    if( idx < cands.size() &&
        move_candidate_into_hopper( who, here, veh_self, gasifier_idx, cands[idx], &moved_name ) ) {
        who.add_msg_if_player( m_good, _( "You load the %s into the wood gasifier hopper." ), moved_name );
    } else {
        who.add_msg_if_player( m_info, _( "Not enough space left in the wood gasifier hopper." ) );
    }
}

void prompt_remove_fuel( Character &who, vehicle &veh_self, int gasifier_idx )
{
    vehicle_part &hopper = veh_self.parts[gasifier_idx];
    if( hopper.items.empty() ) {
        who.add_msg_if_player( m_info, _( "The wood gasifier hopper is empty." ) );
        return;
    }
    std::vector<item *> ptrs;
    std::vector<ccb::protocol::ChoiceOption> opts;
    for( item &it : hopper.items ) {
        opts.push_back( { std::to_string( ptrs.size() ), it.display_name(), true } );
        ptrs.push_back( &it );
    }
    const std::string chosen = query_gasifier_choice(
                                   who.world(), "wood_gasifier::remove_fuel",
                                   _( "Remove fuel from wood gasifier" ), opts );
    if( chosen.empty() ) {
        return;
    }
    const size_t ret = static_cast<size_t>( std::stoul( chosen ) );
    if( ret >= ptrs.size() ) {
        return;
    }
    auto it = std::find_if( hopper.items.begin(), hopper.items.end(), [&]( const item & entry ) {
        return &entry == ptrs[ret];
    } );
    if( it == hopper.items.end() ) {
        return;
    }
    item taken = *it;
    hopper.items.erase( it );
    who.i_add_or_drop( taken );
    who.add_msg_if_player( m_info, _( "You remove the %s from the wood gasifier hopper." ),
                           taken.tname() );
}

std::string build_menu_title( const vehicle &veh_self, const map &here, int gasifier_idx )
{
    const vehicle_part &vp = veh_self.parts[gasifier_idx];
    const item &base = vp.get_base();
    const double ambient_c = current_ambient_c( veh_self, here );
    const bool lit = base.get_var( "wg_lit", 0.0 ) > 0.5;
    const double temp_c = base.get_var( "wg_temp_c", ambient_c );
    const double used_l = static_cast<double>( units::to_milliliter( hopper_used_volume(
                              vp ) ) ) / 1000.0;
    const double cap_l = static_cast<double>( units::to_milliliter( vp.info().size ) ) / 1000.0;
    double fuel_kg = 0.0;
    for( const item &it : vp.items ) {
        if( ccb::domains::vehicles::gasifier::is_gasifier_fuel_item( it ) ) {
            fuel_kg += static_cast<double>( units::to_gram( it.weight() ) ) / 1000.0;
        }
    }
    const std::string state = !lit ? _( "off" ) :
                              temp_c >= ready_temp_c ? _( "ready" ) :
                              _( "warming up" );
    return string_format(
               _( "Wood gasifier [%1$s | %2$.0f/%3$.0f C | hopper %4$.1f/%5$.0f L (%6$.1f kg)]" ),
               state, temp_c, ready_temp_c, used_l, cap_l, fuel_kg );
}

} // namespace

namespace ccb::domains::vehicles::gasifier
{

void open_wood_gasifier_menu( vehicle &veh_self, map &here, Character &who,
                              const tripoint_bub_ms &pos )
{
    const int idx = find_primary_gasifier( veh_self, here, pos );
    if( idx < 0 ) {
        who.add_msg_if_player( m_info, _( "This %s has no working wood gasifier." ), veh_self.name );
        return;
    }
    for( ;; ) {
        vehicle_part &vp = veh_self.parts[idx];
        const bool lit = vp.get_base().get_var( "wg_lit", 0.0 ) > 0.5;
        const bool has_space = hopper_used_volume( vp ) < vp.info().size;
        const tripoint_bub_ms gas_pos = veh_self.bub_part_pos( here, vp );
        item_location tool = lit ? item_location() : find_fireplace_firestarter( who, here, gas_pos );
        const bool can_bionic = !lit && can_light_fireplace_with_bionic( who );
        const bool has_battery = !lit && veh_self.fuel_left( here, itype_battery ) > 0;
        const bool can_fire_tool = !lit && !!tool;
        std::vector<ccb::protocol::ChoiceOption> opts;
        opts.push_back( { "add_fuel", _( "Add fuel (wood or charcoal)" ), has_space } );
        if( !lit ) {
            opts.push_back( { "start_fire",
                              can_fire_tool ? _( "Start a fire" ) :
                              _( "Start a fire... you'll need a fire source." ),
                              can_fire_tool } );
            if( can_bionic ) {
                opts.push_back( { "bionic_fire", _( "Use a CBM to start a fire" ), true } );
            }
            if( has_battery ) {
                opts.push_back( { "battery_fire",
                                  _( "Use vehicle battery igniter (5 kJ)" ), true } );
            }
        } else {
            opts.push_back( { "extinguish", _( "Extinguish fire" ), true } );
        }
        if( !vp.items.empty() ) {
            opts.push_back( { "remove_fuel", _( "Remove fuel from hopper" ), true } );
        }
        opts.push_back( { "status", _( "Check detailed status" ), true } );
        const std::string chosen = query_gasifier_choice(
                                       who.world(), "wood_gasifier::menu",
                                       build_menu_title( veh_self, here, idx ), opts );
        if( chosen == "add_fuel" ) {
            prompt_add_fuel( who, here, veh_self, idx, gas_pos );
        } else if( chosen == "start_fire" ) {
            if( light_wood_gasifier( veh_self, here, who ) && tool &&
                tool->charges > 0 && !tool->has_flag( flag_UNRECOVERABLE ) ) {
                ccb::domains::items::activation_consume( *tool, 1, tool.pos_bub( here ), &who );
            }
        } else if( chosen == "bionic_fire" ) {
            if( light_wood_gasifier( veh_self, here, who ) ) {
                ccb::domains::character::mod_power_level( who, -units::from_kilojoule( 5 ) );
            }
        } else if( chosen == "battery_fire" ) {
            if( light_wood_gasifier( veh_self, here, who ) ) {
                ccb::domains::vehicles::power_grid::discharge_battery( veh_self, here, 5 );
            }
        } else if( chosen == "extinguish" ) {
            extinguish_wood_gasifier( veh_self, here, who );
        } else if( chosen == "remove_fuel" ) {
            prompt_remove_fuel( who, veh_self, idx );
        } else if( chosen == "status" ) {
            report_wood_gasifier_status( veh_self, here, who );
        } else {
            return;
        }
    }
}

} // namespace ccb::domains::vehicles::gasifier
