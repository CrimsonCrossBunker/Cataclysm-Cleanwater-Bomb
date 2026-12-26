#include "activities/activity_actor.h"
#include "activities/actor_defs_common.h"
#include "activities/actor_defs_tools_medical.h"
#include "activities/actor_defs_zone_multi.h"

#include <cmath>
#include <cstddef>
#include <list>
#include <stdexcept>

#include "domains/character/character_action_guard.h"
#include "domains/character/character_id.h"
#include "sim/prompts/item_prompt_port.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/crafting/crafting.h"
#include "domains/systems/debug.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_group.h"
#include "domains/systems/json.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/systems/options.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/crafting/farming.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/map/submap.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"

static const item_group_id
Item_spawn_data_SUS_trash_forest_no_manmade( "SUS_trash_forest_no_manmade" );
static const item_group_id Item_spawn_data_forage_autumn( "forage_autumn" );
static const item_group_id Item_spawn_data_forage_spring( "forage_spring" );
static const item_group_id Item_spawn_data_forage_summer( "forage_summer" );
static const item_group_id Item_spawn_data_forage_winter( "forage_winter" );
static const skill_id skill_survival( "survival" );

namespace
{
map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}

// Delayed plant work owns its actor and absolute plot, never whichever
// avatar currently views the map.
bool validate_crop_target( player_activity &act, Character &who,
                           const tripoint_abs_ms &position, character_id &owner,
                           std::optional<tool_activity_target> &target )
{
    map &here = target_map( who );
    const bool client_mode = who.world() != nullptr && who.world()->mp_hooks() != nullptr &&
                             who.world()->mp_hooks()->is_client_mode( *who.world() );
    if( client_mode || who.is_dead_state() || !here.inbounds( position ) ||
        position.z() != who.pos_abs().z() || rl_dist( who.pos_abs(), position ) > 1 ) {
        act.set_to_null();
        return false;
    }
    // Legacy saves had no owner/surface record. Bind once after checking reach.
    if( !target ) {
        owner = who.getID();
        target = tool_activity_target::capture( here, position );
    }
    if( owner != who.getID() || target->position != position || !target->matches( here ) ) {
        act.set_to_null();
        return false;
    }
    act.set_execution( activity_execution::authoritative );
    return true;
}
} // namespace

fertilize_plant_activity_actor::fertilize_plant_activity_actor(
    time_duration initial_moves, const map &here, const tripoint_bub_ms &position,
    itype_id fertilizer ) :
    initial_moves( initial_moves ), plant_position( here.get_abs( position ) ),
    fertilizer( fertilizer )
{
}

bool fertilize_plant_activity_actor::continue_work( player_activity &act, Character &who )
{
    const bool capture_seed = !target;
    if( !validate_crop_target( act, who, plant_position, operator_id, target ) ) {
        return false;
    }
    map &here = target_map( who );
    const tripoint_bub_ms position = here.get_bub( plant_position );
    if( !fertilizer.is_valid() || !fertilizer->has_flag( flag_FERTILIZER ) ) {
        act.set_to_null();
        return false;
    }
    if( here.ter( position )->terrain_growth ) {
        return true;
    }
    if( capture_seed ) {
        if( item *seed = iexamine::get_seed_at( here, position ) ) {
            seed_source = capture_item_source( who, item_location( map_cursor( here, plant_position ),
                                               seed ) );
        }
    }
    if( !seed_source || seed_source->position != plant_position ||
        !resolve_planted_seed( here, *seed_source ) ) {
        act.set_to_null();
        return false;
    }
    return true;
}

void fertilize_plant_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = to_moves<int>( initial_moves );
    act.moves_left = act.moves_total;
    continue_work( act, who );
}

void fertilize_plant_activity_actor::do_turn( player_activity &act, Character &who )
{
    continue_work( act, who );
}

