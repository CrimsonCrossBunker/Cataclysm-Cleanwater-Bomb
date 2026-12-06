#include "domains/vehicles/vehicle_control.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/vehicles/vpart_range.h"

#include "domains/items/active_item_cache.h"
#include "domains/systems/calendar.h"
#include "domains/character/character_id.h"
#include "domains/character/effect.h"
#include "domains/systems/global_vars.h"
#include "domains/items/item_location.h"
#include "domains/items/item_stack.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/point.h"
#include "domains/systems/safe_reference.h"
#include "domains/dialogue/talker.h"
#include "domains/map/tileray.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_uid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <list>
#include <map>
#include <memory>
#include <numeric>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_bitset.h"
#include "domains/systems/cata_utility.h"
#include "domains/map/clzones.h"
#include "domains/systems/colony.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enum_traits.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/npc/faction.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/hsv_color.h"
#include "domains/items/item_components.h"
#include "domains/items/item_group.h"
#include "domains/items/item_uid.h"
#include "domains/items/itype.h"
#include "domains/systems/json.h"
#include "domains/systems/json_loader.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapbuffer.h"
#include "domains/map/mapdata.h"
#include "domains/items/material.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap_ui.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe.h"
#include "domains/systems/ret_val.h"
#include "domains/systems/rng.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_palette.h"
#include "domains/vehicles/vehicle_part_location.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/worldgen/weather_type.h"

#include "domains/vehicles/vehicle_internal.h"
#include "domains/vehicles/vehicle_work_types.h"
#include "domains/systems/enum_conversions.h"
#include "domains/map/map_selector.h"
#include "domains/crafting/requirements.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"

