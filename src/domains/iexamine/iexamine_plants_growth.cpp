#include "domains/systems/cata_scope_helpers.h"
#include "domains/items/item_uid.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/safe_reference.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <stdexcept>
#include <array>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include "activities/activity_actor_definitions.h"
#include "domains/items/ammo.h"
#include "domains/crafting/arc_furnace.h"
#include "domains/crafting/autoclave.h"
#include "domains/camp/basecamp.h"
#include "domains/character/bionic_activation.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/crafting/construction.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/crafting/crafting_enums.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/map/deployed_furniture.h"
#include "domains/dialogue/dialogue.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/character/effect.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/crafting/farming.h"
#include "domains/crafting/fermentation_vessel.h"
#include "domains/map/field_type.h"
#include "domains/map/finite_water.h"
#include "domains/crafting/fireplace.h"
#include "domains/items/flag.h"
#include "domains/systems/flat_set.h" // IWYU pragma: keep
#include "domains/creatures/fungal_effects.h"
#include "domains/items/furniture_reload.h"
#include "domains/systems/game_constants.h"
#include "domains/items/game_inventory.h"
#include "domains/items/handle_liquid.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/items/item_components.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_source.h"
#include "domains/items/item_unload.h"
#include "domains/items/itype.h"
#include "activities/tool_activity_target.h"
#include "domains/iexamine/terrain_examine.h"
#include "domains/iuse/iuse.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/crafting/keg.h"
#include "domains/items/liquid_transfer.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_teleporter_list.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/crafting/mill.h"
#include "domains/missions/mission_companion.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_class.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/map/point.h"
#include "domains/crafting/recipe.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/safecracking.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/stook.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/try_parse_integer.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/movement/vertical_movement.h"
#include "domains/items/visitable.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"

#include "domains/iexamine/iexamine_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Character &who )
{
    if( who.world() != nullptr && who.world()->active_map_context() != nullptr ) {
        return who.world()->current_map();
    }
    throw std::logic_error( "iexamine character has no bound WorldRuntime map context" );
}
} // namespace

static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );

int iexamine::get_plant_max_water( const furn_t &furn )
{
    if( furn.plant ) {
        if( furn.plant->max_water_storage > 0 ) {
            return furn.plant->max_water_storage;
        }
        if( !furn.plant->base.is_null() && furn.plant->base.is_valid() ) {
            // If base is explicitly set, look up the base furniture's capacity.
            const furn_t &base_furn = furn.plant->base.obj();
            return base_furn.plant ? base_furn.plant->max_water_storage : 0;
        }
    }
    return 0;
}

float iexamine::get_plant_water_consumption_multiplier( const furn_t &furn )
{
    if( !furn.plant ) {
        return 1.0f;
    }
    const float mult = furn.plant->water_consumption_multiplier;
    // A stage-specific non-default multiplier takes precedence.
    if( mult != 1.0f ) {
        return mult;
    }
    // Otherwise inherit from the base furniture, if any.
    if( !furn.plant->base.is_null() && furn.plant->base.is_valid() ) {
        const furn_t &base_furn = furn.plant->base.obj();
        if( base_furn.plant && base_furn.plant->water_consumption_multiplier > 0.0f ) {
            return base_furn.plant->water_consumption_multiplier;
        }
    }
    return 1.0f;
}

item *iexamine::get_seed_at( map &here, const tripoint_bub_ms &p )
{
    map_stack items = here.i_at( p );
    for( item &it : items ) {
        if( it.is_seed() ) {
            return &it;
        }
    }
    return nullptr;
}

item *iexamine::sync_and_get_seed_at( map &here, const tripoint_bub_ms &p )
{
    ccb::domains::maps::grow_plant( here,  p );
    return get_seed_at( here, p );
}

bool iexamine::is_plant_fertilized( const item &seed )
{
    return static_cast<int>( seed.get_var( "seed_fertilized", 0.0 ) ) != 0;
}

void iexamine::set_plant_fertilized( item &seed, const bool fertilized )
{
    seed.set_var( "seed_fertilized", fertilized ? 1 : 0 );
}

int iexamine::get_plant_water( const item &seed )
{
    return static_cast<int>( seed.get_var( "seed_water", 0.0 ) );
}

void iexamine::set_plant_water( item &seed, int water )
{
    seed.set_var( "seed_water", std::max( 0, water ) );
}

int iexamine::get_seed_water_consumption( const item &seed )
{
    if( seed.type && seed.type->seed ) {
        return seed.type->seed->water_consumption;
    }
    return irrigation::DEFAULT_SEED_WATER_CONSUMPTION;
}

time_point iexamine::get_plant_last_water_check( const item &seed )
{
    return time_point::from_turn(
               static_cast<int>( seed.get_var( "seed_last_water_check", 0.0 ) ) );
}

