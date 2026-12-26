#include "domains/vehicles/vehicle_turret_control.h"
#include "domains/vehicles/vehicle_control.h"
#include "domains/vehicles/vehicle_harness.h"
#include "domains/vehicles/vehicle_electronics.h"
#include "domains/vehicles/vehicle_appliance.h"
#include "domains/vehicles/vehicle_toolstation.h"
#include "domains/vehicles/vehicle_tool_use.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/map/map_selector.h"
#include "sim/world/world_session_hooks.h"

#include "domains/systems/calendar.h"
#include "domains/systems/coordinates.h"
#include "domains/character/effect.h"
#include "domains/items/item_location.h"
#include "domains/map/point.h"
#include "domains/dialogue/talker.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domains/game/action.h"
#include "activities/actor_defs_common.h"
#include "domains/map/clzones.h"
#include "domains/npc/faction.h"
#include "domains/systems/color.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/items/game_inventory.h"
#include "domains/map/gates.h"
#include "domains/items/handle_liquid.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_pocket.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse.h"
#include "sim/world/world_runtime.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/worldgen/north_america_soil.h"
#include "domains/systems/options.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "activities/player_activity.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "sim/prompts/gameplay_prompt_port.h"
#include "sim/prompts/vehicle_map_prompt_port.h"
#include "domains/systems/sounds.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/veh_utils.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"
#include "domains/vehicles/vehicle_use_internal.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/map/map.h"

static const damage_type_id damage_bash( "bash" );
static const furn_str_id furn_f_plant_seed( "f_plant_seed" );
static const itype_id itype_fungal_seeds( "fungal_seeds" );
static const itype_id itype_marloss_seed( "marloss_seed" );
static const ter_str_id ter_t_dirtmound( "t_dirtmound" );

void ccb::domains::vehicles::interaction::reload_seeds( vehicle &/*veh_self*/,  map *here,
        const tripoint_bub_ms &pos )
{
    if( here == nullptr || here->world() == nullptr ) {
        return;
    }
    Character &player_character = here->world()->player();
    std::vector<item_location> seed_inv = ccb::domains::character::cache_get_items_with(
            player_character,  "is_seed",
            &item::is_seed );

    auto seed_entries = iexamine::get_seed_entries( seed_inv );
    seed_entries.emplace( seed_entries.begin(), itype_id::NULL_ID(), _( "No seed" ), 0 );

    int seed_index = iexamine::query_seed( seed_entries );

    if( seed_index > 0 && seed_index < static_cast<int>( seed_entries.size() ) ) {
        const int count = std::get<2>( seed_entries[seed_index] );
        int amount = count;
        if( const std::optional<int> chosen = ccb::sim::prompts::prompt_gameplay_query_int(
                "vehicle_use::reload_seeds", _( "Move how many?  (0 to cancel)" ), true, count ) ) {
            amount = *chosen;
        } else {
            amount = 0;
        }

        if( amount > 0 ) {
            int actual_amount = std::min( amount, count );
            itype_id seed_id = std::get<0>( seed_entries[seed_index] );
            std::list<item> used_seed;
            if( item::count_by_charges( seed_id ) ) {
                used_seed = player_character.use_charges( seed_id, actual_amount );
            } else {
                used_seed = player_character.use_amount( seed_id, actual_amount );
            }
            ccb::domains::items::set_age( used_seed.front(),  0_turns,
                                          calendar::now( player_character.world() ) );
            //place seeds into the planter
            put_into_vehicle_or_drop( player_character, item_drop_reason::deliberate, used_seed,
                                      here, pos );
        }
    }
}

void ccb::domains::vehicles::interaction::beeper_sound( const vehicle &veh_self,  map &here )
{
    // No power = no sound
    if( veh_self.fuel_left( here, ccb::internal::vehicle_use_split::fuel_type_battery_id() ) == 0 ) {
        return;
    }

    const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
            here.world();
    const bool odd_turn = calendar::once_every( wr, 2_turns );
    for( const vpart_reference &vp : veh_self.get_avail_parts( "BEEPER" ) ) {
        if( ( odd_turn && vp.has_feature( VPFLAG_EVENTURN ) ) ||
            ( !odd_turn && vp.has_feature( VPFLAG_ODDTURN ) ) ) {
            continue;
        }

        //~ Beeper sound
        sounds::sound( wr, vp.pos_bub( here ), vp.info().bonus, sounds::sound_t::alarm,
                       _( "beep!" ), false, "vehicle", "rear_beeper" );
    }
}