namespace ccb::internal::vehicle_split
{

const efftype_id effect_harnessed( "harnessed" );
const fault_id fault_engine_immobiliser( "fault_engine_immobiliser" );
const fault_id fault_flat_tire_riding_on_rims( "fault_flat_tire_riding_on_rims" );
const fault_id fault_punctured_tires( "fault_punctured_tires" );
const itype_id fuel_type_animal( "animal" );
const itype_id fuel_type_battery( "battery" );
const itype_id fuel_type_mana( "mana" );
const itype_id fuel_type_muscle( "muscle" );
const itype_id fuel_type_wind( "wind" );
const itype_id itype_battery( "battery" );
const vpart_location_id vpart_location_on_roof( "on_roof" );
const vpart_location_id vpart_location_structure( "structure" );
const vproto_id vehicle_prototype_none( "none" );
const std::string flag_APPLIANCE( "APPLIANCE" );
const std::string flag_WIRING( "WIRING" );
const translation power_grid_name = to_translation( "power grid" );

int get_turn_from_angle( const units::angle &angle, const tripoint_abs_ms &vehpos,
                         const tripoint_abs_ms &target, bool reverse )
{
    if( angle > 10.0_degrees && angle <= 45.0_degrees ) {
        return reverse ? 4 : 1;
    } else if( angle > 45.0_degrees && angle <= 90.0_degrees ) {
        return 3;
    } else if( angle > 90.0_degrees && angle < 180.0_degrees ) {
        return reverse ? 1 : 4;
    } else if( angle < -10.0_degrees && angle >= -45.0_degrees ) {
        return reverse ? -4 : -1;
    } else if( angle < -45.0_degrees && angle >= -90.0_degrees ) {
        return -3;
    } else if( angle < -90.0_degrees && angle > -180.0_degrees ) {
        return reverse ? -1 : -4;
        // edge case of being exactly on the button for the target.
        // just keep driving, the next path point will be picked up.
    } else if( ( angle == 180_degrees || angle == -180_degrees ) && vehpos == target ) {
        return 0;
    }
    return 0;
}

bool is_sm_tile_over_water( const ccb::sim::WorldRuntime *world,
                             const tripoint_abs_ms &real_global_pos )
{
    tripoint_abs_sm smp;
    point_sm_ms_ib p;
    std::tie( smp, p ) = project_remain < coords::sm > ( real_global_pos );
    mapbuffer *const mb = world != nullptr ? world->submaps() : nullptr;
    const submap *sm = mb != nullptr ? mb->lookup_submap( smp ) : nullptr;
    if( sm == nullptr ) {
        debugmsg( "is_sm_tile_over_water(): couldn't find submap %s", smp.to_string() );
        return false;
    }

    if( p.x() < 0 || p.x() >= SEEX || p.y() < 0 || p.y() >= SEEY ) {
        debugmsg( "err %s", p.to_string() );
        return false;
    }

    return ( sm->get_ter( p ).obj().has_flag( ter_furn_flag::TFLAG_CURRENT ) ||
             sm->get_furn( p ).obj().has_flag( ter_furn_flag::TFLAG_CURRENT ) );
}

bool is_sm_tile_outside( const ccb::sim::WorldRuntime *world,
                         const tripoint_abs_ms &real_global_pos )
{
    tripoint_abs_sm smp;
    point_sm_ms_ib p;
    std::tie( smp, p ) = project_remain < coords::sm > ( real_global_pos );
    mapbuffer *const mb = world != nullptr ? world->submaps() : nullptr;
    const submap *sm = mb != nullptr ? mb->lookup_submap( smp ) : nullptr;
    if( sm == nullptr ) {
        debugmsg( "is_sm_tile_outside(): couldn't find submap %s", smp.to_string() );
        return false;
    }

    if( p.x() < 0 || p.x() >= SEEX || p.y() < 0 || p.y() >= SEEY ) {
        debugmsg( "err %s", p.to_string() );
        return false;
    }

    return !( sm->get_ter( p ).obj().has_flag( ter_furn_flag::TFLAG_INDOORS ) ||
              sm->get_furn( p ).obj().has_flag( ter_furn_flag::TFLAG_INDOORS ) );
}

ccb::sim::vehicles::VehicleTopologyGraph build_vehicle_topology_graph( const vehicle &veh )
{
    std::vector<ccb::sim::vehicles::PartNode> nodes;
    const int total_parts = veh.part_count();
    nodes.reserve( static_cast<size_t>( std::max( total_parts, 0 ) ) );
    for( int i = 0; i < total_parts; ++i ) {
        const vehicle_part &vp = veh.part( i );
        const vpart_info &vpi = vp.info();
        ccb::sim::vehicles::PartNode node;
        node.part_index = i;
        node.mount = ccb::sim::vehicles::MountCoord3{ vp.mount.x(), vp.mount.y(), vp.mount_level };
        node.structural = ( vpi.location == vpart_location_structure );
        node.removed = vp.removed;
        node.carried = vp.has_flag( vp_flag::carried_flag );
        node.protrusion = vpi.has_flag( "PROTRUSION" );
        node.fake = vp.is_fake;
        nodes.push_back( node );
    }
    ccb::sim::vehicles::VehicleTopologyGraph graph;
    graph.rebuild( std::move( nodes ) );
    return graph;
}

} // namespace ccb::internal::vehicle_split

namespace
{

constexpr units::mass VEHICLE_JACK_LIMIT = 8500_kilogram; // 8500kg ( 8.5 metric tonnes )

const quality_id qual_JACK( "JACK" );
const quality_id qual_SELF_JACK( "SELF_JACK" );
const skill_id skill_mechanics( "mechanics" );
const trait_id trait_DEBUG_HS( "DEBUG_HS" );

bool vehicle_work_can_lift( Character &who, map &here, vehicle &target, const vpart_info &info,
                            const tripoint_bub_ms &position )
{
    if( !info.has_flag( "NEEDS_JACKING" ) ) {
        item base( info.base_item );
        return ccb::domains::character::can_lift( who,  base ) ||
               ccb::domains::character::best_nearby_lifting_assist( who,  position ) >= base.weight();
    }
    if( here.ter( position )->has_flag( ter_furn_flag::TFLAG_LIQUID ) ) {
        return false;
    }
    if( ccb::domains::character::can_lift( who,  target, here ) ) {
        return true;
    }
    const int quality = vehicle_jack_quality( here, target );
    return available_vehicle_jack_quality( who, here, target ) >= quality ||
           has_vehicle_self_jack( target, quality );
}

} // namespace