namespace
{
// Fertilizer reduces the remaining distance to mature by a base percentage plus a
// survival-skill bonus, scaled by the fertilizer's quality, with a hard cap.
constexpr double fertilizer_base_reduction = 0.20;
constexpr double fertilizer_survival_bonus = 0.05;
constexpr double fertilizer_max_reduction = 0.50;

void fertilize_terrain_growth_tile( map &here, Character &who, const ter_t &terrain,
                                    const tripoint_bub_ms &plant_position, const itype_id &fertilizer,
                                    const tool_activity_target &expected,
                                    const character_action_guard &lifetime,
                                    const safe_reference<map> &context )
{
    const float crop_growth_speed = ::options_manager::get_option<float>(
                                        who.world() != nullptr ? who.world()->options() : nullptr,
                                        "CROP_GROWTH_SPEED" );
    const double survival_level = who.get_skill_level( skill_survival );
    const double fertilizer_quality = fertilizer->fertilizer_quality;
    const double reduction_pct = std::min(
                                     ( fertilizer_base_reduction + fertilizer_survival_bonus * survival_level ) *
                                     fertilizer_quality,
                                     fertilizer_max_reduction );
    const time_duration effective_reduction = terrain.terrain_growth->growth_time * reduction_pct;
    const time_duration real_reduction = terrain.terrain_growth->growth_multiplier > 0.0f &&
                                         crop_growth_speed > 0.0f ?
                                         effective_reduction /
                                         ( terrain.terrain_growth->growth_multiplier * crop_growth_speed ) :
                                         0_seconds;

    const auto usable_fertilizer = [&who]( const item & it ) {
        return craft_reservation::usable_by_automation( who.world(), it );
    };
    std::list<item> planted = fertilizer->count_by_charges()
                              ? who.use_charges( fertilizer, 1, usable_fertilizer )
                              : who.use_amount( fertilizer, 1, usable_fertilizer );
    if( planted.empty() || !lifetime || !context || !expected.matches( here ) ) {
        return;
    }

    terrain_growth_state growth_state;
    growth_state.fertilized_at = calendar::now( who.world() ) - real_reduction;
    ccb::domains::maps::set_terrain_growth( here, plant_position, growth_state );
    //~ %1$s: plant name, %2$s: fertilizer name
    who.add_msg_if_player( m_info, _( "You fertilize the %1s with the %2s." ), terrain.name(),
                           planted.front().tname() );
}

void notify_fertilized_plant( map &here, Character &who, const tool_activity_target &expected,
                              const item_source &original_seed, const itype_id &fertilizer,
                              const time_duration &reduction,
                              const character_action_guard &lifetime,
                              const safe_reference<map> &context )
{
    ccb::domains::maps::grow_plant( here, here.get_bub( expected.position ), &who );
    if( !lifetime || !context ) {
        return;
    }
    const item *fertilized_seed = resolve_planted_seed( here, original_seed );
    if( !fertilized_seed ) {
        return;
    }
    const tripoint_bub_ms fertilized_position = here.get_bub( expected.position );
    const furn_str_id furniture = here.furn( fertilized_position ).id();
    const itype_id seed_id = fertilized_seed->typeId();
    const int stage_idx = iexamine::get_plant_current_stage_idx_from_effective( here,
                          fertilized_position );
    const std::string stage = stage_idx >= 0 ?
                              fertilized_seed->type->seed->get_growth_stages()[stage_idx].first.str() : "";
    if( here.world() != nullptr && here.world()->events() != nullptr ) {
        here.world()->events()->send<event_type::character_fertilizes_plant>(
            who.getID(), expected.position.raw(), seed_id, furniture,
            fertilizer, to_turns<int>( reduction ) );
    }
    if( !lifetime || !context ) {
        return;
    }
    item *current = resolve_planted_seed( here, original_seed );
    const tripoint_bub_ms current_position = here.get_bub( expected.position );
    if( current && current->typeId() == seed_id && here.furn( current_position ).id() == furniture ) {
        iexamine::run_plant_lifecycle_event(
            "fertilize", who, here, current_position, *current, stage, stage,
        { { "fertilizer_id", fertilizer.str() } }, {
            { "reduction_turns", static_cast<double>( to_turns<int>( reduction ) ) },
            {
                "actor_is_npc",
                !( who.world() != nullptr &&who.world()->controls() != nullptr ?
                   who.world()->controls()->controlled( who ) : who.has_native_player_control() ) ? 1.0 : 0.0
            }
        } );
    }
}

void fertilize_seeded_plant_tile( map &here, Character &who, const tripoint_bub_ms &plant_position,
                                  const itype_id &fertilizer, const tool_activity_target &expected,
                                  const std::optional<item_source> &original_seed,
                                  const character_action_guard &lifetime,
                                  const safe_reference<map> &context )
{
    map_stack items = here.i_at( plant_position );
    const map_stack::iterator seed = std::find_if( items.begin(), items.end(), []( const item & it ) {
        return it.is_seed() && !it.has_var( "crop_relay_waiting" );
    } );
    if( seed == items.end() ) {
        return;
    }

    const float growth_multiplier = here.furn( plant_position )->plant->growth_multiplier;
    const int mature_stage_idx = iexamine::get_plant_mature_stage_idx( *seed->type->seed );
    if( mature_stage_idx < 0 ) {
        who.add_msg_if_player( m_info, _( "The %s is too mature to benefit from fertilizer." ),
                               ccb::domains::items::get_plant_name( *( seed ) ) );
        return;
    }
    const time_duration mature_threshold = iexamine::get_plant_stage_threshold( *seed->type->seed,
                                           mature_stage_idx );
    const float crop_growth_speed = ::options_manager::get_option<float>(
                                        who.world() != nullptr ? who.world()->options() : nullptr,
                                        "CROP_GROWTH_SPEED" );
    const time_duration current_effective = iexamine::get_plant_effective_growth_time( *seed,
                                            growth_multiplier, calendar::now( who.world() ) );
    const time_duration distance_to_mature = mature_threshold - current_effective;
    if( distance_to_mature <= 0_seconds ) {
        who.add_msg_if_player( m_info, _( "The %s is too mature to benefit from fertilizer." ),
                               ccb::domains::items::get_plant_name( *( seed ) ) );
        return;
    }

    const auto usable_fertilizer = [&who]( const item & it ) {
        return craft_reservation::usable_by_automation( who.world(), it );
    };
    const bool available = fertilizer->count_by_charges()
                           ? who.has_charges( fertilizer, 1, usable_fertilizer )
                           : who.has_amount( fertilizer, 1, false, usable_fertilizer );
    if( !available ) {
        who.add_msg_if_player( m_info, _( "You no longer have any available %s." ),
                               fertilizer->nname( 1 ) );
        return;
    }

    std::list<item> planted = fertilizer->count_by_charges()
                              ? who.use_charges( fertilizer, 1, usable_fertilizer )
                              : who.use_amount( fertilizer, 1, usable_fertilizer );
    if( planted.empty() ) {
        debugmsg( "Failed to consume fertilizer %s", fertilizer.c_str() );
        return;
    }
    if( !lifetime || !context || !expected.matches( here ) || !original_seed ) {
        return;
    }
    item *spent_seed = resolve_planted_seed( here, *original_seed );
    if( !spent_seed ) {
        return;
    }

    const double survival_level = who.get_skill_level( skill_survival );
    const double fertilizer_quality = fertilizer->fertilizer_quality;
    const double reduction_pct = std::min(
                                     ( fertilizer_base_reduction + fertilizer_survival_bonus * survival_level ) *
                                     fertilizer_quality,
                                     fertilizer_max_reduction );
    const time_duration reduction = distance_to_mature * reduction_pct;
    const time_duration new_effective = current_effective + reduction;

    iexamine::set_plant_fertilized( *spent_seed, true );
    iexamine::set_plant_effective_growth_time( *spent_seed, new_effective, growth_multiplier,
            crop_growth_speed, who.world() );

    const std::string plant_name = ccb::domains::items::get_plant_name( *( spent_seed ) );
    //~ %1$s: plant name, %2$s: fertilizer name
    who.add_msg_if_player( m_info, _( "You fertilize the %1$s with the %2$s." ),
                           plant_name, planted.front().tname() );
    notify_fertilized_plant( here, who, expected, *original_seed, fertilizer, reduction,
                             lifetime, context );
}
} // namespace