void ccb::domains::vehicles::interaction::play_music( const vehicle &veh_self,  map &here )
{
    ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() : here.world();
    if( wr == nullptr ) {
        return;
    }
    Character &player_character = wr->player();
    for( const vpart_reference &vp : veh_self.get_enabled_parts( "STEREO" ) ) {
        // TODO: Make play_music map aware.
        iuse::play_music( &player_character, vp.pos_bub( here ), 15, 30 );
    }
}

void ccb::domains::vehicles::interaction::play_chimes( const vehicle &veh_self,  map &here )
{
    if( !ccb::sim::random::chance( here.world(),  3 ) ) {
        return;
    }

    for( const vpart_reference &vp : veh_self.get_enabled_parts( "CHIMES" ) ) {
        if( here.is_reality_bubble() ) { // TODO: Make sound handling map aware
            sounds::sound( here.world() != nullptr ? here.world() : veh_self.world(),
                           vp.pos_bub( here ), 40, sounds::sound_t::music,
                           _( "a simple melody blaring from the loudspeakers." ), false, "vehicle", "chimes" );
        }
    }
}

void ccb::domains::vehicles::collision::crash_terrain_around( vehicle &veh_self,  map &here )
{
    if( ccb::domains::vehicles::kinematics::total_power( veh_self,  here ) <= 0_W ) {
        return;
    }
    for( const vpart_reference &vp : veh_self.get_enabled_parts( "CRASH_TERRAIN_AROUND" ) ) {
        tripoint_bub_ms crush_target( 0, 0, -OVERMAP_LAYERS );
        const tripoint_bub_ms start_pos = vp.pos_bub( here );
        const vpslot_terrain_transform &ttd = *vp.info().transform_terrain_info;
        for( size_t i = 0; i < eight_horizontal_neighbors.size() &&
             crush_target.z() == -OVERMAP_LAYERS; i++ ) {
            tripoint_bub_ms cur_pos = start_pos + eight_horizontal_neighbors[i];
            bool busy_pos = false;
            for( const vpart_reference &vp_tmp : veh_self.get_all_parts() ) {
                busy_pos |= vp_tmp.pos_bub( here ) == cur_pos;
            }
            for( const std::string &flag : ttd.pre_flags ) {
                if( here.has_flag( flag, cur_pos ) && !busy_pos ) {
                    crush_target = cur_pos;
                    break;
                }
            }
        }
        //target chosen
        if( crush_target.z() != -OVERMAP_LAYERS ) {
            veh_self.velocity = 0;
            veh_self.cruise_velocity = 0;
            ccb::domains::maps::destroy( here,  crush_target );
            if( here.is_reality_bubble() ) { // TODO: Make sound handling map aware
                sounds::sound( here.world() != nullptr ? here.world() : veh_self.world(),
                               crush_target, 500, sounds::sound_t::combat, _( "Clanggggg!" ),
                               false, "smash_success", "hit_vehicle" );
            }
        }
    }
}

void ccb::domains::vehicles::interaction::transform_terrain( vehicle &veh_self,  map &here )
{
    for( const vpart_reference &vp : veh_self.get_enabled_parts( "TRANSFORM_TERRAIN" ) ) {
        const tripoint_bub_ms start_pos = vp.pos_bub( here );
        const vpslot_terrain_transform &ttd = *vp.info().transform_terrain_info;
        bool prereq_fulfilled = false;
        for( const std::string &flag : ttd.pre_flags ) {
            if( here.has_flag( flag, start_pos ) ) {
                prereq_fulfilled = true;
                break;
            }
        }
        if( prereq_fulfilled ) {
            if( !!ttd.post_terrain ) {
                here.ter_set( start_pos, *ttd.post_terrain );
            }
            if( !!ttd.post_furniture ) {
                here.furn_set( start_pos, *ttd.post_furniture );
            }
            if( !!ttd.post_field ) {
                here.add_field( start_pos, *ttd.post_field, ttd.post_field_intensity, ttd.post_field_age );
            }
        } else {
            const int speed = std::abs( veh_self.velocity );
            int v_damage = ccb::sim::random::range( here.world(),  3, speed );
            ccb::domains::vehicles::collision::damage( veh_self,  here, vp.part_index(), v_damage, damage_bash,
                    false );
            if( here.is_reality_bubble() ) { // TODO: Make sound handling map aware.
                sounds::sound( here.world() != nullptr ? here.world() : veh_self.world(),
                               start_pos, v_damage, sounds::sound_t::combat, _( "Clanggggg!" ),
                               false, "smash_success", "hit_vehicle" );
            }
        }
    }
}

