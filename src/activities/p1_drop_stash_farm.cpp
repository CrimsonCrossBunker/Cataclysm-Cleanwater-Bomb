#include "activities/activity_actor.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "activities/tool_activity_target.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <list>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "activities/activity_actor_definitions.h"
#include "activities/activity_helpers.h"
#include "activities/activity_item_handling.h"
#include "activities/activity_liquid_handling.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/charcoal_kiln.h"
#include "domains/crafting/smoking_rack.h"
#include "domains/character/character_id.h"
#include "domains/items/contents_change_handler.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_command.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/crafting/farming.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/items/game_inventory.h"
#include "domains/items/harvest.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_consumption.h"
#include "domains/items/item_location.h"
#include "domains/items/item_repair.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "domains/systems/json.h"
#include "domains/systems/magic.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/worldgen/omdata.h"
#include "domains/worldgen/overmap.h"
#include "activities/player_activity.h"
#include "domains/character/player_control.h"
#include "domains/systems/safecracking.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_world_ops.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/character/character.h"

static const efftype_id effect_pet( "pet" );
static const furn_str_id furn_f_plant_seed( "f_plant_seed" );
static const quality_id qual_CUT( "CUT" );
static const skill_id skill_survival( "survival" );
static const ter_str_id ter_t_greenhouse( "t_greenhouse" );
static const ter_str_id ter_t_greenhouse_tilled( "t_greenhouse_tilled" );

namespace
{

map &target_map( const Creature &who )
{
    if( who.world() == nullptr ) {
        throw std::logic_error( "Activity character has no bound WorldRuntime" );
    }
    return who.world()->current_map();
}

} // namespace

// TODO: Display costs in the multidrop menu
static void debug_drop_list( const ccb::sim::WorldRuntime *const world,
                             const std::vector<drop_or_stash_item_info> &items )
{
    if( !debug_mode ) {
        return;
    }

    std::string res( "Items ordered to drop:\n" );
    for( const drop_or_stash_item_info &it : items ) {
        const item_location &loc = it.loc();
        if( !loc ) {
            // some items could have been destroyed by e.g. monster attack
            continue;
        }
        res += string_format( "Drop %d %s\n", it.count(), loc->display_name( it.count() ) );
    }
    ccb::sim::messages::push( world, m_debug, "%s", res );
}

static bool is_bulk_unload( const item_location &lhs, const item_location &rhs )
{
    if( lhs.where() == item_location::type::container &&
        rhs.where() == item_location::type::container && lhs.parent_item() == rhs.parent_item() ) {
        return true;
    }
    return false;
}

// Return a list of items to be dropped by the given item-dropping activity in the current turn.
static std::list<item> obtain_activity_items( std::vector<drop_or_stash_item_info> &items,
        contents_change_handler &handler, Character &who, bool &bulk_unload )
{
    std::list<item> res;

    debug_drop_list( who.world(), items );

    auto it = items.begin();
    for( ; it != items.end(); ++it ) {
        item_location loc = it->loc();
        if( !loc ) {
            // some items could have been destroyed by e.g. monster attack
            continue;
        }

        int consumed_moves;
        if( !bulk_unload ) {
            // Cost to take an item from a container or map
            consumed_moves = loc.obtain_cost( who, it->count() );
        } else {
            // Pure cost to handling item excluding overhead.
            consumed_moves = std::max( ccb::domains::character::item_handling_cost( who,  *loc, true, 0,
                                       it->count(), true ), 1 );
        }
        if( ( who.world() != nullptr && who.world()->controls() != nullptr ?
              who.world()->controls()->controlled( who ) : who.has_native_player_control() ) &&
            who.get_moves() <= 0 && consumed_moves > 0 ) {
            break;
        }

        // Check if next is bulk unload before moving item.
        auto it_next = std::next( it );
        if( it_next != items.end() && it_next->loc() ) {
            bulk_unload = is_bulk_unload( loc, it_next->loc() );
        }

        who.mod_moves( -consumed_moves );

        // If item is inside another (container/pocket), unseal it, and update encumbrance
        if( loc.has_parent() ) {
            // Save parent items to be handled when finishing or canceling activity,
            // in case there are still other items to drop from the same container.
            // This assumes that an item and any of its parents/ancestors are not
            // dropped at the same time.
            handler.unseal_pocket_containing( loc );
        } else {
            // when parent's encumbrance cannot be marked as dirty,
            // mark character's encumbrance as dirty instead (correctness over performance)
            ccb::domains::character::set_check_encumbrance( who,  true );
        }

        // Take off the item or remove it from where it's been
        if( loc.where_recursive() == item_location::type::map ||
            loc.where_recursive() == item_location::type::vehicle ) {
            item copy( *loc );
            if( loc->count_by_charges() && loc->count() > it->count() ) {
                copy.charges -= it->count();
            }
            loc.remove_item();
            res.push_back( copy );
        } else if( who.is_worn( *loc ) ) {
            who.takeoff( loc, &res );
        } else if( loc->count_by_charges() ) {
            res.push_back( ccb::domains::character::reduce_charges( who,  &*loc, it->count() ) );
        } else {
            res.push_back( who.i_rem( &*loc ) );
        }
    }

    // Remove handled items from activity
    items.erase( items.begin(), it );
    return res;
}

