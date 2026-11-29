#include "legacy_frontends/menus/veh_interact.h"

#include <color.h>
#include <coordinates.h>
#include <cursesdef.h>
#include "legacy_frontends/input/input_context.h"
#include "legacy_frontends/menus/vehicle_ui.h"
#include <input_enums.h>
#include <item_location.h>
#include <type_id.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <utility>

#include "activity_actor_definitions.h"
#include "avatar.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
#include "character_id.h"
#include "craft_reservation.h"
#include "crafting.h"
#include "creature_tracker.h"
#include "debug.h"
#include "enums.h"
#include "faction.h"
#include "fault.h"
#include "flag.h"
#include "game.h"
#include "game_constants.h"
#include "handle_liquid.h"
#include "imgui/imgui.h"
#include "legacy_frontends/menus/input_popup.h"
#include "item.h"
#include "item_uid.h"
#include "itype.h"
#include "json.h"
#include "line.h"
#include "localized_comparator.h"
#include "map.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "memory_fast.h"
#include "messages.h"
#include "monster.h"
#include "mp_client_conn.h"
#include "mp_gamestate.h"
#include "mp_inventory_activity.h"
#include "npc.h"
#include "output.h"
#include "legacy_frontends/output_ui.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "proficiency.h"
#include "requirements.h"
#include "visitable.h"
#include "ret_val.h"
#include "skill.h"
#include "string_formatter.h"
#include "temp_crafting_inventory.h"
#include "tileray.h"
#include "translation.h"
#include "translations.h"
#include "legacy_frontends/menus/ui_manager.h"
#include "legacy_frontends/menus/uilist.h"
#include "units.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_appliance.h"
#include "legacy_frontends/menus/veh_appliance_ui.h"
#include "veh_shape.h"
#include "veh_type.h"
#include "veh_utils.h"
#include "vehicle.h"
#include "vehicle_control.h"
#include "vehicle_power_connection.h"
#include "vehicle_selector.h"
#include "vpart_position.h"
#include "vpart_range.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_interaction_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "domains/vehicles/vehicle_power_grid_solver.h"
#include "domains/vehicles/vehicle_topology_ops.h"

#if defined(TILES)
    // Only for the graphical vehicle-layout branch in display_veh(): use_tiles (cached_options),
    // get_option (options), and tilecontext / cata_tiles::draw_vehicle_preview (sdltiles / cata_tiles).
    #include "legacy_frontends/sdl/cata_tiles.h"
    #include "options.h"
    #include "legacy_frontends/sdl/sdltiles.h"
#endif

static const ammotype ammo_battery( "battery" );

static const faction_id faction_no_faction( "no_faction" );