namespace
{
// Part indices and borrowed ranges are invalid after a script removes a part.
// Snapshot only the original enabled tools; callbacks cannot add another pass.
struct farm_part_snapshot {
    int64_t identity;
    tripoint_abs_ms position;

    int resolve( vehicle &machine, map &here, const std::string &feature ) const {
        for( const vpart_reference &part : machine.get_enabled_parts( feature ) ) {
            if( part.part().get_base().uid().get_value() == identity &&
                here.get_abs( part.pos_bub( here ) ) == position ) {
                return part.part_index();
            }
        }
        return -1;
    }
};

std::vector<farm_part_snapshot> farm_parts( vehicle &machine, map &here,
        const std::string &feature )
{
    std::vector<farm_part_snapshot> result;
    for( const vpart_reference &part : machine.get_enabled_parts( feature ) ) {
        result.push_back( { part.part().get_base().uid().get_value(),
                            here.get_abs( part.pos_bub( here ) ) } );
    }
    return result;
}

class farm_operation_context
{
    public:
        farm_operation_context( vehicle &machine, map &here ) :
            machine( machine.get_safe_reference() ), terrain( here.get_context_reference() ),
            origin( machine.pos_abs() ) {
            if( Character *who = vehicle_operator( machine, here ) ) {
                driver.emplace( *who );
            }
        }

        Character *actor() const {
            return driver ? driver->get() : nullptr;
        }

        bool valid() const {
            return machine && terrain && machine->pos_abs() == origin &&
                   ( !driver || *driver ) && vehicle_operator( *machine, *terrain ) == actor();
        }

    private:
        safe_reference<vehicle> machine;
        safe_reference<map> terrain;
        tripoint_abs_ms origin;
        std::optional<character_action_guard> driver;
};

bool collect_reaper_products( vehicle &veh_self, map &here,
                              const farm_operation_context &operation,
                              const farm_part_snapshot &tool,
                              const tripoint_bub_ms &position, const ter_id &terrain,
                              units::volume max_pickup_volume,
                              const std::vector<item_location> &products )
{
    for( item_location product : products ) {
        if( !operation.valid() ) {
            return false;
        }
        if( here.furn( position ) != furn_str_id::NULL_ID() ||
            here.ter( position ) != terrain ) {
            break;
        }
        if( !product || product.where() != item_location::type::map ||
            product.has_parent() || product.pos_abs() != tool.position ) {
            continue;
        }
        item_location placed;
        ccb::domains::maps::settle_item_on_ground( here, position, product, operation.actor(), &placed );
        if( !operation.valid() ) {
            return false;
        }
        product = placed;
        const int index = tool.resolve( veh_self, here, "REAPER" );
        if( index < 0 || !product || product.pos_abs() != tool.position ||
            here.furn( position ) != furn_str_id::NULL_ID() || here.ter( position ) != terrain ) {
            continue;
        }
        // A spilling bucket invokes placement callbacks inside add_item;
        // leave such custom yields on the ground for an explicit pickup.
        if( veh_self.part( index ).info().has_flag( VPFLAG_CARGO ) &&
            !ccb::domains::items::is_bucket_nonempty( *( product ) ) &&
            product->volume() <= max_pickup_volume &&
            veh_self.add_item( here, veh_self.part( index ), *product ) ) {
            product.remove_item();
        }
    }
    return true;
}
} // namespace