namespace io
{
template<>
std::string enum_to_string<vehicle_action>( vehicle_action stage )
{
    switch( stage ) {
        case VEHICLE_INSTALL:
            return "VEHICLE_INSTALL";
        case VEHICLE_REPAIR:
            return "VEHICLE_REPAIR";
        case VEHICLE_REFILL:
            return "VEHICLE_REFILL";
        case VEHICLE_REMOVE:
            return "VEHICLE_REMOVE";
        case VEHICLE_REMOVE_APPLIANCE:
            return "VEHICLE_REMOVE_APPLIANCE";
        case VEHICLE_MEND_FAULTS:
            return "VEHICLE_MEND_FAULTS";
        case VEHICLE_SIPHON:
            return "VEHICLE_SIPHON";
        case VEHICLE_UNLOAD:
            return "VEHICLE_UNLOAD";
        case VEHICLE_SHAPE:
            return "VEHICLE_SHAPE";
        case VEHICLE_ASSIGN_CREW:
            return "VEHICLE_ASSIGN_CREW";
        case VEHICLE_RELABEL:
            return "VEHICLE_RELABEL";
        case VEHICLE_QUIT:
            return "VEHICLE_QUIT";
        default:
            return "VEHICLE_LAST";
    }
}
} // namespace io

void vehicle_work_selection::serialize( JsonOut &out ) const
{
    out.start_object();
    out.member( "operation", static_cast<int>( action ) );
    out.member( "origin", origin );
    out.member( "position", position );
    out.member( "mount", mount.xy() );
    if( mount.z() != 0 ) {
        out.member( "mount_level", mount.z() );
    }
    out.member( "vehicle", vehicle_uid );
    out.member( "part", part_uid );
    out.member( "owner", owner );
    out.member( "part_type", part_type );
    out.member( "allow_theft", allow_theft );
    out.member( "allow_flight_loss", allow_flight_loss );
    out.member( "allow_fold_loss", allow_fold_loss );
    if( action == VEHICLE_REFILL ) {
        out.member( "fuel", refill );
        out.member( "allow_refill_theft", allow_refill_theft );
    }
    if( action == VEHICLE_INSTALL || action == VEHICLE_SHAPE ) {
        out.member( "variant", variant );
    }
    if( action == VEHICLE_INSTALL && direction ) {
        out.member( "direction", *direction );
    }
    out.end_object();
}

void vehicle_work_selection::deserialize( const JsonObject &data )
{
    const int operation = data.get_int( "operation" );
    if( ( operation < VEHICLE_INSTALL || operation > VEHICLE_REMOVE_APPLIANCE ) &&
        operation != VEHICLE_SHAPE ) {
        data.throw_error_at( "operation", "Unsupported vehicle work operation" );
    }
    action = static_cast<vehicle_action>( operation );
    data.read( "origin", origin, true );
    data.read( "position", position, true );
    point_rel_ms planar_mount;
    data.read( "mount", planar_mount, true );
    mount = tripoint_rel_ms( planar_mount, data.get_int( "mount_level", 0 ) );
    vehicle_uid = data.get_int64( "vehicle" );
    part_uid = data.get_int64( "part" );
    data.read( "owner", owner, true );
    data.read( "part_type", part_type, true );
    allow_theft = data.get_bool( "allow_theft", false );
    allow_flight_loss = data.get_bool( "allow_flight_loss", false );
    allow_fold_loss = data.get_bool( "allow_fold_loss", false );
    if( action == VEHICLE_REFILL ) {
        data.read( "fuel", refill, true );
        allow_refill_theft = data.get_bool( "allow_refill_theft", false );
    } else if( action == VEHICLE_INSTALL || action == VEHICLE_SHAPE ) {
        variant = data.get_string( "variant", "" );
        if( action == VEHICLE_INSTALL && data.has_member( "direction" ) ) {
            direction = data.get_float( "direction" );
        }
    }
}

