#include "domains/crafting/farming.h"
#include "domains/crafting/farming_internal.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <utility>
#include <vector>

#include "activities/actor_defs_mining_daily.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/flag.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/systems/cached_options.h"
#include "domains/iexamine/iexamine.h"
#include "item.h"
#include "domains/items/item_location.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/items/liquid_transfer.h"
#include "domains/map/map.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "sim/world/world_session_hooks.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/systems/ret_val.h"
#include "sim/world/world_runtime.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/character/char_health_ops.h"

maple_tree_items inspect_maple_tree( map &here, const tripoint_abs_ms &position )
{
    maple_tree_items result;
    if( !here.inbounds( position ) ) {
        return result;
    }
    for( item &value : here.i_at( here.get_bub( position ) ) ) {
        if( !result.tap &&
            ccb::domains::items::get_quality_nonrecursive( value,  quality_id( "TREE_TAP" ) ) > 0 ) {
            result.tap = item_location( map_cursor( here, position ), &value );
        }
        if( !result.container && ( ccb::domains::items::will_spill( value ) ||
                                   ccb::domains::items::is_watertight_container( value ) ) ) {
            result.container = item_location( map_cursor( here, position ), &value );
            for( item *contained : value.all_items_top() ) {
                if( contained->typeId() == itype_id( "maple_sap" ) && contained->charges > 0 ) {
                    result.sap = item_location( result.container, contained );
                    break;
                }
            }
        }
    }
    return result;
}