void ccb::domains::vehicles::interaction::operate_reaper( vehicle &veh_self,  map &here )
{
    const ccb::sim::WorldRuntime *const mp_wr = here.world();
    if( ( mp_wr != nullptr && mp_wr->mp_hooks() != nullptr &&
          mp_wr->mp_hooks()->is_client_mode( *mp_wr ) ) ||
        veh_self.farming_in_progress ) {
        return;
    }
    const auto lifetime = veh_self.get_safe_reference();
    const farm_operation_context operation( veh_self, here );
    veh_self.farming_in_progress = true;
    const on_out_of_scope finish( [lifetime]() {
        if( lifetime ) {
            lifetime->farming_in_progress = false;
        }
    } );
    for( const farm_part_snapshot &tool : farm_parts( veh_self, here, "REAPER" ) ) {
        if( !operation.valid() ) {
            return;
        }
        int index = tool.resolve( veh_self, here, "REAPER" );
        if( index < 0 ) {
            continue;
        }
        const tripoint_bub_ms position = here.get_bub( tool.position );
        const vpart_info &info = veh_self.part( index ).info();
        // Retain the native mechanical yield draws, including empty tiles.
        const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                here.world();
        int plant_count = std::max( 1, static_cast<int>( ccb::sim::random::range( here.world(),  1,
                                    info.bonus ) *
                                    options_manager::get_option<float>( wr != nullptr ? wr->options() :
                                            nullptr, "CROP_HARVEST_MULTIPLIER" ) ) );
        int seed_count = ccb::sim::random::range( here.world(),  1, 3 );
        const units::volume max_pickup_volume = info.size / 20;
        item *original = iexamine::get_seed_at( here, position );
        const int64_t seed_identity = original ? original->uid().get_value() : 0;
        ccb::domains::maps::grow_plant( here,  position, operation.actor() );
        if( !operation.valid() ) {
            return;
        }
        index = tool.resolve( veh_self, here, "REAPER" );
        item *seed = iexamine::get_seed_at( here, position );
        if( index < 0 || !seed || seed->uid().get_value() != seed_identity ||
            seed->typeId() == itype_fungal_seeds || seed->typeId() == itype_marloss_seed ) {
            continue;
        }
        if( iexamine::is_plant_overgrown( here, position ) ) {
            plant_count = 0;
            seed_count = 0;
        } else if( !iexamine::is_plant_harvestable( here, position ) ) {
            continue;
        }
        const item seed_snapshot = *seed;
        const ter_id terrain = here.ter( position );
        const furn_str_id furniture = here.furn( position ).id();
        const int stage_idx = iexamine::get_plant_current_stage_idx_from_effective( here, position );
        const std::string stage = stage_idx >= 0 ?
                                  seed_snapshot.type->seed->get_growth_stages()[stage_idx].first.str() : "";

        here.furn_set( position, furn_str_id::NULL_ID() );
        here.i_clear( position );
        std::vector<item_location> products;
        for( item &value : iexamine::get_harvest_items(
                 *seed_snapshot.type, plant_count, seed_count, false,
                 calendar::now( veh_self.world() != nullptr ? veh_self.world() : here.world() ) ) ) {
            item &stored = ccb::domains::maps::add_item_unprocessed( here,  position, std::move( value ) );
            if( !stored.is_null() ) {
                products.emplace_back( map_cursor( here, tool.position ), &stored );
            }
        }
        // The old crop and its complete yield are settled before any hook.
        // An unattended vehicle has no character to receive these effects.
        if( Character *who = operation.actor() ) {
            if( wr != nullptr && wr->events() != nullptr ) {
                wr->events()->send<event_type::character_harvests_plant>(
                    who->getID(), tool.position.raw(), seed_snapshot.typeId(), furniture,
                    plant_count, seed_count );
            }
            if( !operation.valid() ) {
                return;
            }
            iexamine::run_plant_lifecycle_event(
            "harvest", *who, here, position, seed_snapshot, stage, stage, {}, {
                { "plant_count", static_cast<double>( plant_count ) },
                { "seed_count", static_cast<double>( seed_count ) },
                {
                    "actor_is_npc", !( ( who->world() != nullptr &&who->world()->controls() != nullptr ) ?
                                       who->world()->controls()->controlled( *who ) :
                                       who->has_native_player_control() ) ? 1.0 : 0.0
                }
            }, furniture );
        }
        if( !operation.valid() ) {
            return;
        }
        if( here.is_reality_bubble() ) {
            sounds::sound( here.world() != nullptr ? here.world() : veh_self.world(), position,
                           ccb::sim::random::range( here.world(), 10, 25 ),
                           sounds::sound_t::combat, _( "Swish" ), false, "vehicle", "reaper" );
        }
        // Only collect this harvest, never a new crop placed by a callback.
        if( !collect_reaper_products( veh_self, here, operation, tool, position, terrain,
                                      max_pickup_volume, products ) ) {
            return;
        }
    }
}