static const itype_id fuel_type_battery( "battery" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_plut_cell( "plut_cell" );

static const proficiency_id proficiency_prof_aircraft_mechanic( "prof_aircraft_mechanic" );

static const quality_id qual_HOSE( "HOSE" );
static const quality_id qual_JACK( "JACK" );
static const quality_id qual_LIFT( "LIFT" );
static const quality_id qual_SELF_JACK( "SELF_JACK" );

static const skill_id skill_mechanics( "mechanics" );

static const trait_id trait_BADBACK( "BADBACK" );
static const trait_id trait_DEBUG_HS( "DEBUG_HS" );
static const trait_id trait_STRONGBACK( "STRONGBACK" );

static const vpart_location_id vpart_location_structure( "structure" );

static std::string status_color( bool status )
{
    return status ? "<color_green>" : "<color_red>";
}
static std::string health_color( bool status )
{
    return status ? "<color_light_green>" : "<color_light_red>";
}

// Cap JACK requirements to support arbitrarily large vehicles.
static constexpr units::mass JACK_LIMIT = 8500_kilogram; // 8500kg ( 8.5 metric tonnes )

// cap JACK requirements to support arbitrarily large vehicles
static double jack_quality( map &here, const vehicle &veh )
{
    const units::quantity<double, units::mass::unit_type> mass = std::min( veh.total_mass( here ),
        JACK_LIMIT );
    return std::ceil( mass / lifting_quality_to_mass( 1 ) );
}

/** Can part currently be reloaded with anything? */
static auto can_refill = []( const map &, const vehicle_part &pt )
{
    return pt.can_reload( );
};

static void act_vehicle_unload_fuel( map &here, vehicle *veh );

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
        return ccb::domains::items::is_watertight_container( source ) && ccb::domains::items::num_item_stacks( source ) == 1 &&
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

namespace
{
std::optional<std::string> vehicle_part_removal_denial( const vehicle &target,
        const vehicle_part &part )
{
    const vpart_info &info = part.info();
    if( get_craft_reservations().vehicle_part_reserved( part.get_base().uid().get_value() ) ) {
        return _( "A craft in progress is using this part.\n" );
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

int available_vehicle_jack_quality( Character &who, map &here, vehicle &target )
{
    const tripoint_bub_ms origin = who.pos_bub( here );
    const int mech = who.is_mounted() ? who.body_state().mounted_creature->mech_str_addition() + 10 : 0;
    return std::max( { who.max_quality( qual_JACK ), mech,
                       map_selector( origin, pickup_range ).max_quality( qual_JACK ),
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

bool vehicle_work_can_lift( Character &who, map &here, vehicle &target, const vpart_info &info,
                            const tripoint_bub_ms &position )
{
    if( !info.has_flag( "NEEDS_JACKING" ) ) {
        item base( info.base_item );
        return ccb::domains::character::can_lift( who,  base ) || ccb::domains::character::best_nearby_lifting_assist( who,  position ) >= base.weight();
    }
    if( here.ter( position )->has_flag( ter_furn_flag::TFLAG_LIQUID ) ) {
        return false;
    }
    if( ccb::domains::character::can_lift( who,  target, here ) ) {
        return true;
    }
    const int quality = jack_quality( here, target );
    return available_vehicle_jack_quality( who, here, target ) >= quality ||
           has_vehicle_self_jack( target, quality );
}

struct vehicle_installation_skills {
    int engines = 0;
    int engine_skill = 0;
    int steering_skill = 0;
};

vehicle_installation_skills additional_installation_skills( vehicle &target,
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
} // namespace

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
            const auto extra = additional_installation_skills( target, selection.mount.xy(), info );
            if( selection.part_uid != 0 || info.has_flag( "NO_INSTALL_HIDDEN" ) ||
                info.has_flag( VPFLAG_APPLIANCE ) ||
                veh_interact::service_installation_denial( target, selection.mount.xy(), info,
                        selection.mount.z() ) ||
                veh_interact::service_installation_position_denial( here, target, selection.mount.xy(), info,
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

void veh_interact::assign_activity( map &here )
{
    const vehicle_part *pt = sel_vehicle_part;
    const vpart_info *vp = sel_vpart_info;
    avatar &player_character = get_avatar();

    if( sel_cmd == VEHICLE_SHAPE ) {
        if( !parts_here.empty() ) {
            const vpart_reference part_here( *veh, parts_here[0] );
            if( cata_mp::is_client_mode() ) {
                veh_shape( here, *veh ).start( part_here.pos_bub( here ) );
            } else {
                player_character.set_moves( 0 );
                player_character.assign_activity( veh_shape( here, *veh ).start( part_here.pos_bub( here ) ) );
            }
        }
        return;
    }

    if( sel_cmd == VEHICLE_QUIT || !vp || ( sel_cmd != VEHICLE_INSTALL && !pt ) ) {
        return;
    }

    if( cata_mp::is_client_mode() ) {
        const tripoint_rel_ms mount = sel_cmd == VEHICLE_INSTALL ?
                                      tripoint_rel_ms( -cursor_vp_mount, cursor_level ) : pt->mount_pos3();
        cata_mp::client_start_vehicle_work( here, sel_cmd, *veh, mount, *vp, pt, refill_target,
                                            flight_loss_confirmed, fold_loss_confirmed );
        return;
    }

    const time_duration time = vehicle_work_duration( sel_cmd, player_character, *veh, *vp, pt );
    const vehicle_part *vpt = pt ? pt : &veh->part( 0 );
    player_character.set_moves( 0 );
    player_character.assign_activity(
        vehicle_activity_actor( sel_cmd, time, veh, veh->abs_part_pos( *vpt ),
                                tripoint_rel_ms( cursor_vp_mount, -cursor_level ), veh->index_of_part( vpt ), vp->id,
                                refill_target ) );
}

units::angle query_vehicle_part_direction( map &here, const vehicle &target, const vpart_info &info,
        const std::optional<point_rel_ms> &part_placement )
{
    return query_vehicle_part_direction( here,
                                         target.pos_bub( here ) + part_placement.value_or( point_rel_ms::zero ),
                                         info, target.face.dir() );
}

units::angle query_vehicle_part_direction( map &here, const tripoint_bub_ms &position,
        const vpart_info &info, units::angle facing )
{
    avatar &player_character = get_avatar();
    // Stash offset and set it to the location of the part so look_around will
    // start there.
    const tripoint_rel_ms old_view_offset = player_character.mind().view_offset;
    player_character.mind().view_offset = position - player_character.pos_bub( here );

    point_rel_ms delta;
    do {
        popup( _( "Press space, choose a facing direction for the new %s and "
                  "confirm with enter." ),
               info.name() );

        const std::optional<tripoint_bub_ms> chosen = g->look_around();
        if( !chosen ) {
            continue;
        }
        delta = ( *chosen - position ).xy();
        // atan2 only gives reasonable values when delta is not all zero
    } while( delta == point_rel_ms::zero );

    // Restore previous view offsets.
    player_character.mind().view_offset = old_view_offset;

    return normalize( atan2( delta.raw() ) - facing );
}

void orient_part( map &here, vehicle *veh, const vpart_info &vpinfo, int partnum,
                  const std::optional<point_rel_ms> &part_placement )
{
    veh->part( partnum ).direction = query_vehicle_part_direction( here, *veh, vpinfo, part_placement );
}

void veh_interact::run( map &here, vehicle &veh, const point_rel_ms &p, int deck )
{
    veh_interact vehint( here, veh, p );
    for( const vpart_reference &part : veh.get_all_parts() ) {
        if( part.mount_pos() == -p && part.pos_bub( here ).z() == get_avatar().posz() ) {
            vehint.cursor_level = part.part().mount_level;
            break;
        }
    }
    if( deck >= 0 && deck <= 10 ) {
        vehint.cursor_level = deck;
    }
    vehint.move_cursor( here, point_rel_ms::zero );
    vehint.do_main_loop( here );
    vehint.assign_activity( here );
}

std::optional<vpart_reference> veh_interact::select_part( map &here, const vehicle &veh,
        const part_selector &sel, const std::string &title )
{
    std::optional<vpart_reference> res = std::nullopt;
    const auto act = [&]( const map &, const vehicle_part & pt ) {
        res = vpart_reference( const_cast<vehicle &>( veh ), veh.index_of_part( &pt ) );
    };
    std::function<bool( const vpart_reference & )> sel_wrapper = [sel,
        &here]( const vpart_reference & vpr ) {
        return sel( here, vpr.part() );
    };

    const vehicle_part_range vpr = veh.get_all_parts();
    int opts = std::count_if( vpr.begin(), vpr.end(), sel_wrapper );

    if( opts == 1 ) {
        act( here, std::find_if( vpr.begin(), vpr.end(), sel_wrapper )->part() );

    } else if( opts != 0 ) {
        veh_interact vehint( here, const_cast<vehicle &>( veh ) );
        vehint.title = title.empty() ? _( "Select part" ) : title;
        vehint.overview( here, sel, act );
    }

    return res;
}

std::optional<vpart_reference> veh_interact::select_part_at_grid( map &here, vehicle &veh,
        const part_selector &sel )
{
    const vehicle_part_range all_parts = veh.get_all_parts();
    const bool has_matching_part = std::any_of( all_parts.begin(), all_parts.end(),
    [&here, &sel]( const vpart_reference & vpr ) {
        return sel( here, vpr.part() );
    } );
    if( !has_matching_part ) {
        return std::nullopt;
    }

    veh_interact vehint( here, veh );
    vehint.part_selection_mode = true;
    vehint.part_selection_filter = sel;
    const std::optional<int> selected_part_index = vehint.do_part_selection_loop( here );
    if( !selected_part_index ) {
        return std::nullopt;
    }
    return vpart_reference( veh, *selected_part_index );
}

std::optional<veh_interact::service_selection>
veh_interact::select_service_action_at_grid( map &here, vehicle &veh,
        const std::set<itype_id> &available_base_items, const part_selector &repair_selector )
{
    veh_interact vehint( here, veh );
    vehint.vehicle_service_mode = true;
    vehint.main_context.register_action( "BATCH_INSTALL" );
    vehint.service_install_items = &available_base_items;
    vehint.service_repair_filter = repair_selector;
    vehint.move_cursor( here, point_rel_ms::zero );
    return vehint.do_vehicle_service_loop( here );
}

std::optional<std::string> veh_interact::service_installation_denial( const vehicle &veh,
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

std::optional<std::string> veh_interact::service_installation_position_denial( map &here,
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
    if( vpart.has_flag( VPFLAG_OBSTACLE ) && get_creature_tracker().creature_at( position ) ) {
        return _( "A creature blocks the installation position." );
    }
    return std::nullopt;
}

static int service_installation_area_size( const point_rel_ms &first, const point_rel_ms &second )
{
    const int64_t width = std::abs( static_cast<int64_t>( first.x() ) - second.x() ) + 1;
    const int64_t height = std::abs( static_cast<int64_t>( first.y() ) - second.y() ) + 1;
    if( width > veh_interact::service_installation_area_limit ||
        height > veh_interact::service_installation_area_limit ||
        width * height > veh_interact::service_installation_area_limit ) {
        return 0;
    }
    return static_cast<int>( width * height );
}

std::vector<point_rel_ms> veh_interact::service_installation_mounts( map &here, const vehicle &veh,
        const point_rel_ms &first, const point_rel_ms &second, const vpart_info &vpart,
        int mount_level )
{
    std::vector<point_rel_ms> result;
    if( service_installation_area_size( first, second ) == 0 ) {
        return result;
    }
    const point_rel_ms minimum( std::min( first.x(), second.x() ),
                                std::min( first.y(), second.y() ) );
    const int width = std::max( first.x(), second.x() ) - minimum.x() + 1;
    const int height = std::max( first.y(), second.y() ) - minimum.y() + 1;
    for( int x = 0; x < width; ++x ) {
        for( int y = 0; y < height; ++y ) {
            const point_rel_ms mount( minimum.x() + x, minimum.y() + y );
            if( !service_installation_position_denial( here, veh, mount, vpart, mount_level ) &&
                !service_installation_denial( veh, mount, vpart, mount_level ) ) {
                result.push_back( mount );
            }
        }
    }
    return result;
}

std::optional<std::string> veh_interact::service_removal_denial( const vehicle &veh,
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

/**
 * Creates a blank veh_interact window.
 */
veh_interact::veh_interact( map &here, vehicle &veh, const point_rel_ms &p )
    : cursor_vp_mount( p ), veh( &veh ), main_context( "VEH_INTERACT", keyboard_mode::keycode )
{
    main_context.register_directions();
    main_context.register_action( "QUIT" );
    main_context.register_action( "INSTALL" );
    main_context.register_action( "REPAIR" );
    main_context.register_action( "MEND" );
    main_context.register_action( "REFILL" );
    main_context.register_action( "REMOVE" );
    main_context.register_action( "RENAME" );
    main_context.register_action( "SIPHON" );
    main_context.register_action( "UNLOAD" );
    main_context.register_action( "CHANGE_SHAPE" );
    main_context.register_action( "ASSIGN_CREW" );
    main_context.register_action( "RELABEL" );
    main_context.register_action( "PREV_TAB" );
    main_context.register_action( "NEXT_TAB" );
    main_context.register_action( "OVERVIEW_DOWN" );
    main_context.register_action( "OVERVIEW_UP" );
    main_context.register_action( "FUEL_LIST_DOWN" );
    main_context.register_action( "FUEL_LIST_UP" );
    main_context.register_action( "DESC_LIST_DOWN" );
    main_context.register_action( "DESC_LIST_UP" );
    main_context.register_action( "PAGE_DOWN" );
    main_context.register_action( "PAGE_UP" );
    main_context.register_action( "CONFIRM" );
    main_context.register_action( "HELP_KEYBINDINGS" );
    main_context.register_action( "FILTER" );
    main_context.register_action( "VEHICLE_DECK_UP" );
    main_context.register_action( "VEHICLE_DECK_DOWN" );
    main_context.register_action( "ANY_INPUT" );

    count_durability();
    cache_tool_availability();
    // Initialize info of selected parts
    move_cursor( here, point_rel_ms::zero );
}

veh_interact::~veh_interact() = default;

void veh_interact::allocate_windows()
{
    // grid window
    const point grid( point::south_east );
    const int grid_w = TERMX - 2; // exterior borders take 2
    const int grid_h = TERMY - 2; // exterior borders take 2

    const int mode_h  = 1;
    const int name_h  = 1;

    page_size = grid_h - ( mode_h + stats_h + name_h ) - 2;

    const int pane_y = grid.y + mode_h + 1;

    pane_w = ( grid_w / 3 ) - 1;

    disp_w = grid_w - ( pane_w * 2 ) - 2;
    const int disp_h = page_size * 0.45;
    const int parts_h = page_size - disp_h;
    const int parts_y = pane_y + disp_h;

    const int name_y = pane_y + page_size + 1;
    const int stats_y = name_y + name_h;

    const int list_x = grid.x + disp_w + 1;
    const int msg_x  = list_x + pane_w + 1;

    const int details_y = name_y;
    const int details_x = list_x;

    const int details_h = 7;
    const int details_w = grid.x + grid_w - details_x;

    // make the windows
    w_border = catacurses::newwin( TERMY, TERMX, point::zero );
    w_mode  = catacurses::newwin( mode_h,    grid_w, grid );
    w_msg   = catacurses::newwin( page_size, pane_w, point( msg_x, pane_y ) );
    w_disp  = catacurses::newwin( disp_h,    disp_w, point( grid.x, pane_y ) );
    w_parts = catacurses::newwin( parts_h,   disp_w, point( grid.x, parts_y ) );
    w_list  = catacurses::newwin( page_size, pane_w, point( list_x, pane_y ) );
    w_name  = catacurses::newwin( name_h,    grid_w, point( grid.x, name_y ) );
    w_details = catacurses::newwin( details_h, details_w, point( details_x, details_y ) );
    w_stats_1 = catacurses::newwin( stats_h, disp_w - 2, point( grid.x + 1, stats_y ) );
    w_stats_2 = catacurses::newwin( stats_h, pane_w - 2, point( grid.x + disp_w + 2, stats_y ) );
    w_stats_3 = catacurses::newwin( stats_h, pane_w - 2, point( grid.x + disp_w + pane_w + 3,
        stats_y ) );

}

bool veh_interact::format_reqs( std::string &msg, const requirement_data &reqs,
                                const std::map<skill_id, int> &skills, time_duration time ) const
{
    Character &player_character = get_player_character();
    const temp_crafting_inventory &inv = player_character.crafting_inventory();
    scoped_provider_quality_cache qualities( inv );
    bool ok = reqs.can_make_with_inventory( &player_character, inv, is_crafting_component, 1,
                                            craft_flags::none, false );

    msg += _( "<color_white>Time required:</color>\n" );
    msg += "> " + to_string_approx( time ) + "\n";

    msg += _( "<color_white>Skills required:</color>\n" );
    for( const auto &e : skills ) {
        bool hasSkill = player_character.get_knowledge_level( e.first ) >= e.second;
        if( !hasSkill ) {
            ok = false;
        }
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is skill name, and %3$i is skill level
        msg += string_format( _( "> %1$s%2$s %3$i</color>\n" ), status_color( hasSkill ),
                              e.first.obj().name(), e.second );
    }
    if( skills.empty() ) {
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is the word "NONE"
        msg += string_format( "> %1$s%2$s</color>", status_color( true ), _( "NONE" ) ) + "\n";
    }

    auto comps = reqs.get_folded_components_list( &player_character, getmaxx( w_msg ) - 2, c_white, inv,
        is_crafting_component );
    for( const std::string &line : comps ) {
        msg += line + "\n";
    }
    auto tools = reqs.get_folded_tools_list( &player_character, getmaxx( w_msg ) - 2, c_white, inv );
    for( const std::string &line : tools ) {
        msg += line + "\n";
    }

    return ok;
}

struct veh_interact::install_info_t {
    int pos = 0;
    size_t tab = 0;
    std::vector<const vpart_info *> tab_vparts;
    std::vector<vpart_category> tab_list;
};

struct veh_interact::remove_info_t {
    int pos = 0;
    size_t tab = 0;
};

shared_ptr_fast<ui_adaptor> veh_interact::create_or_get_ui_adaptor( map &here )
{
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if( !current_ui ) {
        ui = current_ui = make_shared_fast<ui_adaptor>();
        current_ui->on_screen_resize( [this]( ui_adaptor & current_ui ) {
            if( ui_hidden ) {
                current_ui.position( point::zero, point::zero );
                return;
            }
            allocate_windows();
            current_ui.position_from_window( catacurses::stdscr );
        } );
        current_ui->mark_resize();
        current_ui->on_redraw( [&here, this]( const ui_adaptor & ) {
            if( ui_hidden ) {
                return;
            }
            display_grid();
            display_name();
            display_stats( here );
            display_veh( here );

            werase( w_parts );
            vehicle_ui::print_part_list( *veh, w_parts, 0, getmaxy( w_parts ) - 1, getmaxx( w_parts ), cpart,
                                         highlight_part,
                                         true, false );
            wnoutrefresh( w_parts );

            werase( w_msg );
            if( !msg.has_value() ) {
                vehicle_ui::print_vparts_descs( *veh, w_msg, getmaxy( w_msg ), getmaxx( w_msg ), cpart, start_at,
                                                start_limit );
            } else {
                const int height = catacurses::getmaxy( w_msg );
                const int width = catacurses::getmaxx( w_msg ) - 2;

                // the following contraption is splitting buffer into separate lines for scrolling
                // since earlier code relies on msg already being folded
                std::vector<std::string> buffer;
                std::istringstream msg_stream( msg.value() );
                while( !msg_stream.eof() ) {
                    std::string line;
                    getline( msg_stream, line );
                    if( utf8_width( line ) <= width ) {
                        buffer.emplace_back( line );
                    } else {
                        std::vector<std::string> folded = foldstring( line, width );
                        std::copy( folded.begin(), folded.end(), std::back_inserter( buffer ) );
                    }
                }

                const int pages = static_cast<int>( buffer.size() / ( height - 2 ) );
                w_msg_scroll_offset = clamp( w_msg_scroll_offset, 0, pages );
                for( int line = 0; line < height; ++line ) {
                    const int idx = w_msg_scroll_offset * ( height - 1 ) + line;
                    if( static_cast<size_t>( idx ) >= buffer.size() ) {
                        break;
                    }
                    nc_color dummy = c_unset;
                    print_colored_text( w_msg, point( 1, line ), dummy, c_unset, buffer[idx] );
                }
            }
            wnoutrefresh( w_msg );

            if( install_info ) {
                display_list( install_info->pos, install_info->tab_vparts, 2 );
                display_details( sel_vpart_info );
            } else if( remove_info ) {
                display_details( sel_vpart_info );
                display_overview( here );
            } else {
                display_overview( here );
            }
            display_mode( here );
        } );
    }
    return current_ui;
}

void veh_interact::hide_ui( map &here, const bool hide )
{
    if( hide != ui_hidden ) {
        ui_hidden = hide;
        create_or_get_ui_adaptor( here )->mark_resize();
    }
}

void veh_interact::do_main_loop( map &here )
{
    input_context::scoped_activation active_context( main_context );
    bool finish = false;
    Character &player_character = get_player_character();
    const bool owned_by_player = cata_mp::is_client_mode() ?
                                 !veh->has_owner() || veh->is_owned_by( player_character ) :
                                 veh->handle_potential_theft( player_character, true );
    faction *owner_fac;
    if( veh->has_owner() ) {
        owner_fac = g->faction_manager_ptr->get( veh->get_owner() );
    } else {
        owner_fac = g->faction_manager_ptr->get( faction_no_faction );
    }

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    while( !finish ) {
        calc_overview( here );
        ui_manager::redraw();
        const int description_scroll_lines = catacurses::getmaxy( w_parts ) - 4;
        const std::string action = main_context.handle_input();
        msg.reset();
        if( const std::optional<tripoint_rel_ms> vec = main_context.get_direction_rel_ms( action ) ) {
            move_cursor( here, vec->xy() );
        } else if( action == "QUIT" ) {
            finish = true;
        } else if( action == "INSTALL" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_install( here );
            }
        } else if( action == "REPAIR" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_repair( here );
            }
        } else if( action == "MEND" ) {
            if( veh->handle_potential_theft( player_character ) ) {
                do_mend( here );
            }
        } else if( action == "REFILL" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_refill( here );
            }
        } else if( action == "REMOVE" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_remove( here );
            }
        } else if( action == "RENAME" ) {
            if( owned_by_player ) {
                do_rename();
            } else {
                if( owner_fac ) {
                    popup( _( "You cannot rename this vehicle as it is owned by: %s." ), owner_fac->get_name() );
                }
            }
        } else if( action == "SIPHON" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                do_siphon( here );
                // Siphoning may have started a player activity. If so, we should close the
                // vehicle dialog and continue with the activity.
                finish = !player_character.mind().activity.is_null();
                if( !finish ) {
                    // it's possible we just invalidated our crafting inventory
                    cache_tool_availability();
                    move_cursor( here, point_rel_ms::zero );
                }
            }
        } else if( action == "UNLOAD" ) {
            if( cata_mp::is_client_mode() || veh->handle_potential_theft( player_character ) ) {
                finish = do_unload( here );
            }
        } else if( action == "CHANGE_SHAPE" ) {
            sel_cmd = VEHICLE_SHAPE;
        } else if( action == "ASSIGN_CREW" ) {
            if( owned_by_player ) {
                do_assign_crew( here );
            } else {
                if( owner_fac ) {
                    popup( _( "You cannot assign crew on this vehicle as it is owned by: %s." ),
                           owner_fac->get_name() );
                }
            }
        } else if( action == "RELABEL" ) {
            if( owned_by_player ) {
                do_relabel( here );
            } else {
                if( owner_fac ) {
                    popup( _( "You cannot relabel this vehicle as it is owned by: %s." ), owner_fac->get_name() );
                }
            }
        } else if( action == "VEHICLE_DECK_UP" || action == "VEHICLE_DECK_DOWN" ) {
            change_deck( here, action == "VEHICLE_DECK_UP" ? 1 : -1 );
        } else if( action == "FUEL_LIST_DOWN" ) {
            move_fuel_cursor( here, 1 );
        } else if( action == "FUEL_LIST_UP" ) {
            move_fuel_cursor( here, -1 );
        } else if( action == "OVERVIEW_DOWN" ) {
            move_overview_line( 1 );
        } else if( action == "OVERVIEW_UP" ) {
            move_overview_line( -1 );
        } else if( action == "DESC_LIST_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, 1 );
        } else if( action == "DESC_LIST_UP" ) {
            move_cursor( here, point_rel_ms::zero, -1 );
        } else if( action == "PAGE_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, description_scroll_lines );
        } else if( action == "PAGE_UP" ) {
            move_cursor( here, point_rel_ms::zero, -description_scroll_lines );
        }
        if( sel_cmd != VEHICLE_QUIT || ( cata_mp::is_client_mode() && player_character.mind().activity ) ) {
            finish = true;
        }
    }
}

std::optional<veh_interact::service_selection> veh_interact::do_vehicle_service_loop(
    map &here )
{
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );
    while( true ) {
        calc_overview( here );
        ui_manager::redraw();
        const int description_scroll_lines = catacurses::getmaxy( w_parts ) - 4;
        const std::string action = main_context.handle_input();
        msg.reset();
        if( const std::optional<tripoint_rel_ms> vec = main_context.get_direction_rel_ms( action ) ) {
            move_cursor( here, vec->xy() );
        } else if( action == "VEHICLE_DECK_UP" || action == "VEHICLE_DECK_DOWN" ) {
            change_deck( here, action == "VEHICLE_DECK_UP" ? 1 : -1 );
        } else if( action == "BATCH_INSTALL" ) {
            if( service_install_items == nullptr || service_install_items->empty() ) {
                msg = _( "Neither side has a tradable vehicle part available for installation." );
                continue;
            }
            if( const std::optional<service_selection> selected = do_service_batch_install( here ) ) {
                return selected;
            }
            move_cursor( here, point_rel_ms::zero );
        } else if( action == "INSTALL" ) {
            if( service_install_items == nullptr || service_install_items->empty() ) {
                msg = _( "Neither side has a tradable vehicle part available for installation." );
                continue;
            }
            sel_cmd = VEHICLE_QUIT;
            do_install( here );
            if( sel_cmd == VEHICLE_INSTALL && sel_vpart_info != nullptr ) {
                service_selection result;
                result.action = service_action::install;
                result.mount = -cursor_vp_mount;
                result.mount_level = cursor_level;
                result.part_id = sel_vpart_info->id;
                return result;
            }
        } else if( action == "REPAIR" ) {
            part_selection_filter = service_repair_filter;
            if( const std::optional<int> selected = select_part_at_cursor( here ) ) {
                service_selection result;
                result.action = service_action::repair;
                result.part_index = *selected;
                result.mount = veh->part( *selected ).mount;
                result.mount_level = veh->part( *selected ).mount_level;
                result.part_id = veh->part( *selected ).info().id;
                return result;
            }
        } else if( action == "REMOVE" ) {
            part_selection_filter = [this]( const map &, const vehicle_part & part ) {
                return !service_removal_denial( *veh, veh->index_of_part( &part ) );
            };
            if( const std::optional<int> selected = select_part_at_cursor( here ) ) {
                service_selection result;
                result.action = service_action::remove;
                result.part_index = *selected;
                result.mount = veh->part( *selected ).mount;
                result.mount_level = veh->part( *selected ).mount_level;
                result.part_id = veh->part( *selected ).info().id;
                return result;
            }
            for( const int index : parts_here ) {
                if( const std::optional<std::string> denial = service_removal_denial( *veh, index ) ) {
                    msg = *denial;
                    break;
                }
            }
        } else if( action == "QUIT" ) {
            return std::nullopt;
        } else if( action == "OVERVIEW_DOWN" ) {
            move_overview_line( 1 );
        } else if( action == "OVERVIEW_UP" ) {
            move_overview_line( -1 );
        } else if( action == "DESC_LIST_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, 1 );
        } else if( action == "DESC_LIST_UP" ) {
            move_cursor( here, point_rel_ms::zero, -1 );
        } else if( action == "PAGE_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, description_scroll_lines );
        } else if( action == "PAGE_UP" ) {
            move_cursor( here, point_rel_ms::zero, -description_scroll_lines );
        }
    }
}

std::optional<veh_interact::service_selection> veh_interact::do_service_batch_install( map &here )
{
    restore_on_out_of_scope restore_start( service_area_start );
    restore_on_out_of_scope restore_end( service_area_end );
    restore_on_out_of_scope restore_title( title );
    service_area_start = -cursor_vp_mount;
    service_area_end.reset();
    bool first_corner_selected = false;
    while( true ) {
        if( !first_corner_selected ) {
            service_area_start = -cursor_vp_mount;
        }
        title = first_corner_selected ? _( "Batch install: choose the opposite corner" ) :
                _( "Batch install: choose the first corner" );
        msg = string_format( _( "Move the cursor and use %1$s to select a corner.  %2$s cancels "
                                "the selection and returns to vehicle services.\n"
                                "The selected rectangle may contain at most %3$d tiles." ),
                             main_context.get_desc( "CONFIRM" ), main_context.get_desc( "QUIT" ),
                             service_installation_area_limit );
        calc_overview( here );
        ui_manager::redraw();
        const std::string action = main_context.handle_input();
        if( const std::optional<tripoint_rel_ms> vec = main_context.get_direction_rel_ms( action ) ) {
            move_cursor( here, vec->xy() );
        } else if( action == "VEHICLE_DECK_UP" || action == "VEHICLE_DECK_DOWN" ) {
            const int previous_level = cursor_level;
            change_deck( here, action == "VEHICLE_DECK_UP" ? 1 : -1 );
            if( cursor_level != previous_level ) {
                first_corner_selected = false;
                service_area_start = -cursor_vp_mount;
            }
        } else if( action == "QUIT" ) {
            msg.reset();
            return std::nullopt;
        } else if( action == "CONFIRM" || action == "BATCH_INSTALL" ) {
            if( !first_corner_selected ) {
                first_corner_selected = true;
                continue;
            }
            if( service_installation_area_size( *service_area_start, -cursor_vp_mount ) == 0 ) {
                popup( _( "Select a smaller rectangle (at most %d tiles)." ),
                       service_installation_area_limit );
                continue;
            }
            service_area_end = -cursor_vp_mount;
            move_cursor( here, point_rel_ms::zero );
            sel_cmd = VEHICLE_QUIT;
            do_install( here );
            if( sel_cmd != VEHICLE_INSTALL || sel_vpart_info == nullptr ) {
                return std::nullopt;
            }
            service_selection result;
            result.action = service_action::install_batch;
            result.mount_level = cursor_level;
            result.part_id = sel_vpart_info->id;
            result.mounts = service_installation_mounts( here, *veh, *service_area_start,
                *service_area_end, *sel_vpart_info, cursor_level );
            if( result.mounts.empty() ) {
                return std::nullopt;
            }
            const int skipped = service_installation_area_size( *service_area_start,
                *service_area_end ) - static_cast<int>( result.mounts.size() );
            if( skipped > 0 ) {
                uilist menu;
                menu.text = string_format( _( "%1$d tiles in the selected rectangle cannot accept %2$s.  "
                                              "%3$d tiles can accept it.  How would you like to proceed?" ),
                                           skipped, sel_vpart_info->name(), result.mounts.size() );
                menu.addentry( 0, true, MENU_AUTOASSIGN, _( "Cancel installation" ) );
                menu.addentry( 1, true, MENU_AUTOASSIGN,
                               _( "Ignore incompatible tiles and install on the remaining tiles" ) );
                menu.query();
                if( menu.ret != 1 ) {
                    return std::nullopt;
                }
            }
            result.mount = result.mounts.front();
            return result;
        }
    }
}

std::optional<int> veh_interact::do_part_selection_loop( map &here )
{
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    while( true ) {
        calc_overview( here );
        ui_manager::redraw();
        const int description_scroll_lines = catacurses::getmaxy( w_parts ) - 4;
        const std::string action = main_context.handle_input();
        msg.reset();
        if( const std::optional<tripoint_rel_ms> vec = main_context.get_direction_rel_ms( action ) ) {
            move_cursor( here, vec->xy() );
        } else if( action == "VEHICLE_DECK_UP" || action == "VEHICLE_DECK_DOWN" ) {
            change_deck( here, action == "VEHICLE_DECK_UP" ? 1 : -1 );
        } else if( action == "CONFIRM" ) {
            if( const std::optional<int> selected = select_part_at_cursor( here ) ) {
                return selected;
            }
        } else if( action == "QUIT" ) {
            return std::nullopt;
        } else if( action == "OVERVIEW_DOWN" ) {
            move_overview_line( 1 );
        } else if( action == "OVERVIEW_UP" ) {
            move_overview_line( -1 );
        } else if( action == "DESC_LIST_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, 1 );
        } else if( action == "DESC_LIST_UP" ) {
            move_cursor( here, point_rel_ms::zero, -1 );
        } else if( action == "PAGE_DOWN" ) {
            move_cursor( here, point_rel_ms::zero, description_scroll_lines );
        } else if( action == "PAGE_UP" ) {
            move_cursor( here, point_rel_ms::zero, -description_scroll_lines );
        }
    }
}

std::optional<int> veh_interact::select_part_at_cursor( map &here )
{
    std::vector<int> selectable_parts;
    for( size_t i = 0; i < parts_here.size(); ++i ) {
        vehicle_part &pt = veh->part( parts_here[i] );
        if( part_selection_filter && part_selection_filter( here, pt ) ) {
            selectable_parts.push_back( static_cast<int>( i ) );
        }
    }
    if( selectable_parts.empty() ) {
        msg = _( "There are no selectable parts at this position." );
        return std::nullopt;
    }

    restore_on_out_of_scope previous_title( title );
    title = _( "Choose a part here:" );
    restore_on_out_of_scope previous_highlight( highlight_part );
    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );
    int pos = 0;

    while( true ) {
        highlight_part = selectable_parts[pos];
        ui_manager::redraw();
        const std::string action = main_context.handle_input();
        if( action == "CONFIRM" ) {
            return parts_here[selectable_parts[pos]];
        }
        if( action == "QUIT" ) {
            return std::nullopt;
        }
        move_in_list( pos, action, selectable_parts.size() );
    }
}

void veh_interact::cache_tool_availability()
{
    cached_most_repairable.reset();
    map &here = get_map();

    Character &player_character = get_player_character();
    crafting_inv = &player_character.crafting_inventory();
    install_requirements_available = installation_requirement_availability( player_character,
        *crafting_inv );
    install_candidates_by_name.clear();
    for( const vpart_info &vpi : vehicles::parts::get_all() ) {
        if( !vpi.has_flag( "NO_INSTALL_HIDDEN" ) && !vpi.has_flag( VPFLAG_APPLIANCE ) ) {
            install_candidates_by_name.push_back( &vpi );
        }
    }
    std::sort( install_candidates_by_name.begin(), install_candidates_by_name.end(),
    []( const vpart_info * a, const vpart_info * b ) {
        return localized_compare( a->name(), b->name() );
    } );

    cache_tool_availability_update_lifting( player_character.pos_bub() );
    max_jack = lifting_quality_to_mass( available_vehicle_jack_quality( player_character, here,
        *veh ) );
}

void veh_interact::cache_tool_availability_update_lifting( const tripoint_bub_ms &world_cursor_pos )
{
    max_lift = ccb::domains::character::best_nearby_lifting_assist( get_player_character(),  world_cursor_pos );
}

/**
 * Checks if the player is able to perform some command, and returns a nonzero
 * error code if they are unable to perform it. The return from this function
 * should be passed into the various do_whatever functions further down.
 * @param mode The command the player is trying to perform (i.e. 'r' for repair).
 * @return CAN_DO if the player has everything they need,
 *         INVALID_TARGET if the command can't target that square,
 *         LACK_TOOLS if the player lacks tools,
 *         NOT_FREE if something else obstructs the action,
 *         LACK_SKILL if the player's skill isn't high enough,
 *         LOW_MORALE if the player's morale is too low while trying to perform
 *             an action requiring a minimum morale,
 *         UNKNOWN_TASK if the requested operation is unrecognized.
 */
task_reason veh_interact::cant_do( const map &here, vehicle_action mode )
{
    bool enough_morale = true;
    bool valid_target = false;
    bool has_tools = false;
    bool part_free = true;
    bool has_skill = true;
    bool enough_light = true;
    const vehicle_part_range vpr = veh->get_all_parts();
    avatar &player_character = get_avatar();
    switch( mode ) {
        case VEHICLE_INSTALL:
            enough_morale = player_character.has_morale_to_craft();
            valid_target = !can_mount.empty();
            //tool checks processed later
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            has_tools = true;
            break;

        case VEHICLE_REPAIR:
            enough_morale = player_character.has_morale_to_craft();
            valid_target = !need_repair.empty() && cpart >= 0;
            // checked later
            has_tools = true;
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            break;

        case VEHICLE_MEND_FAULTS: {
            enough_morale = player_character.has_morale_to_craft();
            const bool toggling = player_character.has_trait( trait_DEBUG_HS );
            valid_target = std::any_of( vpr.begin(), vpr.end(), [toggling]( const vpart_reference & pt ) {
                if( toggling ) {
                    return pt.part().is_available() && !pt.part().faults_potential().empty();
                } else {
                    return pt.part().is_available() && !pt.part().faults().empty();
                }
            } );
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            // checked later
            has_tools = true;
        }
        break;

        case VEHICLE_REFILL:
            valid_target = std::any_of( vpr.begin(), vpr.end(), [&here]( const vpart_reference & pt ) {
                return can_refill( here, pt.part() );
            } );
            has_tools = true;
            break;

        case VEHICLE_REMOVE:
            enough_morale = player_character.has_morale_to_craft();
            valid_target = cpart >= 0;
            part_free = parts_here.size() > 1 ||
                        ( cpart >= 0 && ccb::domains::vehicles::topology::can_unmount( *(veh),  veh->part( cpart ) ).success() );
            //tool and skill checks processed later
            has_tools = true;
            has_skill = true;
            enough_light = player_character.fine_detail_vision_mod() <= 4;
            break;

        case VEHICLE_SIPHON:
            valid_target = false;
            for( const vpart_reference &vp : veh->get_any_parts( VPFLAG_FLUIDTANK ) ) {
                if( vp.part().base.has_item_with( []( const item & it ) {
                return it.made_of( phase_id::LIQUID );
                } ) ) {
                    valid_target = true;
                    break;
                }
            }
            has_tools = player_character.crafting_inventory( false ).has_quality( qual_HOSE );
            break;

        case VEHICLE_UNLOAD:
            valid_target = false;
            has_tools = true;
            for( auto &e : veh->fuels_left( ) ) {
                if( e.first != fuel_type_battery && item::find_type( e.first )->phase == phase_id::SOLID ) {
                    valid_target = true;
                    break;
                }
            }
            break;

        case VEHICLE_ASSIGN_CREW:
            if( g->allies().empty() ) {
                return task_reason::INVALID_TARGET;
            }
            return std::any_of( vpr.begin(), vpr.end(), []( const vpart_reference & e ) {
                return e.part().is_seat();
            } ) ? task_reason::CAN_DO : task_reason::INVALID_TARGET;

        case VEHICLE_SHAPE:
        // intentional fall-through
        case VEHICLE_RELABEL:
            // relabel
            valid_target = cpart >= 0;
            has_tools = true;
            break;
        default:
            return task_reason::UNKNOWN_TASK;
    }

    if( std::abs( veh->velocity ) > 100 || player_character.body_state().controlling_vehicle ) {
        return task_reason::MOVING_VEHICLE;
    }
    if( !valid_target ) {
        return task_reason::INVALID_TARGET;
    }
    if( !enough_morale ) {
        return task_reason::LOW_MORALE;
    }
    if( !enough_light ) {
        return task_reason::LOW_LIGHT;
    }
    if( !has_tools ) {
        return task_reason::LACK_TOOLS;
    }
    if( !part_free ) {
        return task_reason::NOT_FREE;
    }
    // TODO: that is always false!
    if( !has_skill ) {
        return task_reason::LACK_SKILL;
    }
    return task_reason::CAN_DO;
}

bool veh_interact::can_self_jack( map &here )
{
    return has_vehicle_self_jack( *veh, jack_quality( here, *veh ) );
}

bool veh_interact::update_part_requirements( map &here )
{
    if( sel_vpart_info == nullptr ) {
        return false;
    }

    if( vehicle_service_mode ) {
        std::string nmsg =
            _( "The mechanic supplies all skills, tools, lifting, and installation materials.\n" );
        if( service_area_end ) {
            const int total = service_installation_area_size( *service_area_start, *service_area_end );
            const int eligible = static_cast<int>( service_installation_mounts(
                    here, *veh, *service_area_start, *service_area_end, *sel_vpart_info,
                    cursor_level ).size() );
            nmsg += string_format( _( "Install one identical part at each of %1$d eligible tiles.\n"
                                      "%2$d tiles in the selected rectangle cannot accept this part.\n" ),
                                   eligible, total - eligible );
            sel_vpart_info->format_description( nmsg, c_light_gray, getmaxx( w_msg ) - 4 );
            msg = colorize( nmsg, c_light_gray );
            return eligible > 0;
        }
        const std::optional<std::string> denial = service_installation_denial(
                *veh, -cursor_vp_mount, *sel_vpart_info, cursor_level );
        if( denial ) {
            nmsg += _( "<color_white>Cannot install due to:</color>\n> " );
            nmsg += colorize( *denial, c_red ) + "\n";
        }
        sel_vpart_info->format_description( nmsg, c_light_gray, getmaxx( w_msg ) - 4 );
        msg = colorize( nmsg, c_light_gray );
        return !denial;
    }

    if( std::any_of( parts_here.begin(), parts_here.end(), [&]( const int e ) {
    return veh->part( e ).has_flag( vp_flag::carried_flag );
    } ) ) {
        msg = _( "Unracking is required before installing any parts here." );
        return false;
    }

    if( const std::optional<std::string> conflict = ccb::domains::vehicles::fuel::has_engine_conflict( *(veh),  *sel_vpart_info ) ) {
        //~ %1$s is fuel_type
        msg = string_format( _( "Only one %1$s powered engine can be installed." ), conflict.value() );
        return false;
    }
    if( veh->has_part( "NO_MODIFY_VEHICLE" ) && !sel_vpart_info->has_flag( "SIMPLE_PART" ) ) {
        msg = _( "This vehicle cannot be modified in this way.\n" );
        return false;
    } else if( sel_vpart_info->has_flag( "NO_INSTALL_PLAYER" ) ) {
        msg = _( "This part cannot be installed.\n" );
        return false;
    }

    if( sel_vpart_info->has_flag( "FUNNEL" ) ) {
        if( std::none_of( parts_here.begin(), parts_here.end(), [&]( const int e ) {
        return veh->part( e ).is_tank();
        } ) ) {
            msg = _( "Funnels need to be installed over a tank." );
            return false;
        }
    }

    if( sel_vpart_info->has_flag( "TURRET" ) ) {
        if( std::any_of( parts_here.begin(), parts_here.end(), [&]( const int e ) {
        return veh->part( e ).is_turret();
        } ) ) {
            msg = _( "Can't install turret on another turret." );
            return false;
        }
    }

    const auto extra = additional_installation_skills( *veh, -cursor_vp_mount, *sel_vpart_info );
    const int engines = extra.engines;
    const int dif_eng = extra.engine_skill;
    const int dif_steering = extra.steering_skill;

    const requirement_data reqs = sel_vpart_info->install_requirements();

    avatar &player_character = get_avatar();
    std::string nmsg;
    bool ok = format_reqs( nmsg, reqs, sel_vpart_info->install_skills,
                           sel_vpart_info->install_time( player_character ) );

    nmsg += _( "<color_white>Additional requirements:</color>\n" );

    bool allow_more_eng = engines < 2 || player_character.has_trait( trait_DEBUG_HS );

    if( dif_eng > 0 ) {
        if( !allow_more_eng || player_character.get_knowledge_level( skill_mechanics ) < dif_eng ) {
            ok = false;
        }
        if( allow_more_eng ) {
            //~ %1$s represents the internal color name which shouldn't be translated, %2$s is skill name, and %3$i is skill level
            nmsg += string_format( _( "> %1$s%2$s %3$i</color> for extra engines." ),
                                   status_color( player_character.get_knowledge_level( skill_mechanics ) >= dif_eng ),
                                   skill_mechanics.obj().name(), dif_eng ) + "\n";
        } else {
            nmsg += _( "> <color_red>You cannot install any more engines on this vehicle.</color>" ) +
                    std::string( "\n" );
        }
    }

    if( dif_steering > 0 ) {
        if( player_character.get_knowledge_level( skill_mechanics ) < dif_steering ) {
            ok = false;
        }
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is skill name, and %3$i is skill level
        nmsg += string_format( _( "> %1$s%2$s %3$i</color> for extra steering axles." ),
                               status_color( player_character.get_knowledge_level( skill_mechanics ) >= dif_steering ),
                               skill_mechanics.obj().name(), dif_steering ) + "\n";
    }

    std::pair<bool, std::string> res = calc_lift_requirements( here, *sel_vpart_info );
    if( !res.first ) {
        ok = res.first;
    }
    nmsg += res.second;

    const ret_val<void> can_mount = ccb::domains::vehicles::topology::can_mount( *(veh),  tripoint_rel_ms( -cursor_vp_mount, cursor_level ),
        *sel_vpart_info );
    if( !can_mount.success() ) {
        ok = false;
        nmsg += _( "<color_white>Cannot install due to:</color>\n> " ) +
                colorize( can_mount.str(), c_red ) + "\n";
    }

    sel_vpart_info->format_description( nmsg, c_light_gray, getmaxx( w_msg ) - 4 );

    msg = colorize( nmsg, c_light_gray );
    return can_mount.success() && ( ok || player_character.has_trait( trait_DEBUG_HS ) );
}

/**
 * Moves list of fuels up or down.
 * @param delta -1 if moving up,
 *              1 if moving down
 */
void veh_interact::move_fuel_cursor( map &here, int delta )
{
    int max_fuel_indicators = static_cast<int>( ccb::domains::vehicles::fuel::get_printable_fuel_types( *(veh),  here ).size() );
    int height = 5;
    fuel_index += delta;

    if( fuel_index < 0 ) {
        fuel_index = 0;
    } else if( fuel_index > max_fuel_indicators - height ) {
        fuel_index = std::max( max_fuel_indicators - height, 0 );
    }
}

void veh_interact::do_install( map &here )
{
    flight_loss_confirmed = false;
    fold_loss_confirmed = false;
    const task_reason reason = vehicle_service_mode ?
                               ( can_mount.empty() ? task_reason::INVALID_TARGET : task_reason::CAN_DO ) :
                               cant_do( here, VEHICLE_INSTALL );

    if( reason == task_reason::INVALID_TARGET ) {
        msg = service_area_end ? _( "No available part can be installed in the selected rectangle." ) :
              _( "Cannot install any part here." );
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = service_area_end ? _( "Choose one part type to install throughout the selected area:" ) :
            _( "Choose new part to install here:" );

    restore_on_out_of_scope prev_install_info( std::move(
                install_info ) );
    install_info = std::make_unique<install_info_t>();

    std::string filter; // The user specified filter
    std::vector<vpart_category> &tab_list = install_info->tab_list = {};
    std::vector <std::function<bool( const vpart_info * )>> tab_filters;

    for( const vpart_category &cat : vpart_category::all() ) {
        tab_list.push_back( cat );
        if( cat.get_id() == "_all" ) {
            tab_filters.emplace_back( []( const vpart_info * ) {
                return true;
            } );
        } else if( cat.get_id() == "_filter" ) {
            tab_filters.emplace_back( [&filter]( const vpart_info * p ) {
                return lcmatch( p->name(), filter );
            } );
        } else {
            tab_filters.emplace_back( [ cat = cat.get_id()]( const vpart_info * p ) {
                return p->has_category( cat );
            } );
        }
    }

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    int &pos = install_info->pos = 0;
    size_t &tab = install_info->tab = 0;
    avatar &player_character = get_avatar();

    std::vector<const vpart_info *> &tab_vparts = install_info->tab_vparts;

    while( true ) {
        tab = ( tab + tab_list.size() ) % tab_list.size(); // handle tabs rolling under/over
        tab_vparts.clear();
        std::copy_if( can_mount.begin(), can_mount.end(), std::back_inserter( tab_vparts ),
                      tab_filters[tab] );
        // tab_vparts can be empty or pos out of bounds
        sel_vpart_info = pos >= 0 && pos < static_cast<int>( tab_vparts.size() )
                         ? tab_vparts[pos] : nullptr;

        const bool can_install = update_part_requirements( here );
        ui_manager::redraw();

        const std::string action = main_context.handle_input();
        msg.reset();
        if( action == "FILTER" ) {
            string_input_popup_imgui popup( 34 );
            popup.set_text( _( "Search for part" ) );
            popup.set_description( _( "Filter" ) );
            popup.set_max_input_length( 100 );

            filter = popup.query();
            tab = tab_filters.size() - 1; // Move to the user filter tab.
            pos = 0;
        } else if( action == "REPAIR" ) {
            filter.clear();
            tab = 0;
            pos = 0;
        } else if( action == "INSTALL" || action == "CONFIRM" ) {
            if( !can_install || sel_vpart_info == nullptr ) {
                continue;
            }
            switch( reason ) {
                case task_reason::LOW_MORALE:
                    msg = _( "Your morale is too low to construct…" );
                    return;
                case task_reason::LOW_LIGHT:
                    msg = _( "It's too dark to see what you are doing…" );
                    return;
                case task_reason::MOVING_VEHICLE:
                    msg = _( "You can't install parts while driving." );
                    return;
                default:
                    break;
            }
            // Modifying a vehicle with rotors will make in not flightworthy
            // (until we've got a better model)
            // It can only be the player doing this - an npc won't work well with query_yn
            if( !vehicle_service_mode &&
                ccb::domains::vehicles::kinematics::would_install_prevent_flyable( *(veh),  *sel_vpart_info, player_character ) ) {
                if( query_yn(
                        _( "Installing this part will mean that this vehicle is no longer "
                           "flightworthy.  Continue?" ) ) ) {
                    flight_loss_confirmed = true;
                    if( !cata_mp::is_client_mode() ) {
                        ccb::domains::vehicles::kinematics::set_flyable( *(veh),  false );
                    }
                } else {
                    return;
                }
            }
            if( ccb::domains::vehicles::topology::is_foldable( *(veh) ) && !sel_vpart_info->folded_volume ) {
                if( !query_yn( _( "Installing this part will make the vehicle unfoldable.  Continue?" ) ) ) {
                    return;
                }
                fold_loss_confirmed = true;
            }

            sel_cmd = VEHICLE_INSTALL;
            break;
        } else if( action == "QUIT" ) {
            sel_vpart_info = nullptr;
            break;
        } else if( action == "PREV_TAB" ) {
            pos = 0;
            tab--;
        } else if( action == "NEXT_TAB" ) {
            pos = 0;
            tab++;
        } else if( action == "DESC_LIST_DOWN" ) {
            w_msg_scroll_offset++;
        } else if( action == "DESC_LIST_UP" ) {
            w_msg_scroll_offset--;
        } else {
            move_in_list( pos, action, tab_vparts.size(), 2 );
            pos = std::max( pos, 0 ); // move_in_list sets pos to -1 when moving up in empty list
        }
    }
}

bool veh_interact::move_in_list( int &pos, const std::string &action, const int size,
                                 const int header ) const
{
    int lines_per_page = page_size - header;
    if( action == "PREV_TAB" || action == "LEFT" || action == "PAGE_UP" ) {
        pos -= lines_per_page;
    } else if( action == "NEXT_TAB" || action == "RIGHT" || action == "PAGE_DOWN" ) {
        pos += lines_per_page;
    } else if( action == "UP" ) {
        pos--;
    } else if( action == "DOWN" ) {
        pos++;
    } else {
        // Anything else -> no movement
        return false;
    }
    if( pos < 0 ) {
        pos = size - 1;
    } else if( pos >= size ) {
        pos = 0;
    }
    return true;
}

void veh_interact::do_repair( map &here )
{
    flight_loss_confirmed = false;
    task_reason reason = cant_do( here, VEHICLE_REPAIR );

    if( reason == task_reason::INVALID_TARGET ) {
        vehicle_part *most_repairable = get_most_repairable_part();
        if( most_repairable && most_repairable->is_repairable() ) {
            cursor_level = most_repairable->mount_level;
            move_cursor( here, ( most_repairable->mount.raw() + cursor_vp_mount ).rotate( 3 ) );
            return;
        }
    }

    auto can_repair = [this, &reason]() {
        switch( reason ) {
            case task_reason::LOW_MORALE:
                msg = _( "Your morale is too low to repair…" );
                return false;
            case task_reason::LOW_LIGHT:
                msg = _( "It's too dark to see what you are doing…" );
                return false;
            case task_reason::MOVING_VEHICLE:
                msg = _( "You can't repair stuff while driving." );
                return false;
            case task_reason::INVALID_TARGET:
                msg = _( "There are no parts which can be repaired on this vehicle." );
                return false;
            default:
                break;
        }
        return true;
    };

    if( !can_repair() ) {
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose a part here to repair:" );

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    int pos = 0;

    restore_on_out_of_scope prev_hilight_part( highlight_part );

    avatar &player_character = get_avatar();
    while( true ) {
        vehicle_part &pt = veh->part( parts_here[need_repair[pos]] );
        const vpart_info &vp = pt.info();

        std::string nmsg;

        // this will always be set, but the gcc thinks that sometimes it won't be
        bool ok = true;
        if( pt.is_broken() ) {
            ok = format_reqs( nmsg, vp.install_requirements(), vp.install_skills,
                              vp.install_time( player_character ) );

            if( pt.info().has_flag( "NEEDS_JACKING" ) ) {

                nmsg += _( "<color_white>Additional requirements:</color>\n" );
                std::pair<bool, std::string> res = calc_lift_requirements( here, pt.info() );
                if( !res.first ) {
                    ok = false;
                }
                nmsg += res.second;
            }
            if( pt.has_flag( vp_flag::carried_flag ) ) {
                nmsg += colorize( _( "\nUnracking is required before replacing this part.\n" ),
                                  c_red );
                ok = false;
            }

        } else {
            if( !pt.is_repairable() ) {
                nmsg += colorize( _( "This part cannot be repaired.\n" ), c_light_red );
                ok = false;
            } else if( veh->has_part( "NO_MODIFY_VEHICLE" ) && !vp.has_flag( "SIMPLE_PART" ) ) {
                nmsg += colorize( _( "This vehicle cannot be repaired.\n" ), c_light_red );
                ok = false;
            } else {
                const int levels = ccb::domains::items::repairable_levels( pt.base );
                ok = format_reqs( nmsg, vp.repair_requirements() * levels, vp.repair_skills,
                                  vp.repair_time( player_character ) * levels );
            }
        }

        bool would_prevent_flying = ccb::domains::vehicles::kinematics::would_repair_prevent_flyable( *(veh),  pt, player_character );
        if( would_prevent_flying &&
            !player_character.has_proficiency( proficiency_prof_aircraft_mechanic ) ) {
            nmsg += string_format(
                        _( "\n<color_yellow>You require the \"%s\" proficiency to repair this part safely!</color>\n\n" ),
                        proficiency_prof_aircraft_mechanic->name() );
        }

        const nc_color desc_color = pt.is_broken() ? c_dark_gray : c_light_gray;
        vp.format_description( nmsg, desc_color, getmaxx( w_msg ) - 4 );

        msg = colorize( nmsg, c_light_gray );

        highlight_part = need_repair[pos];

        ui_manager::redraw();

        const std::string action = main_context.handle_input();
        msg.reset();
        if( ( action == "REPAIR" || action == "CONFIRM" ) && ok ) {
            // Modifying a vehicle with rotors will make in not flightworthy (until we've got a better model)
            if( would_prevent_flying ) {
                // It can only be the player doing this - an npc won't work well with query_yn
                if( query_yn(
                        _( "Repairing this part will mean that this vehicle is no longer flightworthy.  Continue?" ) ) ) {
                    flight_loss_confirmed = true;
                    if( !cata_mp::is_client_mode() ) {
                        ccb::domains::vehicles::kinematics::set_flyable( *(veh),  false );
                    }
                } else {
                    nmsg += colorize( _( "You chose not to install this part to keep the vehicle flyable.\n" ),
                                      c_light_red );
                    ok = false;
                }
            }
            if( ok ) {
                reason = cant_do( here, VEHICLE_REPAIR );
                if( !can_repair() ) {
                    return;
                }
                sel_vehicle_part = &pt;
                sel_vpart_info = &vp;
                for( const Character *helper : ccb::domains::character::get_crafting_helpers( player_character ) ) {
                    add_msg( m_info, _( "%s helps with this task…" ), helper->get_name() );
                }
                sel_cmd = VEHICLE_REPAIR;
                break;
            }
        } else if( action == "QUIT" ) {
            break;
        } else {
            move_in_list( pos, action, need_repair.size() );
        }
    }
}

void veh_interact::do_mend( map &here )
{
    switch( cant_do( here, VEHICLE_MEND_FAULTS ) ) {
        case task_reason::LOW_MORALE:
            msg = _( "Your morale is too low to mend…" );
            return;
        case task_reason::LOW_LIGHT:
            msg = _( "It's too dark to see what you are doing…" );
            return;
        case task_reason::INVALID_TARGET:
            msg = _( "No faulty parts require mending." );
            return;
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't mend stuff while driving." );
            return;
        default:
            break;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose a part here to mend:" );

    avatar &player_character = get_avatar();
    const bool toggling = player_character.has_trait( trait_DEBUG_HS );
    auto sel = [toggling]( const map &, const vehicle_part & pt ) {
        if( toggling ) {
            return !pt.faults_potential().empty();
        } else {
            return !pt.faults().empty();
        }
    };

    auto act = [&]( const map &, const vehicle_part & pt ) {
        ccb::domains::character::mend_item( player_character,  veh->part_base( veh->index_of_part( &pt ) ) );
        sel_cmd = VEHICLE_QUIT;
    };

    overview( here, sel, act );
}

void veh_interact::do_refill( map &here )
{
    switch( cant_do( here, VEHICLE_REFILL ) ) {
        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't refill a moving vehicle." );
            return;

        case task_reason::INVALID_TARGET:
            msg = _( "No parts can currently be refilled." );
            return;

        default:
            break;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Select part to refill:" );

    auto act = [&]( const map &, const vehicle_part & pt ) {
        const auto validate = [&]( const item & source ) {
            return can_refill_vehicle_part( pt, source );
        };

        refill_target = g->inv_map_splice( validate, string_format( _( "Refill %s" ), pt.name() ), 1 );
        if( refill_target ) {
            sel_vehicle_part = &pt;
            sel_vpart_info = &pt.info();
            sel_cmd = VEHICLE_REFILL;
        }
    };

    overview( here, can_refill, act );
}

void veh_interact::calc_overview( map &here )
{
    const hotkey_queue &hotkeys = hotkey_queue::alphabets();

    const auto next_hotkey = [&]( input_event & evt ) {
        input_event prev = evt;
        evt = main_context.next_unassigned_hotkey( hotkeys, evt );
        return prev;
    };
    auto is_selectable = [&]( const vehicle_part & pt ) {
        return overview_action && overview_enable && overview_enable( here,  pt );
    };

    overview_opts.clear();
    overview_headers.clear();

    units::power epower = veh->net_battery_charge_rate( here, /* include_reactors = */ true );
    overview_headers["1_ENGINE"] = [this, &here]( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray,
                        string_format( _( "Engines: %sSafe %4d kW</color> %sMax %4d kW</color>" ),
                                       health_color( true ), units::to_kilowatt( ccb::domains::vehicles::kinematics::total_power( *(veh),  here, true, true ) ),
                                       health_color( false ), units::to_kilowatt( ccb::domains::vehicles::kinematics::total_power( *(veh),  here ) ) ) );
        right_print( w, y, 1, c_light_gray, _( "Fuel     Use" ) );
    };
    overview_headers["2_TANK"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Tanks" ) );
        right_print( w, y, 1, c_light_gray, _( "Contents     Qty" ) );
    };
    overview_headers["3_BATTERY"] = [epower]( const catacurses::window & w, int y ) {
        std::string batt;
        if( epower < 10_kW || epower > 10_kW ) {
            batt = string_format( _( "Batteries: %s%+4d W</color>" ),
                                  health_color( epower >= 0_W ), units::to_watt( epower ) );
        } else {
            batt = string_format( _( "Batteries: %s%+4.1f kW</color>" ),
                                  health_color( epower >= 0_W ), units::to_watt( epower ) / 1000.0 );
        }
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, batt );
        right_print( w, y, 1, c_light_gray, _( "Capacity  Status" ) );
    };
    overview_headers["4_REACTOR"] = [this]( const catacurses::window & w, int y ) {
        units::power reactor_epower = ccb::domains::vehicles::power_grid::max_reactor_epower( *(veh) );
        std::string reactor;
        if( reactor_epower == 0_W ) {
            reactor = _( "Reactors" );
        } else if( reactor_epower < 10_kW ) {
            reactor = string_format( _( "Reactors: Up to %s%+4d W</color>" ),
                                     health_color( reactor_epower > 0_W ), units::to_watt( reactor_epower ) );
        } else {
            reactor = string_format( _( "Reactors: Up to %s%+4.1f kW</color>" ),
                                     health_color( reactor_epower > 0_W ), units::to_watt( reactor_epower ) / 1000.0 );
        }
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, reactor );
        right_print( w, y, 1, c_light_gray, _( "Contents     Qty" ) );
    };
    overview_headers["5_TURRET"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Turrets" ) );
        right_print( w, y, 1, c_light_gray, _( "Ammo     Qty" ) );
    };
    overview_headers["6_SEAT"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Seats" ) );
        right_print( w, y, 1, c_light_gray, _( "Who" ) );
    };
    overview_headers["7_WHEELS"] = []( const catacurses::window & w, int y ) {
        trim_and_print( w, point( 1, y ), getmaxx( w ) - 2, c_light_gray, _( "Wheels" ) );
    };

    input_event hotkey = main_context.first_unassigned_hotkey( hotkeys );
    bool selectable;

    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( !vpr.part().is_available() ) {
            continue;
        }

        if( vpr.part().is_engine() ) {
            // if tank contains something then display the contents in milliliters
            auto details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                right_print(
                    w, y, 1, item::find_type( pt.ammo_current() )->color,
                    string_format(
                        "%s     <color_light_gray>%s</color>",
                        !pt.fuel_current().is_null() ? item::nname( pt.fuel_current() ) : "",
                        //~ translation should not exceed 3 console cells
                        right_justify( pt.enabled ? _( "Yes" ) : _( "No" ), 3 ) ) );
            };

            // display engine faults (if any)
            auto msg_cb = [&]( const vehicle_part & pt ) {
                msg = std::string();
                for( const auto &e : pt.faults() ) {
                    msg = msg.value() + string_format( "%s\n  %s\n\n", colorize( e->name(), c_red ),
                                                       colorize( e->description(), c_light_gray ) );
                }
            };
            selectable = is_selectable( vpr.part() );
            overview_opts.emplace_back( "1_ENGINE", &vpr.part(), selectable,
                                        selectable ? next_hotkey( hotkey ) : input_event(),
                                        details,
                                        msg_cb );
        }

        if( vpr.part().is_tank() || ( vpr.part().is_fuel_store() &&
                                      !( vpr.part().is_turret() || vpr.part().is_battery() || vpr.part().is_reactor() ) ) ) {
            auto tank_details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                if( !pt.ammo_current().is_null() ) {
                    std::string specials;
                    // vehicle parts can only have one pocket, and we are showing a liquid,
                    // which can only be one.
                    const item &it = ccb::domains::items::legacy_front( pt.base );
                    // a space isn't actually needed in front of the tags here,
                    // but item::display_name tags use a space so this prevents
                    // needing *second* translation for the same thing with a
                    // space in front of it
                    if( it.has_own_flag( flag_FROZEN ) ) {
                        specials += _( " (frozen)" );
                    } else if( ccb::domains::items::rotten( it ) ) {
                        specials += _( " (rotten)" );
                    }
                    const itype *pt_ammo_cur = item::find_type( pt.ammo_current() );
                    int offset = 1;
                    std::string fmtstring = "%s %s  %s";
                    if( pt.is_leaking() ) {
                        fmtstring = str_cat( "%s %s ", leak_marker, "%s", leak_marker );
                        offset = 0;
                    }
                    right_print( w, y, offset, pt_ammo_cur->color,
                                 string_format( fmtstring, specials, pt_ammo_cur->nname( 1 ),
                                                pt_ammo_cur->item_measure_prefix( pt.ammo_remaining() ) ) );
                } else {
                    if( pt.is_leaking() ) {
                        std::string outputstr = str_cat( leak_marker, "      ", leak_marker );
                        right_print( w, y, 0, c_light_gray, outputstr );
                    }
                }
            };
            auto no_tank_details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                // An empty fuel store can still report its default ammo type.
                // Solid fuel is in a magazine pocket, not a container pocket.
                if( pt.ammo_remaining() > 0 && !pt.ammo_current().is_null() ) {
                    const itype *pt_ammo_cur = item::find_type( pt.ammo_current() );
                    const double vol_L = to_liter( ccb::domains::items::first_ammo( pt.base ).volume() );
                    int offset = 1;
                    std::string fmtstring = "%s  %5.1fL";
                    if( pt.is_leaking() ) {
                        fmtstring = str_cat( "%s  ", leak_marker, "%5.1fL", leak_marker );
                        offset = 0;
                    }
                    right_print( w, y, offset, pt_ammo_cur->color,
                                 string_format( fmtstring, item::nname( pt.ammo_current() ),
                                                round_up( vol_L, 1 ) ) );
                }
            };

            selectable = is_selectable( vpr.part() );
            if( vpr.part().is_tank() ) {
                overview_opts.emplace_back( "2_TANK", &vpr.part(), selectable, selectable ? next_hotkey(
                                                hotkey ) : input_event(),
                                            tank_details );
            } else if( vpr.part().is_fuel_store() && !( vpr.part().is_turret() ||
                    vpr.part().is_battery() || vpr.part().is_reactor() ) ) {
                overview_opts.emplace_back( "2_TANK", &vpr.part(), selectable, selectable ? next_hotkey(
                                                hotkey ) : input_event(),
                                            no_tank_details );
            }
        }

        if( vpr.part().is_battery() ) {
            // always display total battery capacity and percentage charge
            auto details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                int pct = ( static_cast<double>( pt.ammo_remaining( ) ) / pt.ammo_capacity(
                                ammo_battery ) ) * 100;
                int offset = 1;
                std::string fmtstring = "%i    %3i%%";
                if( pt.is_leaking() ) {
                    fmtstring = str_cat( "%i   ", leak_marker, "%3i%%", leak_marker );
                    offset = 0;
                }
                right_print( w, y, offset, item::find_type( pt.ammo_current() )->color,
                             string_format( fmtstring, pt.ammo_capacity( ammo_battery ), pct ) );
            };
            selectable = is_selectable( vpr.part() );
            overview_opts.emplace_back( "3_BATTERY", &vpr.part(), selectable,
                                        selectable ? next_hotkey( hotkey ) : input_event(), details );
        }

        if( vpr.part().is_reactor() || vpr.part().is_turret() ) {
            auto details_ammo = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                if( pt.ammo_remaining( ) ) {
                    int offset = 1;
                    std::string fmtstring = "%s   %5i";
                    if( pt.is_leaking() ) {
                        fmtstring = str_cat( "%s  ", leak_marker, "%5i", leak_marker );
                        offset = 0;
                    }
                    right_print( w, y, offset, item::find_type( pt.ammo_current() )->color,
                                 string_format( fmtstring, item::nname( pt.ammo_current() ), pt.ammo_remaining( ) ) );
                }
            };
            selectable = is_selectable( vpr.part() );
            if( vpr.part().is_reactor() ) {
                overview_opts.emplace_back( "4_REACTOR", &vpr.part(), selectable,
                                            selectable ? next_hotkey( hotkey ) : input_event(),
                                            details_ammo );
            }
            if( vpr.part().is_turret() ) {
                if( ccb::domains::items::uses_firing_requirements( vpr.part().get_base() ) ) {
                    auto multimag_details = [veh = this->veh]( const vehicle_part & pt,
                    const catacurses::window & w, int y ) {
                        const turret_data td = ccb::domains::vehicles::interaction::turret_query( *(veh),  const_cast<vehicle_part &>( pt ) );
                        const std::vector<multimag_display_pocket> dps = td.multimag_display_state();
                        int row = y + 1;
                        for( const multimag_display_pocket &dp : dps ) {
                            const std::string &label = dp.pocket_id;
                            std::string ammo_text;
                            nc_color ammo_clr = c_light_gray;
                            if( !dp.ammo_itype.is_null() ) {
                                const itype *ad = item::find_type( dp.ammo_itype );
                                ammo_text = ad ? ad->nname( std::max( dp.effective_qty, 1 ) ) : dp.pocket_id;
                                ammo_clr = ad ? ad->color : c_light_gray;
                            } else {
                                ammo_text = "-";
                            }
                            const nc_color row_clr = ( dp.effective_qty < dp.per_use_qty )
                                                     ? c_red : c_light_gray;
                            const std::string source_tag = dp.vehicle_bound ?
                                                           colorize( "[v] ", c_cyan ) : "    ";
                            trim_and_print( w, point( 8, row ), getmaxx( w ) - 14, row_clr, "%s",
                                            label );
                            right_print( w, row, 1, ammo_clr,
                                         string_format( "%s%s   %5i", source_tag,
                                                        colorize( ammo_text, ammo_clr ),
                                                        dp.effective_qty ) );
                            row++;
                        }
                    };
                    auto multimag_extra_rows = [veh = this->veh]( const vehicle_part & pt ) {
                        const turret_data td = ccb::domains::vehicles::interaction::turret_query( *(veh),  const_cast<vehicle_part &>( pt ) );
                        return static_cast<int>( td.multimag_display_state().size() );
                    };
                    overview_opts.emplace_back( "5_TURRET", &vpr.part(), selectable,
                                                selectable ? next_hotkey( hotkey ) : input_event(),
                                                multimag_details );
                    overview_opts.back().extra_rows = multimag_extra_rows;
                } else {
                    overview_opts.emplace_back( "5_TURRET", &vpr.part(), selectable,
                                                selectable ? next_hotkey( hotkey ) : input_event(),
                                                details_ammo );
                }
            }
        }

        if( vpr.part().is_seat() ) {
            auto details = []( const vehicle_part & pt, const catacurses::window & w, int y ) {
                const npc *who = pt.crew();
                if( who ) {
                    right_print( w, y, 1, pt.passenger_id == who->getID() ? c_green : c_light_gray, who->get_name() );
                }
            };
            selectable = is_selectable( vpr.part() );
            overview_opts.emplace_back( "6_SEAT", &vpr.part(), selectable, selectable ? next_hotkey(
                                            hotkey ) : input_event(), details );
        }
        if( vpr.part().is_wheel() ) {
            selectable = is_selectable( vpr.part() );
            auto dummy_lambda = []( const vehicle_part &, const catacurses::window &, int ) {};
            overview_opts.emplace_back( "7_WHEELS", &vpr.part(), selectable, selectable ? next_hotkey(
                                            hotkey ) : input_event(), dummy_lambda );
        }
    }

    auto compare = []( veh_interact::part_option & s1,
    veh_interact::part_option & s2 ) {
        // NOLINTNEXTLINE cata-use-localized-sorting
        return  s1.key <  s2.key;
    };
    std::sort( overview_opts.begin(), overview_opts.end(), compare );

}