void iexamine::set_plant_last_water_check( item &seed, const time_point &turn )
{
    seed.set_var( "seed_last_water_check", to_turn<int>( turn ) );
}

int iexamine::get_plant_effective_growth_turns( const item &seed )
{
    return static_cast<int>( seed.get_var( "seed_effective_growth_turns", 0.0 ) );
}

void iexamine::set_plant_effective_growth_turns( item &seed, int turns )
{
    seed.set_var( "seed_effective_growth_turns", std::max( 0, turns ) );
}

void iexamine::set_plant_effective_growth_time( item &seed, time_duration effective,
        float growth_multiplier, float crop_growth_speed,
        const ccb::sim::WorldRuntime *rt )
{
    effective = std::max( 0_seconds, effective );
    set_plant_effective_growth_turns( seed, to_turns<int>( effective ) );
    if( growth_multiplier > 0.0f && crop_growth_speed > 0.0f ) {
        ccb::domains::items::set_birthday( seed,
                                           calendar::now( rt ) - effective / ( growth_multiplier * crop_growth_speed ) );
    }
}

void iexamine::water_plant( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    if( !ccb::internal::iexamine_split::reachable_crop( you, here, examp ) ) {
        return;
    }
    const character_action_guard lifetime( you );
    const auto context = here.get_context_reference();
    const tool_activity_target plot = tool_activity_target::capture( here, here.get_abs( examp ) );
    const furn_t &furn = here.furn( examp ).obj();
    const int max_water = get_plant_max_water( furn );
    if( max_water <= 0 ) {
        you.add_msg_if_player( m_info, _( "This %s cannot hold water." ), furn.name() );
        return;
    }
    item *seed = get_seed_at( here, examp );
    if( !seed ) {
        you.add_msg_if_player( m_info, _( "There is no plant here to water." ) );
        return;
    }
    const item_source original = capture_item_source( you,
        item_location( map_cursor( here, plot.position ), seed ) );
    const int current_water = get_plant_water( *seed );
    if( current_water >= max_water ) {
        you.add_msg_if_player( m_info, _( "The %s is already fully watered." ),
                               ccb::domains::items::get_plant_name( *(seed) ) );
        return;
    }
    const auto usable_water = [&you]( const item & it ) {
        return craft_reservation::usable_by_automation( you.world(), it );
    };
    const itype_id water_type = you.has_charges( itype_water_clean, 1,
        usable_water ) ? itype_water_clean : itype_water;
    if( you.use_charges( water_type, 1, usable_water ).empty() ) {
        if( lifetime ) {
            you.add_msg_if_player( m_info, _( "You have no water to pour." ) );
        }
        return;
    }
    if( !lifetime || !context || !plot.matches( here ) ) {
        return;
    }
    item *watered = resolve_planted_seed( here, original );
    if( !watered ) {
        return;
    }
    if( !watered->has_var( "seed_last_water_check" ) ) {
        set_plant_last_water_check( *watered, calendar::now( you.world() ) );
    }
    set_plant_water( *watered, std::min( max_water,
                                         get_plant_water( *watered ) + irrigation::WATER_PER_POUR ) );
    const itype_id seed_type = watered->typeId();
    const int stage_idx = get_plant_current_stage_idx_from_effective( here,
        here.get_bub( plot.position ) );
    const std::string stage = stage_idx >= 0 ?
                              seed_type->seed->get_growth_stages()[stage_idx].first.str() : "";
    you.add_msg_if_player( m_good, _( "You pour some water on the %s." ),
                           ccb::domains::items::get_plant_name( *( watered ) ) );
    if( you.world() != nullptr && you.world()->events() != nullptr ) {
        you.world()->events()->send<event_type::character_waters_plant>(
            you.getID(), plot.position.raw(), seed_type, plot.furniture, irrigation::WATER_PER_POUR );
    }
    if( !lifetime || !context || !plot.matches( here ) ) {
        return;
    }
    item *current = resolve_planted_seed( here, original );
    if( current && current->typeId() == seed_type ) {
        run_plant_lifecycle_event( "water", you, here, here.get_bub( plot.position ), *current,
        stage, stage, {},
        { { "water_added", static_cast<double>( irrigation::WATER_PER_POUR ) } } );
    }
}

bool iexamine::can_water_plant( Character &you, const tripoint_bub_ms &examp )
{
    map &here = target_map( you );
    const furn_t &furn = here.furn( examp ).obj();
    const int max_water = get_plant_max_water( furn );
    if( max_water <= 0 ) {
        return false;
    }

    item *seed = get_seed_at( here, examp );
    if( seed == nullptr ) {
        return false;
    }

    if( get_plant_water( *seed ) >= max_water ) {
        return false;
    }

    const auto usable_water = [&you]( const item & it ) {
        return craft_reservation::usable_by_automation( you.world(), it );
    };
    return you.has_charges( itype_water_clean, 1, usable_water ) ||
           you.has_charges( itype_water, 1, usable_water );
}