void ccb::domains::vehicles::interaction::operate_planter( vehicle &veh_self,  map &here )
{
    const ccb::sim::WorldRuntime *const mp_wr = here.world();
    if( ( mp_wr != nullptr && mp_wr->mp_hooks() != nullptr &&
          mp_wr->mp_hooks()->is_client_mode( *mp_wr ) ) ||
        veh_self.farming_in_progress ) {
        return;
    }
    const auto lifetime = veh_self.get_safe_reference();
    const farm_operation_context operation( veh_self, here );
    veh_self.farming_in_progress = true;
    const on_out_of_scope finish( [lifetime]() {
        if( lifetime ) {
            lifetime->farming_in_progress = false;
        }
    } );
    for( const farm_part_snapshot &tool : farm_parts( veh_self, here, "PLANTER" ) ) {
        if( !operation.valid() ) {
            return;
        }
        int index = tool.resolve( veh_self, here, "PLANTER" );
        if( index < 0 ) {
            continue;
        }
        const tripoint_bub_ms position = here.get_bub( tool.position );
        if( here.has_flag_furn( ter_furn_flag::TFLAG_PLANT, position ) ) {
            continue;
        }
        vehicle_stack seeds = veh_self.get_items( veh_self.part( index ) );
        const auto seed = std::find_if( seeds.begin(), seeds.end(), []( const item & value ) {
            return value.is_seed() && value.count() > 0;
        } );
        if( seed == seeds.end() ) {
            continue;
        }
        const ter_id terrain = here.ter( position );
        const bool plant = north_america::canonical_soil( terrain ) == ter_t_dirtmound &&
                           here.furn( position ) == furn_str_id::NULL_ID() && here.i_at( position ).empty();
        if( !plant && veh_self.part( index ).info().has_flag( "ADVANCED_PLANTER" ) ) {
            continue;
        }
        const bool damage_planter = !plant && !here.has_flag( ter_furn_flag::TFLAG_PLOWABLE,
                                    position );
        item planted = *seed;
        if( planted.count_by_charges() ) {
            planted.charges = 1;
        }
        ccb::domains::items::set_age( planted,  0_turns, calendar::now( here.world() ) );
        // Debit cargo before placement, damage or event callbacks can reenter.
        if( seed->count_by_charges() && seed->charges > 1 ) {
            --seed->charges;
            ccb::domains::vehicles::kinematics::invalidate_mass( veh_self );
        } else {
            seeds.erase( seed );
        }
        if( plant ) {
            here.set( position, north_america::planted_soil( terrain ), furn_f_plant_seed );
        }
        item &stored = here.add_item( position, std::move( planted ) );
        if( !operation.valid() ) {
            return;
        }
        const item_location planted_seed = stored.is_null() ? item_location() :
                                           item_location( map_cursor( here, tool.position ), &stored );
        index = tool.resolve( veh_self, here, "PLANTER" );
        if( index < 0 ) {
            continue;
        }
        if( damage_planter ) {
            ccb::domains::vehicles::collision::damage( veh_self,  here, index,
                    ccb::sim::random::range( here.world(),  1, 10 ), damage_bash, false );
            if( !operation.valid() ) {
                return;
            }
            if( here.is_reality_bubble() ) {
                sounds::sound( here.world() != nullptr ? here.world() : veh_self.world(), position,
                               ccb::sim::random::range( here.world(),  10, 20 ),
                               sounds::sound_t::combat, _( "Clink" ), false,
                               "smash_success", "hit_vehicle" );
            }
        }
        if( !plant || !planted_seed ) {
            continue; // A basic planter can spill seeds on untilled ground.
        }
        Character *who = operation.actor();
        if( !who ) {
            continue;
        }
        const itype_id seed_type = planted_seed->typeId();
        if( const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                here.world();
            wr != nullptr && wr->events() != nullptr ) {
            wr->events()->send<event_type::character_plants_seed>(
                who->getID(), tool.position.raw(), seed_type, furn_f_plant_seed );
        }
        if( !operation.valid() ) {
            return;
        }
        if( !planted_seed || planted_seed->typeId() != seed_type ||
            planted_seed.pos_abs() != tool.position ||
            iexamine::get_seed_at( here, position ) != planted_seed.get_item() ||
            here.furn( position ) != furn_f_plant_seed ) {
            continue;
        }
        iexamine::run_plant_lifecycle_event(
        "plant", *who, here, position, *planted_seed, "GROWTH_SEED", "GROWTH_SEED", {}, {
            {
                "actor_is_npc", !( ( who->world() != nullptr &&who->world()->controls() != nullptr ) ?
                                   who->world()->controls()->controlled( *who ) :
                                   who->has_native_player_control() ) ? 1.0 : 0.0
            }
        } );
    }
}