void veh_interact::display_overview( const map &here )
{
    werase( w_list );
    std::string last;
    int y = 0;
    if( overview_offset ) {
        trim_and_print( w_list, point( 1, y ), getmaxx( w_list ) - 1,
                        c_yellow, _( "'{' to scroll up" ) );
        y++;
    }
    for( int idx = overview_offset; idx != static_cast<int>( overview_opts.size() ); ++idx ) {
        const vehicle_part &pt = *overview_opts[idx].part;

        // if this is a new section print a header row
        if( last != overview_opts[idx].key ) {
            y += last.empty() ? 0 : 1;
            overview_headers[overview_opts[idx].key]( w_list, y );
            y += 2;
            last = overview_opts[idx].key;
        }

        bool highlighted = false;
        // No action means no selecting, just highlight relevant ones
        if( overview_pos < 0 && overview_enable && !overview_action ) {
            highlighted = overview_enable( here, pt );
        } else if( overview_pos == idx ) {
            highlighted = true;
        }

        // print part name
        nc_color col = overview_opts[idx].selectable ? c_white : c_dark_gray;
        trim_and_print( w_list, point( 1, y ), getmaxx( w_list ) - 1,
                        highlighted ? hilite( col ) : col,
                        "<color_dark_gray>%s </color>%s",
                        right_justify( overview_opts[idx].hotkey.short_description(), 2 ), pt.name() );

        // print extra columns (if any)
        overview_opts[idx].details( pt, w_list, y );
        const int rows_used = 1 + ( overview_opts[idx].extra_rows
                                    ? overview_opts[idx].extra_rows( pt ) : 0 );
        y += rows_used;
        if( y < ( getmaxy( w_list ) - 1 ) ) {
            overview_limit = overview_offset;
        } else {
            overview_limit = idx;
            trim_and_print( w_list, point( 1, y ), getmaxx( w_list ) - 1,
                            c_yellow, _( "'}' to scroll down" ) );
            break;
        }
    }

    wnoutrefresh( w_list );
}