void fertilize_plant_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    map &here = target_map( who );
    const auto context = here.get_context_reference();
    const character_action_guard lifetime( who );
    const std::uint64_t generation = act.identity_generation();
    tool_activity_target expected = *target;
    const std::optional<item_source> original_seed = seed_source;
    const tripoint_bub_ms plant_position = here.get_bub( this->plant_position );
    const itype_id fertilizer = this->fertilizer;
    if( original_seed ) {
        const item *seed = resolve_planted_seed( here, *original_seed );
        if( seed && seed->type->seed->climate && seed->type->seed->get_harvest_stage_idx() > 0 ) {
            ccb::domains::maps::grow_plant( here, plant_position, &who, true );
            if( !lifetime || !context || act.identity_generation() != generation ) {
                return;
            }
            if( !resolve_planted_seed( here, *original_seed ) ) {
                act.set_to_null();
                return;
            }
            expected = tool_activity_target::capture( here, here.get_abs( plant_position ) );
        }
    }
    const ret_val<void> eligible = multi_farm_activity_actor::can_fertilize( who, plant_position );
    if( !lifetime || !context || act.identity_generation() != generation ) {
        return;
    }
    if( !eligible.success() || !expected.matches( here ) ||
        expected.position.z() != who.pos_abs().z() || rl_dist( who.pos_abs(), expected.position ) > 1 ||
        ( original_seed && !resolve_planted_seed( here, *original_seed ) ) ) {
        act.set_to_null();
        return;
    }
    // Later growth and event callbacks can assign a new activity; never clear it.
    act.set_to_null();
    const ter_t &terrain = here.ter( plant_position ).obj();
    if( terrain.terrain_growth ) {
        fertilize_terrain_growth_tile( here, who, terrain, plant_position, fertilizer,
                                       expected, lifetime, context );
        return;
    }
    fertilize_seeded_plant_tile( here, who, plant_position, fertilizer, expected,
                                 original_seed, lifetime, context );
}