void ccb::domains::vehicles::interaction::operate_scoop( vehicle &veh_self,  map &here )
{
    for( const vpart_reference &vp : veh_self.get_enabled_parts( "SCOOP" ) ) {
        const size_t scoop = vp.part_index();
        const int chance_to_damage_item = 9;
        const units::volume max_pickup_volume = vp.info().size / 10;
        const std::array<std::string, 4> sound_msgs = {{
                _( "Whirrrr" ), _( "Ker-chunk" ), _( "Swish" ), _( "Cugugugugug" )
            }
        };
        if( here.is_reality_bubble() ) { // TODO: Make sound handling map aware.
            sounds::sound( here.world() != nullptr ? here.world() : veh_self.world(),
                           veh_self.bub_part_pos( here, scoop ),
                           ccb::sim::random::range( here.world(),  20, 35 ),
                           sounds::sound_t::combat, random_entry_ref( here.world(),  sound_msgs ),
                           false, "vehicle", "scoop" );
        }
        std::vector<tripoint_bub_ms> parts_points;
        parts_points.reserve( 8 );
        for( const tripoint_bub_ms &current :
             here.points_in_radius( veh_self.bub_part_pos( here, scoop ), 1 ) ) {
            parts_points.push_back( current );
        }
        for( const tripoint_bub_ms &position : parts_points ) {
            ccb::domains::maps::mop_spills( here,  position );
            if( !here.has_items( position ) ) {
                continue;
            }
            item *that_item_there = nullptr;
            map_stack items = here.i_at( position );
            if( here.has_flag( ter_furn_flag::TFLAG_SEALED, position ) ) {
                // Ignore it. Street sweepers are not known for their ability to harvest crops.
                continue;
            }
            for( item &it : items ) {
                if( it.volume() < max_pickup_volume ) {
                    that_item_there = &it;
                    break;
                }
            }
            if( !that_item_there ) {
                continue;
            }
            if( ccb::sim::random::chance( here.world(),  chance_to_damage_item ) &&
                that_item_there->damage() < that_item_there->max_damage() ) {
                //The scoop will not destroy the item, but it may damage it a bit.
                ccb::domains::items::inc_damage( *( that_item_there ) );
                //The scoop gets a lot louder when breaking an item.
                if( here.is_reality_bubble() ) { // TODO: Make sound handling map aware.
                    sounds::sound( here.world() != nullptr ? here.world() : veh_self.world(),
                                   position, ccb::sim::random::range( here.world(),  10,
                                           that_item_there->volume() * 2 / 250_ml + 10 ),
                                   sounds::sound_t::combat, _( "BEEEThump" ), false,
                                   "vehicle", "scoop_thump" );
                }
            }
            //This attempts to add the item to the scoop inventory and if successful, removes it from the map.
            if( veh_self.add_item( here, vp.part(), *that_item_there ) ) {
                here.i_rem( position, that_item_there );
            } else {
                break;
            }
        }
    }
}

void ccb::domains::vehicles::interaction::alarm( vehicle &veh_self,  map &here )
{
    if( ccb::sim::random::chance( here.world(),  4 ) ) {
        //first check if the alarm is still installed
        bool found_alarm = ccb::domains::vehicles::interaction::has_security_working( veh_self,  here );

        //if alarm found, make noise, else set alarm disabled
        if( found_alarm ) {
            if( here.is_reality_bubble() ) { // TODO: Make sound handling map aware.
                const std::array<std::string, 4> sound_msgs = { {
                        _( "WHOOP WHOOP" ), _( "NEEeu NEEeu NEEeu" ), _( "BLEEEEEEP" ), _( "WREEP" )
                    }
                };
                sounds::sound( here.world() != nullptr ? here.world() : veh_self.world(),
                               veh_self.pos_bub( here ),
                               static_cast<int>( ccb::sim::random::range( here.world(), 45, 80 ) ),
                               sounds::sound_t::alarm, random_entry_ref( here.world(),  sound_msgs ),
                               false, "vehicle", "car_alarm" );
            }
            if( ccb::sim::random::chance( here.world(),  1000 ) ) {
                veh_self.is_alarm_on = false;
            }
        } else {
            veh_self.is_alarm_on = false;
        }
    }
}