void veh_interact::overview( map &here,
                             const overview_enable_t &enable,
                             const overview_action_t &action )
{
    restore_on_out_of_scope prev_overview_enable( overview_enable );
    restore_on_out_of_scope prev_overview_action( overview_action );
    overview_enable = enable;
    overview_action = action;

    restore_on_out_of_scope prev_overview_pos( overview_pos );

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    while( true ) {
        calc_overview( here );

        if( overview_pos < 0 || static_cast<size_t>( overview_pos ) >= overview_opts.size() ) {
            overview_pos = -1;
            do {
                if( ++overview_pos >= static_cast<int>( overview_opts.size() ) ) {
                    overview_pos = -1;
                    break; // nothing could be selected
                }
            } while( !overview_opts[overview_pos].selectable );
        }

        const bool has_any_selectable_part = std::any_of( overview_opts.begin(), overview_opts.end(),
        []( const part_option & e ) {
            return e.selectable;
        } );
        if( !has_any_selectable_part ) {
            return; // nothing is selectable
        }

        if( overview_pos >= 0 && static_cast<size_t>( overview_pos ) < overview_opts.size() ) {
            cursor_level = overview_opts[overview_pos].part->mount_level;
            move_cursor( here, ( overview_opts[overview_pos].part->mount.raw() + cursor_vp_mount ).rotate(
                             3 ) );
        }

        if( overview_pos >= 0 && static_cast<size_t>( overview_pos ) < overview_opts.size() &&
            overview_opts[overview_pos].message ) {
            overview_opts[overview_pos].message( *overview_opts[overview_pos].part );
        } else {
            msg.reset();
        }

        ui_manager::redraw();

        const std::string input = main_context.handle_input();
        msg.reset();
        if( input == "CONFIRM" && overview_opts[overview_pos].selectable && overview_action ) {
            overview_action( here, *overview_opts[overview_pos].part );
            break;

        } else if( input == "QUIT" ) {
            break;

        } else if( input == "UP" ) {
            do {
                move_overview_line( -1 );
                if( --overview_pos < 0 ) {
                    overview_pos = overview_opts.size() - 1;
                }
            } while( !overview_opts[overview_pos].selectable );
        } else if( input == "DOWN" ) {
            do {
                move_overview_line( 1 );
                if( ++overview_pos >= static_cast<int>( overview_opts.size() ) ) {
                    overview_pos = 0;
                }
            } while( !overview_opts[overview_pos].selectable );
        } else if( input == "ANY_INPUT" ) {
            // did we try and activate a hotkey option?
            const input_event hotkey = main_context.get_raw_input();
            if( hotkey != input_event() && overview_action ) {
                auto iter = std::find_if( overview_opts.begin(),
                overview_opts.end(), [&hotkey]( const part_option & e ) {
                    return e.hotkey == hotkey;
                } );
                if( iter != overview_opts.end() ) {
                    overview_action( here,  *iter->part );
                    break;
                }
            }
        }
    }
}

void veh_interact::move_overview_line( int amount )
{
    overview_offset += amount;
    overview_offset = std::max( 0, overview_offset );
    overview_offset = std::min( overview_limit, overview_offset );
}

vehicle_part *veh_interact::get_most_damaged_part() const
{
    auto part_damage_comparison = []( const vpart_reference & a, const vpart_reference & b ) {
        return !b.part().removed && b.part().base.damage() > a.part().base.damage();
    };
    const vehicle_part_range vpr = veh->get_all_parts();
    auto high_damage_iterator = std::max_element( vpr.begin(),
        vpr.end(),
        part_damage_comparison );
    if( high_damage_iterator == vpr.end() ||
        high_damage_iterator->part().removed ) {
        return nullptr;
    }

    return &( *high_damage_iterator ).part();
}

vehicle_part *veh_interact::get_most_repairable_part() const
{
    if( !cached_most_repairable ) {
        cached_most_repairable = veh_utils::most_repairable_part( *veh, get_player_character() );
    }
    return *cached_most_repairable;
}

bool veh_interact::can_remove_part( map &here, int idx, const Character &you )
{
    sel_vehicle_part = &veh->part( idx );
    sel_vpart_info = &sel_vehicle_part->info();
    std::string nmsg;
    bool smash_remove = sel_vpart_info->has_flag( "SMASH_REMOVE" );

    if( const auto denial = vehicle_part_removal_denial( *veh, *sel_vehicle_part ) ) {
        msg = *denial;
        return false;
    }

    if( sel_vehicle_part->is_broken() ) {
        nmsg += string_format(
                    _( "<color_white>Removing the broken %1$s may yield some fragments.</color>\n" ),
                    sel_vehicle_part->name() );
    } else if( smash_remove ) {
        std::set<std::string> removed_names;
        for( const item &it : sel_vehicle_part->pieces_for_broken_part() ) {
            removed_names.insert( it.tname() );
        }
        nmsg += string_format( _( "<color_white>Removing the %1$s may yield:</color>\n> %2$s\n" ),
                               sel_vehicle_part->name(), enumerate_as_string( removed_names ) );
    } else {
        item result_of_removal = ccb::domains::vehicles::topology::part_to_item( *(veh),  here, *sel_vehicle_part );
        nmsg += string_format(
                    _( "<color_white>Removing the %1$s will yield:</color>\n> %2$s\n" ),
                    sel_vehicle_part->name(), result_of_removal.display_name() );

        std::map<itype_id, int> unique_salvageable_items;
        for( const item &it : sel_vehicle_part->get_salvageable() ) {
            unique_salvageable_items[ it.typeId() ] += it.count();
        }

        std::map<itype_id, int>::iterator it;
        for( it = unique_salvageable_items.begin(); it != unique_salvageable_items.end(); it++ ) {
            const item salvage( it->first );
            nmsg += "> " + ccb::domains::items::display_name_with_count( salvage,  it->second ) + "\n";
        }
    }

    const requirement_data reqs = sel_vpart_info->removal_requirements();
    bool ok = format_reqs( nmsg, reqs, sel_vpart_info->removal_skills,
                           sel_vpart_info->removal_time( you ) );

    nmsg += _( "<color_white>Additional requirements:</color>\n" );

    std::pair<bool, std::string> res = calc_lift_requirements( here, *sel_vpart_info );
    if( !res.first ) {
        ok = res.first;
    }
    nmsg += res.second;

    const ret_val<void> unmount = ccb::domains::vehicles::topology::can_unmount( *(veh),  *sel_vehicle_part );
    if( !unmount.success() ) {
        //~ %1$s represents the internal color name which shouldn't be translated, %2$s is pre-translated reason
        nmsg += string_format( _( "> %1$s%2$s</color>" ), status_color( false ), unmount.str() ) + "\n";
        ok = false;
    }
    const nc_color desc_color = sel_vehicle_part->is_broken() ? c_dark_gray : c_light_gray;
    sel_vehicle_part->info().format_description( nmsg, desc_color, getmaxx( w_msg ) - 4 );

    msg = colorize( nmsg, c_light_gray );
    return ok || get_avatar().has_trait( trait_DEBUG_HS );
}