void drop_or_stash_item_info::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "loc", _loc );
    jsout.member( "count", _count );
    jsout.end_object();
}

void drop_or_stash_item_info::deserialize( const JsonObject &jsobj )
{
    jsobj.read( "loc", _loc );
    jsobj.read( "count", _count );
}

void drop_activity_actor::do_turn( player_activity &, Character &who )
{
    map &here = target_map( who );
    const tripoint_bub_ms pos = placement + who.pos_bub();
    put_into_vehicle_or_drop( who, item_drop_reason::deliberate,
                              obtain_activity_items( items, handler, who, current_bulk_unload ),
                              &here, pos, force_ground );
    // Cancel activity if items is empty. Otherwise, we modified in place and we will continue
    // to resolve the drop next turn. This is different from the pickup logic which creates
    // a brand new activity every turn and cancels the old activity
    if( items.empty() ) {
        who.cancel_activity();
    }
}

void drop_activity_actor::canceled( player_activity &, Character &who )
{
    handler.handle_by( who );
}

void drop_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "items", items );
    jsout.member( "unhandled_containers", handler );
    jsout.member( "placement", placement );
    jsout.member( "force_ground", force_ground );
    jsout.member( "current_bulk_unload", current_bulk_unload );
    jsout.end_object();
}

std::unique_ptr<activity_actor> drop_activity_actor::deserialize( JsonValue &jsin )
{
    drop_activity_actor actor;

    JsonObject jsobj = jsin.get_object();
    jsobj.read( "items", actor.items );
    jsobj.read( "unhandled_containers", actor.handler );
    jsobj.read( "placement", actor.placement );
    jsobj.read( "force_ground", actor.force_ground );
    jsobj.read( "current_bulk_unload", actor.current_bulk_unload );

    return actor.clone();
}

