#include "domains/crafting/farming.h"
#include "domains/crafting/farming_split_internal.h"

#include "activities/activity_actor_definitions.h"
#include "activities/player_activity.h"
#include "domains/character/character.h"
#include "domains/character/character_action_guard.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/iexamine/iexamine.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/map/map.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/mapdata.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/json.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/translations.h"
#include "domains/worldgen/plant_climate.h"
#include "domains/worldgen/weather.h"
#include "item.h"
#include "sim/world/world_runtime.h"
#include "sim/world/world_session_hooks.h"

void farming_command::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "action", static_cast<int>( action ) );
    out.member( "target", target );
    out.member( "seed", seed );
    out.member( "seed_type", seed_type );
    out.member( "material", material );
    out.member( "drink", drink );
    out.member( "pick", pick );
    out.member( "tap", tap );
    out.member( "container", container );
    out.member( "sap_destination", sap_destination );
    out.end_object();
}

void farming_command::deserialize( const JsonObject &data )
{
    const int value = data.get_int( "action" );
    if( value < static_cast<int>( farming_action::plant ) ||
        value > static_cast<int>( farming_action::relay_plant_corn ) ) {
        data.throw_error_at( "action", "Invalid farming operation" );
    }
    action = static_cast<farming_action>( value );
    data.read( "target", target, true );
    data.read( "seed", seed );
    data.read( "seed_type", seed_type );
    data.read( "material", material );
    drink = data.get_bool( "drink", false );
    pick = data.get_bool( "pick", true );
    data.read( "tap", tap );
    data.read( "container", container );
    data.read( "sap_destination", sap_destination );
}

farming_command capture_farming_command( Character &who, map &here,
        const tripoint_abs_ms &position, farming_action action )
{
    farming_command result;
    result.action = action;
    if( !here.inbounds( position ) ) {
        result.target.position = position;
        return result;
    }
    result.target = tool_activity_target::capture( here, position );
    const tripoint_bub_ms tile = here.get_bub( position );
    if( here.inbounds( tile ) && here.furn( tile )->plant ) {
        if( item *seed = iexamine::get_seed_at( here, tile ) ) {
            result.seed = capture_item_source( who, item_location( map_cursor( here, position ), seed ) );
            result.seed_type = seed->typeId();
        }
    }
    return result;
}

item *resolve_planted_seed( map &here, const item_source &source )
{
    if( source.kind != "map" || source.path.size() != 1 || !here.inbounds( source.position ) ) {
        return nullptr;
    }
    const tripoint_bub_ms position = here.get_bub( source.position );
    if( !here.furn( position )->plant ) {
        return nullptr;
    }
    // Crop furniture is sealed to keep its seed out of pickup and crafting.
    // Resolve only the planted seed, never other contents of the sealed tile.
    item *seed = iexamine::get_seed_at( here, position );
    return seed && seed->uid().get_value() == source.path.front() ? seed : nullptr;
}

namespace
{
const itype_id relay_winter_wheat_seed( "seed_red_winter_wheat" );

bool execute_gather_command( Character &who, map &here, const tripoint_bub_ms &tile,
                             const farming_command &command, bool automatic_harvest,
                             const character_action_guard &lifetime )
{
    const furn_t &furn = here.furn( tile ).obj();
    const ter_t &terrain = here.ter( tile ).obj();
    const bool allowed = here.has_furn( tile ) ?
                         ( furn.has_examine( iexamine::harvest_furn ) ||
                           furn.has_examine( iexamine::harvest_furn_nectar ) ) :
                         ( terrain.has_examine( iexamine::harvest_ter ) ||
                           terrain.has_examine( iexamine::harvest_ter_nectar ) ||
                           terrain.has_examine( iexamine::tree_hickory ) );
    if( command.seed || !allowed || who.is_mounted() ) {
        return false;
    }
    who.assign_activity( harvest_activity_actor( here, tile, automatic_harvest ) );
    return lifetime && who.mind().activity.id() == activity_id( "ACT_HARVEST" );
}

bool execute_plant_command( Character &who, map &here, const tripoint_bub_ms &tile,
                            const farming_command &command, ccb::sim::WorldRuntime *wr,
                            const character_action_guard &lifetime )
{
    if( command.seed || !command.material.is_valid() || !command.material->seed ||
        !here.i_at( tile ).empty() ||
        !here.has_flag_ter_or_furn( command.material->seed->required_terrain_flag, tile ) ||
        wr->weather() == nullptr ||
        !warm_enough_to_plant( *wr->weather(), tile, command.material ).success() ) {
        return false;
    }
    const auto usable_seed = [&who]( const item & it ) {
        return craft_reservation::usable_by_automation( who.world(), it );
    };
    const bool available = command.material->count_by_charges() ?
                           who.has_charges( command.material, 1, usable_seed ) :
                           who.has_amount( command.material, 1, false, usable_seed );
    if( !available ) {
        return false;
    }
    iexamine::plant_seed( who, tile, command.material );
    return lifetime && who.mind().activity.id() == activity_id( "ACT_PLANT_SEED" );
}

bool execute_harvest_or_clear_command( Character &who, map &here, const tripoint_bub_ms &tile,
                                       const farming_command &command,
                                       const character_action_guard &lifetime,
                                       const safe_reference<map> &context )
{
    if( !command.seed ) {
        return false;
    }
    const auto generation = who.mind().activity.identity_generation();
    ccb::domains::maps::grow_plant( here, tile, &who );
    if( !lifetime || !context || who.mind().activity.identity_generation() != generation ||
        !resolve_planted_seed( here, *command.seed ) ) {
        return false;
    }
    const tripoint_bub_ms current_tile = here.get_bub( command.target.position );
    if( command.action == farming_action::harvest ) {
        const bool green = command.material == itype_id( "raw_edamame" );
        if( green ? !iexamine::can_harvest_edamame( here, current_tile ) :
            !iexamine::is_plant_harvestable( here, current_tile ) ) {
            return false;
        }
        iexamine::harvest_plant( who, current_tile, false, green );
    } else {
        if( !iexamine::is_plant_overgrown( here, current_tile ) ) {
            return false;
        }
        iexamine::clear_overgrown( who, current_tile );
    }
    return true;
}

} // namespace