void veh_interact::do_remove( map &here )
{
    flight_loss_confirmed = false;
    task_reason reason = cant_do( here, VEHICLE_REMOVE );

    if( reason == task_reason::INVALID_TARGET ) {
        msg = _( "No parts here." );
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Choose a part here to remove:" );

    restore_on_out_of_scope prev_remove_info( std::move(
                remove_info ) );
    remove_info = std::make_unique<remove_info_t>();

    avatar &player_character = get_avatar();
    int pos = 0;
    for( size_t i = 0; i < parts_here.size(); i++ ) {
        if( can_remove_part( here, parts_here[ i ], player_character ) ) {
            pos = i;
            break;
        }
    }
    msg.reset();

    shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );

    restore_on_out_of_scope prev_overview_enable( overview_enable );

    restore_on_out_of_scope prev_hilight_part( highlight_part );

    while( true ) {
        int part = parts_here[ pos ];

        bool can_remove = can_remove_part( here, part, player_character );

        overview_enable = [this, part]( const map &,  const vehicle_part & pt ) {
            return &pt == &veh->part( part );
        };

        highlight_part = pos;

        calc_overview( here );
        ui_manager::redraw();

        //read input
        const std::string action = main_context.handle_input();
        msg.reset();
        if( can_remove && ( action == "REMOVE" || action == "CONFIRM" ) ) {
            switch( reason ) {
                case task_reason::LOW_MORALE:
                    msg = _( "Your morale is too low to construct…" );
                    return;
                case task_reason::LOW_LIGHT:
                    msg = _( "It's too dark to see what you are doing…" );
                    return;
                case task_reason::NOT_FREE:
                    msg = _( "You cannot remove that part while something is attached to it." );
                    return;
                case task_reason::MOVING_VEHICLE:
                    msg = _( "Better not remove something while driving." );
                    return;
                default:
                    break;
            }

            // Modifying a vehicle with rotors will make in not flightworthy (until we've got a better model)
            // It can only be the player doing this - an npc won't work well with query_yn
            if( ccb::domains::vehicles::kinematics::would_removal_prevent_flyable( *(veh),  veh->part( part ), player_character ) ) {
                if( query_yn(
                        _( "Removing this part will mean that this vehicle is no longer flightworthy.  Continue?" ) ) ) {
                    flight_loss_confirmed = true;
                    if( !cata_mp::is_client_mode() ) {
                        ccb::domains::vehicles::kinematics::set_flyable( *(veh),  false );
                    }
                } else {
                    return;
                }
            }
            for( const Character *helper : ccb::domains::character::get_crafting_helpers( player_character ) ) {
                add_msg( m_info, _( "%s helps with this task…" ), helper->get_name() );
            }
            sel_cmd = VEHICLE_REMOVE;
            break;
        } else if( action == "QUIT" ) {
            break;
        } else {
            move_in_list( pos, action, parts_here.size() );
        }
    }
    veh->recalculate_enchantment_cache();
}

void veh_interact::do_siphon( map &here )
{
    switch( cant_do( here, VEHICLE_SIPHON ) ) {
        case task_reason::INVALID_TARGET:
            msg = _( "The vehicle has no liquid fuel left to siphon." );
            return;

        case task_reason::LACK_TOOLS:
            msg = _( "You need a <color_red>hose</color> to siphon liquid fuel." );
            return;

        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't siphon from a moving vehicle." );
            return;

        default:
            break;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Select part to siphon:" );

    auto sel = [&]( const map &,  const vehicle_part & pt ) {
        return pt.is_tank() && !pt.base.empty() &&
               pt.base.only_item().made_of( phase_id::LIQUID );
    };

    auto act = [&]( map & here, const vehicle_part & pt ) {
        on_out_of_scope restore_ui( [&]() {
            hide_ui( here, false );
        } );
        hide_ui( here, true );
        if( cata_mp::client_siphon_vehicle( get_player_character(), here, *veh, pt ) ) {
            return;
        }
        const item &base = pt.get_base();
        const int idx = veh->index_of_part( &pt );
        item liquid( ccb::domains::items::legacy_front( base ) );
        const int liq_charges = liquid.charges;
        liquid_dest_opt liquid_target;
        if( liquid_handler::handle_liquid( liquid, liquid_target, nullptr, 1, nullptr, veh, idx ) ) {
            ccb::domains::vehicles::fuel::drain( *(veh),  here, idx, liq_charges - liquid.charges );
        }
    };

    overview( here, sel, act );
}

bool veh_interact::do_unload( map &here )
{
    switch( cant_do( here, VEHICLE_UNLOAD ) ) {
        case task_reason::INVALID_TARGET:
            msg = _( "The vehicle has no solid fuel left to remove." );
            return false;

        case task_reason::MOVING_VEHICLE:
            msg = _( "You can't unload from a moving vehicle." );
            return false;

        default:
            break;
    }

    act_vehicle_unload_fuel( here, veh );
    return true;
}

void veh_interact::do_assign_crew( map &here )
{
    if( cant_do( here, VEHICLE_ASSIGN_CREW ) != task_reason::CAN_DO ) {
        msg = _( "Need at least one seat and an ally to assign crew members." );
        return;
    }

    restore_on_out_of_scope prev_title( title );
    title = _( "Assign crew positions:" );

    auto sel = []( const map &, const vehicle_part & pt ) {
        return pt.is_seat();
    };

    auto act = [&]( map & here, vehicle_part & pt ) {
        const int index = veh->index_of_part( &pt );
        const int64_t uid = pt.get_base().uid().get_value();
        const auto target = veh->get_safe_reference();
        uilist menu;
        menu.text = _( "Select crew member" );

        if( pt.crew() ) {
            menu.addentry( 0, true, 'c', _( "Clear assignment" ) );
        }

        for( const npc *e : g->allies() ) {
            menu.addentry( e->getID().get_value(), true, -1, e->get_name() );
        }

        menu.query();
        if( menu.ret < 0 || !target || index < 0 || index >= target->part_count() ) {
            return;
        }
        vehicle_part &selected = target->part( index );
        if( selected.removed || selected.get_base().uid().get_value() != uid ) {
            return;
        }
        vehicle_management_selection choice;
        choice.operation = "crew";
        choice.crew = character_id( menu.ret );
        if( cata_mp::client_manage_vehicle( get_player_character(), here, *target, choice, &selected ) ) {
            return;
        }
        if( menu.ret == 0 ) {
            selected.unset_crew();
        } else if( const npc *member = g->critter_by_id<npc>( choice.crew ) ) {
            target->assign_seat( selected, *member );
        }
    };

    overview( here, sel, act );
}

void veh_interact::do_rename()
{
    const auto target = veh->get_safe_reference();
    string_input_popup_imgui popup( 34, veh->name, _( "Enter new vehicle name:" ) );
    const std::string name = popup.query();
    if( !target || name.empty() || popup.cancelled() ) {
        return;
    }
    vehicle_management_selection choice;
    choice.operation = "rename";
    choice.text = name;
    if( !cata_mp::client_manage_vehicle( get_player_character(), get_map(), *target, choice ) ) {
        target->rename( name );
    }
}

void veh_interact::do_relabel( map &here )
{
    if( cant_do( here, VEHICLE_RELABEL ) == task_reason::INVALID_TARGET ) {
        msg = _( "There are no parts here to label." );
        return;
    }

    const vpart_position vp( *veh, cpart );
    const int index = cpart;
    const int64_t uid = veh->part( index ).get_base().uid().get_value();
    const auto target = veh->get_safe_reference();
    string_input_popup_imgui popup( 34, vp.get_label().value_or( "" ), _( "New label:" ) );
    const std::string text = popup.query();
    if( popup.cancelled() || !target || index < 0 || index >= target->part_count() ) {
        return;
    }
    const vehicle_part &part = target->part( index );
    if( part.removed || part.get_base().uid().get_value() != uid ) {
        return;
    }
    vehicle_management_selection choice;
    choice.operation = "relabel";
    choice.text = text;
    if( !cata_mp::client_manage_vehicle( get_player_character(), here, *target, choice, &part ) ) {
        vpart_position( *target, index ).set_label( text );
    }
}

std::pair<bool, std::string> veh_interact::calc_lift_requirements( map &here, const vpart_info
        &sel_vpart_info )
{
    int lvl = 0;
    int str = 0;
    quality_id qual;
    bool use_aid = false;
    bool use_str = false;
    bool ok = true;
    std::string nmsg;
    avatar &player_character = get_avatar();

    if( sel_vpart_info.has_flag( "NEEDS_JACKING" ) ) {
        if( terrain_here.has_flag( ter_furn_flag::TFLAG_LIQUID ) ) {
            const auto wrap_badter = foldstring(
                                         _( "<color_red>Unsuitable terrain</color> for working on part that requires jacking." ),
                                         getmaxx( w_msg ) - 4 );
            nmsg += "> " + wrap_badter[0] + "\n";
            for( size_t i = 1; i < wrap_badter.size(); i++ ) {
                nmsg += "  " + wrap_badter[i] + "\n";
            }
            return std::pair<bool, std::string> ( false, nmsg );
        }
        qual = qual_JACK;
        lvl = jack_quality( here, *veh );
        str = ccb::domains::vehicles::kinematics::lift_strength( *(veh),  here );
        use_aid = ( max_jack >= lifting_quality_to_mass( lvl ) ) || can_self_jack( here );
        use_str = ccb::domains::character::can_lift( player_character,  *veh, here );
    } else {
        item base( sel_vpart_info.base_item );
        qual = qual_LIFT;
        lvl = std::ceil( units::quantity<double, units::mass::unit_type>( base.weight() ) /
                         lifting_quality_to_mass( 1 ) );
        str = ccb::domains::items::lift_strength( base );
        use_aid = max_lift >= base.weight();
        use_str = ccb::domains::character::can_lift( player_character,  base );
    }

    if( !( use_aid || use_str ) ) {
        ok = false;
    }

    std::string str_suffix;
    int lift_strength = ccb::domains::character::get_lift_str( player_character );
    int total_lift_strength = lift_strength + ccb::domains::character::get_lift_assist( player_character );
    int total_base_strength = ccb::domains::character::get_arm_str( player_character ) + ccb::domains::character::get_lift_assist( player_character );

    if( player_character.has_trait( trait_STRONGBACK ) && total_lift_strength >= str &&
        total_base_strength < str ) {
        str_suffix = string_format( _( "(Strong Back helped, giving +%d strength)" ),
                                    lift_strength - player_character.get_str() );
    } else if( player_character.has_trait( trait_BADBACK ) && total_base_strength >= str &&
               total_lift_strength < str ) {
        str_suffix = string_format( _( "(Bad Back reduced usable strength by %d)" ),
                                    lift_strength - player_character.get_str() );
    }
    if( player_character.get_str() > lift_strength ) {
        str_suffix += str_suffix.empty() ? "" : "  ";
        str_suffix += string_format( _( "(Effective lifting strength is %d)" ), lift_strength );
    }

    nc_color aid_color = use_aid ? c_green : ( use_str ? c_dark_gray : c_red );
    nc_color str_color = use_str ? c_green : ( use_aid ? c_dark_gray : c_red );
    const std::vector<Character *> helpers = ccb::domains::character::get_crafting_helpers( player_character );
    //~ %1$s is quality name, %2$d is quality level
    std::string aid_string = string_format( _( "1 tool with %1$s %2$d" ),
                                            qual.obj().name, lvl );

    std::string str_string;
    if( !helpers.empty() ) {
        str_string = string_format( _( "strength ( assisted ) %d %s" ), str, str_suffix );
    } else {
        str_string = string_format( _( "strength %d %s" ), str, str_suffix );
    }

    nmsg += string_format( _( "> %1$s <color_white>OR</color> %2$s" ),
                           colorize( aid_string, aid_color ),
                           colorize( str_string, str_color ) ) + "\n";

    std::pair<bool, std::string> result( ok, nmsg );
    return result;
}

/**
 * Returns the first part on the vehicle at the given position.
 * @param d The coordinates, relative to the viewport's 0-point (?)
 * @return The first vehicle part at the specified coordinates.
 */
int veh_interact::part_at_mount( const vehicle &veh, const point_rel_ms &mount )
{
    return part_at_mount( veh, tripoint_rel_ms( mount, 0 ) );
}

int veh_interact::part_at_mount( const vehicle &veh, const tripoint_rel_ms &mount )
{
    const int displayed = veh.part_displayed_at( mount );
    if( displayed >= 0 ) {
        return displayed;
    }
    const std::vector<int> remaining = veh.parts_at_relative( mount, true, false );
    return remaining.empty() ? -1 : remaining.front();
}

int veh_interact::part_at( const point_rel_ms &d )
{
    const point_rel_ms vd{ -cursor_vp_mount + d.rotate( 1 ) };
    return part_at_mount( *veh, tripoint_rel_ms( vd, cursor_level ) );
}

/**
 * Checks to see if you can potentially install this part at current position.
 * Affects coloring in display_list() and is also used to
 * sort can_mount so potentially installable parts come first.
 */
std::map<const vpart_info *, bool> veh_interact::installation_requirement_availability(
    const Character &actor, const temp_crafting_inventory &inv )
{
    std::map<const vpart_info *, bool> result;
    // A temporary inventory keeps references, so absent component queries no
    // longer have the legacy inventory's type bins. Reject impossible groups
    // from one snapshot before walking thousands of items for every part.
    std::set<itype_id> component_types;
    inv.visit_items( [&component_types]( item * it, item * ) {
        if( is_crafting_component( *it ) ) {
            component_types.insert( it->typeId() );
        }
        return VisitResponse::NEXT;
    } );
    const bool hammerspace = actor.has_trait( trait_DEBUG_HS );
    scoped_provider_quality_cache qualities( inv );
    for( const vpart_info &vpart : vehicles::parts::get_all() ) {
        const requirement_data requirements = vpart.install_requirements();
        const bool possible = hammerspace || std::all_of(
                                  requirements.get_components().begin(), requirements.get_components().end(),
        [&component_types]( const std::vector<item_comp> &alternatives ) {
            return std::any_of( alternatives.begin(), alternatives.end(),
            [&component_types]( const item_comp & component ) {
                return component.count == 0 || component_types.count( component.type ) != 0;
            } );
        } );
        result.emplace( &vpart, possible && requirements.can_make_with_inventory(
                            &actor, inv, is_crafting_component, 1, craft_flags::none, false ) );
    }
    return result;
}

bool veh_interact::can_potentially_install( const vpart_info &vpart )
{
    if( vehicle_service_mode ) {
        return service_install_items != nullptr &&
               service_install_items->count( vpart.base_item ) > 0 &&
               !vpart.has_flag( VPFLAG_APPLIANCE );
    }
    bool engine_reqs_met = true;
    const auto available = install_requirements_available.find( &vpart );
    const bool can_make = available != install_requirements_available.end() && available->second;
    bool hammerspace = get_player_character().has_trait( trait_DEBUG_HS );

    int engines = 0;
    if( vpart.has_flag( VPFLAG_ENGINE ) && vpart.has_flag( "E_HIGHER_SKILL" ) ) {
        for( const vpart_reference &vp : veh->get_avail_parts( "ENGINE" ) ) {
            if( vp.has_feature( "E_HIGHER_SKILL" ) ) {
                engines++;
            }
        }
        engine_reqs_met = engines < 2;
    }

    return hammerspace || ( can_make && engine_reqs_met && !vpart.has_flag( VPFLAG_APPLIANCE ) );
}

/**
 * Moves the cursor on the vehicle editing window.
 * @param d How far to move the cursor.
 * @param dstart_at How far to change the start position for vehicle part descriptions
 */
void veh_interact::change_deck( map &here, int dz )
{
    int highest = 0;
    for( const vpart_reference &part : veh->get_all_parts() ) {
        highest = std::max( highest, part.part().mount_level );
    }
    const int next = cursor_level + dz;
    if( next < 0 || next > std::min( highest + 1, 10 ) ||
        !here.inbounds( ccb::domains::vehicles::topology::mount_to_tripoint( *(veh),  &here,
                tripoint_rel_ms( -cursor_vp_mount, next ) ) ) ) {
        return;
    }
    cursor_level = next;
    start_at = 0;
    start_limit = 0;
    move_cursor( here, point_rel_ms::zero );
}

void veh_interact::move_cursor( map &here, const point_rel_ms &d, int dstart_at )
{
    cursor_vp_mount += d.rotate( 3 );
    if( d != point_rel_ms::zero ) {
        start_limit = 0;
    } else {
        start_at += dstart_at;
    }

    // Update the current active component index to the new position.
    cpart = part_at( point_rel_ms::zero );
    const point_rel_ms vd = -cursor_vp_mount;
    const tripoint_bub_ms vehp = ccb::domains::vehicles::topology::mount_to_tripoint( *(veh),  &here,
        tripoint_rel_ms( vd, cursor_level ) );
    const bool has_critter = get_creature_tracker().creature_at( vehp );
    terrain_here = here.ter( vehp ).obj();
    bool obstruct = ccb::domains::maps::impassable_ter_furn( here,  vehp );
    const optional_vpart_position ovp = here.veh_at( vehp );
    if( ovp && &ovp->vehicle() != veh ) {
        obstruct = true;
    }

    can_mount.clear();
    if( !obstruct || service_area_end ) {
        std::vector<const vpart_info *> req_missing;
        for( const vpart_info *candidate : install_candidates_by_name ) {
            const vpart_info &vpi = *candidate;
            if( !service_area_end && has_critter && vpi.has_flag( VPFLAG_OBSTACLE ) ) {
                continue;
            }
            if( vpi.has_flag( "NO_INSTALL_HIDDEN" ) ||
                vpi.has_flag( VPFLAG_APPLIANCE ) ) {
                continue; // hide parts with incompatible flags
            }
            if( vehicle_service_mode &&
                ( service_install_items == nullptr ||
                  service_install_items->count( vpi.base_item ) == 0 ) ) {
                continue;
            }
            if( service_area_end && service_installation_mounts( here, *veh, *service_area_start,
                    *service_area_end, vpi, cursor_level ).empty() ) {
                continue;
            }
            if( can_potentially_install( vpi ) ) {
                can_mount.push_back( &vpi );
            } else if( !vehicle_service_mode ) {
                req_missing.push_back( &vpi );
            }
        }
        can_mount.insert( can_mount.end(), req_missing.cbegin(), req_missing.cend() );
    }

    need_repair.clear();
    parts_here.clear();
    if( cpart >= 0 ) {
        parts_here = veh->parts_at_relative( veh->part( cpart ).mount_pos3(), true );
        for( size_t i = 0; i < parts_here.size(); i++ ) {
            vehicle_part &pt = veh->part( parts_here[i] );

            if( pt.is_repairable() || pt.is_broken() ) {
                need_repair.push_back( i );
            }
        }
    }

    /* Update the lifting quality to be the that is available for this newly selected tile */
    cache_tool_availability_update_lifting( vehp );
}

void veh_interact::display_grid()
{
    // border window
    draw_border( w_border );

    wattron( w_border, BORDER_COLOR );

    // match grid lines
    const int y_mode = getmaxy( w_mode ) + 1;
    // |-
    mvwaddch( w_border, point( 0, y_mode ), LINE_XXXO );
    // -|
    mvwaddch( w_border, point( TERMX - 1, y_mode ), LINE_XOXX );
    const int y_list = getbegy( w_list ) + getmaxy( w_list );
    // |-
    mvwaddch( w_border, point( 0, y_list ), LINE_XXXO );
    // -|
    mvwaddch( w_border, point( TERMX - 1, y_list ), LINE_XOXX );

    const int grid_w = getmaxx( w_border ) - 2;

    // Two lines dividing the three middle sections.
    mvwvline( w_border, point( getmaxx( w_disp ) + 1,                     getmaxy( w_mode ) + 2 ),
              LINE_XOXO, page_size );
    mvwvline( w_border, point( getmaxx( w_disp ) + 2 + getmaxx( w_list ), getmaxy( w_mode ) + 2 ),
              LINE_XOXO, page_size );
    // Two lines dividing the vertical menu sections.
    mvwhline( w_border, point( 1,             getmaxy( w_mode ) + 1 ), LINE_OXOX, grid_w );
    mvwhline( w_border, point( 1, getmaxy( w_mode ) + 2 + page_size ), LINE_OXOX, grid_w );
    // Fix up the line intersections.
    mvwaddch( w_border, point( getmaxx( w_disp ) + 1, getmaxy( w_mode ) + 1 ), LINE_OXXX );
    // _|_
    mvwaddch( w_border, point( getmaxx( w_disp ) + 1, getmaxy( w_mode ) + 2 + page_size ), LINE_XXOX );
    mvwaddch( w_border, point( getmaxx( w_disp ) + 2 + getmaxx( w_list ), getmaxy( w_mode ) + 1 ),
              LINE_OXXX );
    // _|_
    mvwaddch( w_border, point( getmaxx( w_disp ) + 2 + getmaxx( w_list ),
                               getmaxy( w_mode ) + 2 + page_size ),
              LINE_XXOX );

    wattroff( w_border, BORDER_COLOR );

    wnoutrefresh( w_border );
}

/**
 * Draws the viewport with the vehicle.
 */
void veh_interact::display_veh( map &here )
{
#if defined(TILES)
    // Graphical layout (option-gated, active tileset only). Falls through to ASCII below
    // when disabled, when no tileset is loaded, or for isometric tilesets.
    if( use_tiles && get_option<bool>( "VEHICLE_EDIT_TILES" ) ) {
        werase( w_disp );
        wnoutrefresh( w_disp );
        std::optional<std::pair<point_rel_ms, point_rel_ms>> selection;
        if( service_area_start ) {
            selection = std::make_pair( *service_area_start,
                                        service_area_end.value_or( -cursor_vp_mount ) );
        }
        if( tilecontext->draw_vehicle_preview( w_disp, *veh, cursor_vp_mount, cpart, selection,
                                               cursor_level ) ) {
            return;
        }
    }
#endif
    werase( w_disp );
    const point h_size = point( getmaxx( w_disp ), getmaxy( w_disp ) ) / 2;

    if( debug_mode ) {
        // show CoM, pivot in debug mode

        const point_rel_ms &pivot = ccb::domains::vehicles::kinematics::pivot_point( *(veh),  here );
        const point_rel_ms &com = ccb::domains::vehicles::kinematics::local_center_of_mass( *(veh),  here );

        mvwprintz( w_disp, point::zero, c_green, "CoM   %d,%d", com.x(), com.y() );
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        mvwprintz( w_disp, point( 0, 1 ), c_red,   "Pivot %d,%d", pivot.x(), pivot.y() );

        const point_rel_ms com_s = ( com + cursor_vp_mount ).rotate( 3 ) + h_size;
        const point_rel_ms pivot_s = ( pivot + cursor_vp_mount ).rotate( 3 ) + h_size;

        mvwhline( w_disp, point( 0, com_s.y() ), c_green, LINE_OXOX, std::min( getmaxx( w_disp ),
                com_s.x() + 1 ) );
        mvwvline( w_disp, point( com_s.x(), 0 ), c_green, LINE_XOXO, std::min( getmaxy( w_disp ),
                com_s.y() + 1 ) );

        mvwhline( w_disp, point( std::max( 0, pivot_s.x() ), pivot_s.y() ), c_red, LINE_OXOX,
                  getmaxx( w_disp ) - std::max( 0, pivot_s.x() ) + 1 );
        mvwvline( w_disp, point( pivot_s.x(), std::max( 0, pivot_s.y() ) ), c_red, LINE_XOXO,
                  getmaxy( w_disp ) - std::max( 0, pivot_s.y() ) + 1 );
    }

    // Draw guidelines to make current selection point more visible.
    mvwvline( w_disp, point( h_size.x, 0 ), c_dark_gray, LINE_XOXO, getmaxy( w_disp ) );
    mvwhline( w_disp, point( 0, h_size.y ), c_dark_gray, LINE_OXOX, getmaxx( w_disp ) );

    const auto in_service_area = [&]( const point_rel_ms & mount ) {
        if( !service_area_start ) {
            return false;
        }
        const point_rel_ms end = service_area_end.value_or( -cursor_vp_mount );
        return mount.x() >= std::min( service_area_start->x(), end.x() ) &&
               mount.x() <= std::max( service_area_start->x(), end.x() ) &&
               mount.y() >= std::min( service_area_start->y(), end.y() ) &&
               mount.y() <= std::max( service_area_start->y(), end.y() );
    };
    if( service_area_start ) {
        for( int x = 0; x < getmaxx( w_disp ); ++x ) {
            for( int y = 0; y < getmaxy( w_disp ); ++y ) {
                const point screen( x, y );
                const point_rel_ms mount = point_rel_ms( screen - h_size ).rotate( 1 ) - cursor_vp_mount;
                if( in_service_area( mount ) ) {
                    mvwputch( w_disp, screen, hilite( c_dark_gray ), ' ' );
                }
            }
        }
    }

    nc_color col_at_cursor = c_black;
    int sym_at_cursor = ' ';
    //Iterate over structural parts so we only hit each square once
    for( const int structural_part_idx : veh->all_parts_at_location( vpart_location_structure ) ) {
        const vehicle_part &vp = veh->part( structural_part_idx );
        if( vp.mount_level != cursor_level ) {
            continue;
        }
        const vpart_display vd = ccb::domains::vehicles::interaction::get_display_of_tile( *(veh),  vp.mount_pos3(), false, false );
        const point_rel_ms q = ( vp.mount + cursor_vp_mount ).rotate( 3 );

        if( q != point_rel_ms::zero ) { // cursor is not on this part
            mvwputch( w_disp, h_size + q.raw(), in_service_area( vp.mount ) ? hilite( vd.color ) :
                      vd.color, vd.symbol_curses );
            continue;
        }
        cpart = structural_part_idx;
        col_at_cursor = vd.color;
        sym_at_cursor = vd.symbol_curses;
    }

    const point pt_disp( getmaxx( w_disp ) / 2, getmaxy( w_disp ) / 2 );
    const tripoint_bub_ms pos_at_cursor = ccb::domains::vehicles::topology::mount_to_tripoint( *(veh),  &here,
        tripoint_rel_ms( -cursor_vp_mount, cursor_level ) );
    const optional_vpart_position ovp = here.veh_at( pos_at_cursor );
    col_at_cursor = hilite( col_at_cursor );
    if( ccb::domains::maps::impassable_ter_furn( here,  pos_at_cursor ) || ( ovp && &ovp->vehicle() != veh ) ) {
        col_at_cursor = red_background( col_at_cursor );
    }
    mvwputch( w_disp, pt_disp, col_at_cursor, sym_at_cursor );
    wnoutrefresh( w_disp );
}

static std::string wheel_state_description( map &here, const vehicle &veh )
{
    bool is_boat = !veh.floating.empty();
    bool is_land = !veh.wheelcache.empty() || !is_boat;

    bool suf_land = ccb::domains::vehicles::kinematics::sufficient_wheel_config( veh );
    bool bal_land = ccb::domains::vehicles::kinematics::balanced_wheel_config( veh,  here );

    bool suf_boat = veh.can_float( here );

    float steer = ccb::domains::vehicles::kinematics::steering_effectiveness( veh,  here );

    std::string wheel_status;
    if( !suf_land && is_boat ) {
        wheel_status = _( "<color_light_red>disabled</color>" );
    } else if( !suf_land ) {
        wheel_status = _( "<color_light_red>lack</color>" );
    } else if( !bal_land ) {
        wheel_status = _( "<color_light_red>unbalanced</color>" );
    } else if( steer < 0 ) {
        wheel_status = _( "<color_light_red>no steering</color>" );
    } else if( steer < 0.033 ) {
        wheel_status = _( "<color_light_red>broken steering</color>" );
    } else if( steer < 0.5 ) {
        wheel_status = _( "<color_light_red>poor steering</color>" );
    } else {
        wheel_status = _( "<color_light_green>enough</color>" );
    }

    std::string boat_status;
    if( !suf_boat ) {
        boat_status = _( "<color_light_red>sinks</color>" );
    } else {
        boat_status = _( "<color_light_blue>floats</color>" );
    }

    if( is_boat && is_land ) {
        return string_format( _( "Wheels/boat: %s/%s" ), wheel_status, boat_status );
    }

    if( is_boat ) {
        return string_format( _( "Boat: %s" ), boat_status );
    }

    return string_format( _( "Wheels: %s" ), wheel_status );
}

/**
 * Displays the vehicle's stats at the bottom of the window.
 */
void veh_interact::display_stats( map &here ) const
{
    werase( w_stats_1 );
    werase( w_stats_2 );
    werase( w_stats_3 );

    on_out_of_scope refresh_windows( [&]() {
        wnoutrefresh( w_stats_1 );
        wnoutrefresh( w_stats_2 );
        wnoutrefresh( w_stats_3 );
    } );

    // 3 * stats_h
    const int slots = 24;
    std::array<const catacurses::window *, slots> win;
    std::array<int, slots> row;

    units::volume total_cargo = 0_ml;
    units::volume free_cargo = 0_ml;
    for( const vpart_reference &vpr : veh->get_any_parts( VPFLAG_CARGO ) ) {
        const vehicle_stack vs = vpr.items();
        total_cargo += vs.max_volume();
        free_cargo += vs.free_volume();
    }

    for( int i = 0; i < slots; i++ ) {
        if( i < stats_h ) {
            // First column
            win[i] = &w_stats_1;
            row[i] = i;
        } else if( i < ( 2 * stats_h ) ) {
            // Second column
            win[i] = &w_stats_2;
            row[i] = i - stats_h;
        } else {
            // Third column
            win[i] = &w_stats_3;
            row[i] = i - 2 * stats_h;
        }
    }

    bool is_boat = !veh->floating.empty();
    bool is_ground = !veh->wheelcache.empty() || !is_boat;
    bool is_aircraft = ccb::domains::vehicles::kinematics::is_aircraft( *(veh),  here ) && veh->is_flying_in_air();

    const auto vel_to_str = []( const double vel ) {
        return three_digit_display( convert_velocity( vel, VU_VEHICLE ) );
    };

    int i = 0;
    if( is_aircraft ) {
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Air Safe/Top speed: <color_light_green>%3s</color>/<color_light_red>%3s</color> %s" ),
                        vel_to_str( ccb::domains::vehicles::kinematics::safe_rotor_velocity( *(veh),  here, false ) ),
                        vel_to_str( ccb::domains::vehicles::kinematics::max_rotor_velocity( *(veh),  here, false ) ),
                        velocity_units( VU_VEHICLE ) );
        i += 1;
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Air acceleration: <color_light_blue>%3s</color> %s/s" ),
                        vel_to_str( ccb::domains::vehicles::kinematics::rotor_acceleration( *(veh),  here, false ) ),
                        velocity_units( VU_VEHICLE ) );
        i += 1;
    } else {
        if( is_ground ) {
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Safe/Top speed: <color_light_green>%3s</color>/<color_light_red>%3s</color> %s" ),
                            vel_to_str( ccb::domains::vehicles::kinematics::safe_ground_velocity( *(veh),  here, false ) ),
                            vel_to_str( ccb::domains::vehicles::kinematics::max_ground_velocity( *(veh),  here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
            // TODO: extract accelerations units to its own function
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            //~ /t means per turn
                            _( "Acceleration: <color_light_blue>%3s</color> %s/s" ),
                            vel_to_str( ccb::domains::vehicles::kinematics::ground_acceleration( *(veh),  here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
        } else {
            i += 2;
        }
        if( is_boat ) {
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Water Safe/Top speed: <color_light_green>%3s</color>/<color_light_red>%3s</color> %s" ),
                            vel_to_str( ccb::domains::vehicles::kinematics::safe_water_velocity( *(veh),  here, false ) ),
                            vel_to_str( ccb::domains::vehicles::kinematics::max_water_velocity( *(veh),  here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
            // TODO: extract accelerations units to its own function
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            //~ /t means per turn
                            _( "Water acceleration: <color_light_blue>%3s</color> %s/s" ),
                            vel_to_str( ccb::domains::vehicles::kinematics::water_acceleration( *(veh),  here, false ) ),
                            velocity_units( VU_VEHICLE ) );
            i += 1;
        } else {
            i += 2;
        }
    }
    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Mass: <color_light_blue>%5.0f</color> %s" ),
                    convert_weight( veh->total_mass( here ) ), weight_units() );
    i += 1;
    if( !veh->balloons.empty() ) {
        // total_balloon_lift() is expressed in newtons.  Convert it back to the
        // equivalent supported mass so it can use the player's weight units.
        const units::mass maximum_lift =
            units::from_kilogram( veh->total_balloon_lift() / 9.8 );
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Maximum Lift: <color_light_blue>%5.0f</color> %s" ),
                        convert_weight( maximum_lift ), weight_units() );
        i += 1;
    }
    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    disp_w > 35 ? _( "Cargo volume: <color_light_blue>%s</color> / <color_light_blue>%s</color> %s" ) :
                    _( "Cargo: <color_light_blue>%s</color> / <color_light_blue>%s</color> %s" ),
                    format_volume( total_cargo - free_cargo ),
                    format_volume( total_cargo ), volume_units_abbr() );
    i += 1;
    // Write the overall damage
    mvwprintz( *win[i], point( 0, row[i] ), c_light_gray, _( "Status: " ) );
    fold_and_print( *win[i], point( utf8_width( _( "Status: " ) ), row[i] ), getmaxx( *win[i] ),
                    total_durability_color, total_durability_text );
    i += 1;

    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    wheel_state_description( here, *veh ) );
    i += 1;

    if( install_info || remove_info ) {
        // don't draw the second and third columns which would be overwritten by w_details
        return;
    }

    // advance to next column if necessary
    i = std::max( i, stats_h );

    //This lambda handles printing parts in the "Most damaged" and "Needs repair" cases
    //for the veh_interact ui
    const auto print_part = [&]( const std::string & str, int slot, vehicle_part * pt ) {
        mvwprintz( *win[slot], point( 0, row[slot] ), c_light_gray, str );
        int iw = utf8_width( str ) + 1;
        return fold_and_print( *win[slot], point( iw, row[slot] ), getmaxx( *win[slot] ), c_light_gray,
                               pt->name() );
    };

    vehicle_part *mostDamagedPart = get_most_damaged_part();
    vehicle_part *most_repairable = get_most_repairable_part();

    // Write the most damaged part
    if( mostDamagedPart && mostDamagedPart->damage_percent() ) {
        const std::string damaged_header = mostDamagedPart == most_repairable ?
                                           _( "Most damaged:" ) :
                                           _( "Most damaged (can't repair):" );
        i += print_part( damaged_header, i, mostDamagedPart );
    } else {
        i += 1;
    }

    // Write the part that needs repair the most.
    if( most_repairable && most_repairable != mostDamagedPart ) {
        const std::string needsRepair = _( "Needs repair:" );
        i += print_part( needsRepair, i, most_repairable );
    } else {
        i += 1;
    }

    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Air drag:       <color_light_blue>%5.2f</color>" ),
                    ccb::domains::vehicles::kinematics::coeff_air_drag( *(veh) ) );
    i += 1;

    if( is_boat ) {
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Water drag:     <color_light_blue>%5.2f</color>" ),
                        ccb::domains::vehicles::kinematics::coeff_water_drag( *(veh),  here ) );
    }
    i += 1;

    if( is_ground ) {
        if( debug_mode ) {
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Contact area:   <color_light_blue>%d</color>" ),
                            ccb::domains::vehicles::kinematics::wheel_area( *(veh) ) );
            i += 1;
            fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                            _( "Total wheel traction:   <color_light_blue>%5.2f</color>" ),
                            ccb::domains::maps::vehicle_wheel_traction( here,  *veh ) );
            i += 1;
        }
        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        _( "Rolling drag:   <color_light_blue>%5.2f</color>" ),
                        ccb::domains::vehicles::kinematics::coeff_rolling_drag( *(veh),  here ) );
    }
    i += 1;

    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Static drag:    <color_light_blue>%5d</color>" ),
                    units::to_watt( ccb::domains::vehicles::kinematics::static_drag( *(veh),  false ) ) );
    i += 1;

    fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                    _( "Offroad:        <color_light_blue>%4d</color>%%" ),
                    static_cast<int>( ccb::domains::vehicles::kinematics::k_traction( *(veh),  here, ccb::domains::vehicles::kinematics::wheel_area( *(veh) ) *
                            ccb::domains::vehicles::kinematics::average_offroad_rating( *(veh) ) ) * 100 ) );
    i += 1;

    if( is_boat ) {

        const double water_clearance = ccb::domains::vehicles::kinematics::water_hull_height( *(veh),  here ) - ccb::domains::vehicles::kinematics::water_draft( *(veh),  here );
        const char *draft_string = water_clearance > 0 ?
                                   _( "Draft/Clearance:<color_light_blue>%4.2f</color>m/<color_light_blue>%4.2f</color>m" ) :
                                   _( "Draft/Clearance:<color_light_blue>%4.2f</color>m/<color_light_red>%4.2f</color>m" ) ;

        fold_and_print( *win[i], point( 0, row[i] ), getmaxx( *win[i] ), c_light_gray,
                        draft_string,
                        ccb::domains::vehicles::kinematics::water_draft( *(veh),  here ), water_clearance );
        i += 1;
    }

    // advance to next column if necessary
    i = std::max( i, 2 * stats_h );

    // Print fuel percentage & type name only if it fits in the window, 10 is width of "E...F 100%"
    vehicle_ui::print_fuel_indicators( *veh, here, *win[i], point( 0, row[i] ), fuel_index, true,
                                       ( getmaxx( *win[i] ) > 10 ),
                                       ( getmaxx( *win[i] ) > 10 ) );

}