namespace
{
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

harvest_activity_actor::harvest_activity_actor( const map &here,
        const tripoint_bub_ms &position, bool automatic ) : target( here.get_abs( position ) ),
    auto_forage( automatic )
{
}

bool harvest_activity_actor::continue_work( player_activity &act, Character &who )
{
    if( !validate_crop_target( act, who, target, operator_id, surface ) ) {
        return false;
    }
    map &here = target_map( who );
    const tripoint_bub_ms position = here.get_bub( target );
    const furn_id furn = here.furn( position );
    const ter_id ter = here.ter( position );
    const furn_t &furniture = furn.obj();
    const ter_t &terrain = ter.obj();
    exam_furn = here.has_furn( position );
    const bool allowed = exam_furn ?
                         ( furniture.has_examine( iexamine::harvest_furn ) ||
                           furniture.has_examine( iexamine::harvest_furn_nectar ) ) :
                         ( terrain.has_examine( iexamine::harvest_ter ) ||
                           terrain.has_examine( iexamine::harvest_ter_nectar ) ||
                           terrain.has_examine( iexamine::tree_hickory ) );
    const harvest_id current_harvest = ccb::domains::maps::get_harvest( here,  position );
    if( !allowed || who.is_mounted() || current_harvest.is_null() || current_harvest->empty() ||
        ( !harvest.is_null() && harvest != current_harvest ) ) {
        act.set_to_null();
        return false;
    }
    if( exam_furn && furniture.has_examine( iexamine::harvest_furn ) &&
        furniture.has_flag( ter_furn_flag::TFLAG_HARVEST_REQ_CUT1 ) && who.max_quality( qual_CUT ) < 1 ) {
        if( !auto_forage ) {
            who.add_msg_if_player( m_info, _( "You'll need a cutting tool to harvest this." ) );
        }
        act.set_to_null();
        return false;
    }
    harvest = current_harvest;
    nectar = exam_furn ? furniture.has_examine( iexamine::harvest_furn_nectar ) :
             terrain.has_examine( iexamine::harvest_ter_nectar );
    return true;
}

void harvest_activity_actor::start( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    act.placement = target;
    const time_duration forage_time = ccb::sim::random::range( who.world(),  5_seconds, 15_seconds );
    act.moves_total = to_moves<int>( forage_time );
    act.moves_left = act.moves_total;
}

bool harvest_activity_actor::can_resume_with_internal( const activity_actor &other,
        const Character &who ) const
{
    const harvest_activity_actor &actor = static_cast<const harvest_activity_actor &>( other );
    return target == actor.target && auto_forage == actor.auto_forage &&
           ( !operator_id.is_valid() || operator_id == who.getID() ) &&
           ( !actor.operator_id.is_valid() || !operator_id.is_valid() ||
             operator_id == actor.operator_id ) &&
           ( !surface || surface->matches( target_map( who ) ) ) &&
           ( actor.harvest.is_null() ||
             ( harvest == actor.harvest && exam_furn == actor.exam_furn &&
               nectar == actor.nectar ) );
}

void harvest_activity_actor::do_turn( player_activity &act, Character &who )
{
    continue_work( act, who );
}

void harvest_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    map &here = target_map( who );
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms position = target;
    const tripoint_abs_ms origin = who.pos_abs();
    const bool furniture = exam_furn;
    const bool drink_nectar = nectar;
    const harvest_id harvest_type = harvest;
    act.set_to_null();
    const std::uint64_t generation = who.mind().activity.identity_generation();
    // Nectar uses the same native consumption activity for this character.
    // No remote action can open a host menu or consume from the host inventory.
    if( drink_nectar && iexamine_helper::drink_nectar( who ) ) {
        return;
    }
    const tripoint_bub_ms tile = here.get_bub( position );
    const float survival = who.get_skill_level( skill_survival );
    if( furniture ) {
        here.furn_set( tile, furn_str_id::NULL_ID() );
    } else {
        here.ter_set( tile, ccb::domains::maps::get_ter_transforms_into( here,  tile ) );
    }
    // Generate and publish the entire native yield before acquisition, eating,
    // skill or drop callbacks. A second worker now sees the depleted surface.
    std::vector<item_location> products;
    for( const harvest_entry &entry : harvest_type.obj() ) {
        const float minimum = entry.scale_num.first * survival + entry.base_num.first;
        const float maximum = entry.scale_num.second * survival + entry.base_num.second;
        const int count = std::min<int>( entry.max, std::round( rng_float( who.world(),  minimum,
                                         maximum ) ) );
        for( int i = 0; i < count; ++i ) {
            item value( itype_id( entry.drop ) );
            if( ccb::domains::items::has_temperature( value ) &&
                who.world() != nullptr && who.world()->weather() != nullptr ) {
                ccb::domains::items::set_item_temperature( value,
                        who.world()->weather()->get_temperature( here.get_bub( origin ) ) );
            }
            item &stored = ccb::domains::maps::add_item_unprocessed( here,  here.get_bub( origin ),
                           std::move( value ) );
            if( !stored.is_null() ) {
                products.emplace_back( map_cursor( here, origin ), &stored );
            }
        }
    }
    if( products.empty() ) {
        who.add_msg_if_player( m_bad, _( "You couldn't harvest anything." ) );
        who.add_msg_if_npc( m_bad, _( "<npcname> couldn't harvest anything." ) );
    }
    for( const item_location &product : products ) {
        if( !lifetime || !context || who.pos_abs() != origin ||
            who.mind().activity.identity_generation() != generation ) {
            return;
        }
        if( product && product.pos_abs() == origin ) {
            iexamine_helper::handle_harvest( who, product, false );
        }
    }
    if( lifetime && context && who.pos_abs() == origin &&
        who.mind().activity.identity_generation() == generation ) {
        iexamine::practice_survival_while_foraging( who );
    }
}

void harvest_activity_actor::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "target_abs", target );
    out.member( "operator_id", operator_id );
    out.member( "surface", surface );
    out.member( "harvest", harvest );
    out.member( "exam_furn", exam_furn );
    out.member( "nectar", nectar );
    out.member( "auto_forage", auto_forage );
    out.end_object();
}

std::unique_ptr<activity_actor> harvest_activity_actor::deserialize( JsonValue &input )
{
    harvest_activity_actor actor;
    JsonObject data = input.get_object();
    if( !data.read( "target_abs", actor.target ) ) {
        tripoint_bub_ms legacy;
        data.read( "target", legacy, true );
        if( input.world() == nullptr ) {
            throw std::logic_error( "harvest_activity_actor::deserialize legacy target without WorldRuntime" );
        }
        actor.target = input.world()->current_map().get_abs( legacy );
    }
    data.read( "operator_id", actor.operator_id );
    data.read( "surface", actor.surface );
    data.read( "harvest", actor.harvest );
    data.read( "exam_furn", actor.exam_furn );
    data.read( "nectar", actor.nectar );
    data.read( "auto_forage", actor.auto_forage );
    return actor.clone();
}