int iexamine::rain_water_for_weather( const weather_type_id &weather )
{
    if( !weather->rains || weather->precip == precip_class::none ) {
        return 0;
    }

    switch( weather->precip ) {
        case precip_class::very_light:
            return irrigation::RAIN_WATER_VERY_LIGHT;
        case precip_class::light:
            return irrigation::RAIN_WATER_LIGHT;
        case precip_class::heavy:
            return irrigation::RAIN_WATER_HEAVY;
        default:
            return 0;
    }
}

std::string iexamine::plant_water_description( map &here, const tripoint_bub_ms &p )
{
    const furn_t &furn = here.furn( p ).obj();
    const int max_water = get_plant_max_water( furn );
    if( max_water <= 0 ) {
        return std::string();
    }

    item *seed = get_seed_at( here, p );
    if( seed != nullptr ) {
        // Defensive sync: make sure displayed water/age matches the authoritative
        // effective growth time before any UI reads it.
        ccb::domains::maps::grow_plant( here,  p );
        const int current_water = get_plant_water( *seed );
        const int base_consumption = get_seed_water_consumption( *seed );
        const float consumption_mult = get_plant_water_consumption_multiplier( furn );
        const float crop_water_consumption = ::options_manager::get_option<float>(
                here.world() != nullptr ? here.world()->options() : nullptr,
                "CROP_WATER_CONSUMPTION" );
        const int consumption = std::max( 1,
                                          static_cast<int>( base_consumption * consumption_mult *
                                                  crop_water_consumption ) );
        std::string desc = string_format(
                               _( "Water: <color_cyan>%d</color>/<color_cyan>%d</color>\n"
                                  "Daily consumption: <color_cyan>%d</color>\n"
                                  "%s" ),
                               current_water, max_water, consumption,
                               plant_age_description( *seed, furn.plant->growth_multiplier,
                                       calendar::now( here.world() ) ).c_str() );
        if( current_water >= consumption ) {
            desc += string_format( _( "\n<color_green>Moisture sufficient for accelerated growth.</color>" ) );
        } else if( current_water > 0 ) {
            desc += string_format( _( "\n<color_yellow>Moisture low; growth is normal.</color>" ) );
        } else {
            desc += string_format( _( "\n<color_red>Dry; growth is normal.</color>" ) );
        }
        if( is_plant_fertilized( *seed ) ) {
            desc += string_format( _( "\n<color_green>Fertilized.</color>" ) );
        } else {
            desc += string_format( _( "\n<color_light_gray>Not fertilized.</color>" ) );
        }
        return desc;
    }

    return string_format( _( "Empty planter.  Water capacity: <color_cyan>%d</color>." ),
                          max_water );
}

int iexamine::get_plant_current_stage_idx( const map &here, const tripoint_bub_ms &p,
        const std::vector<std::pair<flag_id, time_duration>> &growth_stages )
{
    for( int i = 0; i < static_cast<int>( growth_stages.size() ); ++i ) {
        if( here.has_flag_furn( growth_stages[i].first.str(), p ) ) {
            return i;
        }
    }
    return -1;
}

int iexamine::get_plant_mature_stage_idx( const islot_seed &seed_data )
{
    return seed_data.get_mature_stage_idx();
}

int iexamine::get_plant_harvest_stage_idx( const islot_seed &seed_data )
{
    return seed_data.get_harvest_stage_idx();
}

int iexamine::get_plant_overgrown_stage_idx( const islot_seed &seed_data )
{
    return seed_data.get_overgrown_stage_idx();
}

time_duration iexamine::get_plant_stage_threshold( const islot_seed &seed_data, int stage_idx )
{
    if( stage_idx <= 0 ) {
        return 0_seconds;
    }
    const std::vector<time_duration> &thresholds = seed_data.get_cumulative_stage_thresholds();
    const int idx = stage_idx - 1;
    if( idx < static_cast<int>( thresholds.size() ) ) {
        return thresholds[idx];
    }
    return thresholds.empty() ? 0_seconds : thresholds.back();
}

time_duration iexamine::get_plant_effective_growth_time( const item &seed, float growth_multiplier,
        const time_point &now )
{
    if( seed.has_var( "seed_effective_growth_turns" ) ) {
        return time_duration::from_turns( get_plant_effective_growth_turns( seed ) );
    }
    return ccb::domains::items::age( seed, now ) * growth_multiplier;
}