void veh_interact::display_name()
{
    werase( w_name );
    // NOLINTNEXTLINE(cata-use-named-point-constants)
    mvwprintz( w_name, point( 1, 0 ), c_light_gray, _( "Name: " ) );

    trim_and_print( w_name, point( 1 + utf8_width( _( "Name: " ) ), 0 ),
                    getmaxx( w_name ) - utf8_width( _( "Name: " ) ) - 2,
                    !veh->is_owned_by( get_player_character(), true ) ? c_light_red : c_light_green,
                    //~ Original Chinese: 楼层 %d  [%s / %s]
                    string_format( _( "Deck %d  [%s / %s]  " ), cursor_level + 1,
                                   main_context.get_desc( "VEHICLE_DECK_UP" ),
                                   main_context.get_desc( "VEHICLE_DECK_DOWN" ) ) +
                    string_format( _( "%s (%s)" ), veh->name, veh->get_owner_name() ) );
    wnoutrefresh( w_name );
}

static std::string veh_act_desc( const input_context &ctxt, const std::string &id,
                                 const std::string &desc, const task_reason reason )
{
    static const translation inline_fmt_enabled = to_translation(
            "keybinding", "<color_light_gray>%1$s<color_light_green>%2$s</color>%3$s</color>" );
    static const translation inline_fmt_disabled = to_translation(
            "keybinding", "<color_dark_gray>%1$s<color_green>%2$s</color>%3$s</color>" );
    static const translation separate_fmt_enabled = to_translation(
            "keybinding", "<color_light_gray><color_light_green>%1$s</color>-%2$s</color>" );
    static const translation separate_fmt_disabled = to_translation(
            "keybinding", "<color_dark_gray><color_green>%1$s</color>-%2$s</color>" );
    if( reason == task_reason::CAN_DO ) {
        return ctxt.get_desc( id, desc, input_context::allow_all_keys,
                              inline_fmt_enabled, separate_fmt_enabled );
    } else {
        return ctxt.get_desc( id, desc, input_context::allow_all_keys,
                              inline_fmt_disabled, separate_fmt_disabled );
    }
}

/**
 * Prints the list of usable commands, and highlights the hotkeys used to activate them.
 */
void veh_interact::display_mode( const map &here )
{
    werase( w_mode );

    if( title.has_value() ) {
        nc_color title_col = c_light_gray;
        // NOLINTNEXTLINE(cata-use-named-point-constants)
        print_colored_text( w_mode, point( 1, 0 ), title_col, title_col, title.value() );
    } else if( part_selection_mode || vehicle_service_mode ) {
        constexpr size_t maximum_action_count = 5;
        const size_t action_cnt = vehicle_service_mode ? maximum_action_count : 2;
        const std::array<std::string, maximum_action_count> actions = { {
                veh_act_desc( main_context, vehicle_service_mode ? "INSTALL" : "CONFIRM",
                              vehicle_service_mode ? pgettext( "veh_interact", "install" ) :
                              pgettext( "veh_interact", "select part" ),
                              task_reason::CAN_DO ),
                vehicle_service_mode ? veh_act_desc( main_context, "REPAIR",
                                                     pgettext( "veh_interact", "repair" ), task_reason::CAN_DO ) :
                veh_act_desc( main_context, "QUIT", pgettext( "veh_interact", "back" ),
                              task_reason::CAN_DO ),
                vehicle_service_mode ? veh_act_desc( main_context, "REMOVE",
                                                     pgettext( "veh_interact", "remove" ), task_reason::CAN_DO ) :
                std::string(),
                vehicle_service_mode ? veh_act_desc( main_context, "BATCH_INSTALL",
                                                     pgettext( "veh_interact", "batch install" ), task_reason::CAN_DO ) :
                std::string(),
                veh_act_desc( main_context, "QUIT",
                              pgettext( "veh_interact", "back" ),
                              task_reason::CAN_DO ),
            }
        };
        std::array < int, maximum_action_count + 1 > pos;
        pos[0] = 0;
        for( size_t i = 0; i < action_cnt; ++i ) {
            pos[i + 1] = pos[i] + utf8_width( actions[i], true );
        }
        const int space = std::max<int>( getmaxx( w_mode ) - pos[action_cnt], action_cnt + 1 );
        for( size_t i = 0; i < action_cnt; ++i ) {
            nc_color dummy = c_white;
            print_colored_text( w_mode, point( pos[i] + space * ( i + 1 ) / ( action_cnt + 1 ), 0 ),
                                dummy, c_white, actions[i] );
        }
    } else {
        constexpr size_t action_cnt = 12;
        const std::array<std::string, action_cnt> actions = { {
                veh_act_desc( main_context, "INSTALL",
                              pgettext( "veh_interact", "install" ),
                              cant_do( here,  VEHICLE_INSTALL ) ),
                veh_act_desc( main_context, "REPAIR",
                              pgettext( "veh_interact", "repair" ),
                              cant_do( here, VEHICLE_REPAIR ) ),
                veh_act_desc( main_context, "MEND",
                              pgettext( "veh_interact", "mend" ),
                              cant_do( here, VEHICLE_MEND_FAULTS ) ),
                veh_act_desc( main_context, "REFILL",
                              pgettext( "veh_interact", "refill" ),
                              cant_do( here,  VEHICLE_REFILL ) ),
                veh_act_desc( main_context, "REMOVE",
                              pgettext( "veh_interact", "remove" ),
                              cant_do( here,  VEHICLE_REMOVE ) ),
                veh_act_desc( main_context, "SIPHON",
                              pgettext( "veh_interact", "siphon" ),
                              cant_do( here,  VEHICLE_SIPHON ) ),
                veh_act_desc( main_context, "UNLOAD",
                              pgettext( "veh_interact", "unload" ),
                              cant_do( here, VEHICLE_UNLOAD ) ),
                veh_act_desc( main_context, "ASSIGN_CREW",
                              pgettext( "veh_interact", "crew" ),
                              cant_do( here, VEHICLE_ASSIGN_CREW ) ),
                veh_act_desc( main_context, "CHANGE_SHAPE",
                              pgettext( "veh_interact", "shape" ),
                              cant_do( here, VEHICLE_SHAPE ) ),
                veh_act_desc( main_context, "RENAME",
                              pgettext( "veh_interact", "rename" ),
                              task_reason::CAN_DO ),
                veh_act_desc( main_context, "RELABEL",
                              pgettext( "veh_interact", "label" ),
                              cant_do( here,  VEHICLE_RELABEL ) ),
                veh_act_desc( main_context, "QUIT",
                              pgettext( "veh_interact", "back" ),
                              task_reason::CAN_DO ),
            }
        };

        std::array < int, action_cnt + 1 > pos;
        pos[0] = 0;
        for( size_t i = 0; i < action_cnt; i++ ) {
            pos[i + 1] = pos[i] + utf8_width( actions[i], true );
        }
        const int space = std::max<int>( getmaxx( w_mode ) - pos.back(), action_cnt + 1 );
        for( size_t i = 0; i < action_cnt; i++ ) {
            nc_color dummy = c_white;
            print_colored_text( w_mode, point( pos[i] + space * ( i + 1 ) / ( action_cnt + 1 ), 0 ),
                                dummy, c_white, actions[i] );
        }
    }
    wnoutrefresh( w_mode );
}