bool plant_seed_activity_actor::continue_work( player_activity &act, Character &who )
{
    if( !validate_crop_target( act, who, plant_location, operator_id, target ) ) {
        return false;
    }
    map &here = target_map( who );
    const tripoint_bub_ms position = here.get_bub( plant_location );
    if( !seed_type.is_valid() || !seed_type->seed || !here.i_at( position ).empty() ||
        here.has_flag( ter_furn_flag::TFLAG_DESTROY_ITEM, position ) ||
        !here.has_flag_ter_or_furn( seed_type->seed->required_terrain_flag, position ) ) {
        act.set_to_null();
        return false;
    }
    return true;
}

void plant_seed_activity_actor::start( player_activity &act, Character &who )
{
    act.moves_total = to_moves<int>( plant_duration );
    act.moves_left = act.moves_total;
    continue_work( act, who );
}

void plant_seed_activity_actor::do_turn( player_activity &act, Character &who )
{
    continue_work( act, who );
}

void plant_seed_activity_actor::finish( player_activity &act, Character &who )
{
    if( !continue_work( act, who ) ) {
        return;
    }
    map &here = target_map( who );
    const auto context = here.get_context_reference();
    const character_action_guard lifetime( who );
    const itype_id seed_id = seed_type;
    const tool_activity_target expected = *target;
    // Retire before item placement/events, which may replace the activity.
    act.set_to_null();
    const auto usable_seed = [&who]( const item & it ) {
        return craft_reservation::usable_by_automation( who.world(), it );
    };
    std::list<item> used_seed = item::count_by_charges( seed_id ) ?
                                who.use_charges( seed_id, 1, usable_seed ) :
                                who.use_amount( seed_id, 1, usable_seed );
    if( used_seed.empty() || !lifetime || !context || !expected.matches( here ) ) {
        return;
    }
    const tripoint_bub_ms examp = here.get_bub( expected.position );
    if( !here.i_at( examp ).empty() ) {
        return;
    }
    item &seed = used_seed.front();
    ccb::domains::items::set_age( seed,  0_turns, calendar::now( who.world() ) );
    if( seed.has_var( "activity_var" ) ) {
        activity_helpers::clear_activity_item( seed );
    }
    seed.set_flag( json_flag_HIDDEN_ITEM );
    iexamine::set_plant_water( seed, 0 );
    iexamine::set_plant_last_water_check( seed, calendar::now( who.world() ) );
    iexamine::set_plant_effective_growth_turns( seed, 0 );
    // Store the seed directly in the plot. Crop furniture rejects ordinary drops.
    item &planted = ccb::domains::maps::add_item_unprocessed( here,  examp, std::move( seed ) );
    if( planted.is_null() ) {
        return;
    }
    const item_source planted_source = capture_item_source( who,
                                       item_location( map_cursor( here, expected.position ), &planted ) );
    // Finish occupying the plot before notifying listeners.
    if( here.has_flag_furn( seed_id->seed->required_terrain_flag, examp ) &&
        here.furn( examp )->plant != nullptr ) {
        here.furn_set( examp, here.furn( examp )->plant->transform );
    } else if( seed_id->seed->required_terrain_flag == ter_furn_flag::TFLAG_PLANTABLE ) {
        const ter_id ter = here.ter( examp );
        const ter_t &terrain = ter.obj();
        if( here.ter( examp ).id() == ter_t_greenhouse_tilled ) {
            here.set( examp, ter_t_greenhouse, furn_f_plant_seed );
        } else if( terrain.plant != nullptr ) {
            here.set( examp, terrain.id, terrain.plant->transform );
        } else {
            here.set( examp, north_america::planted_soil( here.ter( examp ) ), furn_f_plant_seed );
        }
    } else {
        here.furn_set( examp, furn_f_plant_seed );
    }
    const tool_activity_target planted_plot = tool_activity_target::capture( here,
            here.get_abs( examp ) );
    who.add_msg_player_or_npc( _( "You plant some %s." ), _( "<npcname> plants some %s." ),
                               item::nname( seed_id ) );
    if( who.world() != nullptr && who.world()->events() != nullptr ) {
        who.world()->events()->send<event_type::character_plants_seed>(
            who.getID(), planted_plot.position.raw(), seed_id, planted_plot.furniture );
    }
    if( !lifetime || !context || !planted_plot.matches( here ) ) {
        return;
    }
    item *current = resolve_planted_seed( here, planted_source );
    if( current && current->typeId() == seed_id ) {
        const std::string seed_stage( "GROWTH_SEED" );
        iexamine::run_plant_lifecycle_event(
            "plant", who, here, here.get_bub( planted_plot.position ), *current,
        seed_stage, seed_stage, {}, {
            {
                "actor_is_npc",
                !( who.world() != nullptr &&who.world()->controls() != nullptr ?
                   who.world()->controls()->controlled( who ) : who.has_native_player_control() ) ? 1.0 : 0.0
            }
        } );
    }
}