std::string iexamine::plant_age_description( const item &seed, float growth_multiplier,
        const time_point &now )
{
    time_duration effective_age;
    if( seed.has_var( "seed_effective_growth_turns" ) ) {
        // Effective growth time is stored in base growth units.  Divide by the
        // furniture's growth multiplier to show an equivalent "default-speed" age
        // that matches the growth stage computed from seed_effective_growth_turns.
        effective_age = get_plant_effective_growth_time( seed, growth_multiplier, now ) /
                        growth_multiplier;
    } else {
        // Old saves: show real age as a fallback.
        effective_age = ccb::domains::items::age( seed, now );
    }
    return string_format( _( "Effective age: <color_cyan>%s</color>" ),
                          to_string( seed.runtime_state().world, effective_age ) );
}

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
    // Effective growth time is the authoritative progress measure; furniture is
    // just its visual representation. Callers should synchronize with grow_plant()
    // before querying if they need the latest visual stage.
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
    // Effective growth time is the authoritative progress measure; furniture is
    // just its visual representation. Callers should synchronize with grow_plant()
    // before querying if they need the latest visual stage.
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
    const std::vector<std::pair<flag_id, time_duration>> &growth_stages =
        seed->type->seed->get_growth_stages();
    const int overgrown_stage_idx = get_plant_overgrown_stage_idx( *seed->type->seed );
    if( overgrown_stage_idx < 0 ) {
        return false;
    }
    // Overgrowth is a visible furniture stage.  When CROP_OVERGROWN_ENABLED is false
    // grow_plant clamps the furniture at mature, so this check must reflect the
    // actual furniture rather than the unclamped effective growth time.
    const int current_stage_idx = get_plant_current_stage_idx( here, p, growth_stages );
    return current_stage_idx >= overgrown_stage_idx;
}

void iexamine::run_plant_eocs(
    const std::vector<effect_on_condition_id> &,
    Character &,
    map &,
    const tripoint_bub_ms &,
    const item &,
    const std::string &,
    const std::string &,
    const std::map<std::string, std::string> &,
    const std::map<std::string, double> & )
{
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
    using eoc_collection = std::vector<effect_on_condition_id>;
    const auto select_eocs = [phase]( const auto & source ) -> const eoc_collection * {
        if( phase == "plant" )
        {
            return &source.eoc_on_plant;
        }
        if( phase == "grow" )
        {
            return &source.eoc_on_grow;
        }
        if( phase == "mature" )
        {
            return &source.eoc_on_mature;
        }
        if( phase == "overgrow" )
        {
            return &source.eoc_on_overgrow;
        }
        if( phase == "harvest" )
        {
            return &source.eoc_on_harvest;
        }
        if( phase == "fertilize" )
        {
            return &source.eoc_on_fertilize;
        }
        if( phase == "water" )
        {
            return &source.eoc_on_water;
        }
        return nullptr;
    };
    if( !seed.type->seed ) {
        debugmsg( "plant lifecycle event '%s' has no seed data", phase );
        return;
    }
    const std::vector<effect_on_condition_id> *seed_eocs =
        select_eocs( *seed.type->seed );
    if( seed_eocs == nullptr ) {
        debugmsg( "unknown plant lifecycle phase '%s'", phase );
        return;
    }
    const character_action_guard lifetime( alpha );
    const auto context = here.get_context_reference();
    if( !lifetime || !context ) {
        return;
    }
    // Lifecycle handlers can erase the plant and actor. All payload and hook
    // selection belongs to this phase, not references into the mutable map.
    const item snapshot = seed;
    const eoc_collection seed_hooks = *seed_eocs;
    const furn_t &furniture = source_furniture ? source_furniture->obj() :
                              here.furn( plant_pos ).obj();
    const eoc_collection furniture_hooks = furniture.plant ?
                                           *select_eocs( *furniture.plant ) : eoc_collection{};
    auto strings = string_context;
    strings["furniture_id"] = furniture.id.str();
    const std::string seed_id = snapshot.typeId().str();
    const int effective_growth_turns = get_plant_effective_growth_turns( snapshot );
    const int water = get_plant_water( snapshot );
    run_plant_eocs( furniture_hooks, alpha, here, plant_pos,
                    snapshot, old_stage, new_stage, strings, num_context );
    if( !lifetime || !context ) {
        return;
    }
    run_plant_eocs( seed_hooks, alpha, here, plant_pos, snapshot,
                    old_stage, new_stage, strings, num_context );
    if( !lifetime || !context ) {
        return;
    }
    ccb::sim::scripting::domain_script_port( here.world() ).invoke_plant_lifecycle_handlers(
                phase, alpha, here, ccb::sim::scripting::to_domain_point3( plant_pos ), seed_id, old_stage,
                new_stage,
                effective_growth_turns, water, strings, num_context );
}