void fertilize_plant_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "position_abs", plant_position );
    jsout.member( "initial_moves", initial_moves );
    jsout.member( "fertilizer", fertilizer );
    jsout.member( "operator_id", operator_id );
    jsout.member( "target", target );
    jsout.member( "seed_source", seed_source );
    jsout.end_object();
}

std::unique_ptr<activity_actor> fertilize_plant_activity_actor::deserialize( JsonValue &jsin )
{
    fertilize_plant_activity_actor actor;
    JsonObject data = jsin.get_object();
    if( data.has_member( "position_abs" ) ) {
        data.read( "position_abs", actor.plant_position );
    } else {
        tripoint_bub_ms legacy;
        data.read( "plant_position", legacy );
        if( jsin.world() == nullptr ) {
            throw std::logic_error( "fertilize_plant_activity_actor::deserialize legacy position without WorldRuntime" );
        }
        actor.plant_position = jsin.world()->current_map().get_abs( legacy );
    }
    data.read( "initial_moves", actor.initial_moves );
    data.read( "fertilizer", actor.fertilizer );
    data.read( "operator_id", actor.operator_id );
    data.read( "target", actor.target );
    data.read( "seed_source", actor.seed_source );
    return actor.clone();
}

std::optional<itype_id> multi_farm_activity_actor::query_fertilizer( Character &you )
{
    std::vector<item_location> f_inv = ccb::domains::character::cache_get_items_with( you,
                                       flag_FERTILIZER );
    if( f_inv.empty() ) {
        ccb::sim::messages::push( you.world(),  m_info, _( "You have no fertilizer." ) );
        return std::nullopt;
    }

    std::vector<itype_id> f_types;
    std::vector<std::string> f_names;
    for( const item_location &f : f_inv ) {
        if( std::find( f_types.begin(), f_types.end(), f->typeId() ) == f_types.end() ) {
            f_types.push_back( f->typeId() );
            f_names.push_back( f->tname() );
        }
    }

    // Choose fertilizer from list
    int f_index = 0;
    if( f_types.size() > 1 ) {
        std::vector<ccb::sim::prompts::PromptMenuOption> options;
        options.reserve( f_names.size() );
        for( std::size_t i = 0; i < f_names.size(); ++i ) {
            options.push_back( {
                static_cast<int>( i ), f_types[i].str(), f_names[i], true, -1, {}, {}
            } );
        }
        f_index = ccb::sim::prompts::choose_item_menu(
                      "p2_farming_forage::choose_fertilizer",
                      _( "Use which fertilizer?" ), options, true );
    }
    if( f_index < 0 || static_cast<std::size_t>( f_index ) >= f_types.size() ) {
        return std::nullopt;
    }

    return f_types[f_index];

}