/**
 * Draws the list of parts that can be mounted in the selected square. Used
 * when installing new parts.
 * @param pos The current cursor position in the list.
 * @param list The list to display parts from.
 * @param header Number of lines occupied by the list header
 */
void veh_interact::display_list( size_t pos, const std::vector<const vpart_info *> &list,
                                 const int header )
{
    werase( w_list );
    int lines_per_page = page_size - header;
    size_t page = pos / lines_per_page;
    for( size_t i = page * lines_per_page; i < ( page + 1 ) * lines_per_page && i < list.size(); i++ ) {
        const vpart_info &info = *list[i];
        const vpart_variant &vv = info.variants.at( info.variant_default );
        int y = i - page * lines_per_page + header;
        mvwputch( w_list, point( 1, y ), info.color, vv.get_symbol_curses( 0_degrees, false ) );
        nc_color col = can_potentially_install( info ) ? c_white : c_dark_gray;
        trim_and_print( w_list, point( 3, y ), getmaxx( w_list ) - 3, pos == i ? hilite( col ) : col,
                        info.name() );
    }

    if( install_info ) {
        auto &tab_list = install_info->tab_list;
        size_t &tab = install_info->tab;
        // draw tab menu
        int tab_x = 0;
        for( size_t i = 0; i < tab_list.size(); i++ ) {
            bool active = tab == i; // current tab is active
            std::string tab_name = active ? tab_list[i].name() : tab_list[i].short_name();
            tab_x += active; // add a space before selected tab
            draw_subtab( w_list, tab_x, tab_name, active, false );
            // one space padding and add a space after selected tab
            tab_x += 1 + utf8_width( tab_name ) + active;
        }
    }
    wnoutrefresh( w_list );
}

/**
 * Used when installing parts.
 * Opens up w_details containing info for part currently selected in w_list.
 */