void plant_seed_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "plant_location", plant_location );
    jsout.member( "seed_type", seed_type );
    jsout.member( "plant_duration", plant_duration );
    jsout.member( "operator_id", operator_id );
    jsout.member( "target", target );
    jsout.end_object();
}

std::unique_ptr<activity_actor> plant_seed_activity_actor::deserialize( JsonValue &jsin )
{
    plant_seed_activity_actor actor;

    JsonObject jsobj = jsin.get_object();
    jsobj.read( "plant_location", actor.plant_location );
    jsobj.read( "seed_type", actor.seed_type );
    jsobj.read( "plant_duration", actor.plant_duration );
    jsobj.read( "operator_id", actor.operator_id );
    jsobj.read( "target", actor.target );
    return actor.clone();
}

static void stash_on_pet( const std::list<item> &items, monster &pet, Character &who )
{
    units::volume remaining_volume = ccb::domains::items::get_volume_capacity( *
                                     ( pet.storage_item ) ) - ccb::domains::creatures::get_carried_volume( pet );
    units::mass remaining_weight = pet.weight_capacity() - ccb::domains::creatures::get_carried_weight(
                                       pet );
    map &here = target_map( who );

    for( const item &it : items ) {
        if( it.volume() > remaining_volume ) {
            ccb::sim::messages::push( who.world(),  m_bad, _( "%1$s did not fit and fell to the %2$s." ),
                                      it.display_name(),
                                      here.name( pet.pos_bub() ) );
            here.add_item_or_charges( pet.pos_bub(), it );
        } else if( it.weight() > remaining_weight ) {
            ccb::sim::messages::push( who.world(),  m_bad, _( "%1$s is too heavy and fell to the %2$s." ),
                                      it.display_name(),
                                      here.name( pet.pos_bub() ) );
            here.add_item_or_charges( pet.pos_bub(), it );
        } else {
            pet.add_item( it );
            remaining_volume -= it.volume();
            remaining_weight -= it.weight();
        }
        // TODO: if NPCs can have pets or move items onto pets
        // Create a new temporary, handle pickup ownership on it, immediately throw away the temporary??
        item owner_tmp( it );
        ccb::domains::items::handle_pickup_ownership( owner_tmp, who );
    }
}

void stash_activity_actor::do_turn( player_activity &, Character &who )
{
    const tripoint_bub_ms pos = placement + who.pos_bub();

    monster *pet = ( who.world() != nullptr && who.world()->creatures() != nullptr ) ?
                   who.world()->creatures()->creature_at<monster>( pos ) : nullptr;
    if( pet != nullptr && pet->has_effect( effect_pet ) ) {
        stash_on_pet( obtain_activity_items( items, handler, who, current_bulk_unload ),
                      *pet, who );
        if( items.empty() ) {
            who.cancel_activity();
        }
    } else {
        who.add_msg_if_player( _( "The pet has moved somewhere else." ) );
        who.cancel_activity();
    }
}

void stash_activity_actor::canceled( player_activity &, Character &who )
{
    handler.handle_by( who );
}

void stash_activity_actor::serialize( JsonOut &jsout ) const
{
    jsout.start_object();
    jsout.member( "items", items );
    jsout.member( "unhandled_containers", handler );
    jsout.member( "placement", placement );
    jsout.member( "current_bulk_unload", current_bulk_unload );
    jsout.end_object();
}

std::unique_ptr<activity_actor> stash_activity_actor::deserialize( JsonValue &jsin )
{
    stash_activity_actor actor;

    JsonObject jsobj = jsin.get_object();
    jsobj.read( "items", actor.items );
    jsobj.read( "unhandled_containers", actor.handler );
    jsobj.read( "placement", actor.placement );
    jsobj.read( "current_bulk_unload", actor.current_bulk_unload );

    return actor.clone();
}