ret_val<void> multi_farm_activity_actor::can_fertilize( Character &you,
        const tripoint_bub_ms &tile )
{
    map &here = target_map( you );
    const auto context = here.get_context_reference();
    const character_action_guard lifetime( you );
    if( !here.inbounds( tile ) ) {
        return ret_val<void>::make_failure( _( "Tile is outside the loaded map" ) );
    }
    // Synchronize terrain growth before deciding whether an existing terrain
    // growth state means the tile is still waiting on fertilizer.
    ccb::domains::maps::grow_terrain_plant( here,  tile );

    const ter_t &terrain = here.ter( tile ).obj();
    if( terrain.terrain_growth ) {
        if( ccb::domains::maps::get_terrain_growth( here,  tile ) != nullptr ) {
            return ret_val<void>::make_failure( _( "The %s has already been fertilized." ),
                                                terrain.name() );
        }
        if( !terrain.terrain_growth->fertilize_seasons.empty() &&
            terrain.terrain_growth->fertilize_seasons.count( season_of_year( you.world(),
                    calendar::now( you.world() ) ) ) == 0 ) {
            return ret_val<void>::make_failure(
                       _( "The %s can only be fertilized in the correct season." ), terrain.name() );
        }
        return ret_val<void>::make_success();
    }
    if( !here.has_flag_furn( ter_furn_flag::TFLAG_PLANT, tile ) ) {
        return ret_val<void>::make_failure( _( "Tile isn't a plant" ) );
    }

    // Synchronize furniture flag with effective growth time before deciding
    // whether the plant can still benefit from fertilizer.
    ccb::domains::maps::grow_plant( here,  tile, &you );
    if( !lifetime || !context || !here.has_flag_furn( ter_furn_flag::TFLAG_PLANT, tile ) ) {
        return ret_val<void>::make_failure( _( "The plant is no longer available." ) );
    }

    // Authoritative check based on effective growth time: mature, harvestable,
    // or overgrown plants cannot benefit from fertilizer.
    if( iexamine::is_plant_mature( here, tile ) ||
        iexamine::is_plant_harvestable( here, tile ) ||
        iexamine::is_plant_overgrown( here, tile ) ) {
        return ret_val<void>::make_failure( _( "Tile is too mature to fertilize" ) );
    }

    // A plant can only benefit from fertilizer once.
    map_stack items = here.i_at( tile );
    const map_stack::iterator seed = std::find_if( items.begin(), items.end(),
    []( const item & it ) {
        return it.is_seed() && !it.has_var( "crop_relay_waiting" );
    } );
    if( seed == items.end() || !here.furn( tile )->plant ) {
        return ret_val<void>::make_failure( _( "The plant is no longer available." ) );
    }
    if( iexamine::is_plant_fertilized( *seed ) ) {
        return ret_val<void>::make_failure( _( "This plant has already been fertilized." ) );
    }

    return ret_val<void>::make_success();
}

std::unique_ptr<activity_actor> multi_farm_activity_actor::deserialize( JsonValue &jsin )
{
    multi_farm_activity_actor actor;
    actor.read_context( jsin.get_object() );
    return actor.clone();
}

bool forage_activity_actor::continue_work( player_activity &act, Character &who )
{
    if( !target ) {
        target = act.placement; // Old activities already saved absolute placement.
    }
    if( !validate_crop_target( act, who, *target, operator_id, surface ) ) {
        return false;
    }
    map &here = target_map( who );
    const int current_season = static_cast<int>( season_of_year( who.world(),
                               calendar::now( who.world() ) ) );
    if( who.is_mounted() ||
        !here.ter( here.get_bub( *target ) )->has_examine( iexamine::shrub_wildveggies ) ||
        ( season >= 0 && current_season != season ) ) {
        act.set_to_null();
        return false;
    }
    season = current_season;
    return true;
}

void forage_activity_actor::start( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    act.placement = *target;
    // Duration is derived only on the authority from the native skill/perception formula.
    moves = 100000 / ( 2 * who.get_skill_level( skill_survival ) + 5 );
    moves /= ccb::sim::random::range( who.world(),  std::max( 4, who.get_per() ),
                                      4 + who.get_per() * 2 );
    act.moves_total = moves;
    act.moves_left = moves;
    act.auto_resume = true;
}

void forage_activity_actor::do_turn( player_activity &act, Character &who )
{
    continue_work( act, who );
}