double vehicle_jack_quality( map &here, const vehicle &veh )
{
    const units::quantity<double, units::mass::unit_type> mass = std::min( veh.total_mass( here ),
        VEHICLE_JACK_LIMIT );
    return std::ceil( mass / lifting_quality_to_mass( 1 ) );
}

int available_vehicle_jack_quality( Character &who, map &here, vehicle &target )
{
    const tripoint_bub_ms origin = who.pos_bub( here );
    const int mech = who.is_mounted() ? who.body_state().mounted_creature->mech_str_addition() + 10 : 0;
    return std::max( { who.max_quality( qual_JACK ), mech,
                       map_selector( here, origin, pickup_range ).max_quality( qual_JACK ),
                       vehicle_selector( here, origin, 2, true, target ).max_quality( qual_JACK ) } );
}

bool has_vehicle_self_jack( vehicle &target, int quality )
{
    for( const vpart_reference &entry : target.get_avail_parts( "SELF_JACK" ) ) {
        if( entry.part().get_base().has_quality( qual_SELF_JACK, quality ) ) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> vehicle_part_removal_denial( const vehicle &target,
        const vehicle_part &part )
{
    const vpart_info &info = part.info();
    if( const craft_reservation_index *const idx = try_get_craft_reservations(
                target.world() != nullptr ? target.world() : part.get_base().runtime_state().world ) ) {
        if( idx->vehicle_part_reserved( part.get_base().uid().get_value() ) ) {
            return _( "A craft in progress is using this part.\n" );
        }
    }
    if( target.has_part( "NO_MODIFY_VEHICLE" ) && !info.has_flag( "SIMPLE_PART" ) &&
        !info.has_flag( "SMASH_REMOVE" ) ) {
        return _( "This vehicle cannot be modified in this way.\n" );
    }
    if( info.has_flag( "NO_UNINSTALL" ) ) {
        return _( "This part cannot be uninstalled.\n" );
    }
    return std::nullopt;
}

vehicle_installation_skills additional_vehicle_installation_skills( vehicle &target,
        const point_rel_ms &mount, const vpart_info &info )
{
    vehicle_installation_skills skills;
    if( info.has_flag( "ENGINE" ) && info.has_flag( "E_HIGHER_SKILL" ) ) {
        for( const vpart_reference &engine : target.get_avail_parts( "ENGINE" ) ) {
            if( engine.has_feature( "E_HIGHER_SKILL" ) ) {
                ++skills.engines;
                skills.engine_skill = skills.engine_skill / 2 + 8;
            }
        }
    }
    if( info.has_flag( "STEERABLE" ) ) {
        std::set<int> axles;
        for( const int index : target.steering ) {
            const vehicle_part &wheel = target.part( index );
            if( !wheel.info().has_flag( "TRACKED" ) ) {
                axles.insert( wheel.mount.x() );
            }
        }
        if( !axles.empty() && !axles.count( mount.x() ) ) {
            skills.steering_skill = static_cast<int>( axles.size() ) + 5;
        }
    }
    return skills;
}

time_duration vehicle_work_duration( vehicle_action action, const Character &who,
                                     const vehicle &target, const vpart_info &info,
                                     const vehicle_part *part )
{
    if( who.has_trait( trait_DEBUG_HS ) ) {
        return 1_seconds;
    }
    switch( action ) {
        case VEHICLE_INSTALL:
            return info.install_time( who );
        case VEHICLE_REPAIR:
            if( part && part->is_broken() ) {
                return info.install_time( who );
            }
            return part && part->is_repairable() ?
                   info.repair_time( who ) * ccb::domains::items::repairable_levels( part->get_base() ) : 0_seconds;
        case VEHICLE_REMOVE:
        case VEHICLE_REMOVE_APPLIANCE:
            return info.removal_time( who );
        case VEHICLE_REFILL:
            return target.is_appliance() ? 5_minutes : 0_seconds;
        default:
            return 0_seconds;
    }
}

bool can_refill_vehicle_part( const vehicle_part &part, const item &source )
{
    if( part.is_tank() ) {
        return ccb::domains::items::is_watertight_container( source ) &&
               ccb::domains::items::num_item_stacks( source ) == 1 &&
               part.can_reload( source.only_item() );
    }
    return part.is_fuel_store() &&
           ( part.can_reload( source ) || ccb::domains::items::can_reload_with( part.get_base(),  source, true ) );
}

bool vehicle_work_in_reach( const Character &who, map &here, const vehicle &target )
{
    for( const tripoint_bub_ms &position : here.points_in_radius( who.pos_bub( here ), 1 ) ) {
        const auto at = here.veh_at( position );
        if( at && &at->vehicle() == &target ) {
            return true;
        }
    }
    return false;
}

std::optional<time_duration> validate_vehicle_work( Character &who, map &here, vehicle &target,
        const vehicle_work_selection &selection, const vehicle_part *part, item_location fuel )
{
    if( who.is_dead_state() || who.pos_abs() != selection.origin || who.body_state().controlling_vehicle ||
        !here.inbounds( selection.origin ) || !here.inbounds( selection.position ) ||
        selection.origin.z() != selection.position.z() || std::abs( target.velocity ) > 100 ||
        target.magic || target.get_owner() != selection.owner ||
        !vehicle_work_in_reach( who, here, target ) || !selection.part_type.is_valid() ) {
        return std::nullopt;
    }

    const vehicle_action action = selection.action;
    const bool install = action == VEHICLE_INSTALL;
    const int max_mount = here.getmapsize() * SEEX;
    if( install && ( std::abs( static_cast<int64_t>( selection.mount.x() ) ) > max_mount ||
                     std::abs( static_cast<int64_t>( selection.mount.y() ) ) > max_mount ||
                     selection.mount.z() < 0 || selection.mount.z() > vehicle::max_deck_level ||
                     ccb::domains::vehicles::topology::mount_to_tripoint_abs( target,  selection.mount ) != selection.position ) ) {
        return std::nullopt;
    }
    if( !install && ( !part || part->removed || part->is_fake ||
                      target.abs_part_pos( *part ) != selection.position || part->info().id != selection.part_type ) ) {
        return std::nullopt;
    }
    const vpart_info &info = selection.part_type.obj();
    if( action == VEHICLE_SHAPE ) {
        return info.variants.count( selection.variant ) ? std::optional<time_duration>( 0_seconds ) :
               std::nullopt;
    }
    if( action == VEHICLE_REFILL ) {
        if( !fuel || ( selection.refill.kind != "carried" && selection.refill.kind != "map" &&
                       ( selection.refill.kind != "vehicle" || selection.refill.vehicle <= 0 ||
                         selection.refill.cargo <= 0 ) ) ||
            ( !fuel->is_owned_by( who, true ) && !selection.allow_refill_theft ) ||
            !can_remove_from_item_pockets( who, fuel ) ) {
            return std::nullopt;
        }
        const item_location source = part->is_tank() && fuel.has_parent() ? fuel.parent_item() : fuel;
        if( ( part->is_tank() && source == fuel ) || !can_refill_vehicle_part( *part, *source ) ) {
            return std::nullopt;
        }
        return vehicle_work_duration( action, who, target, info, part );
    }
    const bool appliance_removal = action == VEHICLE_REMOVE_APPLIANCE;
    const bool debug = who.has_trait( trait_DEBUG_HS );
    if( !appliance_removal && ( !who.has_morale_to_craft() || who.fine_detail_vision_mod() > 4 ) ) {
        return std::nullopt;
    }
    requirement_data requirements;
    const std::map<skill_id, int> *skills = nullptr;
    bool needs_lifting = false;
    switch( action ) {
        case VEHICLE_INSTALL: {
            const auto extra = additional_vehicle_installation_skills( target, selection.mount.xy(), info );
            if( selection.part_uid != 0 || info.has_flag( "NO_INSTALL_HIDDEN" ) ||
                info.has_flag( VPFLAG_APPLIANCE ) ||
                vehicle_service_installation_denial( target, selection.mount.xy(), info,
                        selection.mount.z() ) ||
                vehicle_service_installation_position_denial( here, target, selection.mount.xy(), info,
                        selection.mount.z() ) ||
                ( !debug && who.get_knowledge_level( skill_mechanics ) <
                  std::max( extra.engine_skill, extra.steering_skill ) ) ||
                ( ccb::domains::vehicles::kinematics::would_install_prevent_flyable( target,  info, who ) && !selection.allow_flight_loss ) ||
                ( ccb::domains::vehicles::topology::is_foldable( target ) && !info.folded_volume && !selection.allow_fold_loss ) ||
                ( !selection.variant.empty() && !info.variants.count( selection.variant ) ) ) {
                return std::nullopt;
            }
            if( selection.direction && ( !std::isfinite( *selection.direction ) ||
                                         *selection.direction < 0 || *selection.direction >= 360 ||
                                         !( info.has_flag( VPFLAG_CONE_LIGHT ) ||
                                            info.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
                                            info.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ) ) ) {
                return std::nullopt;
            }
            requirements = info.install_requirements();
            skills = &info.install_skills;
            needs_lifting = true;
            break;
        }
        case VEHICLE_REPAIR:
            if( ( !part->is_broken() && !part->is_repairable() ) ||
                ( ccb::domains::vehicles::kinematics::would_repair_prevent_flyable( target,  *part, who ) && !selection.allow_flight_loss ) ) {
                return std::nullopt;
            }
            requirements = part->is_broken() ? info.install_requirements() :
                           info.repair_requirements() * ccb::domains::items::repairable_levels( part->get_base() );
            skills = part->is_broken() ? &info.install_skills : &info.repair_skills;
            needs_lifting = part->is_broken() && info.has_flag( "NEEDS_JACKING" );
            break;
        case VEHICLE_REMOVE:
        case VEHICLE_REMOVE_APPLIANCE: {
            if( appliance_removal != target.is_appliance() ||
                ( appliance_removal && !info.has_flag( VPFLAG_APPLIANCE ) ) ||
                vehicle_part_removal_denial( target, *part ) ||
                ( !appliance_removal && !ccb::domains::vehicles::topology::can_unmount( target,  *part ).success() ) ||
                ( ccb::domains::vehicles::kinematics::would_removal_prevent_flyable( target,  *part, who ) && !selection.allow_flight_loss ) ) {
                return std::nullopt;
            }
            requirements = info.removal_requirements();
            skills = &info.removal_skills;
            needs_lifting = !appliance_removal;
            break;
        }
        default:
            return std::nullopt;
    }
    if( !debug && ( ( !appliance_removal && !who.meets_skill_requirements( *skills ) ) ||
                    !requirements.can_make_with_inventory( &who, who.crafting_inventory(),
                            is_crafting_component, 1, craft_flags::none, false ) ||
                    ( needs_lifting && !vehicle_work_can_lift( who, here, target, info,
                            here.get_bub( selection.position ) ) ) ) ) {
        return std::nullopt;
    }
    return vehicle_work_duration( action, who, target, info, part );
}

std::optional<std::string> vehicle_service_installation_denial( const vehicle &veh,
        const point_rel_ms &mount, const vpart_info &vpart, int mount_level )
{
    const tripoint_rel_ms deck_mount( mount, mount_level );
    const std::vector<int> parts_here = veh.parts_at_relative( deck_mount, true );
    if( std::any_of( parts_here.begin(), parts_here.end(), [&]( const int index ) {
    return veh.part( index ).has_flag( vp_flag::carried_flag );
    } ) ) {
        return _( "Unracking is required before installing any parts here." );
    }
    if( const std::optional<std::string> conflict = ccb::domains::vehicles::fuel::has_engine_conflict( veh,  vpart ) ) {
        return string_format( _( "Only one %s powered engine can be installed." ), *conflict );
    }
    if( veh.has_part( "NO_MODIFY_VEHICLE" ) && !vpart.has_flag( "SIMPLE_PART" ) ) {
        return _( "This vehicle cannot be modified in this way." );
    }
    if( vpart.has_flag( "NO_INSTALL_PLAYER" ) ) {
        return _( "This part cannot be installed." );
    }
    if( vpart.has_flag( "FUNNEL" ) &&
    std::none_of( parts_here.begin(), parts_here.end(), [&]( const int index ) {
    return veh.part( index ).is_tank();
    } ) ) {
        return _( "Funnels need to be installed over a tank." );
    }
    if( vpart.has_flag( "TURRET" ) &&
    std::any_of( parts_here.begin(), parts_here.end(), [&]( const int index ) {
    return veh.part( index ).is_turret();
    } ) ) {
        return _( "Can't install turret on another turret." );
    }
    if( vpart.has_flag( "ENGINE" ) && vpart.has_flag( "E_HIGHER_SKILL" ) ) {
        int complex_engines = 0;
        for( const vpart_reference &part : veh.get_avail_parts( "ENGINE" ) ) {
            complex_engines += part.has_feature( "E_HIGHER_SKILL" );
        }
        if( complex_engines >= 2 ) {
            return _( "No more complex engines can be installed on this vehicle." );
        }
    }
    const ret_val<void> can_mount = ccb::domains::vehicles::topology::can_mount( veh,  deck_mount, vpart );
    if( !can_mount.success() ) {
        return can_mount.str();
    }
    return std::nullopt;
}

std::optional<std::string> vehicle_service_installation_position_denial( map &here,
        const vehicle &veh, const point_rel_ms &mount, const vpart_info &vpart, int mount_level )
{
    const tripoint_bub_ms position = ccb::domains::vehicles::topology::mount_to_tripoint( veh,  &here,
        tripoint_rel_ms( mount, mount_level ) );
    if( !here.inbounds( position ) ) {
        return _( "The installation position is outside the loaded map." );
    }
    if( ccb::domains::maps::impassable_ter_furn( here,  position ) ) {
        return _( "Terrain or furniture blocks the installation position." );
    }
    const optional_vpart_position other = here.veh_at( position );
    if( other && &other->vehicle() != &veh ) {
        return _( "Another vehicle blocks the installation position." );
    }
    if( vpart.has_flag( VPFLAG_OBSTACLE ) && here.world() != nullptr &&
        here.world()->creatures() != nullptr &&
        here.world()->creatures()->creature_at( position ) ) {
        return _( "A creature blocks the installation position." );
    }
    return std::nullopt;
}

int vehicle_service_installation_area_size( const point_rel_ms &first, const point_rel_ms &second )
{
    const int64_t width = std::abs( static_cast<int64_t>( first.x() ) - second.x() ) + 1;
    const int64_t height = std::abs( static_cast<int64_t>( first.y() ) - second.y() ) + 1;
    if( width > vehicle_service_installation_area_limit ||
        height > vehicle_service_installation_area_limit ||
        width * height > vehicle_service_installation_area_limit ) {
        return 0;
    }
    return static_cast<int>( width * height );
}

std::vector<point_rel_ms> vehicle_service_installation_mounts( map &here, const vehicle &veh,
        const point_rel_ms &first, const point_rel_ms &second, const vpart_info &vpart,
        int mount_level )
{
    std::vector<point_rel_ms> result;
    if( vehicle_service_installation_area_size( first, second ) == 0 ) {
        return result;
    }
    const point_rel_ms minimum( std::min( first.x(), second.x() ),
                                std::min( first.y(), second.y() ) );
    const int width = std::max( first.x(), second.x() ) - minimum.x() + 1;
    const int height = std::max( first.y(), second.y() ) - minimum.y() + 1;
    for( int x = 0; x < width; ++x ) {
        for( int y = 0; y < height; ++y ) {
            const point_rel_ms mount( minimum.x() + x, minimum.y() + y );
            if( !vehicle_service_installation_position_denial( here, veh, mount, vpart, mount_level ) &&
                !vehicle_service_installation_denial( veh, mount, vpart, mount_level ) ) {
                result.push_back( mount );
            }
        }
    }
    return result;
}

std::optional<std::string> vehicle_service_removal_denial( const vehicle &veh,
        const int part_index )
{
    if( part_index < 0 || part_index >= veh.part_count() ) {
        return _( "That vehicle part no longer exists." );
    }
    const vehicle_part &part = veh.part( part_index );
    const vpart_info &info = part.info();
    if( part.removed || part.is_fake ) {
        return _( "That is not a real installed vehicle part." );
    }
    const bool smash_remove = info.has_flag( "SMASH_REMOVE" );
    if( veh.has_part( "NO_MODIFY_VEHICLE" ) && !info.has_flag( "SIMPLE_PART" ) &&
        !smash_remove ) {
        return _( "This vehicle cannot be modified in this way." );
    }
    if( info.has_flag( "NO_UNINSTALL" ) ) {
        return _( "This part cannot be uninstalled." );
    }
    if( part.has_flag( vp_flag::passenger_flag ) ) {
        return _( "The passenger must leave this part before it can be removed." );
    }
    if( part.has_flag( vp_flag::animal_flag ) ) {
        return _( "Remove the carried animal before removing this part." );
    }
    if( part.has_flag( vp_flag::carrying_flag ) || part.has_flag( vp_flag::carried_flag ) ) {
        return _( "Unrack the carried vehicle before removing this part." );
    }
    if( part.has_flag( vp_flag::linked_flag ) ) {
        return _( "Disconnect the item linked to this part before removing it." );
    }
    if( info.has_flag( VPFLAG_POWER_TRANSFER ) || info.has_flag( "TOW_CABLE" ) ) {
        return _( "Disconnect this part from the other vehicle before removing it." );
    }
    for( const int attached_index : veh.parts_at_relative( part.mount_pos3(), false ) ) {
        const vehicle_part &attached_part = veh.part( attached_index );
        const vpart_info &attached_info = attached_part.info();
        if( attached_part.has_flag( vp_flag::linked_flag ) ) {
            return _( "Disconnect the item linked at this position before removing the part." );
        }
        if( attached_info.has_flag( VPFLAG_POWER_TRANSFER ) ||
            attached_info.has_flag( "TOW_CABLE" ) ) {
            return _( "Disconnect the cable attached at this position before removing the part." );
        }
    }
    if( info.has_flag( VPFLAG_APPLIANCE ) && veh.part_count_real() > 1 ) {
        return _( "Disconnect this appliance from its power grid before removing it." );
    }
    const ret_val<void> can_unmount = ccb::domains::vehicles::topology::can_unmount( veh,  part );
    if( !can_unmount.success() ) {
        return can_unmount.str();
    }
    return std::nullopt;
}