void veh_interact::display_details( const vpart_info *part )
{
    const int details_w = getmaxx( w_details );

    werase( w_details );

    draw_border( w_details );

    if( part == nullptr ) {
        wnoutrefresh( w_details );
        return;
    }
    // displays data in two columns
    int column_width = details_w / 2;
    int col_1 = 2;
    int col_2 = col_1 + column_width;
    int line = 0;
    bool small_mode = column_width < 20;

    // TODO: show mod part comes from
    // line 0: part name
    fold_and_print( w_details, point( col_1, line ), details_w, c_light_green, part->name() );

    // line 1: (column 1) durability   (column 2) damage mod
    fold_and_print( w_details, point( col_1, line + 1 ), column_width, c_white,
                    "%s: <color_light_gray>%d</color>",
                    small_mode ? _( "Dur" ) : _( "Durability" ),
                    part->durability );
    fold_and_print( w_details, point( col_2, line + 1 ), column_width, c_white,
                    "%s: <color_light_gray>%d%%</color>",
                    small_mode ? _( "Dmg" ) : _( "Damage" ),
                    part->dmg_mod );

    // line 2: (column 1) weight   (column 2) folded volume (if applicable)
    fold_and_print( w_details, point( col_1, line + 2 ), column_width, c_white,
                    "%s: <color_light_gray>%.1f%s</color>",
                    small_mode ? _( "Wgt" ) : _( "Weight" ),
                    convert_weight( item::find_type( part->base_item )->weight ),
                    weight_units() );
    if( part->folded_volume ) {
        fold_and_print( w_details, point( col_2, line + 2 ), column_width, c_white,
                        "%s: <color_light_gray>%s %s</color>",
                        small_mode ? _( "FoldVol" ) : _( "Folded Volume" ),
                        format_volume( part->folded_volume.value() ),
                        volume_units_abbr() );
    }

    // line 3: (column 1) size, bonus, wheel diameter (if applicable)    (column 2) epower, wheel width (if applicable)
    if( part->size > 0_ml && part->has_flag( VPFLAG_CARGO ) ) {
        fold_and_print( w_details, point( col_1, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%s %s</color>",
                        small_mode ? _( "Cap" ) : _( "Capacity" ),
                        format_volume( part->size ), volume_units_abbr() );
    }

    if( part->bonus > 0 ) {
        std::string label;
        if( part->has_flag( VPFLAG_SEATBELT ) ) {
            label = small_mode ? _( "Str" ) : _( "Strength" );
        } else if( part->has_flag( "HORN" ) ) {
            label = _( "Noise" );
        } else if( part->has_flag( "MUFFLER" ) ) {
            label = small_mode ? _( "NoisRed" ) : _( "Noise Reduction" );
        } else if( part->has_flag( VPFLAG_EXTENDS_VISION ) ) {
            label = _( "Range" );
        } else if( part->has_flag( VPFLAG_LIGHT ) || part->has_flag( VPFLAG_CONE_LIGHT ) ||
                   part->has_flag( VPFLAG_WIDE_CONE_LIGHT ) ||
                   part->has_flag( VPFLAG_CIRCLE_LIGHT ) || part->has_flag( VPFLAG_DOME_LIGHT ) ||
                   part->has_flag( VPFLAG_AISLE_LIGHT ) || part->has_flag( VPFLAG_EVENTURN ) ||
                   part->has_flag( VPFLAG_ODDTURN ) || part->has_flag( VPFLAG_ATOMIC_LIGHT ) ) {
            label = _( "Light" );
        }

        if( !label.empty() ) {
            fold_and_print( w_details, point( col_1, line + 3 ), column_width, c_white,
                            "%s: <color_light_gray>%d</color>", label,
                            part->bonus );
        }
    }

    if( part->has_flag( VPFLAG_WHEEL ) ) {
        // Note: there is no guarantee that whl is non-empty!
        const cata::value_ptr<islot_wheel> &whl = item::find_type( part->base_item )->wheel;
        fold_and_print( w_details, point( col_1, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%d\"</color>",
                        small_mode ? _( "Dia" ) : _( "Wheel Diameter" ),
                        whl ? whl->diameter : 0 );
        fold_and_print( w_details, point( col_2, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%d\"</color>",
                        small_mode ? _( "Wdt" ) : _( "Wheel Width" ),
                        whl ? whl->width : 0 );
    }

    if( part->epower != 0_W ) {
        fold_and_print( w_details, point( col_2, line + 3 ), column_width, c_white,
                        "%s: <color_light_gray>%+4d</color>",
                        small_mode ? _( "Epwr" ) : _( "Electric Power" ),
                        units::to_watt( part->epower ) );
    }

    // line 4 [horizontal]: fuel_type (if applicable)
    // line 4 [vertical/hybrid]: (column 1) fuel_type (if applicable)    (column 2) power (if applicable)
    // line 5 [horizontal]: power (if applicable)
    if( !part->fuel_type.is_null() ) {
        fold_and_print( w_details, point( col_1, line + 4 ), column_width,
                        c_white, _( "Charge: <color_light_gray>%s</color>" ),
                        item::nname( part->fuel_type ) );
    }
    int part_consumption = units::to_watt( part->energy_consumption );
    if( part_consumption != 0 ) {
        fold_and_print( w_details, point( col_2, line + 4 ), column_width, c_white,
                        _( "Drain: <color_light_gray>%+8d</color>" ), -part_consumption );
    }

    // line 5 [vertical/hybrid] flags
    std::vector<std::string> flags = { { "OPAQUE", "OPENABLE", "BOARDABLE" } };
    std::vector<std::string> flag_labels = { { _( "opaque" ), _( "openable" ), _( "boardable" ) } };
    std::string label;
    for( size_t i = 0; i < flags.size(); i++ ) {
        if( part->has_flag( flags[i] ) ) {
            label += ( label.empty() ? "" : " " ) + flag_labels[i];
        }
    }
    // 6 [horizontal]: (column 1) flags    (column 2) battery capacity (if applicable)
    fold_and_print( w_details, point( col_1, line + 5 ), details_w, c_yellow, label );

    if( part->fuel_type == itype_battery && !part->has_flag( VPFLAG_ENGINE ) &&
        !part->has_flag( VPFLAG_ALTERNATOR ) ) {
        const cata::value_ptr<islot_magazine> &battery = item::find_type( part->base_item )->magazine;
        fold_and_print( w_details, point( col_2, line + 5 ), column_width, c_white,
                        "%s: <color_light_gray>%8d</color>",
                        small_mode ? _( "BatCap" ) : _( "Battery Capacity" ),
                        battery->capacity );
    } else {
        units::power part_power = part->power;
        if( part_power != 0_W ) {
            fold_and_print( w_details, point( col_2, line + 5 ), column_width, c_white,
                            _( "Power: <color_light_gray>%+8d</color>" ), units::to_watt( part_power ) );
        }
    }

    wnoutrefresh( w_details );
}

void veh_interact::count_durability()
{
    const vehicle_part_range vpr = veh->get_all_parts();
    int qty = std::accumulate( vpr.begin(), vpr.end(), 0,
    []( int lhs, const vpart_reference & rhs ) {
        return lhs + std::max( rhs.part().base.damage(), rhs.part().base.degradation() );
    } );

    int total = std::accumulate( vpr.begin(), vpr.end(), 0,
    []( int lhs, const vpart_reference & rhs ) {
        return lhs + rhs.part().base.max_damage();
    } );

    int pct = total ? 100 * qty / total : 0;

    if( pct < 5 ) {
        total_durability_text = _( "like new" );
        total_durability_color = c_light_green;

    } else if( pct < 33 ) {
        total_durability_text = pgettext( "adjective", "dented" );
        total_durability_color = c_yellow;

    } else if( pct < 66 ) {
        total_durability_text = _( "battered" );
        total_durability_color = c_magenta;

    } else if( pct < 100 ) {
        total_durability_text = _( "wrecked" );
        total_durability_color = c_red;

    } else {
        total_durability_text = _( "destroyed" );
        total_durability_color = c_dark_gray;
    }
}

void act_vehicle_siphon( map &here, vehicle *veh )
{
    std::vector<itype_id> fuels;
    bool has_liquid = false;
    // Check all tanks on this vehicle to see if they contain any liquid
    for( const vpart_reference &vp : veh->get_any_parts( VPFLAG_FLUIDTANK ) ) {
        if( vp.part().contains_liquid() ) {
            has_liquid = true;
            break;
        }
    }
    if( !has_liquid ) {
        add_msg( m_info, _( "The vehicle has no liquid fuel left to siphon." ) );
        return;
    }

    std::string title = _( "Select tank to siphon:" );
    auto sel = []( const map &, const vehicle_part & pt ) {
        return pt.contains_liquid();
    };
    if( const std::optional<vpart_reference> tank = veh_interact::select_part( here, *veh, sel,
        title ) ) {
        if( cata_mp::client_siphon_vehicle( get_player_character(), here, *veh, tank->part() ) ) {
            return;
        }
        item liquid( tank->part().get_base().only_item() );
        const int liq_charges = liquid.charges;
        liquid_dest_opt liquid_target;
        if( liquid_handler::handle_liquid( liquid, liquid_target, nullptr, 1, nullptr, veh,
                                           tank->part_index() ) ) {
            ccb::domains::vehicles::fuel::drain( *(veh),  here, tank->part_index(), liq_charges - liquid.charges );
            ccb::domains::vehicles::kinematics::invalidate_mass( *(veh) );
        }
    }
}

void act_vehicle_unload_fuel( map &here, vehicle *veh )
{
    std::vector<itype_id> fuels;
    for( auto &e : veh->fuels_left( ) ) {
        const itype *type = item::find_type( e.first );

        if( e.first == fuel_type_battery || type->phase != phase_id::SOLID ||
            ( e.first == itype_plut_cell && e.second < PLUTONIUM_CHARGES ) ) {
            continue;
        }
        fuels.push_back( e.first );
    }
    if( fuels.empty() ) {
        add_msg( m_info, _( "The vehicle has no solid fuel left to remove." ) );
        return;
    }
    itype_id fuel;
    if( fuels.size() > 1 ) {
        uilist smenu;
        smenu.text = _( "Remove what?" );
        for( const itype_id &fuel : fuels ) {
            smenu.addentry( item::nname( fuel ) );
        }
        smenu.query();
        if( smenu.ret < 0 || static_cast<size_t>( smenu.ret ) >= fuels.size() ) {
            add_msg( m_info, _( "Never mind." ) );
            return;
        }
        fuel = fuels[smenu.ret];
    } else {
        fuel = fuels.front();
    }

    Character &who = get_player_character();
    vehicle_management_selection choice;
    choice.operation = "unload_fuel";
    choice.fuel = fuel;
    if( !cata_mp::client_manage_vehicle( who, here, *veh, choice ) ) {
        veh_utils::unload_solid_fuel( who, here, *veh, fuel );
    }
}

namespace
{
std::optional<input_event> veh_keybind( const std::optional<std::string> &hotkey )
{
    if( !hotkey.has_value() || hotkey->empty() ) {
        return std::nullopt;
    }

    const std::vector<input_event> hk = input_context( "VEHICLE" )
                                        .keys_bound_to( *hotkey, /* maximum_modifier_count = */ 1 );
    if( !hk.empty() ) {
        return hk.front();
    }

    return input_event();
}

class veh_menu_cb : public uilist_callback
{
    public:
        explicit veh_menu_cb( const std::vector<tripoint> &pts ) : points( pts ) {
            last = INT_MIN;
            avatar &player_character = get_avatar();
            last_view = player_character.mind().view_offset;
            terrain_draw_cb = make_shared_fast<game::draw_callback_t>( [this, &player_character]() {
                if( draw_trail && last >= 0 && static_cast<size_t>( last ) < points.size() ) {
                    g->draw_trail_to_square( player_character.mind().view_offset, true );
                }
            } );
            g->add_draw_callback( terrain_draw_cb );
        }

        ~veh_menu_cb() override {
            get_avatar().mind().view_offset = last_view;
        }

        std::function<void()> on_select;
        bool draw_trail = false;
    private:
        const std::vector< tripoint > &points;
        int last; // to suppress redrawing
        tripoint_rel_ms last_view; // to reposition the view after selecting
        shared_ptr_fast<game::draw_callback_t> terrain_draw_cb;

        void select( uilist *menu ) override {
            if( last == menu->selected ) {
                return;
            }
            last = menu->selected;
            avatar &player_character = get_avatar();
            if( menu->selected < 0 || menu->selected >= static_cast<int>( points.size() ) ) {
                player_character.mind().view_offset = tripoint_rel_ms::zero;
            } else {
                const tripoint &center = points[menu->selected];
                player_character.mind().view_offset = tripoint_rel_ms( center - player_character.pos_bub().raw() );
                player_character.mind().view_offset.z() = 0;
            }
            g->invalidate_main_ui_adaptor();
            if( on_select ) {
                on_select();
                map &here = get_map();
                here.invalidate_map_cache( here.get_abs_sub().z() );
            }
        }
};

const itype_id app_fuel_type_battery( "battery" );
const itype_id app_itype_power_cord( "power_cord" );
const quality_id app_qual_HOSE( "HOSE" );
const trait_id app_trait_DEBUG_HS( "DEBUG_HS" );
const std::string app_flag_WIRING( "WIRING" );
const int app_win_width = 60;
#if defined(TILES)
bool app_showing_connections = true;

void draw_imgui_line( point start, point end, uint32_t line_color, float width )
{
    ImGui::GetBackgroundDrawList()->AddLine(
    {static_cast<float>( start.x ), static_cast<float>( start.y )},
    {static_cast<float>( end.x ), static_cast<float>( end.y )},
    line_color,
    width
    );
}

void draw_connection_lines( point start, point end )
{
    const uint32_t line_color = IM_COL32( 245, 255, 55, 200 );
    const uint32_t line_border_color = IM_COL32( 0, 0, 0, 255 );
    const float line_width = 4.0f;

    draw_imgui_line( start, end, line_border_color, line_width * 3 );
    draw_imgui_line( start, end, line_color, line_width );
}

void draw_appliance_connections( vehicle *veh )
{
    if( !app_showing_connections ) {
        return;
    }
    const map &here = get_map();
    const point mid_tile_offset( tilecontext->get_tile_width() / 2,
                                 tilecontext->get_tile_height() / 2 );
    point start = tilecontext->player_to_screen( veh->bub_part_pos( here,
        veh->part( 0 ) ).xy() ) + mid_tile_offset;

    for( const auto &other_vehicle : ccb::domains::vehicles::power_grid::search_connected_vehicles( *(veh),  here ) ) {
        vehicle *that_veh = other_vehicle.first;
        point end = tilecontext->player_to_screen( that_veh->bub_part_pos( here,
            that_veh->part( 0 ) ).xy() ) + mid_tile_offset;
        draw_connection_lines( start, end );
    }

    for( vpart_reference some_part : veh->get_all_parts() ) {
        point end = tilecontext->player_to_screen( veh->bub_part_pos( here,
            some_part.part() ).xy() ) + mid_tile_offset;
        draw_connection_lines( start, end );
    }
}

void toggle_connections_visibility()
{
    app_showing_connections = !app_showing_connections;
}
#endif

bool has_battery_in_grid( map &here, vehicle *veh )
{
    return !ccb::domains::vehicles::power_grid::search_connected_batteries( *(veh),  here ).empty();
}

vehicle_part *app_pick_part( const std::vector<vehicle_part *> &parts,
                             const std::string &query_msg )
{
    if( parts.empty() ) {
        return nullptr;
    }
    vehicle_part *pt = parts.front();
    if( parts.size() > 1 ) {
        uilist pt_sel( query_msg, {} );
        for( const vehicle_part *vpr : parts ) {
            std::string enttxt;
            std::string vname = vpr->name();
            if( !vpr->ammo_current().is_null() && vpr->ammo_current() != app_fuel_type_battery &&
                !vpr->get_base().empty() ) {
                units::volume mult = 250_ml / item::find_type(
                                         vpr->ammo_current() )->stack_size;
                double vcur = to_liter( vpr->ammo_remaining( ) * mult );
                double vmax = to_liter( vpr->ammo_capacity( vpr->get_base().only_item().ammo_type() ) * mult );
                enttxt = string_format( _( "%1$s (%2$.1f/%3$.1fL %4$s)" ), vname, round_up( vcur, 1 ),
                                        round_up( vmax, 1 ), item::nname( vpr->ammo_current() ) );
            } else {
                enttxt = vname;
            }
            pt_sel.addentry( enttxt );
        }
        pt_sel.query();
        int sel = pt_sel.ret;
        if( sel < 0 || static_cast<size_t>( sel ) >= parts.size() ) {
            return nullptr;
        }
        pt = parts[sel];
    }
    return pt;
}
} // namespace

std::vector<uilist_entry> veh_menu::get_uilist_entries() const
{
    std::vector<uilist_entry> entries;

    for( size_t i = 0; i < items.size(); i++ ) {
        const veh_menu_item &it = items[i];
        uilist_entry entry( it._text, std::nullopt );
        if( it._hotkey_action.has_value() ) {
            entry = uilist_entry( it._text, veh_keybind( it._hotkey_action ) );
        } else if( it._hotkey_char.has_value() ) {
            entry = uilist_entry( it._text, it._hotkey_char.value() );
        }

        entry.retval = static_cast<int>( i );
        entry.desc = it._desc;
        entry.enabled = it._enabled;
        entry.text_color = it._text_color;
        if( it._symbol != 0 ) {
            entry.extratxt.color = it._symbol_color;
            entry.extratxt.sym = it._symbol;
        }

        if( it._check_locked && veh.is_locked ) {
            entry.enabled = false;
            if( !entry.desc.empty() ) {
                entry.desc += "\n";
            }
            entry.desc += _( "Vehicle is locked." );
        }

        entries.push_back( entry );
    }

    return entries;
}

bool veh_menu::query()
{
    map &here = get_map();

    if( items.empty() ) {
        debugmsg( "veh_menu::query() called with empty items" );
        return false;
    }

    uilist menu;

    menu.input_category = "VEHICLE";
    for( const veh_menu_item &it : items ) {
        if( it._hotkey_action.has_value() ) {
            menu.additional_actions.emplace_back( it._hotkey_action.value(), translation() );
        }
    }

    menu.title = title;
    menu.entries = get_uilist_entries();
    menu.desc_enabled = std::any_of( menu.entries.begin(), menu.entries.end(),
    []( const uilist_entry & it ) {
        return !it.desc.empty();
    } );
    menu.hilight_disabled = true;

    const std::vector<tripoint> locations = get_locations();
    veh_menu_cb cb( locations );

    cb.on_select = [this, &menu]() {
        if( items[menu.selected]._on_select ) {
            items[menu.selected]._on_select();
        }
    };

    if( locations.size() == items.size() ) {
        menu.callback = &cb;
        menu.desired_bounds = { 4.0, -1.0, -1.0, -1.0 };
    } else {
        menu.callback = nullptr;
    }

    if( last_selected.has_value() ) {
        menu.selected = std::min( static_cast<int>( items.size() ), last_selected.value() );
    } else {
        for( menu.selected = 0; menu.selected < static_cast<int>( items.size() ); menu.selected++ ) {
            if( items[menu.selected]._selected ) {
                break;
            }
        }
    }
    menu.query();
    last_selected = menu.selected;

    const size_t index = static_cast<size_t>( menu.ret );
    if( index >= items.size() ) {
        return false;
    }

    const veh_menu_item &chosen = items[index];
    if( chosen._check_theft && !veh.handle_potential_theft( get_player_character() ) ) {
        return false;
    }

    if( !chosen._on_submit ) {
        debugmsg( "selected veh_menu_item has no attached std::function" );
        return false;
    }

    chosen._on_submit();

    if( !g->swapping_dimensions ) {
        veh.refresh( );
        here.invalidate_visibility_cache();
        here.invalidate_map_cache( here.get_abs_sub().z() );
    }

    return chosen._keep_menu_open;
}

void veh_app_interact::run( map &here, vehicle &veh, const point_rel_ms &p )
{
    veh_app_interact ap( veh, p );
    ap.app_loop( here );
}

veh_app_interact::veh_app_interact( vehicle &veh, const point_rel_ms &p )
    : a_point( p ), veh( &veh ), ctxt( "APP_INTERACT", keyboard_mode::keycode )
{
    ctxt.register_directions();
    ctxt.register_action( "REFILL" );
    ctxt.register_action( "SIPHON" );
    ctxt.register_action( "RENAME" );
    ctxt.register_action( "REMOVE" );
    ctxt.register_action( "MERGE" );
    ctxt.register_action( "DISCONNECT_GRID" );
#if defined( TILES )
    ctxt.register_action( "TOGGLE_CONNECTION_VISIBILITY" );
#endif
}

void veh_app_interact::init_ui_windows( map &here )
{
    imenu.reset();
    populate_app_actions( here );

    int height_info = ccb::domains::vehicles::fuel::get_printable_fuel_types( *(veh),  here ).size() + 2;

    if( !has_battery_in_grid( here, veh ) ) {
        height_info++;
    }
    if( !veh->batteries.empty() ) {
        height_info++;
    }
    if( !veh->reactors.empty() ) {
        height_info++;
    }
    if( !veh->wind_turbines.empty() ) {
        height_info++;
    }
    if( !veh->solar_panels.empty() ) {
        height_info++;
    }
    if( !veh->water_wheels.empty() ) {
        height_info++;
    }
    if( !veh->alternators.empty() ) {
        height_info++;
    }
    if( !veh->accessories.empty() ) {
        height_info++;
    }
    const int height_input = app_actions.size();
    const int win_height = height_info + 2;
    const int full_height = win_height + height_input;

    point topleft( TERMX / 2 - app_win_width / 2, TERMY / 2 - full_height / 2 );

    ImVec2 text_metrics = { ImGui::CalcTextSize( "X" ).x, ImGui::GetTextLineHeight() };
    ImVec2 origin = text_metrics * ImVec2{ static_cast<float>( topleft.x ), static_cast<float>( topleft.y + win_height ) };
    ImVec2 size = text_metrics * ImVec2{ static_cast<float>( app_win_width ), static_cast<float>( height_input ) };
    imenu.desired_bounds = { origin.x,
                             origin.y,
                             size.x,
                             -1,
                           };

    imenu.allow_cancel = true;
    imenu.border_color = c_white;
    imenu.setup();
}

std::string veh_app_interact::draw_info_imgui_header( map &here )
{
    if( !has_battery_in_grid( here, veh ) ) {
        return colorize( _( "Appliance has no connection to a battery." ), c_light_red );
    }

    std::string ret = ccb::domains::vehicles::fuel::print_fuel_indicators( *(veh),  here, 0 );

    if( !veh->batteries.empty() ) {
        std::pair<int, int> battery = ccb::domains::vehicles::power_grid::battery_power_level( *(veh)  );
        nc_color batt_col = c_yellow;
        if( battery.second > 0 ) {
            batt_col = battery.first == 0 ? c_light_red :
                       battery.first == battery.second ? c_light_green : c_yellow;
        }
        ret += colorize( string_format( _( "Onboard battery power: " ) ), c_white );
        ret += colorize( string_format( "%d/%d", battery.first, battery.second ), batt_col );
    }

    auto print_charge = []( const std::string & lbl, units::power rate, std::string & out ) {
        std::string rstr;
        if( rate > 10_kW || rate < -10_kW ) {
            rstr = string_format( _( "%+4.1f kW" ), units::to_watt( rate ) / 1000.f );
        } else {
            rstr = string_format( _( "%+4.1f W" ), units::to_milliwatt( rate ) / 1000.f );
        }
        nc_color rcol = rate < 0_W ? c_light_red :
                        rate > 0_W ? c_light_green : c_yellow;
        out += colorize( lbl, c_white );
        out += colorize( rstr, rcol );
        out += "\n";
    };

    units::power grid_flow = 0_W;
    for( const std::pair<vehicle *const, float> &pair : ccb::domains::vehicles::power_grid::search_connected_vehicles( *(veh),  here ) ) {
        grid_flow += pair.first->net_battery_charge_rate( here, /* include_reactors = */ true );
    }
    ret += "\n";
    print_charge( _( "Grid battery power flow: " ), grid_flow, ret );

    if( !veh->reactors.empty() ) {
        const units::power rate = ccb::domains::vehicles::power_grid::active_reactor_epower( *(veh),  here );
        print_charge( _( "Reactor power output: " ), rate, ret );
    }
    if( !veh->wind_turbines.empty() ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_wind_epower( *(veh),  here );
        print_charge( _( "Wind power output: " ), rate, ret );
    }
    if( !veh->solar_panels.empty() ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_solar_epower( *(veh),  here );
        print_charge( _( "Solar power output: " ), rate, ret );
    }
    if( !veh->water_wheels.empty() ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_water_wheel_epower( *(veh),  here );
        print_charge( _( "Water power output: " ), rate, ret );
    }
    if( !veh->alternators.empty() ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_alternator_epower( *(veh),  here );
        print_charge( _( "Alternator power output: " ), rate, ret );
    }
    if( !veh->accessories.empty() || veh->has_part( "RECHARGE" ) ) {
        units::power rate = ccb::domains::vehicles::power_grid::total_accessory_epower( *(veh) ) + veh->recharge_epower_this_turn;
        print_charge( _( "Appliance power consumption: " ), rate, ret );
    }

    return ret;
}

bool veh_app_interact::can_refill( )
{
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( vpr.part().can_reload( ) ) {
            return true;
        }
    }
    return false;
}

bool veh_app_interact::can_siphon()
{
    for( const vpart_reference &vpr : veh->get_any_parts( VPFLAG_FLUIDTANK ) ) {
        if( vpr.part().get_base().has_item_with( []( const item & it ) {
        return it.made_of( phase_id::LIQUID );
        } ) ) {
            return get_player_character().has_quality( app_qual_HOSE );
        }
    }
    return false;
}

void veh_app_interact::refill( )
{
    std::vector<vehicle_part *> ptlist;
    for( const vpart_reference &vpr : veh->get_all_parts() ) {
        if( vpr.part().can_reload( ) ) {
            ptlist.emplace_back( &vpr.part() );
        }
    }
    vehicle_part *pt = app_pick_part( ptlist, _( "Which part to refill?" ) );
    if( pt == nullptr ) {
        return;
    }

    const auto validate = [&]( const item & source ) {
        return can_refill_vehicle_part( *pt, source );
    };

    item_location target = g->inv_map_splice( validate, string_format( _( "Refill %s" ), pt->name() ),
        1 );
    if( target ) {
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_start_vehicle_work( get_map(), VEHICLE_REFILL, *veh, pt->mount_pos3(), pt->info(),
                                                pt,
                                                target );
            return;
        }
        const point_rel_ms q = ccb::domains::vehicles::topology::coord_translate( *(veh),  pt->mount );
        tripoint_abs_ms mount_adjusted = veh->pos_abs() + q;
        Character &you = get_player_character();
        you.set_moves( 0 );
        you.assign_activity(
            vehicle_activity_actor( VEHICLE_REFILL, 5_minutes, veh, mount_adjusted,
                                    tripoint_rel_ms( a_point, 0 ), veh->index_of_part( pt ), pt->info().id, target ) );
    }
}

void veh_app_interact::siphon( map &here )
{
    std::vector<vehicle_part *> ptlist;
    for( const vpart_reference &vpr : veh->get_any_parts( VPFLAG_FLUIDTANK ) ) {
        if( vpr.part().get_base().has_item_with( []( const item & it ) {
        return it.made_of( phase_id::LIQUID );
        } ) ) {
            ptlist.emplace_back( &vpr.part() );
        }
    }
    vehicle_part *pt = app_pick_part( ptlist, _( "Which part to siphon from?" ) );
    if( pt == nullptr ) {
        return;
    }

    if( cata_mp::client_siphon_vehicle( get_player_character(), here, *veh, *pt ) ) {
        return;
    }

    const item &base = pt->get_base();
    const int idx = veh->index_of_part( pt );
    item liquid( ccb::domains::items::legacy_front( base ) );
    const int liq_charges = liquid.charges;
    liquid_dest_opt liquid_target;

    if( liquid_handler::handle_liquid( liquid, liquid_target, nullptr, 1, nullptr, veh, idx ) ) {
        ccb::domains::vehicles::fuel::drain( *(veh),  here, idx, liq_charges - liquid.charges );
    }
}

void veh_app_interact::rename()
{
    const auto target = veh->get_safe_reference();
    string_input_popup_imgui popup( 34, "", _( "Enter new appliance name:" ) );
    const std::string name = popup.query();
    if( !target || name.empty() || popup.cancelled() ) {
        return;
    }
    vehicle_management_selection choice;
    choice.operation = "rename";
    choice.text = name;
    if( !cata_mp::client_manage_vehicle( get_player_character(), get_map(), *target, choice ) ) {
        target->rename( name );
    }
}

void veh_app_interact::remove( map &here )
{
    const tripoint_abs_ms a_point_abs( ccb::domains::vehicles::topology::mount_to_tripoint_abs( *(veh),  a_point ) );

    vehicle_part *vp;
    if( auto sel_part = here.veh_at( a_point_abs ).part_with_feature( VPFLAG_APPLIANCE, false ) ) {
        vp = &sel_part->part();
    } else {
        int const part = veh->part_at( ccb::domains::vehicles::topology::coord_translate( *(veh),  a_point ) );
        vp = &veh->part( part >= 0 ? part : 0 );
    }
    const vpart_info &vpinfo = vp->info();
    const requirement_data reqs = vpinfo.removal_requirements();
    Character &you = get_player_character();
    const temp_crafting_inventory &inv = you.crafting_inventory();
    std::string msg;
    bool can_remove = reqs.can_make_with_inventory( &you, inv, is_crafting_component );
    if( !can_remove ) {
        msg += _( "Insufficient components/tools!\n" );
        msg += reqs.list_missing();
    }

    time_duration time = vpinfo.removal_time( you );
    if( you.has_trait( app_trait_DEBUG_HS ) ) {
        can_remove = true;
        time = 1_seconds;
    }

    if( !can_remove ) {
        popup( msg );
    } else if( query_yn( _( "Are you sure you want to take down the %s?" ), veh->name ) ) {
        if( cata_mp::is_client_mode() ) {
            cata_mp::client_start_vehicle_work( here, VEHICLE_REMOVE_APPLIANCE, *veh, vp->mount_pos3(), vpinfo,
                                                vp, item_location() );
            return;
        }
        you.set_moves( 0 );
        you.assign_activity( vehicle_activity_actor( VEHICLE_REMOVE_APPLIANCE, time, veh,
                a_point_abs, tripoint_rel_ms( a_point, 0 ), veh->index_of_part( vp ), vpinfo.id ) );
    }
}

bool veh_app_interact::can_disconnect()
{
    return ccb::domains::vehicles::topology::can_separate_from_grid( *(veh),  a_point );
}

void veh_app_interact::disconnect( map &here )
{
    Character &who = get_player_character();
    const int index = veh->part_displayed_at( a_point, true );
    if( index < 0 ) {
        return;
    }
    vehicle_management_selection choice;
    choice.operation = "disconnect_grid";
    if( !cata_mp::client_manage_vehicle( who, here, *veh, choice, &veh->part( index ) ) ) {
        ccb::domains::vehicles::topology::separate_from_grid( *(veh),  here, a_point, who );
        ccb::domains::character::pause( who );
    }
}

void veh_app_interact::plug( map &here )
{
    if( cata_mp::is_client_mode() ) {
        Character &who = get_player_character();
        if( !cata_mp::is_client_waiting_for_ack() ) {
            if( const auto selection = query_appliance_connection( who, here, *veh, a_point ) ) {
                cata_mp::client_plug_appliance( *selection );
            }
        }
        return;
    }
    const int part = veh->part_at( ccb::domains::vehicles::topology::coord_translate( *(veh),  a_point ) );
    if( part < 0 ) {
        return;
    }
    const tripoint_bub_ms pos = veh->bub_part_pos( here, part );
    item cord( app_itype_power_cord );
    if( !ccb::domains::items::link_to( cord,  *veh, a_point, link_state::automatic ).success() ) {
        return;
    }
    if( cord.get_use( "link_up" ) ) {
        cord.type->get_use( "link_up" )->call( &get_player_character(), cord, pos );
    }
}

void veh_app_interact::hide()
{
    for( const int index : veh->parts_at_relative( a_point, true ) ) {
        vehicle_part &part = veh->part( index );
        if( part.removed || part.is_fake || !part.info().has_flag( app_flag_WIRING ) ) {
            continue;
        }
        vehicle_management_selection choice;
        choice.operation = "hide_wiring";
        choice.hidden = !part.hidden;
        if( !cata_mp::client_manage_vehicle( get_player_character(), get_map(), *veh, choice, &part ) ) {
            part.hidden = choice.hidden;
        }
        return;
    }
}

void veh_app_interact::populate_app_actions( map &here )
{
    vehicle_part *vp;
    const tripoint_abs_ms a_point_abs( ccb::domains::vehicles::topology::mount_to_tripoint_abs( *(veh),  a_point ) );
    if( auto sel_part = here.veh_at( a_point_abs ).part_with_feature( VPFLAG_APPLIANCE, false ) ) {
        vp = &sel_part->part();
    } else {
        const int part = veh->part_at( ccb::domains::vehicles::topology::coord_translate( *(veh),  a_point ) );
        vp = &veh->part( part >= 0 ? part : 0 );
    }

    const std::string ctxt_letters = ctxt.get_available_single_char_hotkeys();
    imenu.entries.clear();
    imenu.title = veh->name;
    imenu.text = draw_info_imgui_header( here );
    app_actions.clear();

    app_actions.emplace_back( [this]() {
        refill( );
    } );
    imenu.addentry( -1, can_refill( ), ctxt.keys_bound_to( "REFILL" ).front(),
                    ctxt.get_action_name( "REFILL" ) );
    app_actions.emplace_back( [&here, this]() {
        siphon( here );
    } );
    imenu.addentry( -1, can_siphon(), ctxt.keys_bound_to( "SIPHON" ).front(),
                    ctxt.get_action_name( "SIPHON" ) );
    app_actions.emplace_back( [this]() {
        rename();
    } );
    imenu.addentry( -1, true, ctxt.keys_bound_to( "RENAME" ).front(),
                    ctxt.get_action_name( "RENAME" ) );
    app_actions.emplace_back( [&here, this]() {
        remove( here );
    } );
    imenu.addentry( -1, ccb::domains::vehicles::topology::can_unmount( *(veh),  *vp, true ).success(), ctxt.keys_bound_to( "REMOVE" ).front(),
                    ctxt.get_action_name( "REMOVE" ) );
    app_actions.emplace_back( [&here, this]() {
        plug( here );
    } );
    imenu.addentry( -1, true, ctxt.keys_bound_to( "PLUG" ).front(),
                    string_format( "%s%s", ctxt.get_action_name( "PLUG" ),
                                   veh->is_powergrid() ? _( " / merge power grid" ) : "" ) );
#if defined(TILES)
    app_actions.emplace_back( []() {
        toggle_connections_visibility();
    } );
    imenu.addentry( -1, true, ctxt.keys_bound_to( "TOGGLE_CONNECTION_VISIBILITY" ).front(),
                    ctxt.get_action_name( "TOGGLE_CONNECTION_VISIBILITY" ) );

    if( use_tiles && vp->info().has_flag( app_flag_WIRING ) ) {
        app_actions.emplace_back( [this]() {
            hide();
        } );
        imenu.addentry( -1, true, 0, _( "Hide/Unhide wiring" ) );
    }
#endif

    if( veh->is_powergrid() && veh->part_count() > 1 && !vp->info().has_flag( VPFLAG_WALL_MOUNTED ) ) {
        app_actions.emplace_back( [&here, this]() {
            disconnect( here );
            veh = nullptr;
        } );
        const bool can_disc = can_disconnect();
        imenu.addentry_desc( -1, can_disc, ctxt.keys_bound_to( "DISCONNECT_GRID" ).front(),
                             ctxt.get_action_name( "DISCONNECT_GRID" ), can_disc ? "" : _( "Remove other cables first" ) );
    }

    veh_menu menu( veh, "IF YOU SEE THIS IT IS A BUG" );
    ccb::domains::vehicles::interaction::build_interact_menu( *(veh),  menu, &here, ccb::domains::vehicles::topology::mount_to_tripoint( *(veh),  &here, a_point ), false );
    const std::vector<veh_menu_item> items = menu.get_items();
    for( size_t i = 0; i < items.size(); i++ ) {
        const veh_menu_item &it = items[i];
        const char hotkey = i < ctxt_letters.size() ? ctxt_letters[i] : 0;
        imenu.addentry( -1, it._enabled, hotkey, it._text );
        app_actions.emplace_back( it._on_submit );
    }
}

shared_ptr_fast<ui_adaptor> veh_app_interact::create_or_get_ui_adaptor( map &here )
{
    shared_ptr_fast<ui_adaptor> current_ui = ui.lock();
    if( !current_ui ) {
        ui = current_ui = make_shared_fast<ui_adaptor>();
        current_ui->on_screen_resize( [&here, this]( ui_adaptor & cui ) {
            init_ui_windows( here );
            cui.position_from_window( catacurses::stdscr );
        } );
        current_ui->mark_resize();
#if defined(TILES)
        current_ui->on_redraw( [this]( const ui_adaptor & ) {
            draw_appliance_connections( veh );
        } );
#endif
    }
    return current_ui;
}

void veh_app_interact::app_loop( map &here )
{
    bool done = false;
    Character &you = get_player_character();
    while( !done ) {
        {
            ui.reset();
            shared_ptr_fast<ui_adaptor> current_ui = create_or_get_ui_adaptor( here );
            ui_manager::redraw();
            shared_ptr_fast<uilist_impl> input_ui = imenu.create_or_get_ui();
            imenu.query();
        }

        int ret = imenu.ret;
        if( ret < 0 || static_cast<size_t>( ret ) >= imenu.entries.size() ) {
            done = true;
        } else if( imenu.entries[ret].enabled ) {
            app_actions[ret]();
        }
        if( veh == nullptr || you.mind().activity ) {
            done = true;
        }
    }
}