void forage_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    map &here = target_map( who );
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms position = *target;
    const tripoint_abs_ms origin = who.pos_abs();
    const season_type foraging_season = static_cast<season_type>( season );
    act.set_to_null();
    const std::uint64_t generation = who.mind().activity.identity_generation();
    const tripoint_bub_ms bush = here.get_bub( position );
    here.ter_set( bush, ccb::domains::maps::get_ter_transforms_into( here,  bush ) );
    const ter_id depleted = here.ter( bush );
    const int veggy_chance = ccb::sim::random::range( who.world(),  1, 100 );
    item_group_id group;
    switch( foraging_season ) {
        case SPRING:
            group = Item_spawn_data_forage_spring;
            break;
        case SUMMER:
            group = Item_spawn_data_forage_summer;
            break;
        case AUTUMN:
            group = Item_spawn_data_forage_autumn;
            break;
        case WINTER:
            group = Item_spawn_data_forage_winter;
            break;
        default:
            return;
    }
    std::vector<item> generated;
    if( veggy_chance < round( who.get_skill_level( skill_survival ) * 3 + who.get_per() - 2 ) ) {
        for( item &value : item_group::items_from( group, calendar::now( who.world() ),
                spawn_flags::use_spawn_rate, who.world() ) ) {
            // Roll hidden properties once per new stack, without poisoning an
            // older stack already on the player's tile when the yields merge.
            const bool merged = value.count_by_charges() &&
            std::any_of( generated.begin(), generated.end(), [&]( item & other ) {
                return ccb::domains::items::merge_charges( other,  value );
            } );
            if( !merged ) {
                generated.push_back( std::move( value ) );
            }
        }
        for( item &value : generated ) {
            if( value.has_flag( flag_FORAGE_POISON ) && ccb::sim::random::chance( who.world(),  10 ) ) {
                value.set_flag( flag_HIDDEN_POISON );
                value.poison = ccb::sim::random::range( who.world(),  2, 7 );
            } else if( value.has_flag( flag_FORAGE_HALLU ) && ccb::sim::random::chance( who.world(),  10 ) ) {
                value.set_flag( flag_HIDDEN_HALLU );
            }
        }
    }
    if( ccb::sim::random::chance( who.world(),  10 ) ) {
        for( item &value : item_group::items_from( Item_spawn_data_SUS_trash_forest_no_manmade,
                calendar::now( who.world() ), spawn_flags::use_spawn_rate, who.world() ) ) {
            generated.push_back( std::move( value ) );
        }
    }
    std::vector<item_location> products;
    for( item &value : generated ) {
        item &stored = ccb::domains::maps::add_item_unprocessed( here,  here.get_bub( origin ),
                       std::move( value ) );
        if( !stored.is_null() ) {
            products.emplace_back( map_cursor( here, origin ), &stored );
        }
    }
    if( products.empty() ) {
        who.add_msg_if_player( _( "You didn't find anything." ) );
        who.add_msg_if_npc( _( "<npcname> didn't find anything." ) );
    }
    for( const item_location &product : products ) {
        if( !lifetime || !context || who.pos_abs() != origin ||
            who.mind().activity.identity_generation() != generation ) {
            return;
        }
        if( product && product.pos_abs() == origin ) {
            const std::string name = product->display_name();
            ccb::domains::maps::settle_item_on_ground( here,  here.get_bub( origin ), product, &who );
            if( !lifetime || !context ) {
                return;
            }
            who.add_msg_if_player( m_good, _( "You found: %s!" ), name );
            who.add_msg_if_npc( m_good, _( "<npcname> found: %s!" ), name );
        }
    }
    if( !lifetime || !context || who.pos_abs() != origin ||
        who.mind().activity.identity_generation() != generation ) {
        return;
    }
    iexamine::practice_survival_while_foraging( who );
    if( lifetime && context && who.pos_abs() == origin &&
        who.mind().activity.identity_generation() == generation && here.ter( bush ) == depleted ) {
        ccb::domains::maps::maybe_trigger_trap( here,  bush, who, true );
    }
}

void forage_activity_actor::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "moves", moves );
    out.member( "target", target );
    out.member( "operator_id", operator_id );
    out.member( "surface", surface );
    out.member( "season", season );
    out.end_object();
}

std::unique_ptr<activity_actor> forage_activity_actor::deserialize( JsonValue &input )
{
    forage_activity_actor actor;
    JsonObject data = input.get_object();
    data.read( "moves", actor.moves );
    data.read( "target", actor.target );
    data.read( "operator_id", actor.operator_id );
    data.read( "surface", actor.surface );
    data.read( "season", actor.season );
    return actor.clone();
}

