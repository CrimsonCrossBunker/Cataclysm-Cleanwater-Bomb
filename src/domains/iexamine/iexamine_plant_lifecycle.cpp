#include "domains/iexamine/iexamine.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/items/itype.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/systems/calendar.h"
#include "domains/systems/debug.h"
#include "sim/scripting/domain_script_port.h"

int iexamine::get_plant_stage_idx_from_effective_time( const islot_seed &seed_data,
        const time_duration &effective_time )
{
    const std::vector<time_duration> &thresholds = seed_data.get_cumulative_stage_thresholds();
    int stage_idx = 0;
    for( int i = 0; i < static_cast<int>( thresholds.size() ); ++i ) {
        if( effective_time >= thresholds[i] ) {
            stage_idx = i + 1;
        } else {
            break;
        }
    }
    return std::min( stage_idx, static_cast<int>( seed_data.get_growth_stages().size() ) - 1 );
}

int iexamine::get_plant_current_stage_idx_from_effective( map &here, const tripoint_bub_ms &p )
{
    item *seed = get_seed_at( here, p );
    const furn_t &furn = here.furn( p ).obj();
    if( seed == nullptr || seed->type == nullptr || seed->type->seed == nullptr || !furn.plant ) {
        return -1;
    }
    const time_duration effective_time = get_plant_effective_growth_time( *seed,
                                         furn.plant->growth_multiplier, calendar::now( here.world() ) );
    return get_plant_stage_idx_from_effective_time( *seed->type->seed, effective_time );
}

bool iexamine::can_harvest_edamame( map &here, const tripoint_bub_ms &p )
{
    const item *seed = get_seed_at( here, p );
    if( !seed || !seed->type->seed || !here.furn( p )->plant ||
        ( seed->typeId() != itype_id( "soybean_seed" ) && seed->typeId() != itype_id( "soybean" ) &&
          seed->typeId() != itype_id( "dry_soybean" ) ) ) {
        return false;
    }
    const islot_seed &slot = *seed->type->seed;
    const int mature = slot.get_mature_stage_idx();
    const int harvest = slot.get_harvest_stage_idx();
    if( mature <= 0 || harvest <= mature ) {
        return false;
    }
    const auto &thresholds = slot.get_cumulative_stage_thresholds();
    const time_duration start = thresholds[mature - 1];
    const time_duration end = thresholds[harvest - 1];
    const time_duration effective = get_plant_effective_growth_time( *seed,
                                    here.furn( p )->plant->growth_multiplier,
                                    calendar::now( here.world() ) );
    return effective >= start + ( end - start ) * 0.75 && effective < end;
}

bool iexamine::is_plant_harvestable( map &here, const tripoint_bub_ms &p )
{
    item *seed = get_seed_at( here, p );
    const furn_t &furn = here.furn( p ).obj();
    if( seed == nullptr || seed->type == nullptr || seed->type->seed == nullptr || !furn.plant ) {
        return false;
    }
    const int harvest_stage_idx = get_plant_harvest_stage_idx( *seed->type->seed );
    if( harvest_stage_idx < 0 ) {
        return false;
    }
    const int current_stage_idx = get_plant_current_stage_idx_from_effective( here, p );
    return current_stage_idx >= harvest_stage_idx;
}

bool iexamine::is_plant_mature( map &here, const tripoint_bub_ms &p )
{
    item *seed = get_seed_at( here, p );
    const furn_t &furn = here.furn( p ).obj();
    if( seed == nullptr || seed->type == nullptr || seed->type->seed == nullptr || !furn.plant ) {
        return false;
    }
    const int mature_stage_idx = get_plant_mature_stage_idx( *seed->type->seed );
    if( mature_stage_idx < 0 ) {
        return false;
    }
    const int current_stage_idx = get_plant_current_stage_idx_from_effective( here, p );
    return current_stage_idx >= mature_stage_idx;
}

bool iexamine::is_plant_overgrown( map &here, const tripoint_bub_ms &p )
{
    item *seed = get_seed_at( here, p );
    const furn_t &furn = here.furn( p ).obj();
    if( seed == nullptr || seed->type == nullptr || seed->type->seed == nullptr || !furn.plant ) {
        return false;
    }
    const int overgrown_stage_idx = get_plant_overgrown_stage_idx( *seed->type->seed );
    if( overgrown_stage_idx < 0 ) {
        return false;
    }
    const std::vector<std::pair<flag_id, time_duration>> &growth_stages =
        seed->type->seed->get_growth_stages();
    const int current_stage_idx = get_plant_current_stage_idx( here, p, growth_stages );
    return current_stage_idx >= overgrown_stage_idx;
}

void iexamine::run_plant_lifecycle_event(
    const std::string_view phase,
    Character &alpha,
    map &here,
    const tripoint_bub_ms &plant_pos,
    const item &seed,
    const std::string &old_stage,
    const std::string &new_stage,
    const std::map<std::string, std::string> &string_context,
    const std::map<std::string, double> &num_context,
    const std::optional<furn_str_id> source_furniture )
{
    if( phase != "plant" && phase != "grow" && phase != "mature" &&
        phase != "overgrow" && phase != "harvest" && phase != "fertilize" &&
        phase != "water" ) {
        debugmsg( "unknown plant lifecycle phase '%s'", phase );
        return;
    }
    if( !seed.type->seed ) {
        debugmsg( "plant lifecycle event '%s' has no seed data", phase );
        return;
    }
    const character_action_guard lifetime( alpha );
    const auto context = here.get_context_reference();
    if( !lifetime || !context ) {
        return;
    }
    const item snapshot = seed;
    const furn_t &furniture = source_furniture ? source_furniture->obj() :
                              here.furn( plant_pos ).obj();
    auto strings = string_context;
    strings["furniture_id"] = furniture.id.str();
    const std::string seed_id = snapshot.typeId().str();
    const int effective_growth_turns = get_plant_effective_growth_turns( snapshot );
    const int water = get_plant_water( snapshot );
    ccb::sim::scripting::domain_script_port( here.world() ).invoke_plant_lifecycle_handlers(
        phase, alpha, here, ccb::sim::scripting::to_domain_point3( plant_pos ), seed_id, old_stage,
        new_stage, effective_growth_turns, water, strings, num_context );
}