bool is_crop_sheltered( const map &here, const tripoint_bub_ms &p )
{
    return p.z() < 0 || here.has_flag( ter_furn_flag::TFLAG_INDOORS, p ) ||
           ( here.has_loaded_submap( p + tripoint::above ) && ccb::domains::maps::is_roofed( here, p ) );
}

bool can_relay_plant_corn( map &here, const tripoint_bub_ms &p )
{
    const item *wheat = iexamine::get_seed_at( here, p );
    return wheat && wheat->typeId() == relay_winter_wheat_seed && !is_crop_sheltered( here, p ) &&
           here.furn( p )->has_flag( ter_furn_flag::TFLAG_PLANT ) &&
           iexamine::is_plant_mature( here, p ) && !iexamine::is_plant_overgrown( here, p ) &&
           !relay_crop_at( here, p );
}

bool execute_farming_command( Character &who, const farming_command &command, bool auto_forage )
{
    ccb::sim::WorldRuntime *const wr = who.world();
    cata_assert( wr != nullptr && wr->active_map_context() != nullptr );
    map &here = wr->current_map();
    const tripoint_abs_ms position = command.target.position;
    // An automatic harvest can be queued after walking spends the current moves.
    const bool automatic_harvest = auto_forage && command.action == farming_action::gather;
    const bool is_client = wr->mp_hooks() != nullptr && wr->mp_hooks()->is_client_mode( *wr );
    if( is_client || who.mind().activity || who.is_dead_state() ||
        ( who.get_moves() <= 0 && !automatic_harvest ) || !here.inbounds( position ) ||
        position.z() != who.pos_abs().z() || rl_dist( who.pos_abs(), position ) > 1 ||
        !command.target.matches( here ) ) {
        return false;
    }
    const tripoint_bub_ms tile = here.get_bub( position );
    if( command.seed ) {
        if( command.seed->position != position ) {
            return false;
        }
        const item *original = resolve_planted_seed( here, *command.seed );
        if( !original || original->typeId() != command.seed_type ) {
            return false;
        }
    } else if( here.furn( tile )->plant && iexamine::get_seed_at( here, tile ) ) {
        return false;
    }
    const character_action_guard lifetime( who );
    const auto context = here.get_context_reference();
    switch( command.action ) {
        case farming_action::maple_tap:
        case farming_action::maple_untap:
        case farming_action::maple_add_container:
        case farming_action::maple_remove_container:
        case farming_action::maple_sap:
            return !command.seed && ccb::internal::farming_split::run_work_maple_tree( who, here, command );
        case farming_action::flower:
            return !command.seed && ccb::internal::farming_split::run_harvest_flower( who, here, command );
        case farming_action::fungus:
            if( command.seed || !here.furn( tile )->has_examine( iexamine::fungus ) ) {
                return false;
            }
            who.add_msg_if_player( _( "The %s crumbles into spores!" ), here.furnname( tile ) );
            here.furn_set( tile, furn_str_id::NULL_ID() );
            who.mod_moves( -to_moves<int>( 1_seconds ) / 2 );
            fungal_effects().create_spores( here, tile, &who );
            return true;
        case farming_action::marloss:
        case farming_action::hickory_roots:
            return !command.seed &&
                   ccb::internal::farming_split::run_harvest_special_tree( who, here, command );
        case farming_action::gather:
            return execute_gather_command( who, here, tile, command, automatic_harvest, lifetime );
        case farming_action::forage:
            if( command.seed || who.is_mounted() ||
                !here.ter( tile )->has_examine( iexamine::shrub_wildveggies ) ) {
                return false;
            }
            who.assign_activity( forage_activity_actor( position ) );
            return lifetime && who.mind().activity.id() == activity_id( "ACT_FORAGE" );
        case farming_action::plant:
            return execute_plant_command( who, here, tile, command, wr, lifetime );
        case farming_action::fertilize:
            if( !command.seed && !here.ter( tile )->terrain_growth ) {
                return false;
            }
            iexamine::fertilize_plant( who, tile, command.material );
            return lifetime && who.mind().activity.id() == activity_id( "ACT_FERTILIZE_PLANT" );
        case farming_action::harvest:
        case farming_action::clear:
            return execute_harvest_or_clear_command( who, here, tile, command, lifetime, context );
        case farming_action::water:
            if( !command.seed || !iexamine::can_water_plant( who, tile ) ) {
                return false;
            }
            iexamine::water_plant( who, tile );
            return true;
        case farming_action::relay_plant_corn:
            return command.seed &&
                   ccb::internal::farming_split::run_plant_relay_corn( who, here, tile, command );
    }
    return false;
}