namespace
{
const itype_id relay_corn_seed( "seed_corn" );

bool plant_relay_corn( Character &who, map &here, const tripoint_bub_ms &tile,
                       const farming_command &command )
{
    if( !can_relay_plant_corn( here, tile ) || !relay_corn_seed.is_valid() ||
        !relay_corn_seed->seed ) {
        return false;
    }
    if( !relay_corn_has_planting_weather( here, tile ) ) {
        who.add_msg_if_player( m_info, _( "It is still too cold to relay-plant corn." ) );
        return false;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const auto usable_corn = [&who]( const item & it ) {
        return craft_reservation::usable_by_automation( who.world(), it );
    };
    std::list<item> seeds = relay_corn_seed->count_by_charges() ?
                            who.use_charges( relay_corn_seed, 1, usable_corn ) :
                            who.use_amount( relay_corn_seed, 1, usable_corn );
    if( seeds.empty() ) {
        who.add_msg_if_player( m_info, _( "You need corn seeds to relay-plant this field." ) );
        return false;
    }
    const item *wheat = context ? resolve_planted_seed( here, *command.seed ) : nullptr;
    if( !lifetime || !wheat || !command.target.matches( here ) || relay_crop_at( here, tile ) ) {
        if( lifetime ) {
            who.i_add( std::move( seeds.front() ) );
        }
        return false;
    }
    item corn = seeds.front();
    ccb::domains::items::set_age( corn, 0_turns, calendar::now( here.world() ) );
    corn.set_flag( json_flag_HIDDEN_ITEM );
    corn.set_var( "crop_relay_waiting", true );
    corn.set_var( "crop_relay_start_water_mm", wheat->get_var( "crop_soil_moisture_mm", 0.0 ) );
    iexamine::set_plant_water( corn, 0 );
    iexamine::set_plant_effective_growth_turns( corn, 0 );
    if( ccb::domains::maps::add_item_unprocessed( here, tile, std::move( corn ) ).is_null() ) {
        who.i_add( std::move( seeds.front() ) );
        return false;
    }
    who.mod_moves( -to_moves<int>( 30_seconds ) );
    who.add_msg_if_player( _( "You sow corn between the standing wheat." ) );
    if( who.world() != nullptr && who.world()->events() != nullptr ) {
        who.world()->events()->send<event_type::character_plants_seed>(
            who.getID(), command.target.position.raw(), relay_corn_seed, command.target.furniture );
    }
    return true;
}

bool maple_container_accepts_sap( const item_location &container )
{
    return container && ccb::domains::items::get_remaining_capacity_for_liquid( *( container ),
            item( itype_id( "maple_sap" ), calendar::turn_zero ), true ) > 0;
}

bool can_move_maple_item( Character &who, const item_location &source )
{
    return source && ( !source.held_by( who ) ||
                       ( who.can_drop( *source ).success() &&
                         ( !who.is_worn( *source ) || who.can_takeoff( *source ).success() ) ) );
}

// Detach before placement callbacks. Installing/removing a tap may move two
// objects; both must be committed before either object's drop action runs.
item_location stage_maple_item( map &here, item_location source,
                                const tripoint_abs_ms &destination )
{
    const auto context = here.get_context_reference();
    item value( *source );
    source.remove_item();
    if( !context ) {
        return item_location();
    }
    item &placed = ccb::domains::maps::add_item_unprocessed( here,  here.get_bub( destination ),
                   std::move( value ) );
    return placed.is_null() ? item_location() : item_location( map_cursor( here, destination ),
            &placed );
}

bool validate_maple_tree_work( Character &who, map &here, const tripoint_bub_ms &,
                               const farming_command &command, const maple_tree_items &installed,
                               const item_location &tap, const item_location &container )
{
    const bool installing = command.action == farming_action::maple_tap;
    if( !tap || ( command.container && !container ) ||
        ( installing && !can_move_maple_item( who, tap ) ) ||
        ( container && command.action != farming_action::maple_sap &&
          !can_move_maple_item( who, container ) ) ) {
        return false;
    }
    if( installing ) {
        if( installed.tap || installed.container ||
            ccb::domains::items::get_quality_nonrecursive( *tap, quality_id( "TREE_TAP" ) ) <= 0 ||
            ( tap.where_recursive() == item_location::type::map &&
              here.ter( tap.pos_bub( here ) ) == ter_str_id( "t_tree_maple_tapped" ) ) ||
            !who.crafting_inventory().has_quality( quality_id( "DRILL" ) ) ||
            !who.crafting_inventory().has_quality( quality_id( "HAMMER" ) ) ||
            !craft_reservation::usable_by_automation( who.world(), *tap ) ||
            ( container && ( !maple_container_accepts_sap( container ) || tap == container ||
                             tap->has_item( *container ) || container->has_item( *tap ) ) ) ) {
            return false;
        }
    } else if( tap != installed.tap ) {
        return false;
    }
    if( !installing && command.action != farming_action::maple_add_container &&
        container != installed.container ) {
        return false;
    }
    if( command.action == farming_action::maple_untap &&
        !who.crafting_inventory().has_quality( quality_id( "HAMMER" ) ) ) {
        return false;
    }
    if( command.action == farming_action::maple_add_container &&
        ( installed.container || !maple_container_accepts_sap( container ) ||
          container == tap || container->has_item( *tap ) ) ) {
        return false;
    }
    if( ( command.action == farming_action::maple_add_container ||
          command.action == farming_action::maple_remove_container ) && !container ) {
        return false;
    }
    return !container || craft_reservation::usable_by_automation( who.world(), *container );
}

bool collect_maple_sap( Character &who, map &here, const tripoint_bub_ms &tile,
                        const farming_command &command, const maple_tree_items &installed,
                        item_location &container )
{
    const auto context = here.get_context_reference();
    const auto &choice = command.sap_destination;
    item_location sap = installed.sap;
    if( !sap || !choice || sap->uid().get_value() != choice->source ||
        !sap->made_of( phase_id::LIQUID ) ) {
        return false;
    }
    liquid_dest_opt destination;
    std::optional<int> tank;
    if( !resolve_liquid_destination( who, *choice, *container, destination, tank ) ) {
        return false;
    }
    item liquid( *sap );
    const int before = liquid.charges;
    sap.remove_item();
    liquid_handler::transfer_liquid( who, liquid, destination, tank );
    const bool handled = liquid.charges < before;
    if( handled && ( destination.dest_opt == LD_KEG ||
                     ( destination.dest_opt == LD_ITEM && destination.item_loc &&
                       ccb::domains::items::is_watertight_container( *destination.item_loc ) ) ) ) {
        liquid.unset_flag( flag_id( "FROM_FROZEN_LIQUID" ) );
    }
    // A destination callback may remove or fill the original container.
    // Restore only what still fits; any remainder stays on the tree tile.
    if( context && liquid.charges > 0 ) {
        if( container ) {
            liquid.charges -= ccb::domains::items::fill_with( *container, liquid, liquid.charges, true );
        }
        if( liquid.charges > 0 ) {
            ccb::domains::maps::add_item_unprocessed( here, tile, std::move( liquid ), true );
        }
    }
    return handled;
}

bool work_maple_tree( Character &who, map &here, const farming_command &command )
{
    const tripoint_abs_ms position = command.target.position;
    const tripoint_bub_ms tile = here.get_bub( position );
    const bool installing = command.action == farming_action::maple_tap;
    if( here.has_furn( tile ) || !here.ter( tile )->has_examine(
            installing ? iexamine::tree_maple : iexamine::tree_maple_tapped ) ) {
        return false;
    }
    const maple_tree_items installed = inspect_maple_tree( here, position );
    item_location tap = command.tap ? resolve_item_source( who, here, *command.tap, pickup_range ) :
                        item_location();
    item_location container = command.container ?
                              resolve_item_source( who, here, *command.container, pickup_range ) : item_location();
    if( !validate_maple_tree_work( who, here, tile, command, installed, tap, container ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = who.pos_abs();
    const auto generation = who.mind().activity.identity_generation();
    const auto valid = [&]() {
        return lifetime && context && who.pos_abs() == origin &&
               who.mind().activity.identity_generation() == generation;
    };
    if( command.action == farming_action::maple_sap ) {
        return collect_maple_sap( who, here, tile, command, installed, container );
    }
    std::vector<item_location> moved;
    const bool removing = command.action == farming_action::maple_untap ||
                          command.action == farming_action::maple_remove_container;
    const tripoint_abs_ms destination = removing ? origin : position;
    const std::string tap_name = tap->tname();
    const bool adding_container = static_cast<bool>( container );
    if( installing || command.action == farming_action::maple_untap ) {
        who.mod_moves( -to_moves<int>( 20_seconds ) );
        here.ter_set( tile, ter_str_id( installing ? "t_tree_maple_tapped" : "t_tree_maple" ) );
        moved.push_back( stage_maple_item( here, tap, destination ) );
    } else {
        who.mod_moves( -ccb::domains::character::item_handling_cost( who, *container ) );
    }
    if( valid() && container ) {
        moved.push_back( stage_maple_item( here, container, destination ) );
    }
    for( const item_location &value : moved ) {
        if( !valid() ) {
            return true;
        }
        if( value && value.pos_abs() == destination ) {
            ccb::domains::maps::settle_item_on_ground( here, here.get_bub( destination ), value, &who );
        }
    }
    if( valid() && installing ) {
        who.add_msg_if_player( m_info,
                               _( "You drill the maple tree crust and tap a %s into the prepared hole." ), tap_name );
        if( !adding_container ) {
            who.add_msg_if_player( m_info, _( "No container added.  The sap will just spill on the ground." ) );
        }
    }
    return true;
}

// Publish all output before callbacks can interrupt or reenter harvesting.
// Flower products are collected; native spawn_item products stay on the map.
using vegetation_products = std::vector<std::pair<item_location, bool>>;

void stage_vegetation_product( map &here, const tripoint_abs_ms &origin,
                               const itype_id &type, bool collect, vegetation_products &products,
                               int count = 1, int charges = 0 )
{
    const tripoint_bub_ms tile = here.get_bub( origin );
    for( int i = 0; i < count; ++i ) {
        std::optional<item> value;
        if( collect ) {
            value.emplace( type );
            if( ccb::domains::items::has_temperature( *( value ) ) ) {
                const ccb::sim::WorldRuntime *const wr = here.world();
                if( wr != nullptr && wr->weather() != nullptr ) {
                    ccb::domains::items::set_item_temperature( *( value ),
                            wr->weather()->get_temperature( tile ) );
                }
            }
        } else {
            value = here.prepare_spawn_item( tile, type, charges, calendar::now( here.world() ) );
        }
        if( value ) {
            item &stored = ccb::domains::maps::add_item_unprocessed( here,  tile, std::move( *value ) );
            if( !stored.is_null() ) {
                products.emplace_back( item_location( map_cursor( here, origin ), &stored ), collect );
            }
        }
    }
}

void deliver_vegetation_products( Character &who, map &here, const tripoint_abs_ms &origin,
                                  const vegetation_products &products )
{
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const auto generation = who.mind().activity.identity_generation();
    for( const auto &product : products ) {
        if( !lifetime || !context || who.pos_abs() != origin ||
            who.mind().activity.identity_generation() != generation ) {
            return;
        }
        if( product.first && product.first.pos_abs() == origin ) {
            if( product.second ) {
                iexamine_helper::handle_harvest( who, product.first, false );
            } else {
                ccb::domains::maps::settle_item_on_ground( here,  here.get_bub( origin ), product.first, &who );
            }
        }
    }
}

void pick_flower_products( Character &who, map &here, const tripoint_bub_ms &tile,
                           const tripoint_abs_ms &origin, bool poppy, bool cactus, bool dahlia,
                           vegetation_products &products )
{
    here.furn_set( tile, furn_str_id::NULL_ID() );
    if( poppy ) {
        stage_vegetation_product( here, origin, itype_id( "poppy_bud" ), true, products );
    } else if( cactus ) {
        stage_vegetation_product( here, origin, itype_id( "cactus_pad" ), true, products );
        stage_vegetation_product( here, origin, itype_id( "seed_cactus" ), true, products );
    } else if( dahlia ) {
        if( who.has_quality( quality_id( "DIG" ) ) || who.has_trait( trait_id( "BURROW" ) ) ||
            who.has_trait( trait_id( "BURROWLARGE" ) ) ) {
            stage_vegetation_product( here, origin, itype_id( "dahlia_root" ), true, products );
        }
        stage_vegetation_product( here, origin, itype_id( "seed_dahlia" ), true, products );
    } else {
        stage_vegetation_product( here, origin, itype_id( "marloss_seed" ), false, products, 1, 3 );
    }
    if( !cactus ) {
        stage_vegetation_product( here, origin, itype_id( "withered" ), true, products );
    }
}

bool drink_flower_nectar( Character &who, map &here, const tripoint_abs_ms &origin, bool poppy,
                          const character_action_guard &lifetime,
                          const safe_reference<map> &context,
                          std::uint64_t &generation )
{
    if( !poppy ) {
        who.mod_moves( -to_moves<int>( 30_seconds ) );
        who.add_msg_if_player( m_bad, _( "This flower tastes very wrong…" ) );
        who.add_effect( efftype_id( "teleglow" ), 10_minutes );
        return lifetime && context && who.pos_abs() == origin &&
               who.mind().activity.identity_generation() == generation;
    }
    who.add_msg_if_player( _( "You slowly suck up the nectar." ) );
    who.assign_activity( consume_activity_actor( item( itype_id( "poppy_nectar" ),
                         calendar::now( who.world() != nullptr ? who.world() : here.world() ), 1 ) ) );
    if( !lifetime || !context || who.pos_abs() != origin ||
        who.mind().activity.id() != activity_id( "ACT_CONSUME" ) ) {
        return false;
    }
    generation = who.mind().activity.identity_generation();
    who.mod_sleepiness( 20 );
    if( !lifetime || !context || who.pos_abs() != origin ||
        who.mind().activity.identity_generation() != generation ) {
        return false;
    }
    who.add_effect( efftype_id( "pkill2" ), 7_minutes );
    if( !lifetime || !context || who.pos_abs() != origin ||
        who.mind().activity.identity_generation() != generation ) {
        return false;
    }
    if( ccb::sim::random::chance( who.world(), 20 ) ) {
        ccb::domains::character::add_addiction( who,  addiction_id( "opiate" ), 1 );
    }
    return lifetime && context && who.pos_abs() == origin &&
           who.mind().activity.identity_generation() == generation;
}

void apply_poppy_aftermath( Character &who, map &here, const tripoint_abs_ms &origin,
                            const character_action_guard &lifetime,
                            const safe_reference<map> &context,
                            std::uint64_t &generation )
{
    const int resist = who.get_env_resist( bodypart_id( "mouth" ) );
    if( resist < 10 ) {
        who.add_msg_if_player( m_warning, _( "This flower has a heady aroma." ) );
    }
    ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() : here.world();
    const time_point now = calendar::now( wr );
    const int rain_chance = ( wr != nullptr && wr->weather() != nullptr &&
                              sum_conditions( *wr->weather(), now - 10_minutes, now, origin ).rain_amount > 1 ) ?
                            6 : 3;
    if( !ccb::sim::random::chance( wr, rain_chance ) || resist >= 5 ) {
        return;
    }
    who.add_msg_if_player( m_bad, _( "The flower's fragrance makes you extremely drowsy…" ) );
    who.fall_asleep( 2_hours );
    // Falling asleep cancels our nectar activity. A callback-created
    // replacement activity belongs to that callback and must survive.
    if( !lifetime || !context || who.pos_abs() != origin || who.mind().activity ) {
        return;
    }
    generation = who.mind().activity.identity_generation();
    who.add_msg_if_player( m_bad, _( "Your legs are covered in the poppy's roots!" ) );
    who.apply_damage( nullptr, bodypart_id( "leg_l" ), 4 );
    if( !lifetime || !context || who.pos_abs() != origin ||
        who.mind().activity.identity_generation() != generation ) {
        return;
    }
    who.apply_damage( nullptr, bodypart_id( "leg_r" ), 4 );
    if( !lifetime || !context || who.pos_abs() != origin ||
        who.mind().activity.identity_generation() != generation ) {
        return;
    }
    who.mod_moves( -to_moves<int>( 1_seconds ) / 2 );
}

bool harvest_flower( Character &who, map &here, const farming_command &command )
{
    const tripoint_bub_ms tile = here.get_bub( command.target.position );
    const furn_t &flower = here.furn( tile ).obj();
    const bool poppy = flower.has_examine( iexamine::flower_poppy );
    const bool cactus = flower.has_examine( iexamine::flower_cactus );
    const bool dahlia = flower.has_examine( iexamine::flower_dahlia );
    const bool marloss = flower.has_examine( iexamine::flower_marloss );
    const bool nectar = !cactus && iexamine_helper::can_drink_nectar( who );
    const ccb::sim::WorldRuntime *const wr = who.world() != nullptr ? who.world() : here.world();
    if( !( poppy || cactus || dahlia || marloss ) ||
        ( !marloss && season_of_year( wr, calendar::now( wr ) ) == WINTER ) ||
        ( command.drink && !nectar ) || ( nectar && !command.drink ) ||
        ( !command.pick && !command.drink ) || ( dahlia && nectar && command.pick ) ) {
        return false;
    }
    if( dahlia && command.drink ) {
        return iexamine_helper::drink_nectar( who );
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = who.pos_abs();
    std::uint64_t generation = who.mind().activity.identity_generation();
    const auto valid = [&]() {
        return lifetime && context && who.pos_abs() == origin &&
               who.mind().activity.identity_generation() == generation;
    };
    vegetation_products products;
    if( command.pick ) {
        pick_flower_products( who, here, tile, origin, poppy, cactus, dahlia, products );
    }
    if( command.drink && ( !drink_flower_nectar( who, here, origin, poppy, lifetime, context,
                           generation ) || !command.pick ) ) {
        return true;
    }
    if( poppy ) {
        apply_poppy_aftermath( who, here, origin, lifetime, context, generation );
    } else if( cactus && ccb::sim::random::chance( who.world(), 6 ) ) {
        who.add_msg_if_player( m_bad, _( "The cactus' nettles sting you!" ) );
        who.apply_damage( nullptr, bodypart_id( "arm_l" ), 4 );
        if( !valid() ) {
            return true;
        }
        who.apply_damage( nullptr, bodypart_id( "arm_r" ), 4 );
    } else if( marloss && wr != nullptr && wr->events() != nullptr ) {
        wr->events()->send<event_type::character_harvests_plant>( who.getID(),
                command.target.position.raw(), itype_id( "marloss_seed" ),
                command.target.furniture, 0, 0 );
    }
    if( valid() ) {
        deliver_vegetation_products( who, here, origin, products );
    }
    return true;
}

bool harvest_special_tree( Character &who, map &here, const farming_command &command )
{
    const tripoint_bub_ms tile = here.get_bub( command.target.position );
    const ter_t &terrain = here.ter( tile ).obj();
    const bool roots = command.action == farming_action::hickory_roots;
    const bool tree = terrain.has_examine( iexamine::tree_marloss );
    if( here.has_furn( tile ) ||
        ( roots ? ( !terrain.has_examine( iexamine::tree_hickory ) ||
                    !who.has_quality( quality_id( "DIG" ) ) ) :
          ( !tree && !terrain.has_examine( iexamine::shrub_marloss ) ) ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = who.pos_abs();
    const auto generation = who.mind().activity.identity_generation();
    const auto valid = [&]() {
        return lifetime && context && who.pos_abs() == origin &&
               who.mind().activity.identity_generation() == generation;
    };
    const bool mycus = who.has_trait( trait_id( "THRESH_MYCUS" ) );
    const bool offering = !mycus && who.has_trait( trait_id( "THRESH_MARLOSS" ) );
    const float survival = who.get_skill_level( skill_id( "survival" ) );
    const itype_id product = roots ? itype_id( "hickory_root" ) :
                             itype_id( mycus || offering ? "mycus_fruit" : "marloss_berry" );
    const ter_str_id depleted( roots ? "t_tree_hickory_dead" :
                               tree ? "t_tree_fungal" : offering ? "t_fungus" : "t_shrub_fungal" );
    int count = 1;
    if( roots ) {
        count = ccb::sim::random::range( who.world(),  1, std::round( 3 + survival ) );
        who.mod_moves( -to_moves<int>( 20_seconds ) / ( survival + 1 ) + 100 );
    } else if( !offering ) {
        const int base = ccb::sim::random::range( who.world(),  2, 5 );
        count = std::min( ccb::sim::random::range( who.world(),  base, std::round( base + survival / 2 ) ),
                          12 );
    }
    here.ter_set( tile, depleted );
    vegetation_products products;
    stage_vegetation_product( here, origin, product, false, products, count );
    const bool replenish = !roots && tree && mycus && who.has_trait( trait_id( "M_DEPENDENT" ) ) &&
                           ccb::sim::random::chance( who.world(),  3 );
    deliver_vegetation_products( who, here, origin, products );
    if( !valid() ) {
        return true;
    }
    if( !roots && !offering ) {
        who.practice( skill_id( "survival" ), 6 );
    }
    if( !valid() ) {
        return true;
    }
    if( !roots && offering ) {
        who.add_msg_if_player( m_info, tree ?
                               _( "The tree offers up a fruit, then shrivels into a fungal tree." ) :
                               _( "The shrub offers up a fruit, then crumbles into a fungal bed." ) );
    }
    if( replenish && here.ter( tile ) == depleted && !here.has_furn( tile ) ) {
        who.add_msg_if_player( m_info,
                               _( "We have located a particularly vital nutrient deposit underneath this location." ) );
        who.add_msg_if_player( m_good, _( "Additional nourishment is available." ) );
        here.ter_set( tile, command.target.terrain );
    }
    return true;
}
} // namespace

namespace ccb::internal::farming_split
{

bool run_plant_relay_corn( Character &who, map &here, const tripoint_bub_ms &tile,
                           const farming_command &command )
{
    return plant_relay_corn( who, here, tile, command );
}

bool run_work_maple_tree( Character &who, map &here, const farming_command &command )
{
    return work_maple_tree( who, here, command );
}

bool run_harvest_flower( Character &who, map &here, const farming_command &command )
{
    return harvest_flower( who, here, command );
}

bool run_harvest_special_tree( Character &who, map &here, const farming_command &command )
{
    return harvest_special_tree( who, here, command );
}

} // namespace ccb::internal::farming_split
