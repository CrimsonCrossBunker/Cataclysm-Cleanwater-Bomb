#include "vehicle.h"
#include "vehicle_control.h" // IWYU pragma: associated
#include "vpart_position.h" // IWYU pragma: associated
#include "vpart_range.h" // IWYU pragma: associated

#include <active_item_cache.h>
#include <calendar.h>
#include <character_id.h>
#include <effect.h>
#include <global_vars.h>
#include <item_location.h>
#include <item_stack.h>
#include <line.h>
#include <magic_enchantment.h>
#include <point.h>
#include <safe_reference.h>
#include <talker.h>
#include <tileray.h>
#include <type_id.h>
#include <units.h>
#include <vehicle_turning.h>
#include <vehicle_uid.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <list>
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

#include "activity_handlers.h"
#include "avatar.h"
#include "bionics.h"
#include "bodypart.h"
#include "cached_options.h"
#include "cata_assert.h"
#include "cata_bitset.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "character.h"
#include "character_action_guard.h"
#include "clzones.h"
#include "colony.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "effect_source.h"
#include "enum_traits.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "explosion.h"
#include "faction.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "hsv_color.h"
#include "item.h"
#include "item_components.h"
#include "item_group.h"
#include "item_uid.h"
#include "itype.h"
#include "json.h"
#include "json_loader.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "mapbuffer.h"
#include "mapdata.h"
#include "material.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mod_manager.h"
#include "monster.h"
#include "move_mode.h"
#include "mp_client_conn.h"
#include "north_america_elevation.h"
#include "npc.h"
#include "options.h"
#include "output.h"
#include "overmap_ui.h"
#include "overmapbuffer.h"
#include "pimpl.h"
#include "player_activity.h"
#include "pocket_type.h"
#include "proficiency.h"
#include "recipe.h"
#include "ret_val.h"
#include "rng.h"
#include "sounds.h"
#include "string_formatter.h"
#include "submap.h"
#include "talker_vehicle.h"
#include "translation.h"
#include "translations.h"
#include "units_utility.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_appliance.h"
#include "vehicle_palette.h"
#include "vehicle_part_location.h"
#include "vehicle_selector.h"
#include "weather.h"
#include "weather_gen.h"
#include "weather_type.h"

class Skill;

namespace
{
struct scoped_power_graph;

thread_local scoped_power_graph *current_power_graph = nullptr;

struct scoped_power_graph {
    const map *terrain;
    const vehicle *root;
    std::map<const vehicle *, float> distances;
    bool ready = false;
    scoped_power_graph *previous;

    scoped_power_graph( const map &here, const vehicle &veh ) :
        terrain( &here ), root( &veh ), previous( current_power_graph ) {
        current_power_graph = this;
    }
    ~scoped_power_graph() {
        current_power_graph = previous;
    }
};

void invalidate_power_graphs()
{
    for( scoped_power_graph *scope = current_power_graph; scope; scope = scope->previous ) {
        scope->ready = false;
    }
}
} // namespace

static const activity_id ACT_VEHICLE( "ACT_VEHICLE" );

static const ammotype ammo_battery( "battery" );

static const bionic_id bio_jointservo( "bio_jointservo" );

static const damage_type_id damage_heat( "heat" );
static const damage_type_id damage_pure( "pure" );

static const efftype_id effect_harnessed( "harnessed" );
static const efftype_id effect_winded( "winded" );

static const fault_id fault_broken_window( "fault_broken_window" );
static const fault_id fault_engine_immobiliser( "fault_engine_immobiliser" );
static const fault_id fault_flat_tire_riding_on_rims( "fault_flat_tire_riding_on_rims" );
static const fault_id fault_punctured_tires( "fault_punctured_tires" );
static const fault_id fault_tire_treads( "fault_tire_treads" );

static const itype_id fuel_type_animal( "animal" );
static const itype_id fuel_type_battery( "battery" );
static const itype_id fuel_type_mana( "mana" );
static const itype_id fuel_type_muscle( "muscle" );
static const itype_id fuel_type_plutonium_cell( "plut_cell" );
static const itype_id fuel_type_wind( "wind" );
static const itype_id itype_battery( "battery" );
static const itype_id itype_car_key_fob( "car_key_fob" );
static const itype_id itype_generic_folded_vehicle( "generic_folded_vehicle" );
static const itype_id itype_plut_cell( "plut_cell" );
static const itype_id itype_plut_slurry_dense( "plut_slurry_dense" );
static const itype_id itype_seed_buckwheat( "seed_buckwheat" );
static const itype_id itype_wall_wiring( "wall_wiring" );
static const itype_id itype_water( "water" );
static const itype_id itype_water_clean( "water_clean" );
static const itype_id itype_water_faucet( "water_faucet" );
static const itype_id itype_water_purifier( "water_purifier" );

static const json_character_flag json_flag_MUSCLE_VEH_BOOST( "MUSCLE_VEH_BOOST" );

static const proficiency_id proficiency_prof_aircraft_mechanic( "prof_aircraft_mechanic" );
static const proficiency_id proficiency_prof_athlete_basic( "prof_athlete_basic" );
static const proficiency_id proficiency_prof_athlete_expert( "prof_athlete_expert" );
static const proficiency_id proficiency_prof_athlete_master( "prof_athlete_master" );
static const proficiency_id proficiency_prof_boat_pilot( "prof_boat_pilot" );
static const proficiency_id proficiency_prof_driver( "prof_driver" );

static const skill_id skill_swimming( "swimming" );

static const vpart_id vpart_axle_differential( "axle_differential" );
static const vpart_id vpart_door_elock( "door_elock" );
static const vpart_id vpart_door_lock( "door_lock" );
static const vpart_id vpart_drive_shaft( "drive_shaft" );
static const vpart_id vpart_power_cord( "power_cord" );

static const vpart_id vpart_transfer_case( "transfer_case" );

static const vpart_location_id vpart_location_center( "center" );
static const vpart_location_id vpart_location_on_roof( "on_roof" );
static const vpart_location_id vpart_location_shell( "shell" );
static const vpart_location_id vpart_location_structure( "structure" );

static const vproto_id vehicle_prototype_none( "none" );

static const zone_type_id zone_type_VEHICLE_PATROL( "VEHICLE_PATROL" );


static const std::string flag_APPLIANCE( "APPLIANCE" );
static const std::string flag_E_COMBUSTION( "E_COMBUSTION" );
static const std::string flag_FLAT_TIRE( "FLAT_TIRE" );
static const std::string flag_WIRING( "WIRING" );

//~ Name for an array of electronic power grid appliances, like batteries and solar panels
static const translation power_grid_name = to_translation( "power grid" );

static bool is_sm_tile_outside( const tripoint_abs_ms &real_global_pos );
static bool is_sm_tile_over_water( const tripoint_abs_ms &real_global_pos );

static const int MAX_WIRE_VEHICLE_SIZE = 24;

void DefaultRemovePartHandler::removed( map *here, vehicle &veh, const int part )
{
    avatar &player_character = get_avatar();
    const vehicle_part &vp = veh.part( part );
    const tripoint_bub_ms part_pos = veh.bub_part_pos( *here, vp );

    // If the player is currently working on the removed part, stop them as it's futile now.
    const player_activity &act = player_character.activity;
    if( act.id() == ACT_VEHICLE && act.moves_left > 0 && act.values.size() > 6 ) {
        if( veh_pointer_or_null( here->veh_at( tripoint_bub_ms( act.values[0], act.values[1],
                                               player_character.posz() ) ) ) == &veh ) {
            if( act.values[6] >= part ) {
                player_character.cancel_activity();
                add_msg( m_info, _( "The vehicle part you were working on has gone!" ) );
            }
        }
    }
    // TODO: maybe do this for all the nearby NPCs as well?
    if( player_character.get_grab_type() == object_type::VEHICLE &&
        player_character.pos_bub() + player_character.grab_point == part_pos ) {
        if( veh.parts_at_relative( vp.mount_pos3(), false ).empty() ) {
            add_msg( m_info, _( "The vehicle part you were holding has been destroyed!" ) );
            player_character.grab( object_type::NONE );
        }
    }

    here->dirty_vehicle_list.insert( &veh );
    here->clear_vehicle_point_from_cache( &veh, part_pos );
    if( vp.has_fake && vp.fake_part_at >= 0 && vp.fake_part_at < veh.part_count() ) {
        const tripoint_bub_ms fake_pos = veh.bub_part_pos( *here, vp.fake_part_at );
        here->clear_vehicle_point_from_cache( &veh, fake_pos );
        if( here->inbounds( fake_pos ) ) {
            here->memory_cache_dec_set_dirty( fake_pos, true );
        }
        player_character.memorize_clear_decoration(
            here->get_abs( fake_pos ), "vp_" + vp.info().id.str() );
    }
    here->add_vehicle_to_cache( &veh );
    here->memory_cache_dec_set_dirty( part_pos, true );
    player_character.memorize_clear_decoration(
        here->get_abs( part_pos ), "vp_" + vp.info().id.str() );
}

// Vehicle stack methods.
vehicle_stack::vehicle_stack( vehicle &veh, vehicle_part &vp ) :
    item_stack( &vp.items ), veh( veh ), vp( vp ) {}

vehicle_stack::iterator vehicle_stack::erase( vehicle_stack::const_iterator it )
{
    return veh.remove_item( vp, it );
}

void vehicle_stack::insert( map &here, const item &newitem )
{
    veh.add_item( here, vp, newitem );
}

int vehicle_stack::count_limit() const
{
    return max_item_in_square;
}

units::volume vehicle_stack::max_volume() const
{
    const vpart_info &vpi = vp.info();
    if( !vpi.has_flag( VPFLAG_CARGO ) || vp.is_broken() ) {
        return 0_ml;
    }
    // Set max volume for vehicle cargo to prevent integer overflow
    return std::min( vpi.size, units::volume::max() );
}

units::volume vehicle_stack::stored_volume() const
{
    if( vp.get_base().has_var( "tied_down_furniture" ) ) { // There's a furniture in the way!!
        return max_volume();
    }
    units::volume ret = 0_ml;
    for( const item &it : *items ) {
        ret += it.volume();
    }
    return ret;
}

// Vehicle class methods.

vehicle::vehicle( const vproto_id &proto_id )
{
    face.init( 0_degrees );
    move.init( 0_degrees );

    if( proto_id.is_empty() ) {
        refresh( ); // we're not using any blueprint, just return an empty initialized vehicle
    } else if( !proto_id.is_valid() ) {
        debugmsg( "trying to construct vehicle from invalid prototype '%s'", proto_id.str() );
    } else {
        type = proto_id;
        const vehicle_prototype &proto = *type;
        // Copy the already made vehicle. The blueprint is created when the json data is loaded
        // and is guaranteed to be valid (has valid parts etc.).
        *this = *proto.blueprint;
        // The game language may have changed after the blueprint was created,
        // so translated the prototype name again.
        name = proto.name.translated();
        // Roll a random color scheme for this instance from the prototype's
        // palette (each spawned vehicle gets its own colors). Saved vehicles are
        // restored via deserialize instead, so they are not re-rolled here.
        apply_color_palette( proto );
        refresh( );
    }
    ensure_uid();
}

void vehicle::ensure_uid()
{
    if( !uid_.is_valid() ) {
        uid_.deserialize( generate_next_vehicle_uid() );
    }
}

void vehicle::apply_color_palette( const vehicle_prototype &proto )
{
    if( !proto.color_palette.is_valid() || proto.color_match.empty() ) {
        return;
    }
    const std::vector<std::optional<RGBColor>> colors = proto.color_palette->pick_colors();
    if( colors.empty() ) {
        return;
    }
    for( vehicle_part &vp : parts ) {
        const auto it = proto.color_match.find( vp.info().id.str() );
        if( it == proto.color_match.end() ) {
            continue;
        }
        const int idx = it->second;
        // idx indexes color groups 1:1 (see VehiclePalette::pick_colors); a group
        // that rolled no color leaves an empty slot, so skip painting that part.
        if( idx >= 0 && idx < static_cast<int>( colors.size() ) && colors[idx] ) {
            vp.set_color( *colors[idx], *colors[idx] );
        }
    }
}

vehicle::~vehicle()
{
    invalidate_power_graphs();
}

turret_cpu::~turret_cpu() = default;

// rhs is intentionally ignored; assignment resets the cached brain.
// NOLINTNEXTLINE(bugprone-unhandled-self-assignment,cert-oop54-cpp)
turret_cpu &turret_cpu::operator=( const turret_cpu & )
{
    brain = nullptr;
    return *this;
}

turret_cpu::turret_cpu( const turret_cpu & ) {}

safe_reference<vehicle> vehicle::get_safe_reference()
{
    return anchor.reference_to( this );
}

bool vehicle::player_in_control( const map &here, const Character &p ) const
{
    // Debug switch to prevent vehicles from skidding
    // without having to place the player in them.
    if( tags.count( "IN_CONTROL_OVERRIDE" ) ) {
        return true;
    }

    const optional_vpart_position vp = here.veh_at( p.pos_bub() );
    if( vp && &vp->vehicle() == this && p.controlling_vehicle ) {
        const int passenger_part = find_passenger_part( p );
        const bool has_animal_ctrl =
            ( vp->part_with_feature( "CONTROL_ANIMAL", true ).has_value() ||
              ( passenger_part >= 0 && part_with_feature( parts[passenger_part].mount_pos3(),
                      "CONTROL_ANIMAL", true ) >= 0 ) ) &&
            has_engine_type( fuel_type_animal, false ) && get_harnessed_animal( here );
        const bool has_controls =
            vp->avail_part_with_feature( VPFLAG_CONTROLS ).has_value() ||
            ( passenger_part >= 0 && avail_part_with_feature( passenger_part, VPFLAG_CONTROLS ) >= 0 );
        if( has_animal_ctrl || has_controls ) {
            return true;
        }
    }

    return remote_controlled( p );
}

bool vehicle::player_is_driving_this_veh( map *here ) const
{
    // Unfortunate code duplication for tests
    // Debug switch to prevent vehicles from skidding
    // without having to place the player in them.
    if( tags.count( "IN_CONTROL_OVERRIDE" ) ) {
        return true;
    }

    Character &player_character = get_player_character();
    // Check if the player is controlling *this* vehicle
    return player_in_control( *here,  player_character );
}

bool vehicle::remote_controlled( const Character &p ) const
{
    return resolve_remote_vehicle( p, get_map() ) == this;
}

void vehicle::init_state( map &placed_on, int init_veh_fuel, veh_spawn_status init_veh_status,
                          const bool force_status/* = false*/ )
{
    // vehicle parts excluding engines in non-owned vehicles are by default turned off
    for( vehicle_part &pt : parts ) {
        pt.enabled = !has_owner() && pt.is_engine();
    }

    bool destroySeats = false;
    bool destroyControls = false;
    bool destroyTank = false;
    bool destroyEngine = false;
    bool destroyTires = false;
    bool blood_covered = false;
    bool blood_inside = false;
    bool has_no_key = false;
    bool destroyAlarm = false;

    // More realistically it should be -5 days old
    last_update = calendar::turn_zero;

    if( get_option<bool>( "OVERRIDE_VEHICLE_INIT_STATE" ) ) {
        if( !force_status ) {
            init_veh_status = static_cast<veh_spawn_status>( get_option<int>( "VEHICLE_STATUS_AT_SPAWN" ) );
        }
        init_veh_fuel = get_option<int>( "VEHICLE_FUEL_AT_SPAWN" );
    }

    std::map<itype_id, double> fuels; // lets tanks of same fuel type have even contents
    const auto rng_fuel_amount = [&fuels, init_veh_fuel]( vehicle_part & vp,
    const itype_id & fuel ) {
        if( !fuel ) {
            vp.ammo_unset(); // clear if no valid fuel
            return;
        }
        const int max = vp.item_capacity( fuel );
        if( init_veh_fuel < 0 ) {
            // map.emplace(...).first returns iterator to the new or existing element
            const double roll = fuels.emplace( fuel, normal_roll( 0.3, 0.15 ) ).first->second;
            vp.ammo_set( fuel, max * std::clamp( roll, 0.05, 0.95 ) );
        } else if( init_veh_fuel == 0 ) {
            vp.ammo_unset();
        } else if( init_veh_fuel > 0 && init_veh_fuel < 100 ) {
            vp.ammo_set( fuel, max * init_veh_fuel / 100 );
        } else { // init_veh_fuel >= 100
            vp.ammo_set( fuel, max );
        }
    };

    veh_spawn_status veh_status = veh_spawn_status::DEFAULT_LIGHT_DMG;
    if( init_veh_status == veh_spawn_status::UNDAMAGED ) {
        veh_status = veh_spawn_status::UNDAMAGED;
    }
    if( init_veh_status == veh_spawn_status::DISABLED ) {
        veh_status = veh_spawn_status::DISABLED;

        const int rand = rng( 1, 5 );
        switch( rand ) {
            case 1:
                destroySeats = true;
                break;
            case 2:
                destroyControls = true;
                break;
            case 3:
                destroyTank = true;
                break;
            case 4:
                destroyEngine = true;
                break;
            case 5:
                destroyTires = true;
                break;
        }
    }

    if( one_in( 3 ) ) {
        //33% chance for a locked vehicle
        has_no_key = true;
    }

    if( !one_in( 3 ) ) {
        //most cars should have a destroyed alarm
        destroyAlarm = true;
    }
    // Make engine faults more likely
    destroyEngine = destroyEngine || one_in( 3 );

    if( init_veh_status == veh_spawn_status::PRISTINE ) {
        veh_status = veh_spawn_status::UNDAMAGED;
        has_no_key = false;
        destroyAlarm = false;
        destroyEngine = false;
    }

    //Provide some variety to non-mint vehicles
    if( veh_status != veh_spawn_status::UNDAMAGED ) {
        //Leave engine running in some vehicles, if the engine has not been destroyed
        //chance decays from 1 in 4 vehicles on day 0 to 1 in (day + 4) in the future.
        int current_day = std::max( to_days<int>( calendar::turn - calendar::turn_zero ), 0 );
        if( init_veh_fuel != 0 && !engines.empty() &&
            one_in( current_day + 4 ) && !destroyEngine && !has_no_key &&
            has_engine_type_not( fuel_type_muscle, true ) ) {
            engine_on = true;
        }

        bool light_head  = one_in( 20 );
        bool light_whead  = one_in( 20 ); // wide-angle headlight
        bool light_dome  = one_in( 16 );
        bool light_aisle = one_in( 8 );
        bool light_hoverh = one_in( 4 ); // half circle overhead light
        bool light_overh = one_in( 4 );
        bool light_atom  = one_in( 2 );
        for( vehicle_part &vp : parts ) {
            const vpart_info vpi = vp.info();
            if( vpi.has_flag( VPFLAG_CONE_LIGHT ) ) {
                vp.enabled = light_head;
            } else if( vpi.has_flag( VPFLAG_WIDE_CONE_LIGHT ) ) {
                vp.enabled = light_whead;
            } else if( vpi.has_flag( VPFLAG_DOME_LIGHT ) ) {
                vp.enabled = light_dome;
            } else if( vpi.has_flag( VPFLAG_AISLE_LIGHT ) ) {
                vp.enabled = light_aisle;
            } else if( vpi.has_flag( VPFLAG_HALF_CIRCLE_LIGHT ) ) {
                vp.enabled = light_hoverh;
            } else if( vpi.has_flag( VPFLAG_CIRCLE_LIGHT ) ) {
                vp.enabled = light_overh;
            } else if( vpi.has_flag( VPFLAG_ATOMIC_LIGHT ) ) {
                vp.enabled = light_atom;
            }
        }

        if( one_in( 10 ) ) {
            blood_covered = true;
        }

        if( one_in( 8 ) ) {
            blood_inside = true;
        }

        for( const vpart_reference &vp : get_parts_including_carried( "FRIDGE" ) ) {
            vp.part().enabled = true;
        }

        for( const vpart_reference &vp : get_parts_including_carried( "FREEZER" ) ) {
            vp.part().enabled = true;
        }

        for( const vpart_reference &vp : get_parts_including_carried( "WATER_PURIFIER" ) ) {
            vp.part().enabled = true;
        }
    }

    std::optional<point_rel_ms> blood_inside_pos;
    for( const vpart_reference &vp : get_all_parts() ) {
        const size_t p = vp.part_index();
        vehicle_part &pt = vp.part();

        if( vp.has_feature( VPFLAG_REACTOR ) ) {
            // De-hardcoded reactors. Should always start active
            pt.enabled = true;
        }

        if( pt.is_reactor() ) {
            rng_fuel_amount( pt, itype_plut_cell );
        } else if( pt.is_battery() ) {
            rng_fuel_amount( pt, itype_battery );
        } else if( pt.is_tank() || pt.is_fuel_store() ) {
            rng_fuel_amount( pt, pt.ammo_current() );
        }

        if( vp.has_feature( "OPENABLE" ) && !vp.has_feature( "CABIN_WINDOW" ) &&
            !vp.has_feature( "ENGINE_HOOD" ) ) {
            if( !pt.open && one_in( 4 ) ) {
                open( placed_on, p );
            }
        }
        if( vp.has_feature( "BOARDABLE" ) ) {   // no passengers
            pt.remove_flag( vp_flag::passenger_flag );
        }

        // initial vehicle damage
        if( veh_status == veh_spawn_status::UNDAMAGED ) {
            // Completely mint condition vehicle
            set_hp( pt, vp.info().durability, false );
        } else {
            //a bit of initial damage :)
            //clamp 4d8 to the range of [8,20]. 8=broken, 20=undamaged.
            int broken = 8;
            int unhurt = 20;
            // Regular glass wear is based on the rest of the vehicle below.
            int roll = vp.has_feature( VPFLAG_WINDOW ) ? unhurt : dice( 4, 8 );
            if( roll < unhurt ) {
                if( roll <= broken ) {
                    set_hp( pt, 0, false );
                    pt.ammo_unset(); //empty broken batteries and fuel tanks
                } else {
                    set_hp( pt, ( roll - broken ) / static_cast<double>( unhurt - broken ) * vp.info().durability,
                            false );
                }
            } else {
                set_hp( pt, vp.info().durability, false );
            }

            if( vp.has_feature( VPFLAG_ENGINE ) ) {
                // If possible set an engine fault rather than destroying the engine outright
                if( destroyEngine && pt.faults_potential().empty() ) {
                    set_hp( pt, 0, false );
                } else if( destroyEngine ) {
                    do {
                        pt.base.set_random_fault_of_type( "engine_maintenance" );
                    } while( one_in( 3 ) );
                }

            } else if( ( destroySeats && ( vp.has_feature( "SEAT" ) || vp.has_feature( "SEATBELT" ) ) ) ||
                       ( destroyControls && ( vp.has_feature( "CONTROLS" ) || vp.has_feature( "SECURITY" ) ) ) ||
                       ( destroyAlarm && vp.has_feature( "SECURITY" ) ) ) {
                set_hp( pt, 0, false );
            }

            // Fuel tanks should be emptied as well
            if( destroyTank && pt.is_fuel_store() ) {
                set_hp( pt, 0, false );
                pt.ammo_unset();
            }

            //Solar panels have 25% of being destroyed
            if( vp.has_feature( "SOLAR_PANEL" ) && one_in( 4 ) &&
                init_veh_status != veh_spawn_status::PRISTINE ) {
                set_hp( pt, 0, false );
            }

            /* Bloodsplatter the front-end parts. Assume anything with x > 0 is
            * the "front" of the vehicle (since the driver's seat is at (0, 0).
            * We'll be generous with the blood, since some may disappear before
            * the player gets a chance to see the vehicle. */
            if( blood_covered && vp.mount_pos().x() > 0 ) {
                if( one_in( 3 ) ) {
                    //Loads of blood. (200 = completely red vehicle part)
                    pt.blood = rng( 200, 600 );
                } else {
                    //Some blood
                    pt.blood = rng( 50, 200 );
                }
            }

            if( blood_inside ) {
                // blood is splattered around (blood_inside_pos),
                // coordinates relative to mount point; the center is always a seat
                if( blood_inside_pos ) {
                    const int distSq = std::pow( blood_inside_pos->x() - vp.mount_pos().x(), 2 ) +
                                       std::pow( blood_inside_pos->y() - vp.mount_pos().y(), 2 );
                    if( distSq <= 1 ) {
                        pt.blood = rng( 200, 400 ) - distSq * 100;
                    }
                } else if( vp.has_feature( "SEAT" ) ) {
                    // Set the center of the bloody mess inside
                    blood_inside_pos.emplace( vp.mount_pos() );
                }
            }
        }
        //sets the vehicle to locked, if there is no key and an alarm part exists
        if( vp.has_feature( "SECURITY" ) && has_no_key && pt.is_available() ) {
            is_locked = true;

            if( one_in( 2 ) ) {
                // if vehicle has immobilizer 50% chance to add additional fault
                pt.fault_set( fault_engine_immobiliser );
            }
        }
    }
    // destroy tires until the vehicle is not drivable
    if( destroyTires && !wheelcache.empty() ) {
        int tries = 0;
        while( valid_wheel_config( placed_on ) && tries < 100 ) {
            // wheel config is still valid, destroy the tire.
            set_hp( parts[random_entry( wheelcache )], 0, false );
            tries++;
        }
    }

    // Additional 50% chance for heavy damage to disabled vehicles
    if( veh_status == veh_spawn_status::DISABLED && one_in( 2 ) ) {
        damage_all_parts( 0.5 );
    }

    if( veh_status != veh_spawn_status::UNDAMAGED ) {
        double total_damage = 0.0;
        int part_count = 0;
        for( const vpart_reference &vp : get_all_parts() ) {
            if( !vp.part().is_fake && !vp.has_feature( VPFLAG_WINDOW ) && vp.info().durability > 0 ) {
                total_damage += vp.part().damage_percent();
                ++part_count;
            }
        }
        const double wear = part_count > 0 ? total_damage / part_count : 0.0;
        if( wear > 0.0 ) {
            const double glass_damage_chance = std::min( 1.0, wear * 2.0 );
            for( const vpart_reference &vp : get_avail_parts( VPFLAG_WINDOW ) ) {
                vehicle_part &glass = vp.part();
                if( glass.is_fake || !x_in_y( glass_damage_chance, 1.0 ) ) {
                    continue;
                }
                const double damage = std::min( 1.0, wear * rng_float( 1.0, 3.0 ) );
                const int hp = static_cast<int>( vp.info().durability * ( 1.0 - damage ) );
                set_hp( glass, std::min( glass.hp(), hp ), false );
            }
        }
    }

    if( init_veh_status != veh_spawn_status::PRISTINE &&
        veh_status != veh_spawn_status::UNDAMAGED &&
        !is_appliance() && !magic && !force_status &&
        has_part( "LOCKABLE_DOOR" ) ) {
        const bool should_lock_doors = is_locked || has_no_key || !one_in( 4 );
        if( should_lock_doors ) {
            const bool prefer_electronic = has_part( "DOOR_ELOCKING" ) ||
                                           has_part( "SECURITY" ) ||
                                           has_part( "CTRL_ELECTRONIC" ) ||
                                           has_engine_type( fuel_type_battery, false ) ||
                                           one_in( 3 );
            if( prefer_electronic ) {
                has_electronic_lock = true;
                assign_electronic_key_id();
                key_spawn_pending = !x_in_y( 35, 100 );
                is_locked = true;
            }
            const vpart_id &lock_vpart = has_electronic_lock ? vpart_door_elock : vpart_door_lock;
            const std::string lock_flag = has_electronic_lock ? "DOOR_ELOCKING" : "DOOR_LOCKING";
            const int orig_parts = static_cast<int>( parts.size() );
            for( int i = 0; i < orig_parts; ++i ) {
                vehicle_part &pt = parts[i];
                if( pt.removed || pt.is_fake || !pt.is_available() || pt.open ||
                    !pt.info().has_flag( "LOCKABLE_DOOR" ) ) {
                    continue;
                }
                if( has_broken_window_for_part( i ) ) {
                    continue;
                }
                const tripoint_rel_ms mpos = pt.mount_pos3();
                const int existing_lock = part_with_feature( mpos, lock_flag, true );
                if( existing_lock < 0 && can_mount( mpos, lock_vpart.obj() ).success() ) {
                    const int installed = install_part( placed_on, mpos, lock_vpart );
                    if( installed >= 0 ) {
                        set_hp( parts[installed], lock_vpart->durability, false );
                    }
                }
                parts[i].locked = true;
            }
        }
    }

    for( const int p : engines ) {
        auto_select_fuel( placed_on, parts[p] );
    }

    refresh( );
}

void vehicle::activate_magical_follow( Character &who )
{
    for( vehicle_part &vp : parts ) {
        if( vp.info().fuel_type == fuel_type_mana ) {
            vp.enabled = true;
            is_following = true;
            following_character = who.getID();
            engine_on = true;
        } else {
            vp.enabled = true;
        }
    }
}

void vehicle::activate_animal_follow( map &here, Character &who )
{
    for( size_t e = 0; e < parts.size(); e++ ) {
        vehicle_part &vp = parts[ e ];
        if( vp.info().fuel_type == fuel_type_animal ) {
            monster *mon = get_monster( here,  e );
            if( mon && mon->has_effect( effect_harnessed ) ) {
                vp.enabled = true;
                is_following = true;
                following_character = who.getID();
                engine_on = true;
            }
        } else {
            vp.enabled = true;
        }
    }
}

Character *vehicle::get_follow_target() const
{
    if( !is_following ) {
        return nullptr;
    }
    Character *who = following_character ? g->critter_by_id<Character>( *following_character ) :
                     &get_avatar();
    return who && !who->is_dead_state() ? who : nullptr;
}

void vehicle::autopilot_follow( map &here )
{
    if( !is_following ) {
        return;
    }
    Character *who = get_follow_target();
    if( !who || !here.inbounds( who->pos_abs() ) ) {
        stop_autodriving();
        return;
    }
    // Bind legacy local-avatar follow once; an explicit missing owner never
    // redirects an already assigned vehicle to another player's body.
    following_character = who->getID();
    drive_to_local_target( &here, who->pos_abs(), true );
}

void vehicle::autopilot_patrol( map *here )
{
    /** choose one single zone ( multiple zones too complex for now )
     * choose a point at the far edge of the zone
     * the edge chosen is the edge that is smaller, therefore the longer side
     * of the rectangle is the one the vehicle drives mostly parallel too.
     * if its perfect square then choose a point that is on any edge that the
     * vehicle is not currently at
     * drive to that point.
     * then once arrived, choose a random opposite point of the zone.
     * this should ( in a simple fashion ) cause a patrolling behavior
     * in a criss-cross fashion.
     * in an auto-tractor, this would eventually cover the entire rectangle.
     */
    // if we are close to a waypoint, then return to come back to this function next turn.
    if( autodrive_local_target != tripoint_abs_ms::zero ) {
        if( rl_dist( pos_abs(), autodrive_local_target ) <= 3 ) {
            autodrive_local_target = tripoint_abs_ms::zero;
            return;
        }
        if( !here->inbounds( here->get_bub( autodrive_local_target ) ) ) {
            stop_autodriving();
            return;
        }
        drive_to_local_target( here, autodrive_local_target, false );
        return;
    }
    zone_manager &mgr = zone_manager::get_manager();
    const auto &zone_src_set =
        mgr.get_near( zone_type_VEHICLE_PATROL, pos_abs(), MAX_VIEW_DISTANCE, nullptr, patrol_faction );
    if( zone_src_set.empty() ) {
        stop_autodriving();
        return;
    }
    // get corners.
    tripoint_abs_ms min;
    tripoint_abs_ms max;
    for( const tripoint_abs_ms &box : zone_src_set ) {
        if( min == tripoint_abs_ms::zero ) {
            min = box;
            max = box;
            continue;
        }
        min.x() = std::min( box.x(), min.x() );
        min.y() = std::min( box.y(), min.y() );
        min.z() = std::min( box.z(), min.z() );
        max.x() = std::max( box.x(), max.x() );
        max.y() = std::max( box.y(), max.y() );
        max.z() = std::max( box.z(), max.z() );
    }
    const bool x_side = ( max.x() - min.x() ) < ( max.y() - min.y() );
    const int point_along = x_side ? rng( min.x(), max.x() ) : rng( min.y(), max.y() );
    const tripoint_abs_ms max_tri = x_side ? tripoint_abs_ms( point_along, max.y(), min.z() ) :
                                    tripoint_abs_ms( max.x(), point_along, min.z() );
    const tripoint_abs_ms min_tri = x_side ? tripoint_abs_ms( point_along, min.y(), min.z() ) :
                                    tripoint_abs_ms( min.x(), point_along, min.z() );
    tripoint_abs_ms chosen_tri = min_tri;
    if( rl_dist( max_tri, pos_abs() ) >=
        rl_dist( min_tri, pos_abs() ) ) {
        chosen_tri = max_tri;
    }
    autodrive_local_target = chosen_tri;
    drive_to_local_target( here, autodrive_local_target, false );
}

std::set<point_abs_ms> vehicle::immediate_path( map *here, const units::angle &rotate )
{
    std::set<point_abs_ms> points_to_check;
    const int distance_to_check = 10 + ( velocity / 800 );
    units::angle adjusted_angle = normalize( face.dir() + rotate );
    // clamp to multiples of 15.
    adjusted_angle = round_to_multiple_of( adjusted_angle, vehicles::steer_increment );
    tileray collision_vector;
    collision_vector.init( adjusted_angle );
    point_bub_ms top_left_actual = pos_bub( *here ).xy() + coord_translate( front_left );
    point_bub_ms top_right_actual = pos_bub( *here ).xy() + coord_translate( front_right );
    std::vector<point_abs_ms> front_row = line_to( here->get_abs( tripoint_bub_ms{top_left_actual.x(), top_left_actual.y(), here->get_abs_sub().z()} ).xy(),
                                          here->get_abs( tripoint_bub_ms{ top_right_actual.x(), top_right_actual.y(), here->get_abs_sub().z()} ).xy() );
    for( const point_abs_ms &elem : front_row ) {
        for( int i = 0; i < distance_to_check; ++i ) {
            collision_vector.advance( i );
            point_abs_ms point_to_add = elem + point( collision_vector.dx(), collision_vector.dy() );
            points_to_check.emplace( point_to_add );
        }
    }
    collision_check_points = points_to_check;
    return points_to_check;
}

static int get_turn_from_angle( const units::angle &angle, const tripoint_abs_ms &vehpos,
                                const tripoint_abs_ms &target, bool reverse = false )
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

void vehicle::drive_to_local_target( map *here, const tripoint_abs_ms &target,
                                     bool follow_protocol )
{
    Character *followed = follow_protocol ? get_follow_target() : nullptr;
    if( follow_protocol && ( !followed || followed->in_vehicle ||
                             !here->inbounds( followed->pos_abs() ) ) ) {
        if( here == &reality_bubble() ) { // TODO: Make sound handling map aware
            sounds::sound( pos_bub( *here ), 30, sounds::sound_t::alert,
                           string_format( _( "the %s emitting a beep and saying \"Autonomous driving protocols suspended!\"" ),
                                          name ) );
        }
        stop_autodriving();
        return;
    }
    refresh( );
    tripoint_abs_ms vehpos = pos_abs();
    units::angle angle = get_angle_from_targ( target );

    bool stop = precollision_check( angle, *here, follow_protocol );
    if( stop ) {
        if( autopilot_on ) {
            if( here == &reality_bubble() ) { // TODO: Make sound handling map aware
                sounds::sound( pos_bub( *here ), 30, sounds::sound_t::alert,
                               string_format( _( "the %s emitting a beep and saying \"Obstacle detected!\"" ),
                                              name ) );
            }
        }
        stop_autodriving();
        return;
    }
    int turn_x = get_turn_from_angle( angle, vehpos, target );
    int accel_y = 0;
    // best to cruise around at a safe velocity or 40mph, whichever is lowest
    // accelerate when it doesn't need to turn.
    // when following player, take distance to player into account.
    // we really want to avoid running the player over.
    // If its a helicopter, we dont need to worry about airborne obstacles so much
    // And fuel efficiency is terrible at low speeds.
    if( follow_protocol ) {
        const int safe_player_follow_speed = 400 *
                                             followed->current_movement_mode()->move_speed_mult();
        if( ( ( turn_x > 0 || turn_x < 0 ) && velocity > safe_player_follow_speed ) ||
            rl_dist( vehpos, followed->pos_abs() ) < 7 + ( (
                        mount_max.y() * 3 ) + 4 ) ) {
            accel_y = 1;
        }
        if( ( velocity < std::min( safe_velocity( *here ), safe_player_follow_speed ) && turn_x == 0 &&
              rl_dist( vehpos, followed->pos_abs() ) > 8 + ( (
                          mount_max.y() * 3 ) + 4 ) ) ||
            velocity < 100 ) {
            accel_y = -1;
        }
    } else {
        if( ( turn_x > 0 || turn_x < 0 ) && velocity > 1000 ) {
            accel_y = 1;
        }
        if( ( velocity < std::min( safe_velocity( *here ), is_aircraft( *here ) &&
                                   is_flying_in_air() ? 12000 : 32 * 100 ) && turn_x == 0 ) || velocity < 500 ) {
            accel_y = -1;
        }
        if( is_patrolling && velocity > 400 ) {
            accel_y = 1;
        }
    }
    selfdrive( *here, turn_x, accel_y );
}

bool vehicle::precollision_check( units::angle &angle, map &here, bool follow_protocol )
{
    if( !precollision_on ) {
        return false;
    }
    const Character *followed = follow_protocol ? get_follow_target() : nullptr;
    // now we got the angle to the target, we can work out when we are heading towards disaster.
    // Check the tileray in the direction we need to head towards.
    std::set<point_abs_ms> points_to_check = immediate_path( &here, angle );
    bool stop = false;
    creature_tracker &creatures = get_creature_tracker();
    for( const point_abs_ms &pt_elem : points_to_check ) {
        point_bub_ms elem = here.get_bub( pt_elem );
        if( stop ) {
            break;
        }
        const optional_vpart_position ovp = here.veh_at( { elem, sm_pos.z() } );
        if( here.impassable_ter_furn( { elem, sm_pos.z() } ) || ( ovp &&
                &ovp->vehicle() != this ) ) {
            stop = true;
            break;
        }
        bool its_a_pet = false;
        if( Creature *creature = creatures.creature_at( {elem, sm_pos.z()} ) ) {
            if( const Character *person = creature->as_character() ) {
                if( person == followed || ( person->in_vehicle && ovp && &ovp->vehicle() == this ) ) {
                    continue;
                }
                stop = true;
                break;
            }
            for( const vehicle_part &p : parts ) {
                monster *mon = get_monster( here,  index_of_part( &p ) );
                if( mon && mon->pos_bub().xy() == elem ) {
                    its_a_pet = true;
                    break;
                }
            }
            if( !its_a_pet ) {
                stop = true;
                break;
            }
        }
    }
    return stop;
}

units::angle vehicle::get_angle_from_targ( const tripoint_abs_ms &targ ) const
{
    tripoint_abs_ms vehpos = pos_abs();
    rl_vec2d facevec = face_vec();
    point_rel_ms rel_pos_target = targ.xy() - vehpos.xy();
    rl_vec2d targetvec = rl_vec2d( rel_pos_target.x(), rel_pos_target.y() );
    // cross product
    double crossy = ( facevec.x * targetvec.y ) - ( targetvec.x * facevec.y );
    // dot product.
    double dotx = ( facevec.x * targetvec.x ) + ( facevec.y * targetvec.y );

    return units::atan2( crossy, dotx );
}

/**
 * Smashes up a vehicle that has already been placed; used for generating
 * very damaged vehicles. Additionally, any spot where two vehicles overlapped
 * (i.e., any spot with multiple frames) will be completely destroyed, as that
 * was the collision point.
 */
void vehicle::damage_all_parts( float hp_percent_loss_min, float hp_percent_loss_max,
                                float percent_of_parts_to_affect, point_rel_ms damage_origin,
                                float damage_size )
{
    for( vehicle_part &part : parts ) {
        if( part.is_broken() || part.removed ) {
            continue;
        }

        std::vector<int> parts_in_square = parts_at_relative( part.mount_pos3(), true );
        int structures_found = 0;
        for( const int square_part_index : parts_in_square ) {
            const vpart_info &vpi = parts[square_part_index].info();
            if( vpi.location == vpart_location_structure ) {
                structures_found++;
            }
        }

        if( structures_found > 1 ) {
            for( int idx : parts_in_square ) {
                vehicle_part &vp = parts[idx];
                vp.ammo_unset();
                mod_hp( vp, -vp.hp() );
            }
            continue;
        }

        int roll = dice( 1, 1000 );
        int pct_af = ( percent_of_parts_to_affect * 1000.0f );
        if( roll < pct_af ) {
            double dist = damage_size == 0.0f ? 1.0f :
                          clamp( 1.0f - trig_dist( damage_origin, part.precalc[0].xy() ) /
                                 damage_size, 0.0f, 1.0f );
            // Drop by 10-120% of max HP (anything over 100 = broken)
            const float roll = rng_float( hp_percent_loss_min * dist, hp_percent_loss_max * dist );
            if( mod_hp( part, -part.info().durability * roll ) ) {
                part.ammo_unset();
            }
        }
    }
}

void vehicle::smash( map &m, float hp_percent_loss_min, float hp_percent_loss_max,
                     float percent_of_parts_to_affect, point_rel_ms damage_origin, float damage_size )
{
    damage_all_parts( hp_percent_loss_min, hp_percent_loss_max,
                      percent_of_parts_to_affect, damage_origin, damage_size );

    std::unique_ptr<RemovePartHandler> handler_ptr;
    for( int p = static_cast<int>( parts.size() ) - 1; p >= 0; p-- ) {
        vehicle_part &part = parts[p];
        if( part.removed ) {
            continue;
        }
        // OOB parts belong to a neighboring map; leave them alone
        if( !m.inbounds( bub_part_pos( m, part ) ) ) {
            continue;
        }
        std::vector<int> parts_here = parts_at_relative( part.mount_pos3(), true );
        for( int other_i = static_cast<int>( parts_here.size() ) - 1; other_i >= 0; other_i-- ) {
            int other_p = parts_here[other_i];
            if( p == other_p ) {
                continue;
            }
            vehicle_part &vp1 = parts[p];
            vehicle_part &vp2 = parts[other_p];
            const vpart_info &vpi1 = vp1.info();
            const vpart_info &vpi2 = vp2.info();

            if( vpi1.id == vpi2.id ||
                ( !vpi1.location.is_empty() && vpi1.location == vpi2.location ) ) {
                if( !handler_ptr ) {
                    if( g && &reality_bubble() == &m ) {
                        handler_ptr = std::make_unique<DefaultRemovePartHandler>();
                    } else {
                        handler_ptr = std::make_unique<MapgenRemovePartHandler>( m );
                    }
                }
                if( part.is_fake ) {
                    remove_part( vp1, *handler_ptr );
                } else {
                    remove_part( vp2, *handler_ptr );
                }
            }
        }
    }
}

int vehicle::lift_strength( map &here ) const
{
    units::mass mass = total_mass( here );
    return std::max<std::int64_t>( mass / 10000_gram, 1 );
}

bool vehicle::is_engine_type_on( const vehicle_part &vp, const itype_id &ft ) const
{
    return is_engine_on( vp ) && is_engine_type( vp, ft );
}

bool vehicle::has_engine_type( const itype_id &ft, const bool enabled ) const
{
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( is_engine_type( vp, ft ) && ( !enabled || is_engine_on( vp ) ) ) {
            return true;
        }
    }
    return false;
}
bool vehicle::has_engine_type_not( const itype_id &ft, const bool enabled ) const
{
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( !is_engine_type( vp, ft ) && ( !enabled || is_engine_on( vp ) ) ) {
            return true;
        }
    }
    return false;
}

std::optional<std::string> vehicle::has_engine_conflict( const vpart_info &possible_conflict ) const
{
    if( !possible_conflict.engine_info ) {
        return std::nullopt; // not an engine
    }
    const std::vector<std::string> &new_excludes = possible_conflict.engine_info->exclusions;
    if( new_excludes.empty() ) {
        return std::nullopt;
    }
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        std::vector<std::string> install_excludes = vp.info().engine_info->exclusions;
        std::vector<std::string> conflicts;
        std::set_intersection( new_excludes.begin(), new_excludes.end(), install_excludes.begin(),
                               install_excludes.end(), back_inserter( conflicts ) );
        if( !conflicts.empty() ) {
            return conflicts.front();
        }
    }
    return std::nullopt;
}

bool vehicle::is_engine_type( const vehicle_part &vp, const itype_id  &ft ) const
{
    return vp.ammo_current().is_null() ? vp.fuel_current() == ft : vp.ammo_current() == ft;
}

bool vehicle::is_engine_type_combustion( const vehicle_part &vp ) const
{
    return vp.info().has_flag( flag_E_COMBUSTION );
}

bool vehicle::is_perpetual_type( const vehicle_part &vp ) const
{
    return item( vp.info().fuel_type ).has_flag( flag_PERPETUAL );
}

bool vehicle::is_engine_on( const vehicle_part &vp ) const
{
    return vp.is_available() && vp.enabled;
}

bool vehicle::is_alternator_on( map &here, const vehicle_part &vp ) const
{
    if( vp.is_unavailable() ) {
        return false;
    }
    for( const int p : engines ) {
        const vehicle_part &vp_engine = parts[p];
        if( vp_engine.mount_pos3() == vp.mount_pos3()
            && vp_engine.is_available()
            && vp_engine.enabled
            && fuel_left( here, vp_engine.fuel_current() )
            && !vp_engine.has_fault_flag( "NO_ALTERNATOR_CHARGE" ) ) {
            return true; // the engine can drive its alternator
        }
    }
    return false;
}

bool vehicle::has_security_working( map &here ) const
{
    if( fuel_left( here, fuel_type_battery ) > 0 ) {
        for( const int s : speciality ) {
            const vehicle_part &vp = part( s );
            if( vp.info().has_flag( "SECURITY" ) && vp.is_available() ) {
                return true;
            }
        }
    }
    return false;
}

void vehicle::unlock()
{
    is_locked = false;
    is_alarm_on = false;
    key_spawn_pending = false;
    for( vehicle_part &vp : parts ) {
        vp.locked = false;
        if( vp.info().has_flag( "SECURITY" ) ) {
            vp.enabled = false;
        }
        if( vp.is_engine() ) {
            vp.base.remove_fault( fault_engine_immobiliser );
        }
    }
}

void vehicle::assign_electronic_key_id()
{
    if( lock_key_id == 0 ) {
        lock_key_id = ( static_cast<std::uint64_t>( rng( 1, INT_MAX ) ) << 31 ) |
                      static_cast<std::uint64_t>( rng( 1, INT_MAX ) );
        if( lock_key_id == 0 ) {
            lock_key_id = 1;
        }
    }
}

void vehicle::lock_all_closed()
{
    for( int i = 0; i < part_count(); ++i ) {
        vehicle_part &vp = parts[i];
        if( !vp.removed && !vp.is_fake && vp.is_available() && !vp.open &&
            vp.info().has_flag( "LOCKABLE_DOOR" ) && part_has_lock( i ) ) {
            lock( i );
        }
    }
}

bool vehicle::has_broken_window_for_part( int part_index ) const
{
    if( part_index < 0 || part_index >= part_count() ) {
        return false;
    }
    const vehicle_part &target = parts[part_index];
    if( target.info().has_flag( "ENGINE_HOOD" ) ) {
        return false;
    }
    for( const int elem : parts_at_relative( target.mount_pos3(), true, true ) ) {
        const vehicle_part &vp = parts[elem];
        if( vp.info().has_flag( VPFLAG_WINDOW ) &&
            ( vp.has_fault( fault_broken_window ) || vp.is_broken() ) ) {
            return true;
        }
    }
    if( is_subtile() && target.info().has_flag( "DOOR" ) &&
        !target.info().has_flag( "CABIN_WINDOW" ) ) {
        for( const int elem : parts_at_world_tile( target.precalc[0] ) ) {
            const vehicle_part &vp = parts[elem];
            if( !vp.removed && vp.mount_level == target.mount_level &&
                rl_dist( tripoint( vp.mount.raw(), 0 ), tripoint( target.mount.raw(), 0 ) ) <= 2 &&
                vp.info().has_flag( VPFLAG_WINDOW ) &&
                ( vp.has_fault( fault_broken_window ) || vp.is_broken() ) ) {
                return true;
            }
        }
    }
    return false;
}

bool vehicle::part_has_electronic_lock( int p ) const
{
    if( p < 0 || p >= part_count() ) {
        return false;
    }
    const vehicle_part &target = parts[p];
    if( !target.info().has_flag( "LOCKABLE_DOOR" ) ) {
        return false;
    }
    const std::vector<int> parts_here = is_subtile()
                                        ? parts_at_world_tile( target.precalc[0] )
                                        : parts_at_relative( target.mount_pos3(), true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &vp = parts[elem];
        if( vp.info().has_flag( "DOOR_ELOCKING" ) && vp.is_available() ) {
            return true;
        }
    }
    return has_electronic_lock;
}

bool vehicle::has_locked_electronic_part_at( const map &here, const tripoint_bub_ms &pos ) const
{
    const tripoint_rel_ms rel = pos - pos_bub( here );
    const std::vector<int> parts_here = is_subtile()
                                        ? parts_at_world_tile( rel )
                                        : parts_at_relative( rel, true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &vp = parts[elem];
        if( vp.removed || vp.is_fake || !vp.is_available() ) {
            continue;
        }
        if( vp.locked && part_has_electronic_lock( elem ) ) {
            return true;
        }
    }
    if( has_electronic_lock && is_locked ) {
        for( const int elem : parts_here ) {
            const vehicle_part &vp = parts[elem];
            if( !vp.removed && !vp.is_fake && vp.is_available() &&
                vp.info().has_flag( "CONTROLS" ) ) {
                return true;
            }
        }
    }
    return false;
}

bool vehicle::character_has_matching_key( const Character &who ) const
{
    if( lock_key_id == 0 ) {
        return false;
    }
    const std::string target_id = std::to_string( lock_key_id );
    return !who.items_with( [&target_id]( const item & it ) {
        return it.typeId() == itype_car_key_fob &&
               it.get_var( "vehicle_lock_id" ) == target_id;
    } ).empty();
}

bool vehicle::try_unlock_with_key( Character &who, const tripoint_bub_ms *pos )
{
    if( !character_has_matching_key( who ) ) {
        return false;
    }
    const bool any_locked = is_locked || std::any_of( parts.begin(), parts.end(),
    []( const vehicle_part & vp ) {
        return !vp.removed && vp.locked;
    } );
    if( !any_locked ) {
        return false;
    }
    if( !handle_potential_theft( who ) ) {
        return false;
    }
    unlock();
    if( pos != nullptr ) {
        sounds::sound( *pos, 4, sounds::sound_t::activity, _( "chirp!" ) );
    }
    who.add_msg_if_player( m_good, _( "You unlock the %s with your paired car key fob." ), name );
    return true;
}

bool vehicle::is_part_locked_or_covered( int part_index, const Character *who,
        bool check_cargo_lids ) const
{
    if( part_index < 0 || part_index >= part_count() ) {
        return false;
    }
    const vehicle_part &vp = parts[part_index];
    if( vp.removed || vp.is_fake ) {
        return false;
    }
    if( !vp.is_broken() && vp.locked && !vp.open ) {
        return true;
    }
    const bool protect_door_lock = vp.info().has_flag( "DOOR_LOCKING" ) ||
                                   vp.info().has_flag( "DOOR_ELOCKING" );
    for( int i = 0; i < part_count(); ++i ) {
        if( i == part_index ) {
            continue;
        }
        const vehicle_part &cover = parts[i];
        if( cover.removed || cover.is_fake || !cover.is_available() || cover.open ||
            cover.mount_level != vp.mount_level ) {
            continue;
        }
        const vpart_info &cvpi = cover.info();
        if( !cvpi.has_flag( "LOCKABLE_DOOR" ) ) {
            continue;
        }
        if( cvpi.has_flag( "ENGINE_HOOD" ) ) {
            if( hood_covers_part( cover, vp ) ) {
                return true;
            }
            continue;
        }
        if( !cover.locked ) {
            continue;
        }
        if( protect_door_lock && cover.mount == vp.mount ) {
            return true;
        }
        if( check_cargo_lids && vp.info().has_flag( VPFLAG_CARGO ) &&
            ( cover.mount == vp.mount || cover.precalc[0] == vp.precalc[0] ) &&
            ( cvpi.id.str().find( "trunk" ) != std::string::npos ||
              cvpi.has_flag( "OPAQUE" ) || who == nullptr ) ) {
            return true;
        }
    }
    return false;
}

bool vehicle::is_tile_cargo_locked_from( const map &here, const tripoint_bub_ms &pos,
        const Character *who ) const
{
    const tripoint_rel_ms rel = pos - pos_bub( here );
    const bool inside_this = who != nullptr &&
                             veh_pointer_or_null( here.veh_at( who->pos_bub( here ) ) ) == this;
    const std::vector<int> &tile_parts = is_subtile()
                                         ? parts_at_world_tile( rel )
                                         : parts_at_relative( rel, true, true );
    bool has_trunk_cargo = false;
    int trunk_level = 0;
    point_rel_ms trunk_mount = point_rel_ms::zero;
    for( const int idx : tile_parts ) {
        const vehicle_part &vp = parts[idx];
        if( vp.removed || vp.is_fake || !vp.is_available() ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        if( vp.locked && !vp.open && vpi.has_flag( "LOCKABLE_DOOR" ) ) {
            const std::string &id_str = vpi.id.str();
            const bool is_lid = id_str.find( "trunk" ) != std::string::npos ||
                                id_str.find( "hatch" ) != std::string::npos ||
                                string_starts_with( id_str, "door_shutter" ) ||
                                vpi.has_flag( "ENGINE_HOOD" );
            if( is_lid ) {
                if( !has_broken_window_for_part( idx ) ) {
                    return true;
                }
            } else if( !inside_this && !has_broken_window_for_part( idx ) ) {
                return true;
            }
        }
        if( vpi.has_flag( VPFLAG_CARGO ) ) {
            if( vpi.has_flag( "LOCKABLE_DOOR" ) && vp.locked && !vp.open ) {
                return true;
            }
            const std::string &id_str = vpi.id.str();
            if( vpi.has_flag( "LOCKABLE_CARGO" ) ||
                id_str == "trunk" || id_str == "trunk_floor" || id_str == "stow_board" ||
                id_str == "box" ) {
                has_trunk_cargo = true;
                trunk_level = vp.mount_level;
                trunk_mount = vp.mount;
            }
        }
    }
    // Check adjacent rear trunk lids guarding this trunk cargo when standing outside.
    if( has_trunk_cargo && !inside_this ) {
        const int max_gap = std::max( 1, grid_scale );
        for( int idx = 0; idx < part_count(); ++idx ) {
            const vehicle_part &lid = parts[idx];
            if( lid.removed || lid.is_fake || !lid.is_available() || lid.open || !lid.locked ||
                lid.mount_level != trunk_level ) {
                continue;
            }
            const std::string &lid_id = lid.info().id.str();
            if( !string_starts_with( lid_id, "door_trunk" ) &&
                !string_starts_with( lid_id, "hddoor_trunk" ) &&
                !string_starts_with( lid_id, "hatchback_trunk" ) &&
                !string_starts_with( lid_id, "door_shutter" ) ) {
                continue;
            }
            if( std::abs( lid.mount.x() - trunk_mount.x() ) <= max_gap &&
                std::abs( lid.mount.y() - trunk_mount.y() ) <= max_gap &&
                !has_broken_window_for_part( idx ) ) {
                return true;
            }
        }
    }
    return false;
}

void vehicle::backfire( map *here, const vehicle_part &vp ) const
{
    // single space after the exclamation mark because it does not end the sentence
    //~ backfire sound
    const std::string text = _( "a loud BANG! from the %s" ); // NOLINT(cata-text-style);
    const tripoint_bub_ms pos = bub_part_pos( *here, vp );
    const int volume = 40 + units::to_watt( part_vpower_w( *here, vp, true ) ) / 10000;
    if( here == &reality_bubble() ) { // TODO: Make sound handling map aware.
        sounds::sound( pos, volume, sounds::sound_t::movement,
                       string_format( text, vp.name() ), true, "vehicle", "engine_backfire" );
    }
}

// engines & alternators all have power.
// engines provide, whilst alternators consume.
units::power vehicle::part_vpower_w( map &here, const vehicle_part &vp,
                                     const bool at_full_hp ) const
{
    const vpart_info &vpi = vp.info();
    const int vp_index = index_of_part( &vp );
    units::power pwr = vpi.power;
    if( vpi.has_flag( VPFLAG_ENGINE ) ) {
        if( vpi.fuel_type == fuel_type_animal ) {
            int factor = 0;
            if( const monster *mon = get_monster( here, vp_index ); mon &&
                mon->has_effect( effect_harnessed ) ) {
                factor += mon->get_size() - 1;
                factor *= mon->get_speed();
                factor *= mon->get_mountable_weight_ratio();
            }
            pwr = 15_W * factor;
        } else if( vpi.fuel_type == fuel_type_muscle ) {
            if( const Character *muscle_user = get_passenger( vp_index ) ) {
                // Calculate virtual strength bonus from cycling proficiency
                float muscle_veh_boost_bonus = 0;
                const float athlete_form_bonus = muscle_user->get_proficiency_bonus( "athlete",
                                                 proficiency_bonus_type::strength );
                if( muscle_user->has_trait_flag( json_flag_MUSCLE_VEH_BOOST ) ) {
                    muscle_veh_boost_bonus = 8;
                }
                ///\EFFECT_STR increases power produced for MUSCLE_* vehicles
                const float muscle_multiplier = muscle_user->get_str() - 8 + athlete_form_bonus +
                                                muscle_veh_boost_bonus;
                const float weary_multiplier = muscle_user->exertion_adjusted_move_multiplier();
                const float engine_multiplier = vpi.engine_info->muscle_power_factor;
                pwr += units::from_watt( muscle_multiplier * weary_multiplier * engine_multiplier );
            }
        } else if( vpi.fuel_type == fuel_type_wind ) {
            /// wind-powered vehicles have differing power depending on wind direction
            const weather_manager &weather = get_weather();
            const double raddir = ( ( weather.winddirection + 180 ) % 360 ) * ( M_PI / 180 );
            const rl_vec2d windvec( std::sin( raddir ), -std::cos( raddir ) );
            const double dot = windvec.dot_product( face_vec() );
            const units::power windeffectint = units::from_watt( weather.windspeed * dot * 200 );
            pwr = std::max( 1_W, pwr + windeffectint );
        }
    }

    if( pwr < 0_W ) {
        return pwr; // Consumers always draw full power, even if broken
    }
    if( at_full_hp ) {
        return pwr; // Assume full hp
    }
    // Damaged engines give less power, but some engines handle it better
    // dpf is 0 for engines that scale power linearly with damage and
    // provides a floor otherwise
    if( vpi.has_flag( VPFLAG_ENGINE ) ) {
        const float dpf = vpi.engine_info->damaged_power_factor;
        pwr *= dpf + ( ( 1.0f - dpf ) * vp.health_percent() );
    }
    return pwr;
}

// alternators, solar panels, reactors, and accessories all have epower.
// alternators, solar panels, and reactors provide, whilst accessories consume.
// for motor consumption see @ref vpart_info::energy_consumption instead
units::power vehicle::part_epower( const vehicle_part &vp ) const
{
    if( vp.info().has_flag( "SPLIT_HVAC_INDOOR" ) || vp.info().has_flag( "SPLIT_HVAC_OUTDOOR" ) ) {
        return split_hvac_epower( vp );
    }
    units::power e = vp.info().epower;
    if( e < 0_W ) {
        return e; // Consumers always draw full power, even if broken
    }
    return e * vp.health_percent();
}

int vehicle::power_to_energy_bat( const units::power power, const time_duration &d ) const
{
    units::energy produced = power * d;
    int produced_kj = roll_remainder( units::to_millijoule( produced ) / 1000000.0 );
    return produced_kj;
}

// Methods for setting/getting misc key/value pairs.
void vehicle::set_value( const std::string &key, diag_value value )
{
    values[ key ] = std::move( value );
}

void vehicle::remove_value( const std::string &key )
{
    values.erase( key );
}

diag_value const &vehicle::get_value( const std::string &key ) const
{
    return global_variables::_common_get_value( key, values );
}

diag_value const *vehicle::maybe_get_value( const std::string &key ) const
{
    return global_variables::_common_maybe_get_value( key, values );
}

void vehicle::clear_values()
{
    values.clear();
}

void vehicle::add_chat_topic( const std::string &topic )
{
    chat_topics.emplace_back( topic );
}

static constexpr std::array<tripoint, 6> vehicle_structure_neighbors = {{
        tripoint::east, tripoint::west, tripoint::south, tripoint::north, tripoint::above, tripoint::below
    }
};

bool vehicle::has_structural_part( const point &dp ) const
{
    return vehicle::has_structural_part( point_rel_ms( dp ) );
}

bool vehicle::has_structural_part( const tripoint_rel_ms &dp ) const
{
    for( const int elem : parts_at_relative( dp, false ) ) {
        const vehicle_part &vp = part( elem );
        const vpart_info &vpi = vp.info();
        if( vpi.location == vpart_location_structure &&
            !vp.has_flag( vp_flag::carried_flag ) &&
            !vpi.has_flag( "PROTRUSION" ) ) {
            return true;
        }
    }
    return false;
}

/**
 * Returns whether or not the vehicle has a structural part queued for removal,
 * @return true if a structural is queue for removal, false if not.
 * */
bool vehicle::is_structural_part_removed() const
{
    for( const vpart_reference &vp : get_all_parts() ) {
        if( vp.part().removed && vp.info().location == vpart_location_structure ) {
            return true;
        }
    }
    return false;
}

ret_val<void> vehicle::can_mount( const tripoint_rel_ms &dp, const vpart_info &vpi ) const
{
    if( vpi.has_flag( "DRIVE_DIFFERENTIAL" ) &&
    std::none_of( parts.begin(), parts.end(), [&]( const vehicle_part & wheel ) {
    return !wheel.removed && !wheel.is_fake && !wheel.has_flag( vp_flag::carried_flag ) &&
               wheel.info().has_flag( VPFLAG_WHEEL ) && wheel.mount.x() == dp.x() &&
               wheel.mount_level == dp.z();
    } ) ) {
        return ret_val<void>::make_failure(
                   _( "Mount the differential on the same axle line as the wheels." ) );
    }
    if( dp.z() != 0 && ( vpi.has_flag( "DRIVE_DIFFERENTIAL" ) ||
                         vpi.has_flag( "DRIVE_SHAFT" ) || vpi.has_flag( "TRANSFER_CASE" ) ) ) {
        return ret_val<void>::make_failure(
                   _( "Driveline components must be mounted on the chassis deck." ) );
    }
    if( vpi.transmission_info && transmission_part() >= 0 ) {
        return ret_val<void>::make_failure( _( "This vehicle already has a transmission." ) );
    }
    if( dp.z() < 0 || dp.z() > max_deck_level || pos_abs().z() + dp.z() > OVERMAP_HEIGHT ) {
        return ret_val<void>::make_failure(
                   //~ Original Chinese: 该楼层超出了载具可用的高度范围。
                   _( "This deck is outside the vehicle's allowed height range." ) );
    }
    if( dp.z() != 0 && ( vpi.has_flag( VPFLAG_WHEEL ) || vpi.has_flag( VPFLAG_FLOATS ) ) ) {
        return ret_val<void>::make_failure(
                   //~ Original Chinese: 车轮和船体必须安装在底层车架上。
                   _( "Wheels and hulls must be installed on the bottom deck frame." ) );
    }
    const std::vector<int> parts_in_square = parts_at_relative( dp,
            /* use_cache = */ false, /* include_fake = */ false );

    if( parts_in_square.empty() ) {
        // First part in an empty square MUST be a structural part, except exterior shells
        // on 0.125-tile vehicles which can clip onto an overlapping structural frame.
        if( vpi.location != vpart_location_structure &&
            !( is_subtile() && vpi.location == vpart_location_shell &&
               has_adjacent_structure( dp, vpi ) ) ) {
            return ret_val<void>::make_failure( _( "There's no structure to support it." ) );
        }
    } else {
        const vpart_info &vpi_first_in_square = part( parts_in_square[0] ).info();
        // Only tow cables can be placed on tiles with an animal harness or protrusion
        if( vpi_first_in_square.has_flag( "ANIMAL_CTRL" ) ||
            vpi_first_in_square.has_flag( "PROTRUSION" ) ) {
            if( !vpi.has_flag( "TOW_CABLE" ) ) {
                return ret_val<void>::make_failure( _( "%s is in the way." ), vpi_first_in_square.name() );
            }
        }
    }

    for( const int elem : parts_in_square ) {
        const vpart_info &vpi_other = part( elem ).info();
        // No part type can stack with itself, except power cables
        if( vpi.id == vpi_other.id && !vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            return ret_val<void>::make_failure( _( "%s is already installed here." ), vpi.name() );
        }
        // Only parts with empty or different locations can be on same tile
        if( !vpi.location.is_empty() && vpi.location == vpi_other.location ) {
            //~ %1$s - already installed part name, %2$s - part location name
            return ret_val<void>::make_failure( _( "The installed %1$s already occupies the '%2$s' location." ),
                                                vpi_other.name(), vpi.location->name );
        }
        // Until we have an interface for handling multiple components with CARGO space,
        // exclude them from being mounted in the same tile.
        if( vpi.has_flag( VPFLAG_CARGO ) && vpi_other.has_flag( VPFLAG_CARGO ) ) {
            return ret_val<void>::make_failure(
                       _( "There can't be two cargo parts on the same tile.  "
                          "Part conflicts with existing %1$s." ), vpi_other.name() );
        }
        // Mirrors cannot be mounted on OPAQUE parts
        if( vpi.has_flag( "VISION" ) && !vpi.has_flag( "CAMERA" ) ) {
            if( vpi_other.has_flag( VPFLAG_OPAQUE ) ) {
                return ret_val<void>::make_failure( _( "Mirrors cannot be mounted on opaque parts." ) );
            }
        }
        // Opaque parts cannot be mounted on mirrors parts
        if( vpi.has_flag( VPFLAG_OPAQUE ) ) {
            if( vpi_other.has_flag( "VISION" ) && !vpi_other.has_flag( "CAMERA" ) ) {
                return ret_val<void>::make_failure( _( "Opaque parts cannot be mounted on mirror parts." ) );
            }
        }
        // Turret mounts must NOT be installed on other (modded) turret mounts
        if( vpi.has_flag( "TURRET_MOUNT" ) ) {
            if( vpi_other.has_flag( "TURRET_MOUNT" ) ) {
                return ret_val<void>::make_failure( _( "Only one turret mount can be installed." ) );
            }
        }
    }

    // All parts after the first must be installed on or next to an existing part
    // the exception is when a single tile only structural object is being repaired
    if( !parts.empty() ) {
        if( !is_structural_part_removed() && !has_adjacent_structure( dp, vpi ) ) {
            return ret_val<void>::make_failure( _( "Part needs to be adjacent to or on existing structure." ) );
        }
    }

    if( const std::optional<std::string> conflict = has_engine_conflict( vpi ) ) {
        return ret_val<void>::make_failure( _( "Engine conflict: %s." ), conflict.value() );
    }

    // Check all the flags of the part to see if they require other flags
    // If other flags are required check if those flags are present
    for( const std::string &flag : vpi.get_flags() ) {
        const std::string &required_flag = json_flag::get( flag ).requires_flag();
        if( required_flag.empty() ) {
            continue;
        }
        const bool flag_found = std::any_of( parts_in_square.begin(), parts_in_square.end(),
        [this, &required_flag]( int elem ) {
            return part( elem ).info().has_flag( required_flag );
        } );
        if( flag_found ) {
            continue;
        }
        std::set<std::string> possible_parts;
        for( const vpart_info &vpi_option : vehicles::parts::get_all() ) {
            if( vpi_option.has_flag( required_flag ) &&
                !vpi_option.has_flag( "NO_INSTALL_PLAYER" ) &&
                !vpi_option.has_flag( "NO_INSTALL_HIDDEN" ) ) {
                possible_parts.emplace( vpi_option.name() );
            }
        }
        if( possible_parts.empty() ) {
            return ret_val<void>::make_failure( "%s flag required but no parts provide it, this is a bug",
                                                required_flag );
        } else if( possible_parts.size() == 1 ) {
            return ret_val<void>::make_failure( _( "Part requires %s." ), *possible_parts.begin() );
        } else {
            return ret_val<void>::make_failure( _( "Part requires any of: %s." ),
                                                enumerate_as_string( possible_parts, enumeration_conjunction::or_ ) );
        }
    }

    // Anything not explicitly denied is permitted
    return ret_val<void>::make_success();
}

ret_val<void> vehicle::can_unmount( const vehicle_part &vp_to_remove, bool allow_splits ) const
{
    const vpart_info &vpi_to_remove = vp_to_remove.info();
    const std::vector<int> parts_here = parts_at_relative( vp_to_remove.mount_pos3(), false );

    // make sure there are no parts which require flags from this part
    for( const int elem : parts_here ) {
        const vehicle_part &vp_here = parts[elem];
        for( const std::string &flag : vp_here.info().get_flags() ) {
            if( vpi_to_remove.has_flag( json_flag::get( flag ).requires_flag() ) ) {
                return ret_val<void>::make_failure( _( "Remove the attached %s first." ), vp_here.name() );
            }
        }
    }

    if( vp_to_remove.has_flag( vp_flag::animal_flag ) ) {
        return ret_val<void>::make_failure( _( "Remove carried animal first." ) );
    }

    if( vp_to_remove.has_flag( vp_flag::carrying_flag ) ||
        vp_to_remove.has_flag( vp_flag::carried_flag ) ) {
        return ret_val<void>::make_failure( _( "Unracking is required before removing this part." ) );
    }

    const int p = index_of_part( &vp_to_remove );
    if( vpi_to_remove.has_flag( "DOOR_LOCKING" ) && next_part_to_unlock( p ) >= 0 ) {
        return ret_val<void>::make_failure( _( "Unlock this part first." ) );
    }

    if( vpi_to_remove.location != vpart_location_structure ) {
        return ret_val<void>::make_success(); // non-structure parts don't have extra requirements
    }

    if( vp_to_remove.mount_level == 0 &&
    std::any_of( parts.begin(), parts.end(), []( const vehicle_part & part ) {
    return !part.removed && !part.is_fake && part.mount_level > 0;
} ) && std::none_of( parts.begin(), parts.end(), [&]( const vehicle_part & part ) {
    return &part != &vp_to_remove && !part.removed && !part.is_fake &&
           part.mount_level == 0 && part.info().location == vpart_location_structure;
    } ) ) {
        return ret_val<void>::make_failure(
                   //~ Original Chinese: 请先拆卸上层，再拆卸最后一块底层车架。
                   _( "Remove the upper decks before removing the last bottom-deck frame." ) );
    }

    // structure parts can only be removed when no non-structure/non-cable parts are on tile
    bool cable_here = false;
    for( const int elem : parts_here ) {
        const vehicle_part &vp_here = parts[elem];
        bool vp_is_cable = vp_here.info().has_flag( VPFLAG_POWER_TRANSFER ) ||
                           vp_here.info().has_flag( "TOW_CABLE" );
        cable_here = cable_here || vp_is_cable;
        if( vp_here.info().location != vpart_location_structure && !vp_is_cable ) {
            return ret_val<void>::make_failure( _( "Remove all other attached parts first." ) );
        }
    }

    // reaching here means only structure parts and/or cables left on this tile
    if( parts_here.size() > 1 && !cable_here ) {
        return ret_val<void>::make_success(); // wrecks can have more than one structure part, so it's valid for removal
    }

    // find all the vehicle's tiles adjacent to the one we're removing
    std::vector<vehicle_part> adjacent_parts;
    if( is_subtile() ) {
        std::unordered_set<tripoint_rel_ms> seen_mounts;
        for( const vehicle_part &other : parts ) {
            if( other.removed || other.is_fake || other.mount_pos3() == vp_to_remove.mount_pos3() ) {
                continue;
            }
            if( other.info().location != vpart_location_structure ) {
                continue;
            }
            if( sub_footprints_touch( vp_to_remove, other ) &&
                seen_mounts.insert( other.mount_pos3() ).second ) {
                adjacent_parts.push_back( other );
            }
        }
    } else {
        for( const tripoint &offset : vehicle_structure_neighbors ) {
            const std::vector<int> parts_over_there = parts_at_relative( vp_to_remove.mount_pos3() + offset,
                    false );
            if( !parts_over_there.empty() ) {
                //Just need one part from the square to track the x/y
                adjacent_parts.push_back( parts[parts_over_there[0]] );
            }
        }
    }

    if( adjacent_parts.empty() ) {
        return ret_val<void>::make_success(); // this is the only vehicle tile left, valid to remove
    }

    if( adjacent_parts.size() == 1 ) {
        // removing this will create invalid vehicle with only a PROTRUSION part (wing mirror, forklift etc)
        if( adjacent_parts[0].info().has_flag( "PROTRUSION" ) ) {
            return ret_val<void>::make_failure(
                       _( "Remove other parts before removing last structure part." ) );
        }
    }

    if( !allow_splits && adjacent_parts.size() > 1 ) {
        // Reaching here means there is more than one adjacent tile, which means it's possible
        // for removal of this part to split the vehicle in two or more disjoint parts, for
        // example removing the middle section of a quad bike. To prevent that we'll run BFS
        // on every pair combination of adjacent parts to verify each pair is connected.
        for( size_t i = 0; i < adjacent_parts.size(); i++ ) {
            for( size_t j = i + 1; j < adjacent_parts.size(); j++ ) {
                if( !is_connected( adjacent_parts[i], adjacent_parts[j], vp_to_remove ) ) {
                    return ret_val<void>::make_failure( _( "Removing this part would split the vehicle." ) );
                }
            }
        }
    }

    return ret_val<void>::make_success(); // Anything not explicitly denied is permitted
}

/**
 * Performs a breadth-first search from one part to another, to see if a path
 * exists between the two without going through the excluded part. Used to see
 * if a part can be legally removed.
 * @param to The part to reach.
 * @param from The part to start the search from.
 * @param excluded_part The part that is being removed and, therefore, should not
 *        be included in the path.
 * @return true if a path exists without the excluded part, false otherwise.
 */
bool vehicle::is_connected( const vehicle_part &to, const vehicle_part &from,
                            const vehicle_part &excluded_part ) const
{
    const tripoint_rel_ms target = to.mount_pos3();
    const tripoint_rel_ms excluded = excluded_part.mount_pos3();

    if( is_subtile() ) {
        std::vector<const vehicle_part *> structs;
        for( const vehicle_part &vp : parts ) {
            if( vp.removed || vp.is_fake || vp.mount_pos3() == excluded ) {
                continue;
            }
            if( vp.info().location != vpart_location_structure ||
                vp.info().has_flag( "PROTRUSION" ) ||
                vp.has_flag( vp_flag::carried_flag ) ) {
                continue;
            }
            structs.push_back( &vp );
        }
        std::queue<const vehicle_part *> queue;
        std::unordered_set<tripoint_rel_ms> visited;
        queue.push( &from );
        visited.insert( from.mount_pos3() );
        while( !queue.empty() ) {
            const vehicle_part *cur = queue.front();
            queue.pop();
            for( const vehicle_part *cand : structs ) {
                const tripoint_rel_ms next = cand->mount_pos3();
                if( visited.count( next ) > 0 ) {
                    continue;
                }
                if( !sub_footprints_touch( *cur, *cand ) ) {
                    continue;
                }
                if( next == target ) {
                    return true;
                }
                visited.insert( next );
                queue.push( cand );
            }
        }
        return false;
    }

    std::queue<tripoint_rel_ms> queue;
    std::unordered_set<tripoint_rel_ms> visited;

    queue.push( from.mount_pos3() );
    visited.insert( from.mount_pos3() );
    while( !queue.empty() ) {
        const tripoint_rel_ms current_pt = queue.front();
        queue.pop();

        // Deck frames connect vertically as well as along the four planar edges.
        for( const tripoint &offset : vehicle_structure_neighbors ) {
            const tripoint_rel_ms next = current_pt + offset;

            if( next == target ) {
                return true; // found a path, bail out early from BFS
            }

            if( next == excluded ) {
                continue; // can't traverse excluded tile
            }

            const std::vector<int> parts_there = parts_at_relative( next, false );

            if( parts_there.empty() ) {
                continue; // can't traverse empty tiles
            }

            // 2022-08-27 assuming structure part is on 0th index is questionable but it worked before so...
            const vehicle_part &vp_next = parts[ parts_there[ 0 ] ];

            if( vp_next.info().location != vpart_location_structure || // not a structure part
                vp_next.info().has_flag( "PROTRUSION" ) ||            // protrusions are not really a structure
                vp_next.has_flag( vp_flag::carried_flag ) ) {         // carried frames are not a structure
                continue; // can't connect if it's not a structure
            }

            if( visited.insert( vp_next.mount_pos3() ).second ) { // .second is false if already in visited
                queue.push( vp_next.mount_pos3() ); // not visited, need to explore
            }
        }
    }
    return false;
}

void vehicle::recalculate_enchantment_cache()
{
    enchantment_cache.clear();

    for( const auto &elem : effects ) {
        for( const enchantment_id &ench_id : elem.first->enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this, true ) ) {
                enchantment_cache.force_add( ench, *this );
            }
        }
    }

    for( vehicle_part &part : parts ) {
        if( part.removed ) {
            continue;
        }
        for( const enchantment_id &ench_id : part.info().enchantments ) {
            const enchantment &ench = ench_id.obj();
            if( ench.is_active( *this, part.enabled ) && ench.is_vehicle_relevant() ) {
                enchantment_cache.force_add( ench, *this );
            }
        }
    }
}

void vehicle::add_effect( const effect_source &source, const efftype_id &eff_id,
                          const time_duration &dur, bool permanent, int intensity )
{
    if( !eff_id.is_valid() ) {
        debugmsg( "Invalid effect, ID: %s", eff_id.c_str() );
        return;
    }
    const effect_type &type = eff_id.obj();

    // Then check if the effect is blocked by another
    for( auto &elem : effects ) {
        for( const auto &blocked_effect : elem.second.get_blocks_effects() ) {
            if( blocked_effect == eff_id ) {
                // The effect is blocked by another, return
                return;
            }
        }
    }

    bool found = false;
    // Check if we already have it
    auto found_effect = effects.find( eff_id );
    if( found_effect != effects.end() ) {
        found = true;
        effect &e = found_effect->second;
        // If we do, mod the duration, factoring in the mod value
        e.mod_duration( dur * e.get_dur_add_perc() / 100 );
    }

    if( !found ) {
        // If we don't already have it then add a new one

        // Now we can make the new effect for application
        effect e( effect_source( source ), &type, dur, bodypart_str_id::NULL_ID(), permanent, intensity,
                  calendar::turn );

        effects[eff_id] = e;
    }
}

void vehicle::process_effects()
{
    // id's of all effects to be removed.
    std::vector<efftype_id> rem_ids;

    // Decay/removal of effects
    for( auto &elem : effects ) {
        // Add any effects that others remove to the removal list
        for( const auto &removed_effect : elem.second.get_removes_effects() ) {
            rem_ids.push_back( removed_effect );
        }
        std::vector<bodypart_id> empty_bp;
        effect &e = elem.second;

        // Run decay effects, marking effects for removal as necessary.
        e.decay( rem_ids, empty_bp, calendar::turn, false );
    }

    // Actually remove effects. This should be the last thing done in process_effects().
    for( efftype_id &id : rem_ids ) {
        remove_effect( id );
    }
}

bool vehicle::has_visible_effect()
{
    for( const auto &elem : effects ) {
        if( elem.first->is_show_in_info() ) {
            return true;
        }
    }
    return false;
}

std::vector<std::reference_wrapper<const effect>> vehicle::get_effects() const
{
    std::vector<std::reference_wrapper<const effect>> effs;
    effs.reserve( effects.size() );
    for( const std::pair<const efftype_id, effect> &_it : effects ) {
        effs.emplace_back( _it.second );
    }
    return effs;
}

void vehicle::remove_effect( const efftype_id &eff_id )
{
    effects.erase( eff_id );
}

bool vehicle::has_effect( const efftype_id &eff_id ) const
{
    return effects.count( eff_id );
}

bool vehicle::is_appliance() const
{
    return has_tag( flag_APPLIANCE );
}

int vehicle::install_part( map &here, const tripoint_rel_ms &dp, const vpart_id &type )
{
    return install_part( here, dp, type, item( type.obj().base_item ) );
}

int vehicle::install_part( map &here, const tripoint_rel_ms &dp, const vpart_id &type, item &&base )
{
    return install_part( here, dp, vehicle_part( type, std::move( base ) ) );
}

int vehicle::install_part( map &here, const tripoint_rel_ms &dp, const vpart_id &type, item &&base,
                           std::vector<item> &installed_with )
{
    return install_part( here,  dp, vehicle_part( type, std::move( base ), installed_with ) );
}

int vehicle::install_part( map &here, const tripoint_rel_ms &dp, vehicle_part &&vp )
{
    const vpart_info &vpi = vp.info();
    const ret_val<void> valid_mount = can_mount( dp, vpi );
    if( !valid_mount.success() ) {
        debugmsg( "installing %s would make invalid vehicle: %s", vpi.id.str(), valid_mount.str() );
        return -1;
    }
    // Should be checked before installing the part
    bool enable = false;
    if( vp.is_engine() ) {
        enable = true;
        // if smart controller is enabled there is charge in battery, no need to test it
        if( has_enabled_smart_controller && !engine_on && vpi.fuel_type == fuel_type_battery &&
            !has_available_electric_engine() ) {
            engine_on = true;
            sfx::do_vehicle_engine_sfx();
        }
    } else {
        // TODO: read toggle groups from JSON
        static const std::vector<std::string> enable_like = {{
                "CONE_LIGHT",
                "CIRCLE_LIGHT",
                "AISLE_LIGHT",
                "AUTOPILOT",
                "DOME_LIGHT",
                "ATOMIC_LIGHT",
                "STEREO",
                "CHIMES",
                "FRIDGE",
                "FREEZER",
                "RECHARGE",
                "PLOW",
                "REAPER",
                "PLANTER",
                "SCOOP",
                "SPACE_HEATER",
                "COOLER",
                "WATER_PURIFIER",
                "ROCKWHEEL",
                "ROADHEAD"
            }
        };

        for( const std::string &flag : enable_like ) {
            if( vpi.has_flag( flag ) ) {
                enable = has_part( flag, true );
                break;
            }
        }
    }
    const int projected_z = ( mount_to_tripoint_abs( dp ) - pos_abs() ).z();
    // refresh will add them back if needed
    remove_fake_parts( here, true );
    vehicle_part &vp_installed = parts.emplace_back( std::move( vp ) );
    if( vpi.transmission_info ) {
        tags.insert( "TRANSMISSION_REQUIRED" );
        tags.erase( "AMT_MANUAL" );
    }
    if( vpi.has_flag( "DRIVE_DIFFERENTIAL" ) || vpi.has_flag( "DRIVE_SHAFT" ) ||
        vpi.has_flag( "TRANSFER_CASE" ) ) {
        tags.insert( "DRIVELINE_REQUIRED" );
    }
    if( vpi.has_flag( "EXHAUST_PIPE" ) ) {
        tags.insert( "EXHAUST_REQUIRED" );
    }
    vp_installed.enabled = enable;
    vp_installed.mount = dp.xy();
    vp_installed.mount_level = dp.z();
    vp_installed.precalc[0].z() = projected_z;
    vp_installed.precalc[1].z() = projected_z;
    const int vp_installed_index = parts.size() - 1;
    refresh( );
    coeff_air_changed = true;
    recalculate_enchantment_cache();
    return vp_installed_index;
}

std::vector<vehicle::rackable_vehicle> vehicle::find_vehicles_to_rack( map *here, int rack ) const
{
    std::vector<rackable_vehicle> rackables;
    for( const std::vector<int> &maybe_rack : find_lines_of_parts( rack, "BIKE_RACK_VEH" ) ) {
        std::vector<int> filtered_rack; // only empty racks
        std::copy_if( maybe_rack.begin(), maybe_rack.end(), std::back_inserter( filtered_rack ),
        [&]( const int &p ) {
            return !parts[p].has_flag( vp_flag::carrying_flag );
        } );

        for( const point &offset : four_cardinal_directions ) {
            vehicle *veh_matched = nullptr;
            std::set<tripoint_bub_ms> parts_matched;
            for( const int &rack_part : filtered_rack ) {
                const tripoint_bub_ms search_pos = bub_part_pos( *here, rack_part ) + offset;
                const optional_vpart_position ovp = here->veh_at( search_pos );
                if( !ovp || &ovp->vehicle() == this || ovp->vehicle().is_appliance() ) {
                    continue;
                }
                vehicle *const test_veh = &ovp->vehicle();
                if( test_veh != veh_matched ) { // previous vehicle ended, start gathering parts of new one
                    veh_matched = test_veh;
                    parts_matched.clear();
                }
                parts_matched.insert( search_pos );

                std::set<tripoint_bub_ms> test_veh_points;
                for( const vpart_reference &vpr : test_veh->get_all_parts() ) {
                    if( !vpr.part().removed && !vpr.part().is_fake ) {
                        test_veh_points.insert( vpr.pos_bub( *here ) );
                    }
                }

                // racking is valid when all vehicle parts are exactly 1 tile offset from each free rack part
                // not handled: could be multiple racks that can accept same vehicle,
                // ( for example U shaped where the prongs each have rack )
                if( parts_matched == test_veh_points ) {
                    const bool already_inserted = std::any_of( rackables.begin(), rackables.end(),
                    [test_veh]( const rackable_vehicle & r ) {
                        return r.veh == test_veh;
                    } );
                    if( !already_inserted ) {
                        rackables.push_back( { test_veh->name, test_veh, filtered_rack } );
                    }
                }
            }
        }
    }
    return rackables;
}

std::vector<vehicle::unrackable_vehicle> vehicle::find_vehicles_to_unrack( int rack,
        bool only_healthy ) const
{
    std::vector<unrackable_vehicle> unrackables;
    for( const std::vector<int> &rack_parts : find_lines_of_parts( rack, "BIKE_RACK_VEH",
            only_healthy ) ) {
        unrackable_vehicle unrackable;

        // a racked vehicle is "finished" by collecting all of its carried parts and carrying racks
        // involved, if any parts have been collected add them to the lists and clear the temporary
        // variables for the next carried vehicle
        const auto commit_vehicle = [&]() {
            if( unrackable.racks.empty() ) {
                return; // not valid unrackable
            }

            // 2 results with the same name either indicate a bug or this rack is a "corner" that scanned
            // the vehicle twice: once on the correct axis and once on the wrong axis resulting in a 1 tile
            // slice see #47374 for more details. Keep the longest of the two "slices".
            const auto same_name = std::find_if( unrackables.begin(), unrackables.end(),
            [name = unrackable.name]( const unrackable_vehicle & v ) {
                return v.name == name;
            } );
            if( same_name != unrackables.end() ) {
                if( same_name->racks.size() < unrackable.racks.size() ) {
                    *same_name = unrackable;
                }
            } else {
                unrackables.push_back( unrackable );
            }

            unrackable.racks.clear();
            unrackable.parts.clear();
            unrackable.name.clear();
        };

        for( const int &rack_part : rack_parts ) {
            const vehicle_part &vp_rack = this->part( rack_part );
            if( !vp_rack.has_flag( vp_flag::carrying_flag ) ) {
                commit_vehicle();
                continue;
            }
            for( const point &offset : four_cardinal_directions ) {
                const std::vector<int> near_parts = parts_at_relative( vp_rack.mount_pos3() + offset, false );
                if( near_parts.empty() ) {
                    continue;
                }
                const vehicle_part &vp_near = parts[ near_parts[ 0 ] ];
                if( !vp_near.has_flag( vp_flag::carried_flag ) ) {
                    continue;
                }
                // if carried_name is different we have 2 separate vehicles racked on same
                // rack, commit what we have and reset variables to start collecting parts
                // and racks for next carried vehicle.
                if( vp_near.carried_name() != unrackable.name ) {
                    commit_vehicle();
                    unrackable.name = vp_near.carried_name();
                }
                for( const int &carried_part : near_parts ) {
                    unrackable.parts.push_back( carried_part );
                }
                unrackable.racks.push_back( rack_part );
                break; // found parts carried by this rack, bail out from search early
            }
        }

        commit_vehicle();
    }

    // collect total number of parts for each racked vehicle
    std::map<std::string, size_t> racked_parts_per_veh;
    for( const vehicle_part &vp : real_parts() ) {
        racked_parts_per_veh[vp.carried_name()]++;
    }
    // filter out not vehicles not fully "located" on the given rack (corner-scanned)
    unrackables.erase( std::remove_if( unrackables.begin(), unrackables.end(),
    [&racked_parts_per_veh]( const unrackable_vehicle & unrackable ) {
        return unrackable.parts.size() != racked_parts_per_veh[unrackable.name];
    } ), unrackables.end() );

    return unrackables;
}

bool vehicle::merge_rackable_vehicle( map *here, vehicle *carry_veh,
                                      const std::vector<int> &rack_parts )
{
    for( const vpart_reference &vpr : this->get_any_parts( "BIKE_RACK_VEH" ) ) {
        const auto unrackables = find_vehicles_to_unrack( vpr.part_index() );
        for( const unrackable_vehicle &unrackable : unrackables ) {
            if( unrackable.name == carry_veh->name ) {
                debugmsg( "vehicle named %s is already racked on this vehicle", unrackable.name );
                return false;
            }
        }
    }

    // Mapping between the old vehicle and new vehicle mounting points
    struct mapping {
        // All the parts attached to this mounting point
        std::vector<int> carry_parts_here;

        // the index where the racking part is on the vehicle with the rack
        int rack_part = 0;

        // the mount point we are going to add to the vehicle with the rack
        point_rel_ms carry_mount;

        // the mount point on the old vehicle (carry_veh) that will be destroyed
        point_rel_ms old_mount;
    };
    remove_fake_parts( *here, /* cleanup = */ false );
    invalidate_towing( *here, true );
    // By structs, we mean all the parts of the carry vehicle that are at the structure location
    // of the vehicle (i.e. frames)
    std::vector<int> carry_veh_structs = carry_veh->all_parts_at_location( vpart_location_structure );
    std::vector<mapping> carry_data;
    carry_data.reserve( carry_veh_structs.size() );

    units::angle relative_dir = normalize( carry_veh->face.dir() - face.dir() );
    units::angle relative_180 = units::fmod( relative_dir, 180_degrees );
    units::angle face_dir_180 = normalize( face.dir(), 180_degrees );

    // if the carrier is skewed N/S and the carried vehicle isn't aligned with
    // the carrier, force the carried vehicle to be at a right angle
    if( face_dir_180 >= 45_degrees && face_dir_180 <= 135_degrees ) {
        if( relative_180 >= 45_degrees && relative_180 <= 135_degrees ) {
            if( relative_dir < 180_degrees ) {
                relative_dir = 90_degrees;
            } else {
                relative_dir = 270_degrees;
            }
        }
    }

    // We look at each of the structure parts (mount points, i.e. frames) for the
    // carry vehicle and then find a rack part adjacent to it. If we don't find a rack part,
    // then we can't merge.
    bool found_all_parts = true;
    for( const int &carry_part : carry_veh_structs ) {

        // The current position on the original vehicle for this part
        tripoint_abs_ms carry_pos = carry_veh->abs_part_pos( carry_part );

        bool merged_part = false;
        for( int rack_part : rack_parts ) {
            size_t j = 0;
            // There's no mathematical transform from bubble coordinates to vehicle mount, so search for the
            // carry part in bubble coordinates after translating
            point_rel_ms carry_mount;
            for( const point &offset : four_cardinal_directions ) {
                carry_mount = parts[ rack_part ].mount + offset;
                tripoint_abs_ms possible_pos = mount_to_tripoint_abs( carry_mount );
                if( possible_pos == carry_pos ) {
                    break;
                }
                ++j;
            }

            // We checked the adjacent points from the mounting rack and managed
            // to find the current structure part were looking for nearby. If the part was not
            // near this particular rack, we would look at each in the list of rack_parts
            const bool carry_part_next_to_this_rack = j < four_adjacent_offsets.size();
            if( carry_part_next_to_this_rack ) {
                mapping carry_map;
                point_rel_ms old_mount = carry_veh->parts[ carry_part ].mount;
                carry_map.carry_parts_here = carry_veh->parts_at_relative( old_mount, true );
                carry_map.rack_part = rack_part;
                carry_map.carry_mount = carry_mount;
                carry_map.old_mount = old_mount;
                carry_data.push_back( carry_map );
                merged_part = true;
                break;
            }
        }

        // We checked all the racks and could not find a place for this structure part.
        if( !merged_part ) {
            found_all_parts = false;
            break;
        }
    }

    // Now that we have mapped all the parts of the carry vehicle to the vehicle with the rack
    // we can go ahead and merge
    if( found_all_parts ) {
        decltype( loot_zones ) new_zones;
        for( const mapping &carry_map : carry_data ) {
            for( const int &carry_part : carry_map.carry_parts_here ) {
                parts.push_back( carry_veh->parts[ carry_part ] );
                vehicle_part &carried_part = parts.back();
                carried_part.mount = carry_map.carry_mount;
                carried_part.carried_stack.push( {
                    tripoint_rel_ms( carry_map.old_mount.x(), carry_map.old_mount.y(), 0 ),
                    relative_dir,
                    carry_veh->name
                } );
                carried_part.enabled = false;
                carried_part.set_flag( vp_flag::carried_flag );
                //give each carried part a tracked_flag so that we can re-enable overmap tracking on unloading if necessary
                if( carry_veh->tracking_on ) {
                    carried_part.set_flag( vp_flag::tracked_flag );
                }

                if( carried_part.has_flag( vp_flag::passenger_flag ) ) {
                    carried_part.remove_flag( vp_flag::passenger_flag );
                    carried_part.passenger_id = character_id();
                }

                parts[ carry_map.rack_part ].set_flag( vp_flag::carrying_flag );
            }

            const auto zones_on_point = carry_veh->loot_zones.equal_range(
                                            tripoint_rel_ms( carry_map.old_mount, 0 ) );
            for( auto it = zones_on_point.first; it != zones_on_point.second; ++it ) {
                zone_data zone = it->second;
                zone.set_vehicle_owner( *carry_veh );
                new_zones.emplace( tripoint_rel_ms( carry_map.carry_mount, 0 ), zone );
            }
        }

        for( auto &new_zone : new_zones ) {
            zone_manager::get_manager().create_vehicle_loot_zone(
                *this, new_zone.first, new_zone.second, here );
        }

        // Now that we've added zones to this vehicle, we need to make sure their positions
        // update when we next interact with them
        zones_dirty = true;
        remove_fake_parts( *here,  /* cleanup = */ true );
        refresh( );

        //~ %1$s is the vehicle being loaded onto the bicycle rack
        add_msg( _( "You load the %1$s on the rack." ), carry_veh->name );
        here->destroy_vehicle( carry_veh );
        here->dirty_vehicle_list.insert( this );
        here->set_transparency_cache_dirty( sm_pos.z() );
        here->set_seen_cache_dirty( tripoint_bub_ms::zero );
        here->invalidate_map_cache( here->get_abs_sub().z() );
        here->rebuild_vehicle_level_caches();
    } else {
        //~ %1$s is the vehicle being loaded onto the bicycle rack
        add_msg( m_bad, _( "You can't get the %1$s on the rack." ), carry_veh->name );
    }
    return found_all_parts;
}

bool vehicle::merge_vehicle_parts( map *here, vehicle *veh )
{
    // Detach while the original parts are still available to map cleanup.
    std::unique_ptr<vehicle> source = here->detach_vehicle( veh );
    if( !source ) {
        return false;
    }
    for( vehicle_part &part : source->parts ) {
        if( part.is_fake || part.removed ) {
            continue;
        }
        if( part.info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
            // Disconnect cables that are attached between the merging vehicles.
            // Delete power cords, drop extension cords on the ground.
            item drop = source->part_to_item( *here, part );
            if( drop.link().t_veh.get() == this ) {
                if( !source->magic && part.info().id != vpart_power_cord ) {
                    const tripoint_bub_ms drop_pos = source->bub_part_pos( *here, part );
                    drop.reset_link( false, nullptr, -1, true, drop_pos );
                    here->add_item_or_charges( drop_pos, drop );
                }
                source->remove_remote_part( *here, part );
                continue;
            }
        }
        const point_abs_ms part_loc = source->mount_to_tripoint_abs( part.mount ).xy();

        remove_fake_parts( *here );
        parts.push_back( std::move( part ) );
        parts.back().mount = part_loc - pos_abs().xy();

        refresh( );
    }

    here->rebuild_vehicle_level_caches();

    return true;
}

bool vehicle::merge_appliance_into_grid( map *here, vehicle &veh_target )
{
    if( &veh_target == this ) {
        return false;
    }
    // Release grips on either grid before changing part mounts and vehicle identities.
    const auto release_grab = [&]( Character & who ) {
        if( who.get_grab_type() != object_type::VEHICLE ) {
            return;
        }
        const optional_vpart_position grabbed = here->veh_at( who.pos_bub( *here ) + who.grab_point );
        if( grabbed && ( &grabbed->vehicle() == this || &grabbed->vehicle() == &veh_target ) ) {
            who.add_msg_if_player( _( "You release the %s." ), grabbed->vehicle().name );
            who.grab( object_type::NONE );
        }
    };
    release_grab( get_avatar() );
    for( npc &who : g->all_npcs() ) {
        if( who.is_player_controlled() ) {
            release_grab( who );
        }
    }
    //Reset both grid turn_dir to prevent rotation on merge
    turn_dir = 0_degrees;
    veh_target.turn_dir = 0_degrees;

    // Ensure both vehicles have the correct position and a part at 0,0. get_bounding_box will update precalcs.
    shift_if_needed( *here );
    pos -= pivot_anchor[0];
    veh_target.shift_if_needed( *here );
    veh_target.pos -= veh_target.pivot_anchor[0];

    bounding_box vehicle_box = get_bounding_box( false, true );
    bounding_box target_vehicle_box = veh_target.get_bounding_box( false, true );
    const tripoint_bub_ms veh_pos = pos_bub( *here );
    const tripoint_bub_ms target_pos = veh_target.pos_bub( *here );
    const point_bub_ms min = { std::min( veh_pos.x() + vehicle_box.p1.x(), target_pos.x() + target_vehicle_box.p1.x() ),
                               std::min( veh_pos.y() + vehicle_box.p1.y(), target_pos.y() + target_vehicle_box.p1.y() )
                             };
    const point_bub_ms max = { std::max( veh_pos.x() + vehicle_box.p1.x(), target_pos.x() + target_vehicle_box.p1.x() ),
                               std::max( veh_pos.y() + vehicle_box.p1.y(), target_pos.y() + target_vehicle_box.p1.y() )
                             };
    point_rel_ms size;
    size.x() = std::abs( ( max - min ).x() ) + 1;
    size.y() = std::abs( ( max - min ).y() ) + 1;

    //Make sure the resulting vehicle would not be too large
    if( size.x() <= MAX_WIRE_VEHICLE_SIZE && size.y() <= MAX_WIRE_VEHICLE_SIZE ) {
        // Find all item connections to the merging network so they can be updated after merge.
        std::vector<item_reference> network_connections = here->item_network_connections( &veh_target );
        tripoint_bub_ms old_grid_reference{veh_target.pos_bub( *here )};
        if( !merge_vehicle_parts( here, &veh_target ) ) {
            debugmsg( "failed to merge vehicle parts" );
        } else {
            // Redirect existing connections to the same port on the merged grid.
            for( const item_reference &item_ref : network_connections ) {
                if( item_ref.item_ref ) {
                    item::link_data &link = item_ref.item_ref->link();
                    link.t_mount += old_grid_reference - pos_bub( *here );
                    link.t_veh = get_safe_reference();
                    link.t_abs_pos = pos_abs();
                }
            }

            //Keep wall wiring sections from losing their flag
            //A grid with only wires needs this flag to count as a powergrid
            //But it's not a problem if a grid without any has this flag, thus we can add it without issue
            add_tag( flag_WIRING );
            name = power_grid_name.translated();
            return true;
        }
    } else {
        add_msg( m_bad, _( "Can't merge into %s, the resulting grid would be too big." ), veh_target.name );
    }
    return false;
}

bool vehicle::can_separate_from_grid( const point_rel_ms &mount ) const
{
    for( const int index : parts_at_relative( mount, true ) ) {
        const vehicle_part &part = this->part( index );
        if( part.has_flag( vp_flag::linked_flag ) || part.info().has_flag( "TOW_CABLE" ) ) {
            return false;
        }
    }
    return true;
}

void vehicle::rename( const std::string &new_name )
{
    name = new_name;
    if( tracking_on ) {
        overmap_buffer.remove_vehicle( this );
        overmap_buffer.add_vehicle( this );
    }
}

void vehicle::separate_from_grid( map &here, const point_rel_ms &mount, Character &who )
{
    // Disconnect items and power cords
    unlink_cables( here, mount, who, true, true, true );
    part_removal_cleanup( here );
    if( part_count() <= 1 ) {
        // No need to split the power grid up.
        return;
    }

    // Split the target part away from the power grid.
    const int idx = part_displayed_at( mount, true );
    if( idx == -1 ) {
        debugmsg( "no part at mount point %s", mount.to_string() );
        return;
    }
    const std::string part_name = part( idx ).name();
    std::vector<std::vector<int>> split_indices( { { idx } } );
    const std::vector<vehicle *> null_vehicles( 2, nullptr );
    const std::vector<std::vector<point_rel_ms>> null_mounts( 2, std::vector<point_rel_ms>() );
    if( !split_vehicles( here, split_indices, null_vehicles, null_mounts ) ) {
        debugmsg( "unable to split %s from power grid", part( idx ).name( false ) );
        return;
    }

    // Split again if removing the target part separated the power grid into multiple sections.
    find_and_split_vehicles( here, {} );

    // Ensure the position, pivot, and precalc points are up-to-date.
    shift_if_needed( here );
    pos -= pivot_anchor[0];
    precalc_mounts( 0, turn_dir, point_rel_ms::zero );

    who.add_msg_player_or_npc( _( "You separate the %s from the power grid" ),
                               _( "<npcname> separates the %s from the power grid" ), part_name );

    part_removal_cleanup( here );
    here.rebuild_vehicle_level_caches();
}

bool vehicle::is_powergrid() const
{
    if( !has_tag( flag_APPLIANCE ) ) {
        return false;
    }

    return  !solar_panels.empty() || !reactors.empty() || !wind_turbines.empty() ||
            !water_wheels.empty() || !alternators.empty() || !batteries.empty() || has_tag( flag_WIRING );
}

/**
 * Mark a part as removed from the vehicle.
 * @return bool true if the vehicle's 0,0 point shifted.
 */
bool vehicle::remove_part( vehicle_part &vp )
{
    DefaultRemovePartHandler handler;
    return remove_part( vp, handler );
}

bool vehicle::remove_part( vehicle_part &vp, RemovePartHandler &handler )
{
    // NOTE: Don't access g or g->m or anything from it directly here.
    // Forward all access to the handler.
    // There are currently two implementations of it:
    // - one for normal game play (vehicle is on the main map g->m),
    // - one for mapgen (vehicle is on a temporary map used only during mapgen).
    const vpart_info &vpi = vp.info();
    if( vp.removed ) {
        /* This happens only when we had to remove part, because it was depending on
         * other part (using recursive remove_part() call) - currently curtain
         * depending on presence of window and seatbelt depending on presence of seat.
         */
        return false;
    }

    const tripoint_bub_ms part_loc = bub_part_pos( handler.get_map_ref(), vp );

    if( !handler.get_map_ref().inbounds( part_loc ) ) {
        debugmsg( "vehicle::remove_part part '%s' at mount %s bub pos %s is out of map "
                  "bounds on vehicle '%s'(%s), vehicle::pos is %s, vehicle::sm_pos is %s",
                  vpi.id.str(), vp.mount.to_string(), part_loc.to_string(),
                  name, type.str(), pos.to_string(), sm_pos.to_string() );
    }

    // Standing passengers may be anchored to a bare sub-tile frame.
    if( vp.has_flag( vp_flag::passenger_flag ) ) {
        handler.unboard( &handler.get_map_ref(), part_loc );
    }

    // unrack any vehicles that were connected to the part
    if( vpi.has_flag( "BIKE_RACK_VEH" ) && vp.has_flag( vp_flag::carrying_flag ) ) {
        for( const unrackable_vehicle &unrackable : find_vehicles_to_unrack( index_of_part( &vp ),
                /*only_healthy=*/false ) ) {

            if( !remove_carried_vehicle( handler.get_map_ref(), unrackable.parts, unrackable.racks ) ) {
                debugmsg( "%s broke, but could not un-rack %s from %s.", vpi.id.str(),
                          unrackable.name, name );
            }
        }
    }

    for( const item &it : vp.tools ) {
        handler.add_item_or_charges( &handler.get_map_ref(), part_loc, it, false );
    }

    // If `p` has flag `parent_flag`, remove child with flag `child_flag`
    // Returns true if removal occurs
    const auto remove_dependent_part = [&](
    const std::string & parent_flag, const std::string & child_flag ) {
        const int dep = part_with_feature( vp.mount_pos3(), child_flag, false );
        if( magic || ( dep < 0 ) || !vpi.has_flag( parent_flag ) ) {
            return false;
        }
        vehicle_part &vp_dep = parts[dep];
        handler.add_item_or_charges( &handler.get_map_ref(), part_loc, part_to_item( handler.get_map_ref(),
                                     vp_dep ), false );
        remove_part( vp_dep, handler );
        return true;
    };

    // if a windshield is removed (usually destroyed) also remove curtains
    // attached to it.
    if( remove_dependent_part( "WINDOW", "CURTAIN" ) || vpi.has_flag( VPFLAG_OPAQUE ) ) {
        handler.set_transparency_cache_dirty( part_loc.z() );
    }

    if( vpi.has_flag( VPFLAG_ROOF ) || vpi.has_flag( VPFLAG_OPAQUE ) ) {
        handler.set_floor_cache_dirty( part_loc.z() + 1 );
    }

    if( vpi.has_flag( VPFLAG_BOARDABLE ) ||
        ( is_subtile() && vpi.has_flag( "MOUNTABLE" ) ) ) {
        handler.set_floor_cache_dirty( part_loc.z() );
    }
    handler.get_map_ref().set_pathfinding_cache_dirty( part_loc );

    remove_dependent_part( "SEAT", "SEATBELT" );
    remove_dependent_part( "BATTERY_MOUNT", "NEEDS_BATTERY_MOUNT" );
    remove_dependent_part( "HANDHELD_BATTERY_MOUNT", "NEEDS_HANDHELD_BATTERY_MOUNT" );

    // Release any animal held by the part
    if( vp.has_flag( vp_flag::animal_flag ) ) {
        item base = vp.get_base();
        handler.spawn_animal_from_part( base, &handler.get_map_ref(), part_loc );
        vp.set_base( std::move( base ) );
        vp.remove_flag( vp_flag::animal_flag );
    }

    // Update current engine configuration if needed
    if( vpi.has_flag( VPFLAG_ENGINE ) && engines.size() > 1 ) {
        bool any_engine_on = false;

        for( const int e : engines ) {
            const vehicle_part &vp_engine = parts[e];
            if( &vp != &vp_engine && vp_engine.enabled ) {
                any_engine_on = true;
                break;
            }
        }

        if( !any_engine_on ) {
            engine_on = false;
            for( const int e : engines ) {
                vehicle_part &vp_engine = parts[e];
                vp_engine.enabled = true;
            }
        }
    }

    //Remove loot zone if Cargo was removed.
    const auto lz_iter = loot_zones.find( vp.mount_pos3() );
    const bool no_zone = lz_iter != loot_zones.end();

    if( no_zone && vpi.has_flag( VPFLAG_CARGO ) ) {
        // Using the key here (instead of the iterator) will remove all zones on
        // this mount points regardless of how many there are
        loot_zones.erase( vp.mount_pos3() );
        zones_dirty = true;
    }
    vp.removed = true;
    if( vp.has_fake && vp.fake_part_at < static_cast<int>( parts.size() ) ) {
        parts[vp.fake_part_at].removed = true;
    }

    const int vp_idx = index_of_part( &vp, /* include_removed = */ true );
    handler.removed( &handler.get_map_ref(), *this, vp_idx );

    const tripoint_rel_ms vp_mount = vp.mount_pos3();
    const auto iter = labels.find( label( vp_mount ) );
    if( iter != labels.end() && parts_at_relative( vp_mount, false ).empty() ) {
        labels.erase( iter );
    }

    for( item &i : get_items( vp ) ) {
        // Note: this can spawn items on the other side of the wall!
        // TODO: fix this ^^
        if( !magic ) {
            tripoint_bub_ms dest( part_loc + point( rng( -3, 3 ), rng( -3, 3 ) ) );
            // This new point might be out of the map bounds.  It's not
            // reasonable to try to spawn it outside the currently valid map,
            // so we pass true here to cause such points to be clamped to the
            // valid bounds without printing an error (as would normally
            // occur).
            handler.add_item_or_charges( &handler.get_map_ref(), dest, i, true );
        }
    }
    refresh( false );
    coeff_air_changed = true;
    return shift_if_needed( handler.get_map_ref() );
}

bool vehicle::do_remove_part_actual( map *here )
{
    bool changed = false;
    for( std::vector<vehicle_part>::iterator it = parts.end(); it != parts.begin(); /*noop*/ ) {
        --it;
        vehicle_part &vp = *it;
        if( vp.removed || vp.is_fake ) {
            // We are first stripping out removed parts and marking
            // their corresponding real parts as "not fake" so they are regenerated,
            // and then removing any parts that have been marked as removed.
            // This is assured by iterating from the end to the beginning as
            // fake parts are always at the end of the parts vector.
            if( vp.is_fake ) {
                parts[vp.fake_part_to].has_fake = false;
            } else {
                get_items( vp ).clear();
            }
            if( vp.is_real_or_active_fake() ) {
                const tripoint_bub_ms pt = bub_part_pos( *here, vp );
                here->clear_vehicle_point_from_cache( this, pt );
            }
            it = parts.erase( it );
            changed = true;
        }
    }
    return changed;
}
void vehicle::part_removal_cleanup( map &here )
{
    remove_fake_parts( here, false );
    const bool changed =  do_remove_part_actual( &here );
    if( changed || parts.empty() ) {
        refresh( );
        if( parts.empty() ) {
            here.destroy_vehicle( this );
            return;
        } else {
            here.add_vehicle_to_cache( this );
        }
    }
    shift_if_needed( here );
    // If we've split away all of a power grid's parts, rename it from "power grid" to its part name.
    if( is_powergrid() && name == power_grid_name.translated() && part_count() == 1 ) {
        name = parts[0].info().name();
    }
    refresh( false ); // Rebuild cached indices
    coeff_air_dirty = coeff_air_changed;
    coeff_air_changed = false;
}

bool vehicle::remove_carried_vehicle( map &here, const std::vector<int> &carried_parts,
                                      const std::vector<int> &racks )
{
    if( carried_parts.empty() || racks.empty() ) {
        return false;
    }
    std::optional<vehicle_part::carried_part_data> carried_pivot;
    tripoint_bub_ms pivot_pos;
    for( int carried_part : carried_parts ) {
        const auto &carried_stack = parts[carried_part].carried_stack;
        // pivot is the stack that has zeroed mount point, only it has valid axis set
        if( !carried_stack.empty() && carried_stack.top().mount == tripoint_rel_ms::zero ) {
            carried_pivot = carried_stack.top();
            pivot_pos = bub_part_pos( here, carried_part );
            break;
        }
    }
    if( !carried_pivot.has_value() ) {
        debugmsg( "unracking failed: couldn't find pivot of carried vehicle" );
        return false;
    }
    units::angle new_dir = normalize( carried_pivot->face_dir + face.dir() );
    units::angle host_dir = normalize( face.dir(), 180_degrees );
    // if the host is skewed N/S, and the carried vehicle is going to come at an angle,
    // force it to east/west instead
    if( host_dir >= 45_degrees && host_dir <= 135_degrees ) {
        if( new_dir <= 45_degrees || new_dir >= 315_degrees ) {
            new_dir = 0_degrees;
        } else if( new_dir >= 135_degrees && new_dir <= 225_degrees ) {
            new_dir = 180_degrees;
        }
    }
    vehicle *new_vehicle = here.add_vehicle( vehicle_prototype_none, pivot_pos, new_dir );
    if( new_vehicle == nullptr ) {
        add_msg_debug( debugmode::DF_VEHICLE, "Unable to unload bike rack, host face %d, new_dir %d!",
                       to_degrees( face.dir() ), to_degrees( new_dir ) );
        return false;
    }

    std::vector<point_rel_ms> new_mounts;
    new_vehicle->name = carried_pivot->veh_name;
    new_vehicle->owner = owner;
    new_vehicle->old_owner = old_owner;
    for( int carried_part : carried_parts ) {
        const vehicle_part &pt = parts[carried_part];
        tripoint_rel_ms mount;
        if( !pt.carried_stack.empty() ) {
            mount = pt.carried_stack.top().mount;
        } else {
            // FIX #28712; if we get here it means that a part was added to the bike while the latter was a carried vehicle.
            // This part didn't get a carry_names because those are assigned when the carried vehicle is loaded.
            // We can't be sure to which vehicle it really belongs to, so it will be detached from the vehicle.
            // We can at least inform the player that there's something wrong.
            add_msg( m_warning,
                     _( "A part of the vehicle ('%s') has no containing vehicle's name.  It will be detached from the %s vehicle." ),
                     pt.name(),  new_vehicle->name );

            // check if any other parts at the same location have a valid carry name so we can still have a valid mount location.
            for( const int &local_part : parts_at_relative( pt.mount_pos3(), true ) ) {
                if( !parts[local_part].carried_stack.empty() ) {
                    mount = parts[local_part].carried_stack.top().mount;
                    break;
                }
            }
        }
        new_mounts.push_back( mount.xy() );
    }

    for( const int &rack_part : racks ) {
        parts[rack_part].remove_flag( vp_flag::carrying_flag );
        parts[rack_part].remove_flag( vp_flag::tracked_flag );
    }
    if( split_vehicles( here, { carried_parts }, { new_vehicle }, { new_mounts } ) ) {
        //~ %s is the vehicle being loaded onto the bicycle rack
        add_msg( _( "The %s is being unloaded from the bike rack." ), new_vehicle->name );
        bool tracked_parts = false; // if any of the unracked vehicle parts carry a tracked_flag
        for( vehicle_part &part : new_vehicle->parts ) {
            tracked_parts |= part.has_flag( vp_flag::tracked_flag );

            if( part.carried_stack.empty() ) {
                // note: we get here if the part was added while the vehicle was carried / mounted.
                // This is not expected, still try to remove the carried flag, if any.
                debugmsg( "unracked vehicle part had no carried flag, this is an invalid state" );
                part.remove_flag( vp_flag::carried_flag );
                part.remove_flag( vp_flag::tracked_flag );
            } else {
                part.carried_stack.pop();
                if( part.carried_stack.empty() ) {
                    part.remove_flag( vp_flag::carried_flag );
                    part.remove_flag( vp_flag::tracked_flag );
                }
            }
        }
        if( tracked_parts ) {
            new_vehicle->toggle_tracking();
        }
        here.dirty_vehicle_list.insert( this );
        part_removal_cleanup( here );
        new_vehicle->enable_refresh();
        for( const int p : new_vehicle->engines ) {
            vehicle_part &vp = new_vehicle->parts[p];
            vp.enabled = !vp.is_broken();
        }
        here.invalidate_map_cache( here.get_abs_sub().z() );
        here.rebuild_vehicle_level_caches();
        return true;
    } else {
        for( const int &rack_part : racks ) {
            parts[rack_part].set_flag( vp_flag::carrying_flag );
            parts[rack_part].set_flag( vp_flag::tracked_flag );
        }
        //~ %s is the vehicle being loaded onto the bicycle rack
        add_msg( m_bad, _( "You can't unload the %s from the bike rack." ), new_vehicle->name );
        return false;
    }
}

bool vehicle::find_and_split_vehicles( map &here, std::set<int> exclude )
{
    std::vector<int> valid_parts = all_parts_at_location( vpart_location_structure );
    std::set<int> checked_parts = std::move( exclude );

    std::vector<std::vector <int>> all_vehicles;

    for( size_t cnt = 0; cnt < 6; cnt++ ) {
        int test_part = -1;
        for( const int &p : valid_parts ) {
            if( parts[p].removed ) {
                continue;
            }
            if( checked_parts.find( p ) == checked_parts.end() ) {
                test_part = p;
                break;
            }
        }
        if( test_part == -1 || static_cast<size_t>( test_part ) > parts.size() ) {
            break;
        }

        std::queue<std::pair<int, std::vector<int>>> search_queue;

        const auto push_neighbor = [&]( int p, const std::vector<int> &with_p ) {
            std::pair<int, std::vector<int>> data( p, with_p );
            search_queue.push( data );
        };
        auto pop_neighbor = [&]() {
            std::pair<int, std::vector<int>> result = search_queue.front();
            search_queue.pop();
            return result;
        };

        std::vector<int> veh_parts;
        std::set<tripoint_rel_ms> queued_mounts;
        queued_mounts.insert( parts[test_part].mount_pos3() );
        push_neighbor( test_part, parts_at_relative( parts[test_part].mount_pos3(), true ) );
        while( !search_queue.empty() ) {
            std::pair<int, std::vector<int>> test_set = pop_neighbor();
            test_part = test_set.first;
            if( checked_parts.find( test_part ) != checked_parts.end() ) {
                continue;
            }
            for( const int &p : test_set.second ) {
                veh_parts.push_back( p );
            }
            checked_parts.insert( test_part );
            if( is_subtile() ) {
                for( int p = 0; p < static_cast<int>( parts.size() ); ++p ) {
                    const vehicle_part &vp_neighbor = parts[p];
                    if( vp_neighbor.removed || vp_neighbor.is_fake ||
                        vp_neighbor.has_flag( vp_flag::carried_flag ) ||
                        vp_neighbor.info().location != vpart_location_structure ||
                        checked_parts.count( p ) != 0 ) {
                        continue;
                    }
                    const tripoint_rel_ms dp = vp_neighbor.mount_pos3();
                    if( queued_mounts.count( dp ) != 0 ||
                        !sub_footprints_touch( parts[test_part], vp_neighbor ) ) {
                        continue;
                    }
                    queued_mounts.insert( dp );
                    push_neighbor( p, parts_at_relative( dp, true ) );
                }
            } else {
                for( const tripoint &offset : vehicle_structure_neighbors ) {
                    const tripoint_rel_ms dp = parts[test_part].mount_pos3() + offset;
                    std::vector<int> all_neighbor_parts = parts_at_relative( dp, true );
                    int neighbor_struct_part = -1;
                    for( const int p : all_neighbor_parts ) {
                        const vehicle_part &vp_neighbor = parts[p];
                        if( vp_neighbor.removed ) {
                            continue;
                        }
                        if( vp_neighbor.info().location == vpart_location_structure ) {
                            neighbor_struct_part = p;
                            break;
                        }
                    }
                    if( neighbor_struct_part != -1 ) {
                        push_neighbor( neighbor_struct_part, all_neighbor_parts );
                    }
                }
            }
        }
        // don't include the first vehicle's worth of parts
        if( cnt > 0 ) {
            all_vehicles.push_back( veh_parts );
        }
    }

    if( !all_vehicles.empty() ) {
        const std::vector<vehicle *> null_vehicles( all_vehicles.size(), nullptr );
        const std::vector<std::vector<point_rel_ms>> null_mounts( all_vehicles.size(),
                std::vector<point_rel_ms>() );
        std::vector<vehicle *> mark_wreckage { this };
        if( split_vehicles( here, all_vehicles, null_vehicles, null_mounts, &mark_wreckage ) ) {
            for( vehicle *veh : mark_wreckage ) {
                if( !veh->has_tag( flag_APPLIANCE ) ) { // Appliances don't turn into wrecks when split
                    veh->add_tag( "wreckage" ); // wreckages don't get fake parts added
                }
            }
            shift_parts( here, point_rel_ms::zero ); // update the active cache
            return true;
        }
    }
    return false;
}

void vehicle::relocate_passengers( const std::vector<Character *> &passengers ) const
{
    const auto boardables = get_avail_parts( "BOARDABLE" );
    for( Character *passenger : passengers ) {
        for( const vpart_reference &vp : boardables ) {
            if( vp.part().passenger_id == passenger->getID() ) {
                passenger->setpos( vp.pos_abs() );
            }
        }
    }
}

bool vehicle::split_vehicles( map &here,
                              const std::vector<std::vector <int>> &new_vehs,
                              const std::vector<vehicle *> &new_vehicles,
                              const std::vector<std::vector<point_rel_ms>> &new_mounts,
                              std::vector<vehicle *> *added_vehicles )
{
    bool did_split = false;
    bool from_powergrid = is_powergrid();
    size_t i = 0;
    for( i = 0; i < new_vehs.size(); i ++ ) {
        std::vector<int> split_parts = new_vehs[ i ];
        if( split_parts.empty() ) {
            continue;
        }
        const std::vector<point_rel_ms> &split_mounts = new_mounts[ i ];
        did_split = true;

        vehicle *new_vehicle = nullptr;
        if( i < new_vehicles.size() ) {
            new_vehicle = new_vehicles[ i ];
        }
        int split_part0 = split_parts.front();
        int deck_origin = 0;
        tripoint_bub_ms new_v_pos3;
        point_rel_ms mnt_offset;

        // if one part is an appliance it means we're dealing with a power grid
        bool is_appliance = parts[split_part0].info().has_flag( flag_APPLIANCE );
        bool is_wiring = parts[split_part0].info().base_item == itype_wall_wiring;

        decltype( labels ) new_labels;
        decltype( loot_zones ) new_zones;
        if( new_vehicle == nullptr ) {
            // make sure the split_part0 is a legal 0,0 part
            if( split_parts.size() > 1 ) {
                for( int sp : split_parts ) {
                    const vpart_info &vpi_split = parts[sp].info();
                    if( vpi_split.location == vpart_location_structure && !vpi_split.has_flag( "PROTRUSION" ) ) {
                        split_part0 = sp;
                        break;
                    }
                }
            }
            for( int sp : split_parts ) {
                if( parts[sp].mount_level < parts[split_part0].mount_level &&
                    parts[sp].info().location == vpart_location_structure ) {
                    split_part0 = sp;
                }
            }
            deck_origin = parts[split_part0].mount_level;
            new_v_pos3 = bub_part_pos( here, parts[ split_part0 ] );
            mnt_offset = parts[ split_part0 ].mount;
            new_vehicle = here.add_vehicle( vehicle_prototype_none, new_v_pos3, face.dir() );
            if( new_vehicle == nullptr ) {
                // the split part was out of the map bounds.
                continue;
            }
            if( added_vehicles != nullptr ) {
                added_vehicles->emplace_back( new_vehicle );
            }
            // If we've split a power grid down to one part, rename it from "power grid" to its part name.
            new_vehicle->name = from_powergrid && split_parts.size() == 1 ?
                                parts[ split_part0 ].info().name() : name;
            new_vehicle->owner = owner;
            new_vehicle->old_owner = old_owner;
            new_vehicle->move = move;
            new_vehicle->turn_dir = turn_dir;
            new_vehicle->velocity = velocity;
            new_vehicle->vertical_velocity = vertical_velocity;
            new_vehicle->cruise_velocity = cruise_velocity;
            new_vehicle->engine_on = engine_on;
            new_vehicle->tracking_on = tracking_on;
            new_vehicle->camera_on = camera_on;

            // If we were splitting appliances the resulting vehicles are still appliances
            if( is_appliance ) {
                new_vehicle->add_tag( flag_APPLIANCE );
            }
            if( is_wiring ) {
                new_vehicle->add_tag( flag_WIRING );
            }
        }

        std::vector<Character *> passengers;
        for( size_t new_part = 0; new_part < split_parts.size(); new_part++ ) {
            const int mov_part = split_parts[ new_part ];
            vehicle_part &vp_mov = part( mov_part );
            const vpart_info &vpi_mov = vp_mov.info();
            point_rel_ms cur_mount = vp_mov.mount;
            point_rel_ms new_mount = cur_mount;
            if( !split_mounts.empty() ) {
                new_mount = split_mounts[ new_part ];
            } else {
                new_mount -= mnt_offset;
            }

            Character *passenger = nullptr;
            // Unboard any entities standing on any transferred part
            if( vpi_mov.has_flag( VPFLAG_BOARDABLE ) || vp_mov.has_flag( vp_flag::passenger_flag ) ) {
                passenger = get_passenger( mov_part );
                if( passenger ) {
                    passengers.push_back( passenger );
                }
            }
            // if this part is a towing part, transfer the tow_data to the new vehicle.
            if( vpi_mov.has_flag( "TOW_CABLE" ) ) {
                if( is_towed() ) {
                    tow_data.get_towed_by()->tow_data.set_towing( tow_data.get_towed_by(), new_vehicle );
                    tow_data.clear_towing();
                } else if( is_towing() ) {
                    tow_data.get_towed()->tow_data.set_towing( new_vehicle, tow_data.get_towed() );
                    tow_data.clear_towing();
                }
            }
            // transfer the vehicle_part to the new vehicle
            new_vehicle->parts.emplace_back( vp_mov );
            vehicle_part &transferred = new_vehicle->parts.back();
            transferred.mount = new_mount;
            transferred.mount_level -= deck_origin;
            transferred.precalc[0].z() = abs_part_pos( mov_part ).z() - new_vehicle->pos_abs().z();
            transferred.precalc[1].z() = transferred.precalc[0].z();

            // remove labels associated with the mov_part
            const auto iter = labels.find( label( vp_mov.mount_pos3() ) );
            if( iter != labels.end() ) {
                std::string label_str = iter->text;
                labels.erase( iter );
                new_labels.insert( label( transferred.mount_pos3(), label_str ) );
            }
            // Prepare the zones to be moved to the new vehicle
            const auto zones_on_point = loot_zones.equal_range( vp_mov.mount_pos3() );
            for( auto lz_iter = zones_on_point.first; lz_iter != zones_on_point.second; ++lz_iter ) {
                zone_data zone = lz_iter->second;
                zone.set_vehicle_owner( *this );
                new_zones.emplace( transferred.mount_pos3(), zone );
            }

            // Erasing on the key removes all the zones from the point at once
            loot_zones.erase( vp_mov.mount_pos3() );

            // The zone manager will be updated when we next interact with it through get_vehicle_zones
            zones_dirty = true;

            // remove the passenger from the old vehicle
            if( passenger ) {
                vp_mov.remove_flag( vp_flag::passenger_flag );
                vp_mov.passenger_id = character_id();
            }
            // indicate the part needs to be removed from the old vehicle
            vp_mov.removed = true;
        }

        // We want to create the vehicle zones after we've setup the parts
        // because we need only to move the zone once per mount, not per part. If we move per
        // part, we will end up with duplicates of the zone per part on the same mount
        for( auto &zone : new_zones ) {
            zone_manager::get_manager().create_vehicle_loot_zone( *new_vehicle, zone.first, zone.second,
                    &here );
        }

        // create_vehicle_loot_zone marks the vehicle as not dirty but since we got these zones
        // in an unknown state from the previous vehicle, we need to let the cache rebuild next
        // time we interact with them
        new_vehicle->zones_dirty = true;

        here.dirty_vehicle_list.insert( new_vehicle );
        here.set_transparency_cache_dirty( sm_pos.z() );
        here.set_seen_cache_dirty( tripoint_bub_ms::zero );
        if( !new_labels.empty() ) {
            new_vehicle->labels = new_labels;
        }

        if( split_mounts.empty() ) {
            new_vehicle->refresh( );
        } else {
            // include refresh
            new_vehicle->shift_parts( here, - mnt_offset );
        }

        // update the precalc points
        new_vehicle->precalc_mounts( 0, new_vehicle->turn_dir, point_rel_ms::zero );
        new_vehicle->precalc_mounts( 1, new_vehicle->skidding ?
                                     new_vehicle->turn_dir : new_vehicle->face.dir(),
                                     new_vehicle->pivot_point( here ) );
        if( !passengers.empty() ) {
            new_vehicle->relocate_passengers( passengers );
        }
    }
    return did_split;
}

item_location vehicle::part_base( int p )
{
    return item_location( vehicle_cursor( *this, p ), &parts[ p ].base );
}

item_group::ItemList vehicle_part::pieces_for_broken_part() const
{
    const item_group_id &group = info().breaks_into_group;
    // TODO: make it optional? Or use id of empty item group?
    if( group.is_empty() ) {
        return {};
    }

    return item_group::items_from( group, calendar::turn );
}

std::vector<int> vehicle::parts_at_relative( const tripoint_rel_ms &dp, const bool use_cache,
        bool include_fake ) const
{
    std::vector<int> res;
    if( !use_cache ) {
        if( include_fake ) {
            for( const vpart_reference &vp : get_all_parts_with_fakes() ) {
                if( vp.mount_pos3() == dp && !vp.part().removed ) {
                    res.push_back( static_cast<int>( vp.part_index() ) );
                }
            }
        } else {
            for( const vpart_reference &vp : get_all_parts() ) {
                if( vp.mount_pos3() == dp && !vp.part().removed ) {
                    res.push_back( static_cast<int>( vp.part_index() ) );
                }
            }
        }
    } else {
        const auto &iter = relative_parts.find( dp.xy() );
        if( iter != relative_parts.end() ) {
            for( const int vp : iter->second ) {
                if( parts[vp].mount_level == dp.z() &&
                    ( include_fake || !parts[vp].is_fake ) ) {
                    res.push_back( vp );
                }
            }
        }
    }
    return res;
}

std::optional<vpart_reference> vpart_position::obstacle_at_part() const
{
    ::vehicle &veh = this->vehicle();
    const std::vector<int> candidates = veh.is_subtile()
                                        ? veh.parts_at_world_tile( veh.part( part_index() ).precalc[0] )
                                        : veh.parts_at_relative( mount_pos3(), false );
    bool has_boardable = false;
    for( const int idx : candidates ) {
        const vehicle_part &vp = veh.part( idx );
        if( vp.removed || vp.is_broken() ) {
            continue;
        }
        if( vp.info().has_flag( VPFLAG_BOARDABLE ) || veh.can_stand_on_part( idx ) ) {
            has_boardable = true;
        }
        if( !vp.info().has_flag( VPFLAG_CARGO_PASSABLE_BY_STORED ) ) {
            continue;
        }
        if( !vp.info().cargo_passable_size ) {
            continue;
        }
        const units::volume thr = *vp.info().cargo_passable_size;
        if( thr >= vp.info().size ) {
            continue;
        }
        const vpart_reference ref( veh, idx );
        if( ref.items().stored_volume() > thr ) {
            return ref;
        }
    }

    if( veh.is_subtile() ) {
        // On a 0.125-tile vehicle, thin perimeter doors/boards/windows/shells alongside a
        // seat, aisle or bare frame act as directional edge boundaries (checked in walk_move),
        // rather than making the interior cabin tile itself impassable.
        int fallback_obstacle = -1;
        for( const int idx : candidates ) {
            const vehicle_part &vp = veh.part( idx );
            if( vp.removed || vp.is_broken() || !vp.info().has_flag( VPFLAG_OBSTACLE ) ) {
                continue;
            }
            if( vp.info().has_flag( VPFLAG_OPENABLE ) ) {
                if( !vp.info().has_flag( "ENGINE_HOOD" ) && vp.open ) {
                    continue;
                }
                if( !vp.info().has_flag( "CABIN_WINDOW" ) ) {
                    fallback_obstacle = idx;
                    break;
                }
            }
            const point esz = veh.effective_sub_size( vp );
            const bool thin_edge = esz.x <= 2 || esz.y <= 2;
            if( has_boardable && ( thin_edge || vp.info().has_flag( VPFLAG_SHELL ) ) ) {
                continue;
            }
            fallback_obstacle = idx;
            break;
        }
        if( fallback_obstacle >= 0 ) {
            return vpart_reference( veh, fallback_obstacle );
        }
        return std::nullopt;
    }

    std::optional<vpart_reference> part = part_with_feature( VPFLAG_OBSTACLE, true, true );
    if( !part ) {
        return std::nullopt; // No obstacle here
    }

    if( part->has_feature( VPFLAG_OPENABLE ) && part->part().open ) {
        return std::nullopt; // Open door here
    }

    return part;
}

std::optional<vpart_reference> vpart_position::standing_part() const
{
    ::vehicle &veh = vehicle();
    if( !veh.is_subtile() ) {
        return part_with_feature( VPFLAG_BOARDABLE, true );
    }
    int frame = -1;
    for( const int idx : veh.parts_at_world_tile( veh.part( part_index() ).precalc[0] ) ) {
        if( !veh.can_stand_on_part( idx ) ) {
            continue;
        }
        if( veh.part( idx ).info().has_flag( VPFLAG_BOARDABLE ) ) {
            return vpart_reference( veh, idx );
        }
        if( frame < 0 ) {
            frame = idx;
        }
    }
    return frame >= 0 ? std::make_optional( vpart_reference( veh, frame ) ) : std::nullopt;
}

int vpart_position::get_movecost() const
{

    if( obstacle_at_part() ) {
        return 0;
    } else if( part_with_feature( VPFLAG_AISLE, true ) ) {
        return 2;
    } else {
        return 8;
    }
}

bool vpart_position::can_climb_through_window() const
{
    if( vehicle().is_moving() || vehicle().vertical_velocity != 0 ) {
        return false;
    }
    const auto window = part_with_feature( "CABIN_WINDOW", false, true );
    const auto obstacle = obstacle_at_part();
    return window && ( window->part().open || window->part().is_broken() ) &&
           obstacle && obstacle->has_feature( VPFLAG_OPENABLE );
}

std::optional<vpart_reference> vpart_position::part_displayed() const
{
    const int part_id = vehicle().is_subtile()
                        ? vehicle().part_displayed_at_world_tile( vehicle().part( part_index() ).precalc[0], true )
                        : vehicle().part_displayed_at( mount_pos3(), true );
    if( part_id == -1 ) {
        return std::nullopt;
    }
    return vpart_reference( vehicle(), part_id );
}

std::optional<vpart_reference> vpart_position::part_with_tool( map &here,
        const itype_id &tool_type ) const
{
    const std::vector<int> candidates = vehicle().is_subtile()
                                        ? vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] )
                                        : vehicle().parts_at_relative( mount_pos3(), false );
    for( const int idx : candidates ) {
        const vpart_reference vp( vehicle(), idx );
        if( vp.part().is_broken() ) {
            continue;
        }
        const std::map<item, int> tools = vehicle().prepare_tools( here, vp.part() );
        if( std::find_if( tools.begin(), tools.end(),
        [&tool_type]( const std::pair<const item, int> &pair ) {
        return pair.first.typeId() == tool_type;
        } ) != tools.end() ) {
            return vp;
        }
    }
    return std::optional<vpart_reference>();
}

std::optional<vpart_reference> vpart_position::part_with_unreserved_tool( map &here,
        const itype_id &tool_type ) const
{
    const std::vector<int> candidates = vehicle().is_subtile()
                                        ? vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] )
                                        : vehicle().parts_at_relative( mount_pos3(), false );
    for( const int idx : candidates ) {
        const vpart_reference vp( vehicle(), idx );
        if( vp.part().is_broken() ||
            get_craft_reservations().vehicle_part_reserved(
                vp.part().get_base().uid().get_value() ) ) {
            continue;
        }
        const std::map<item, int> tools = vehicle().prepare_tools( here, vp.part() );
        if( std::find_if( tools.begin(), tools.end(),
        [&tool_type]( const std::pair<const item, int> &pair ) {
        return pair.first.typeId() == tool_type;
        } ) != tools.end() ) {
            return vp;
        }
    }
    return std::optional<vpart_reference>();
}

std::vector<vpart_tool_source> vpart_position::get_tools_with_sources( map &here ) const
{
    std::vector<vpart_tool_source> res;
    const std::vector<int> candidates = vehicle().is_subtile()
                                        ? vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] )
                                        : vehicle().parts_at_relative( mount_pos3(), false );
    for( const int part_idx : candidates ) {
        const vehicle_part &vp = this->vehicle().part( part_idx );
        if( vp.is_broken() ) {
            continue;
        }
        for( const auto &[tool_item, hk] : this->vehicle().prepare_tools( here, vp ) ) {
            res.push_back( { tool_item, hk, part_idx, vp.get_base().uid().get_value() } );
        }
    }
    return res;
}

std::map<item, int> vpart_position::get_tools( map &here ) const
{
    std::map<item, int> res;
    const std::vector<int> candidates = vehicle().is_subtile()
                                        ? vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] )
                                        : vehicle().parts_at_relative( mount_pos3(), false );
    for( const int part_idx : candidates ) {
        const vehicle_part &vp = this->vehicle().part( part_idx );
        if( vp.is_broken() ) {
            continue;
        }
        for( const auto &[tool_item, hk] : this->vehicle().prepare_tools( here, vp ) ) {
            res[tool_item] = hk;
        }
    }
    return res;
}

std::optional<vpart_reference> vpart_position::cargo() const
{
    const std::vector<vpart_reference> parts = cargo_parts( true, true );
    if( parts.empty() ) {
        return std::nullopt;
    }
    return parts.front();
}

std::vector<vpart_reference> vpart_position::cargo_parts( const bool include_cleaner,
        const bool allow_open_door_forward ) const
{
    std::vector<vpart_reference> res;
    ::vehicle &veh = this->vehicle();
    if( veh.is_subtile() ) {
        for( const int idx : veh.cargo_parts_at_world_tile( veh.part( part_index() ).precalc[0],
                include_cleaner, allow_open_door_forward ) ) {
            res.emplace_back( veh, idx );
        }
        return res;
    }
    std::vector<int> indices;
    const int direct = veh.part_with_feature( part_index(), VPFLAG_CARGO, true, false );
    if( direct >= 0 ) {
        indices.push_back( direct );
    }
    for( const int idx : veh.parts_at_relative( mount_pos3(), true, false ) ) {
        const vehicle_part &vp = veh.part( idx );
        if( vp.removed || vp.is_fake || vp.is_broken() || !vp.info().has_flag( VPFLAG_CARGO ) ) {
            continue;
        }
        if( std::find( indices.begin(), indices.end(), idx ) == indices.end() ) {
            indices.push_back( idx );
        }
    }
    for( const int idx : indices ) {
        if( include_cleaner || !veh.part( idx ).is_cleaner_on() ) {
            res.emplace_back( veh, idx );
        }
    }
    return res;
}

std::optional<vpart_reference> vpart_position::part_with_feature( const std::string &f,
        bool unbroken, bool include_fake ) const
{
    int i = vehicle().part_with_feature( mount_pos3(), f, unbroken, include_fake );
    if( i < 0 && vehicle().is_subtile() ) {
        for( const int idx : vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] ) ) {
            const vehicle_part &vp = vehicle().part( idx );
            if( vp.removed || ( !include_fake && vp.is_fake ) ) {
                continue;
            }
            if( vp.info().has_flag( f ) && !( unbroken && vp.is_broken() ) ) {
                i = idx;
                break;
            }
        }
    }
    if( i < 0 ) {
        return std::nullopt;
    }
    return vpart_reference( vehicle(), i );
}

std::optional<vpart_reference> vpart_position::part_with_feature( const vpart_bitflags f,
        bool unbroken, bool include_fake ) const
{
    int i = vehicle().part_with_feature( part_index(), f, unbroken, include_fake );
    if( i < 0 && vehicle().is_subtile() ) {
        for( const int idx : vehicle().parts_at_world_tile( vehicle().part( part_index() ).precalc[0] ) ) {
            const vehicle_part &vp = vehicle().part( idx );
            if( vp.removed || ( !include_fake && vp.is_fake ) ) {
                continue;
            }
            if( vp.info().has_flag( f ) && !( unbroken && vp.is_broken() ) ) {
                i = idx;
                break;
            }
        }
    }
    if( i < 0 ) {
        return std::nullopt;
    }
    return vpart_reference( vehicle(), i );
}

template<typename Flag>
static std::optional<vpart_reference> find_avail_world_part(
    const vpart_position &pos, const Flag &f )
{
    vehicle &veh = pos.vehicle();
    if( !veh.is_subtile() ) {
        return std::nullopt;
    }
    for( const int idx : veh.parts_at_world_tile( veh.part( pos.part_index() ).precalc[0] ) ) {
        const vehicle_part &vp = veh.part( idx );
        if( vp.removed || vp.is_fake || vp.is_broken() ) {
            continue;
        }
        if( vp.info().has_flag( f ) && vp.is_available() ) {
            return vpart_reference( veh, idx );
        }
    }
    return std::nullopt;
}

std::optional<vpart_reference> vpart_position::avail_part_with_feature(
    const std::string &f ) const
{
    const std::optional<vpart_reference> found = part_with_feature( f, true, false );
    if( found && found->part().is_available() ) {
        return found;
    }
    return find_avail_world_part( *this, f );
}

std::optional<vpart_reference> vpart_position::avail_part_with_feature( vpart_bitflags f ) const
{
    const std::optional<vpart_reference> found = part_with_feature( f, true, false );
    if( found && found->part().is_available() ) {
        return found;
    }
    return find_avail_world_part( *this, f );
}

std::optional<vpart_reference> optional_vpart_position::part_with_feature( const std::string &f,
        const bool unbroken ) const
{
    return has_value() ? value().part_with_feature( f, unbroken ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::part_with_feature( const vpart_bitflags f,
        const bool unbroken ) const
{
    return has_value() ? value().part_with_feature( f, unbroken ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::cargo() const
{
    return has_value() ? value().cargo() : std::nullopt;
}

std::vector<vpart_reference> optional_vpart_position::cargo_parts( const bool include_cleaner,
        const bool allow_open_door_forward ) const
{
    return has_value()
           ? value().cargo_parts( include_cleaner, allow_open_door_forward )
           : std::vector<vpart_reference>();
}

std::optional<vpart_reference> optional_vpart_position::avail_part_with_feature(
    const std::string &f ) const
{
    return has_value() ? value().avail_part_with_feature( f ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::avail_part_with_feature(
    vpart_bitflags f ) const
{
    return has_value() ? value().avail_part_with_feature( f ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::obstacle_at_part() const
{
    return has_value() ? value().obstacle_at_part() : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::standing_part() const
{
    return has_value() ? value().standing_part() : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::part_displayed() const
{
    return has_value() ? value().part_displayed() : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::part_with_tool(
    map &here, const itype_id &tool_type ) const
{
    return has_value() ? value().part_with_tool( here, tool_type ) : std::nullopt;
}

std::optional<vpart_reference> optional_vpart_position::part_with_unreserved_tool(
    map &here, const itype_id &tool_type ) const
{
    return has_value() ? value().part_with_unreserved_tool( here, tool_type ) : std::nullopt;
}

std::vector<std::string> optional_vpart_position::extended_description() const
{
    std::vector<std::string> ret;
    if( !has_value() ) {
        return ret;
    }

    vehicle &v = value().vehicle();
    if( get_option<bool>( "SHOW_OVERMAP_MOD_SOURCE" ) && v.type.is_valid() &&
        !v.type->src.empty() ) {
        ret.emplace_back( get_origin( v.type->src ) );
        ret.emplace_back( "--" );
    }

    ret.emplace_back( string_format( _( "%s (%s)" ), v.name, v.owner->get_name() ) );
    if( v.is_subtile() ) {
        ret.emplace_back( string_format( _( "%.2fm x %.2fm | Cd %.2f | Hardness %d" ),
                                         v.metric_length(), v.metric_width(),
                                         v.aerodynamic_cd(), v.average_hardness() ) );
    }
    ret.emplace_back( "--" );

    const std::vector<int> listed = v.is_subtile()
                                    ? v.parts_at_world_tile( v.part( value().part_index() ).precalc[0] )
                                    : v.parts_at_relative( value().mount_pos3(), true );
    for( int idx : listed ) {
        ret.emplace_back( v.part( idx ).name() );
    }

    return ret;
}

int vehicle::part_with_feature( int part, vpart_bitflags flag, bool unbroken,
                                bool include_fake ) const
{
    if( part < 0 ) {
        return -1;
    }

    const vehicle_part &vp = this->part( part );
    if( vp.info().has_flag( flag ) && !( unbroken && vp.is_broken() ) ) {
        return part;
    }
    for( const int p : parts_at_relative( vp.mount_pos3(), /* use_cache = */ true, include_fake ) ) {
        const vehicle_part &vp_here = this->part( p );
        if( vp_here.info().has_flag( flag ) && !( unbroken && vp_here.is_broken() ) ) {
            return p;
        }
    }
    return -1;
}

int vehicle::part_with_feature( const tripoint_rel_ms &pt, vpart_bitflags f, bool unbroken,
                                bool include_fake ) const
{
    for( const int p : parts_at_relative( pt, /* use_cache = */ true, include_fake ) ) {
        const vehicle_part &vp_here = this->part( p );
        if( vp_here.info().has_flag( f ) && !( unbroken && vp_here.is_broken() ) ) {
            return p;
        }
    }
    return -1;
}

int vehicle::part_with_feature( const tripoint_rel_ms &pt, const std::string &flag, bool unbroken,
                                bool include_fake ) const
{
    for( const int p : parts_at_relative( pt, /* use_cache = */ false, include_fake ) ) {
        const vehicle_part &vp_here = this->part( p );
        if( vp_here.info().has_flag( flag ) && !( unbroken && vp_here.is_broken() ) ) {
            return p;
        }
    }
    return -1;
}

int vehicle::avail_part_with_feature( int part, vpart_bitflags flag ) const
{
    const int part_a = part_with_feature( part, flag, true );
    if( ( part_a >= 0 ) && this->part( part_a ).is_available() ) {
        return part_a;
    }
    return -1;
}

int vehicle::avail_part_with_feature( const tripoint_rel_ms &pt, const std::string &flag ) const
{
    const int part_a = part_with_feature( pt, flag, true );
    if( ( part_a >= 0 ) && this->part( part_a ).is_available() ) {
        return part_a;
    }
    return -1;
}

int vehicle::avail_linkable_part( const tripoint_rel_ms &pt, bool to_ports ) const
{
    const std::string link_flag = to_ports ? "CABLE_PORTS" : "BATTERY";
    for( const int p : parts_at_relative( pt, /* use_cache = */ false ) ) {
        const vehicle_part &vp_here = this->part( p );
        const vpart_info &info = vp_here.info();
        if( !vp_here.is_broken() && !info.has_flag( "NO_POWER_CONNECTION" ) &&
            ( info.has_flag( "APPLIANCE" ) || info.has_flag( link_flag ) ) ) {
            return p;
        }
    }
    return -1;
}

bool vehicle::has_part( const std::string &flag, bool enabled ) const
{
    for( const vpart_reference &vpr : get_all_parts() ) {
        if( !vpr.part().removed && ( !enabled || vpr.part().enabled ) && !vpr.part().is_broken() &&
            vpr.part().info().has_flag( flag ) ) {
            return true;
        }
    }
    return false;
}

tiny_bitset vehicle::has_parts( const std::vector<std::string> &flags, bool enabled ) const
{
    tiny_bitset ret = tiny_bitset( flags.size() );
    for( const vpart_reference &vpr : get_all_parts() ) {
        vehicle_part &part = vpr.part();
        if( !part.removed && ( !enabled || part.enabled ) && !part.is_broken() ) {
            // Check whether the part has any of the flags we are looking for
            for( size_t i = 0; i < flags.size(); i++ ) {
                const std::string &flag = flags[i];
                if( part.info().has_flag( flag ) ) {
                    ret.set( i );
                }
            }
            // Exit early if we have found parts matching each flag.
            if( ret.all() ) {
                return ret;
            }
        }
    }
    return ret;
}

bool vehicle::has_part( map *here, const tripoint_bub_ms &pos, const std::string &flag,
                        bool enabled ) const
{
    return vehicle::has_part( here->get_abs( pos ), flag, enabled );
}

bool vehicle::has_part( const tripoint_abs_ms &pos, const std::string &flag, bool enabled ) const
{
    const tripoint_rel_ms relative_pos = pos - pos_abs();

    for( const vpart_reference &vpr : get_all_parts() ) {
        if( vpr.part().precalc[0] != relative_pos ) {
            continue;
        }
        if( !vpr.part().removed && ( !enabled || vpr.part().enabled ) && !vpr.part().is_broken() &&
            vpr.part().info().has_flag( flag ) ) {
            return true;
        }
    }
    return false;
}

// NOLINTNEXTLINE(readability-make-member-function-const)
std::vector<vehicle_part *> vehicle::get_parts_at( map *here, const tripoint_bub_ms &pos,
        const std::string &flag,
        const part_status_flag condition )
{
    return vehicle::get_parts_at( here->get_abs( pos ), flag, condition );
}

// NOLINTNEXTLINE(readability-make-member-function-const)
std::vector<vehicle_part *> vehicle::get_parts_at( const tripoint_abs_ms &pos,
        const std::string &flag,
        const part_status_flag condition )
{
    // TODO: provide access to fake parts via argument ?
    const tripoint_rel_ms relative_pos = pos - pos_abs();
    std::vector<vehicle_part *> res;
    for( const vpart_reference &vpr : get_all_parts() ) {
        if( vpr.part().precalc[0] != relative_pos ) {
            continue;
        }
        if( !vpr.part().removed &&
            ( flag.empty() || vpr.part().info().has_flag( flag ) ) &&
            ( !( condition & part_status_flag::enabled ) || vpr.part().enabled ) &&
            ( !( condition & part_status_flag::working ) || !vpr.part().is_broken() ) ) {
            res.push_back( &vpr.part() );
        }
    }
    return res;
}

std::optional<std::string> vpart_position::get_label() const
{
    const auto it = vehicle().labels.find( label( mount_pos3() ) );
    if( it == vehicle().labels.end() ) {
        return std::nullopt;
    }
    if( it->text.empty() ) {
        // legacy support TODO: change labels into a map and keep track of deleted labels
        return std::nullopt;
    }
    return it->text;
}

void vpart_position::set_label( const std::string &text ) const
{
    std::set<label> &labels = vehicle().labels;
    const auto it = labels.find( label( mount_pos3() ) );
    // TODO: empty text should remove the label instead of just storing an empty string, see get_label
    if( it == labels.end() ) {
        labels.insert( label( mount_pos3(), text ) );
    } else {
        // labels should really be a map
        labels.insert( labels.erase( it ), label( mount_pos3(), text ) );
    }
}

int vehicle::next_part_to_close( int p, bool outside, bool include_hood ) const
{
    const std::vector<int> parts_here = is_subtile()
                                        ? parts_at_world_tile( parts[p].precalc[0] )
                                        : parts_at_relative( parts[p].mount_pos3(), true, true );

    // We want reverse, since we close the innermost thing first (door), and then the outermost thing (curtains)
    for( std::vector<int>::const_reverse_iterator part_it = parts_here.rbegin();
         part_it != parts_here.rend();
         ++part_it ) {
        const vehicle_part &vp = part( *part_it );
        const vpart_info &vpi = vp.info();
        if( vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) &&
            ( include_hood || !vpi.has_flag( "ENGINE_HOOD" ) ) &&
            vp.is_available() && vp.open == 1
            && ( !outside || !vpi.has_flag( "OPENCLOSE_INSIDE" ) ) ) {
            return *part_it;
        }
    }
    return -1;
}

int vehicle::next_part_to_open( int p, bool outside, bool include_hood ) const
{
    // We want forwards, since we open the outermost thing first (curtains), and then the innermost thing (door)
    const std::vector<int> parts_here = is_subtile()
                                        ? parts_at_world_tile( parts[p].precalc[0] )
                                        : parts_at_relative( parts[p].mount_pos3(), true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &vp = part( elem );
        const vpart_info &vpi = vp.info();
        if( vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) &&
            ( include_hood || !vpi.has_flag( "ENGINE_HOOD" ) ) &&
            vp.is_available() && vp.open == 0 &&
            !( vp.locked && part_has_lock( elem ) ) &&
            ( !outside || !vpi.has_flag( "OPENCLOSE_INSIDE" ) ) ) {
            return elem;
        }
    }
    return -1;
}

bool vehicle::part_has_lock( int p ) const
{
    if( p < 0 || p >= part_count() ) {
        return false;
    }
    if( part_has_electronic_lock( p ) ) {
        return true;
    }
    const std::vector<int> parts_here = is_subtile()
                                        ? parts_at_world_tile( parts[p].precalc[0] )
                                        : parts_at_relative( parts[p].mount_pos3(), true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &vp = parts[elem];
        if( ( vp.info().has_flag( "DOOR_LOCKING" ) || vp.info().has_flag( "DOOR_ELOCKING" ) ) &&
            vp.is_available() ) {
            return true;
        }
    }
    return false;
}

int vehicle::next_part_to_lock( int p, bool outside ) const
{
    if( !part_has_lock( p ) ) {
        return -1;
    }
    const std::vector<int> parts_here = is_subtile()
                                        ? parts_at_world_tile( parts[p].precalc[0] )
                                        : parts_at_relative( parts[p].mount_pos3(), true, true );
    // We want reverse, since we lock the innermost thing first (door), and then the outermost thing
    for( std::vector<int>::const_reverse_iterator part_it = parts_here.rbegin();
         part_it != parts_here.rend();
         ++part_it ) {
        const vehicle_part &vp = part( *part_it );
        if( vp.info().has_flag( "LOCKABLE_DOOR" ) && vp.is_available() &&
            vp.open == 0 && !vp.locked && !outside ) {
            return *part_it;
        }
    }
    return -1;
}

int vehicle::next_part_to_unlock( int p, bool outside ) const
{
    cata_assert( p >= 0 );
    cata_assert( p < part_count() );
    if( !part_has_lock( p ) ) {
        return -1;
    }
    const std::vector<int> parts_here = is_subtile()
                                        ? parts_at_world_tile( parts[p].precalc[0] )
                                        : parts_at_relative( parts[p].mount_pos3(), true, true );
    for( const int elem : parts_here ) {
        const vehicle_part &vp = part( elem );
        if( !vp.info().has_flag( "LOCKABLE_DOOR" ) || !vp.is_available() || !vp.locked ) {
            continue;
        }
        // Electronic locks cannot be mechanically picked or bypassed via broken windows;
        // they require a paired car key fob or an electrohack.
        if( part_has_electronic_lock( elem ) ) {
            continue;
        }
        if( !outside || has_broken_window_for_part( elem ) ) {
            return elem;
        }
    }
    return -1;
}

vehicle_part_with_feature_range<std::string> vehicle::get_avail_parts( std::string feature ) const
{
    return vehicle_part_with_feature_range<std::string>( const_cast<vehicle &>( *this ),
            std::move( feature ),
            static_cast<part_status_flag>( part_status_flag::working |
                                           part_status_flag::available ) );
}

vehicle_part_with_feature_range<vpart_bitflags> vehicle::get_avail_parts(
    const vpart_bitflags feature ) const
{
    return vehicle_part_with_feature_range<vpart_bitflags>( const_cast<vehicle &>( *this ), feature,
            static_cast<part_status_flag>( part_status_flag::working |
                                           part_status_flag::available ) );
}

vehicle_part_with_feature_range<std::string> vehicle::get_parts_including_carried(
    std::string feature ) const
{
    return vehicle_part_with_feature_range<std::string>( const_cast<vehicle &>( *this ),
            std::move( feature ), part_status_flag::working );
}

vehicle_part_with_feature_range<vpart_bitflags> vehicle::get_parts_including_carried(
    const vpart_bitflags feature ) const
{
    return vehicle_part_with_feature_range<vpart_bitflags>( const_cast<vehicle &>( *this ), feature,
            part_status_flag::working );
}

vehicle_part_with_feature_range<std::string> vehicle::get_any_parts( std::string feature ) const
{
    return vehicle_part_with_feature_range<std::string>( const_cast<vehicle &>( *this ),
            std::move( feature ), part_status_flag::any );
}

vehicle_part_with_feature_range<vpart_bitflags> vehicle::get_any_parts(
    const vpart_bitflags feature ) const
{
    return vehicle_part_with_feature_range<vpart_bitflags>( const_cast<vehicle &>( *this ), feature,
            part_status_flag::any );
}

vehicle_part_with_feature_range<std::string> vehicle::get_enabled_parts(
    std::string feature ) const
{
    return vehicle_part_with_feature_range<std::string>( const_cast<vehicle &>( *this ),
            std::move( feature ),
            static_cast<part_status_flag>( part_status_flag::enabled |
                                           part_status_flag::working |
                                           part_status_flag::available ) );
}

vehicle_part_with_feature_range<vpart_bitflags> vehicle::get_enabled_parts(
    const vpart_bitflags feature ) const
{
    return vehicle_part_with_feature_range<vpart_bitflags>( const_cast<vehicle &>( *this ), feature,
            static_cast<part_status_flag>( part_status_flag::enabled |
                                           part_status_flag::working |
                                           part_status_flag::available ) );
}

/**
 * Returns all parts in the vehicle that exist in the given location slot. If
 * the empty string is passed in, returns all parts with no slot.
 * @param location The location slot to get parts for.
 * @return A list of indices to all parts with the specified location.
 */
std::vector<int> vehicle::all_parts_at_location( const vpart_location_id &location ) const
{
    std::vector<int> parts_found;
    vehicle_part_range all_parts = get_all_parts();
    for( const vpart_reference &vpr : all_parts ) {
        if( vpr.info().location == location && !parts[vpr.part_index()].removed ) {
            parts_found.push_back( vpr.part_index() );
        }
    }
    return parts_found;
}

// another NPC probably removed a part in the time it took to walk here and start the activity.
// as the part index was first "chosen" before the NPC started traveling here.
// therefore the part index is now invalid shifted by one or two ( depending on how many other NPCs working on this vehicle )
// so loop over the part indexes in reverse order to get the next one down that matches the part type we wanted to remove
int vehicle::get_next_shifted_index( int original_index, Character &you ) const
{
    int ret_index = original_index;
    bool found_shifted_index = false;
    for( const vpart_reference &vpr : get_all_parts() ) {
        if( you.get_value( "veh_index_type" ).str() == vpr.info().name() ) {
            ret_index = vpr.part_index();
            found_shifted_index = true;
            break;
        }
    }
    if( !found_shifted_index ) {
        // we are probably down to a few parts left, and things get messy here, so an alternative index maybe can't be found
        // if loads of npcs are all removing parts at the same time.
        // if that's the case, just bail out and give up, somebody else is probably doing the job right now anyway.
        return -1;
    } else {
        return ret_index;
    }
}

/**
 * Returns all parts in the vehicle that have the specified flag in their vpinfo and
 * are on the same X-axis or Y-axis as the input part and are contiguous with each other.
 * @param part The part to find adjacent parts to
 * @param flag The flag to match
 * @return A list of lists of indices of all parts sharing the flag and contiguous with the part
 * on the X or Y axis. Returns 0, 1, or 2 lists of indices.
 */
std::vector<std::vector<int>> vehicle::find_lines_of_parts(
                               int part, const std::string &flag, bool only_healthy ) const
{
    const auto possible_parts = only_healthy ? get_avail_parts( flag ) :  get_any_parts( flag );
    std::vector<std::vector<int>> ret_parts;
    if( empty( possible_parts ) ) {
        return ret_parts;
    }

    std::vector<int> x_parts;
    std::vector<int> y_parts;

    // start from the real part, otherwise it fails in certain orientations
    part = get_non_fake_part( part );

    const vehicle_part &vp = parts[part];
    const vpart_id &part_id = vp.info().id;
    const point_rel_ms target = vp.mount;
    if( is_subtile() && vp.info().has_flag( "ENGINE_HOOD" ) ) {
        std::vector<int> panels = { part };
        for( size_t next = 0; next < panels.size(); ++next ) {
            const vehicle_part &panel = parts[panels[next]];
            for( const vpart_reference &candidate : possible_parts ) {
                const int index = static_cast<int>( candidate.part_index() );
                const vehicle_part &other = candidate.part();
                if( other.is_fake || other.mount_level != vp.mount_level ||
                    other.mount.x() != target.x() || !other.info().has_flag( "ENGINE_HOOD" ) ||
                    std::find( panels.begin(), panels.end(), index ) != panels.end() ) {
                    continue;
                }
                // Quarterpanels on six-unit mounting rows leave a one-unit seam.
                if( 2 * std::abs( panel.mount.y() - other.mount.y() ) <=
                    effective_sub_size( panel ).y + effective_sub_size( other ).y + 2 ) {
                    panels.push_back( index );
                }
            }
        }
        return { panels };
    }
    // create vectors of parts on the same X or Y axis
    for( const vpart_reference &vpr : possible_parts ) {
        const vehicle_part &vp_other = vpr.part();
        const vpart_info &vpi_other = vp_other.info();
        if( vp_other.mount_level != vp.mount_level || ( vp_other.is_broken() && only_healthy ) ||
            !vpi_other.has_flag( "MULTISQUARE" ) ||
            vpi_other.id != part_id )  {
            continue;
        }
        if( vp_other.mount.x() == target.x() ) {
            x_parts.push_back( vpr.part_index() );
        }
        if( vp_other.mount.y() == target.y() ) {
            y_parts.push_back( vpr.part_index() );
        }
    }

    if( x_parts.size() > 1 ) {
        std::vector<int> x_ret;
        // sort by Y-axis, since they're all on the same X-axis
        const auto x_sorter = [&]( const int lhs, const int rhs ) {
            return parts[lhs].mount.y() > parts[rhs].mount.y();
        };
        std::sort( x_parts.begin(), x_parts.end(), x_sorter );
        int first_part = 0;
        int prev_y = parts[ x_parts[ 0 ] ].mount.y();
        int i;
        bool found_part = x_parts[ 0 ] == part;
        for( i = 1; static_cast<size_t>( i ) < x_parts.size(); i++ ) {
            // if the Y difference is > 1, there's a break in the run
            if( std::abs( parts[ x_parts[ i ] ].mount.y() - prev_y )  > 1 ) {
                // if we found the part, this is the run we wanted
                if( found_part ) {
                    break;
                }
                first_part = i;
            }
            found_part |= x_parts[ i ] == part;
            prev_y = parts[ x_parts[ i ] ].mount.y();
        }
        for( size_t j = first_part; j < static_cast<size_t>( i ); j++ ) {
            x_ret.push_back( x_parts[ j ] );
        }
        ret_parts.push_back( x_ret );
    }
    if( y_parts.size() > 1 ) {
        std::vector<int> y_ret;
        const auto y_sorter = [&]( const int lhs, const int rhs ) {
            return parts[lhs].mount.x() > parts[rhs].mount.x();
        };
        std::sort( y_parts.begin(), y_parts.end(), y_sorter );
        int first_part = 0;
        int prev_x = parts[ y_parts[ 0 ] ].mount.x();
        int i;
        bool found_part = y_parts[ 0 ] == part;
        for( i = 1; static_cast<size_t>( i ) < y_parts.size(); i++ ) {
            if( std::abs( parts[ y_parts[ i ] ].mount.x() - prev_x )  > 1 ) {
                if( found_part ) {
                    break;
                }
                first_part = i;
            }
            found_part |= y_parts[ i ] == part;
            prev_x = parts[ y_parts[ i ] ].mount.x();
        }
        for( size_t j = first_part; j < static_cast<size_t>( i ); j++ ) {
            y_ret.push_back( y_parts[ j ] );
        }
        ret_parts.push_back( y_ret );
    }
    if( y_parts.size() == 1 && x_parts.size() == 1 ) {
        ret_parts.push_back( x_parts );
    }
    return ret_parts;
}

int vehicle::part_at( const point_rel_ms &dp ) const
{
    for( const vpart_reference &vp : get_all_parts() ) {
        if( vp.part().precalc[0].xy() == dp && !vp.part().removed ) {
            return static_cast<int>( vp.part_index() );
        }
    }
    return -1;
}

int vehicle::index_of_part( const vehicle_part *part, bool include_removed ) const
{
    if( !part || ( !include_removed && part->removed ) ) {
        return -1;
    }
    for( size_t i = 0; i < parts.size(); i++ ) {
        if( &parts[i] == part ) {
            return static_cast<int>( i );
        }
    }
    return -1;
}

/**
 * Returns which part (as an index into the parts list) is the one that will be
 * displayed for the given square. Returns -1 if there are no parts in that
 * square.
 * @param dp The local coordinate.
 * @param below_roof Include parts below roof.
 * @param roof Include roof parts.
 * @return The index of the part that will be displayed.
 */
int vehicle::part_displayed_at( const tripoint_rel_ms &dp, bool include_fake, bool below_roof,
                                bool roof ) const
{
    std::vector<int> parts_in_square = parts_at_relative( dp, true, include_fake );

    if( parts_in_square.empty() ) {
        return -1;
    }

    bool in_vehicle = !roof;

    if( roof ) {
        in_vehicle = is_passenger( get_player_character() );
    }

    int hide_z_at_or_above = in_vehicle ? vpart_location_on_roof->z_order : INT_MAX;

    int top_part = -1;
    int top_z_order = ( below_roof ? 0 : vpart_location_on_roof->z_order ) - 1;
    for( size_t index = 0; index < parts_in_square.size(); index++ ) {
        int test_index = parts_in_square[index];
        const vehicle_part &vp = parts.at( test_index );
        if( !vp.is_real_or_active_fake() || part_hidden_by_hood( test_index ) ) {
            continue;
        }
        int test_z_order = vp.info().location->z_order;
        if( ( top_z_order < test_z_order ) && ( test_z_order < hide_z_at_or_above ) ) {
            top_part = index;
            top_z_order = test_z_order;
        }
    }
    if( top_part < 0 ) {
        return top_part;
    }

    return parts_in_square[top_part];
}

int vehicle::roof_at_part( const int part ) const
{
    for( const int p : parts_at_relative( parts[part].mount_pos3(), true ) ) {
        const vehicle_part &vp = parts[p];
        if( vp.info().location == vpart_location_on_roof || vp.info().has_flag( VPFLAG_ROOF ) ) {
            return p;
        }
    }
    return -1;
}

namespace
{
std::pair<double, double> rotate_mount_exact_m( const int grid_scale, const units::angle &dir,
        const point_rel_ms &pivot, const point_rel_ms &p )
{
    const double inv_scale = 1.0 / std::max( 1, grid_scale );
    const double dx = static_cast<double>( p.x() - pivot.x() ) * inv_scale;
    const double dy = static_cast<double>( p.y() - pivot.y() ) * inv_scale;
    const double c = units::cos( dir );
    const double s = units::sin( dir );
    return { dx *c - dy * s, dx *s + dy * c };
}

int round_tile_coord( const double val )
{
    return val >= 0.0
           ? static_cast<int>( std::floor( val + 0.5 + 1e-7 ) )
           : -static_cast<int>( std::floor( -val + 0.5 + 1e-7 ) );
}

std::pair<double, double> world_dir_to_local( const units::angle &dir,
        const point_rel_ms &world_dir )
{
    const double c = units::cos( dir );
    const double s = units::sin( dir );
    const double wx = static_cast<double>( world_dir.x() );
    const double wy = static_cast<double>( world_dir.y() );
    return { wx *c + wy * s, -wx *s + wy * c };
}
} // namespace

point_rel_ms vehicle::rotate_mount_to_tile( const int grid_scale, const units::angle &dir,
        const point_rel_ms &pivot, const point_rel_ms &p )
{
    const auto [wx, wy] = rotate_mount_exact_m( grid_scale, dir, pivot, p );
    return point_rel_ms( round_tile_coord( wx ), round_tile_coord( wy ) );
}

point vehicle::effective_sub_size( const point_rel_ms &mount, const vpart_info &vpi,
                                   const std::string &variant, int mount_level ) const
{
    point sz = vpi.sub_size;
    if( !is_subtile() || vpi.has_flag( "PROTRUSION" ) ) {
        return sz;
    }
    if( sz.x != sz.y ) {
        const bool has_vert_var =
            string_starts_with( variant, "vertical" ) ||
            variant == "left" || variant == "right" ||
            variant == "wheel_left" || variant == "wheel_right" ||
            variant == "nw_edge" || variant == "ne_edge" ||
            variant == "sw_edge" || variant == "se_edge";
        const bool has_horiz_var =
            variant == "front" || variant == "rear" ||
            variant == "cover_left" || variant == "cover_right" ||
            string_starts_with( variant, "horizontal" );
        if( sz.x < sz.y ) {
            if( has_vert_var ||
                ( !has_horiz_var && std::abs( mount.y() ) > std::abs( mount.x() ) &&
                  std::abs( mount.y() ) >= 6 ) ) {
                std::swap( sz.x, sz.y );
            }
        } else if( sz.x > sz.y && has_horiz_var ) {
            std::swap( sz.x, sz.y );
        }
    }
    if( vpi.location != vpart_location_structure && vpi.has_flag( VPFLAG_OBSTACLE ) &&
        !vpi.has_flag( VPFLAG_BOARDABLE ) ) {
        for( const vehicle_part &svp : parts ) {
            if( svp.removed || svp.is_fake || svp.mount != mount || svp.mount_level != mount_level ||
                svp.info().location != vpart_location_structure ) {
                continue;
            }
            const point ssz = svp.info().sub_size;
            if( ( ssz.x == 6 && ssz.y == 1 ) || ( ssz.x == 1 && ssz.y == 6 ) ) {
                const point esz = effective_sub_size( svp );
                if( esz.x > 2 && esz.y <= 2 ) {
                    sz.y = std::min( sz.y, 2 );
                } else if( esz.y > 2 && esz.x <= 2 ) {
                    sz.x = std::min( sz.x, 2 );
                }
                break;
            }
        }
    }
    return sz;
}

point vehicle::effective_sub_size( const vehicle_part &vp ) const
{
    if( vp.info().has_flag( "SELECTABLE_ORIENTATION" ) ) {
        point size = vp.info().sub_size;
        if( std::abs( units::sin( vp.direction ) ) > 0.5 ) {
            std::swap( size.x, size.y );
        }
        return size;
    }
    return effective_sub_size( vp.mount, vp.info(), vp.variant, vp.mount_level );
}

static bool engine_bay_component( const vehicle_part &component )
{
    const vpart_info &info = component.info();
    return !info.has_flag( "ENGINE_HOOD" ) &&
           ( component.is_engine() || component.is_battery() || component.is_tank() ||
             component.is_fuel_store() || component.is_reactor() ||
             info.has_flag( "ALTERNATOR" ) || info.has_flag( "SECURITY" ) ||
             info.has_flag( VPFLAG_CARGO ) );
}

bool vehicle::hood_covers_part( const vehicle_part &hood, const vehicle_part &component ) const
{
    if( !hood.info().has_flag( "ENGINE_HOOD" ) || !engine_bay_component( component ) ||
        hood.mount_level != component.mount_level ) {
        return false;
    }
    if( !is_subtile() ) {
        return hood.mount == component.mount;
    }
    const point size = effective_sub_size( hood );
    return 2 * std::abs( hood.mount.x() - component.mount.x() ) < size.x &&
           2 * std::abs( hood.mount.y() - component.mount.y() ) < size.y;
}

bool vehicle::part_hidden_by_hood( int part_index ) const
{
    const vehicle_part &component = part( part_index );
    if( !engine_bay_component( component ) ) {
        return false;
    }
    return std::any_of( parts.begin(), parts.end(), [this, &component]( const vehicle_part & hood ) {
        return !hood.removed && !hood.is_fake && hood.is_available() && !hood.open &&
               hood_covers_part( hood, component );
    } );
}

point_rel_ms vehicle::coord_translate( const point_rel_ms &p ) const
{
    tripoint_rel_ms q;
    coord_translate( pivot_rotation[0], point_rel_ms( pivot_anchor[0] ), p, q );
    return q.xy();
}

void vehicle::coord_translate( const units::angle &dir, const point_rel_ms &pivot,
                               const point_rel_ms &p,
                               tripoint_rel_ms &q ) const
{
    const auto [wx, wy] = rotate_mount_exact_m( grid_scale, dir, pivot, p );
    q.x() = round_tile_coord( wx );
    q.y() = round_tile_coord( wy );
}

void vehicle::coord_translate( tileray tdir, const point_rel_ms &pivot, const point_rel_ms &p,
                               tripoint_rel_ms &q ) const
{
    coord_translate( tdir.dir(), pivot, p, q );
}

rl_vec2d vehicle::coord_translate_exact( const units::angle &dir, const point_rel_ms &pivot,
        const point_rel_ms &p ) const
{
    const auto [wx, wy] = rotate_mount_exact_m( grid_scale, dir, pivot, p );
    return rl_vec2d( static_cast<float>( wx ), static_cast<float>( wy ) );
}

tripoint_bub_ms vehicle::mount_to_tripoint( map *here, const point_rel_ms &mount ) const
{
    return mount_to_tripoint( here, mount, point_rel_ms::zero );
}

tripoint_abs_ms vehicle::mount_to_tripoint_abs( const point_rel_ms &mount ) const
{
    return mount_to_tripoint_abs( mount, point_rel_ms::zero );
}

tripoint_bub_ms vehicle::mount_to_tripoint( map *here, const point_rel_ms &mount,
        const point_rel_ms &offset ) const
{
    tripoint_rel_ms mnt_translated;
    coord_translate( pivot_rotation[0], pivot_anchor[0], mount + offset, mnt_translated );
    return pos_bub( *here ) + mnt_translated;
}

tripoint_abs_ms vehicle::mount_to_tripoint_abs( const point_rel_ms &mount,
        const point_rel_ms &offset ) const
{
    tripoint_rel_ms mnt_translated;
    coord_translate( pivot_rotation[0], pivot_anchor[0], mount + offset, mnt_translated );
    return pos_abs() + mnt_translated;
}

void vehicle::precalc_mounts( int idir, const units::angle &dir,
                              const point_rel_ms &pivot )
{
    if( idir < 0 || idir > 1 ) {
        idir = 0;
    }
    struct cached_precalc_entry {
        tripoint_rel_ms precalc;
        rl_vec2d world_offset;
    };
    std::unordered_map<tripoint_rel_ms, cached_precalc_entry> mount_to_precalc;
    for( vehicle_part &p : parts ) {
        if( p.removed ) {
            continue;
        }
        const auto q = mount_to_precalc.find( p.mount_pos3() );
        if( q == mount_to_precalc.end() ) {
            const auto [wx, wy] = rotate_mount_exact_m( grid_scale, dir, pivot, p.mount );
            p.precalc[idir].x() = round_tile_coord( wx );
            p.precalc[idir].y() = round_tile_coord( wy );
            p.world_offset[idir] = rl_vec2d( static_cast<float>( wx ),
                                             static_cast<float>( wy ) );
            mount_to_precalc.emplace( p.mount_pos3(),
                                      cached_precalc_entry{ p.precalc[idir], p.world_offset[idir] } );
        } else {
            p.precalc[idir] = q->second.precalc;
            p.world_offset[idir] = q->second.world_offset;
        }
    }
    pivot_anchor[idir] = pivot;
    pivot_rotation[idir] = dir;
    if( idir == 0 ) {
        rebuild_world_tile_parts();
    }
}

std::vector<int> vehicle::boarded_parts() const
{
    std::vector<int> res;
    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        const vehicle_part &vp = parts[idx];
        if( !vp.removed && !vp.is_fake && vp.is_available() &&
            vp.has_flag( vp_flag::passenger_flag ) ) {
            res.push_back( idx );
        }
    }
    return res;
}

std::vector<rider_data> vehicle::get_riders() const
{
    std::vector<rider_data> res;
    std::unordered_set<const Creature *> seen_riders;
    for( const int idx : boarded_parts() ) {
        Character *psg = get_passenger( idx );
        if( psg != nullptr && seen_riders.insert( psg ).second ) {
            res.push_back( { psg, idx } );
        }
    }
    creature_tracker &creatures = get_creature_tracker();
    for( const vpart_reference &vp : get_avail_parts( VPFLAG_BOARDABLE ) ) {
        Creature *rider = creatures.creature_at( vp.pos_abs() );
        if( rider != nullptr && seen_riders.insert( rider ).second ) {
            res.push_back( { rider, static_cast<int>( vp.part_index() ) } );
        }
    }
    return res;
}

bool vehicle::is_passenger( Character &c ) const
{
    if( !c.in_vehicle ) {
        return false;
    }
    std::vector<int> psg_parts = boarded_parts();
    for( const int &psg_part : psg_parts ) {
        if( get_passenger( psg_part ) == &c ) {
            return true;
        }
    }
    return false;
}

Character *vehicle::get_passenger( int you ) const
{
    if( you >= 0 && you < static_cast<int>( parts.size() ) &&
        !parts[you].removed && parts[you].has_flag( vp_flag::passenger_flag ) ) {
        return g->critter_by_id<Character>( parts[you].passenger_id );
    }
    you = part_with_feature( you, VPFLAG_BOARDABLE, false );
    if( you >= 0 && parts[you].has_flag( vp_flag::passenger_flag ) ) {
        return g->critter_by_id<Character>( parts[you].passenger_id );
    }
    return nullptr;
}

bool vehicle::has_driver( map &here ) const
{
    return get_driver( here );
}

Character *vehicle::get_driver( map &here ) const
{
    for( const int vp : boarded_parts() ) {
        Character *occupant = get_passenger( vp );
        if( occupant && occupant->controlling_vehicle && !occupant->is_dead_state() &&
            player_in_control( here, *occupant ) ) {
            return occupant;
        }
    }
    // Controls can be installed without a seat. Resolve their occupants through
    // the spatial index instead of treating the avatar as an implicit driver or
    // scanning every character for every parked vehicle.
    for( const char *feature : {
             "CONTROLS", "CONTROL_ANIMAL"
         } ) {
        for( const vpart_reference &control : get_avail_parts( feature ) ) {
            Character *occupant = get_creature_tracker().creature_at<Character>( control.pos_bub( here ) );
            if( occupant && occupant->controlling_vehicle && !occupant->is_dead_state() &&
                player_in_control( here, *occupant ) ) {
                return occupant;
            }
        }
    }
    return nullptr;
}

monster *vehicle::get_monster( const map &here, int p ) const
{
    p = part_with_feature( p, VPFLAG_BOARDABLE, false );
    if( p >= 0 ) {
        return get_creature_tracker().creature_at<monster>( bub_part_pos( here, p ), true );
    }
    return nullptr;
}

tripoint_abs_ms vehicle::pos_abs() const
{
    return coords::project_to<coords::ms>( sm_pos ) + rebase_rel( pos );
}

tripoint_abs_omt vehicle::pos_abs_omt() const
{
    return project_to<coords::omt>( pos_abs() );
}

tripoint_bub_ms vehicle::pos_bub( const map &here ) const
{
    return here.get_bub( pos_abs() );
}

tripoint_bub_ms vehicle::bub_part_pos( const map &here, const int index ) const
{
    return bub_part_pos( here, parts[index] );
}

tripoint_bub_ms vehicle::bub_part_pos( const map &here, const vehicle_part &pt ) const
{
    return pos_bub( here ) + pt.precalc[0];
}

tripoint_abs_ms vehicle::abs_part_pos( const int index ) const
{
    return abs_part_pos( parts[index] );
}

tripoint_abs_ms vehicle::abs_part_pos( const vehicle_part &pt ) const
{
    return pos_abs() + pt.precalc[0];
}

void vehicle::set_submap_moved( map *here, const tripoint_bub_sm &p )
{
    const point_abs_ms old_msp = pos_abs().xy();
    sm_pos = here->get_abs_sub().xy() + rebase_rel( p );
    if( !tracking_on ) {
        return;
    }
    overmap_buffer.move_vehicle( this, old_msp );
}

units::mass vehicle::total_mass( map &here ) const
{
    // local_center_of_mass() is more frequently called
    // than rotated_center_of_mass().
    // To improve performance, refresh mass_center_no_precalc.
    if( mass_dirty ) {
        calc_mass_center( here, false );
    }

    return enchantment_cache.modify_value( enchant_vals::mod::TOTAL_WEIGHT, mass_cache );
}

units::mass vehicle::unloaded_mass() const
{
    units::mass m_total = 0_gram;
    for( const vpart_reference &vp : get_all_parts() ) {
        if( vp.part().removed || vp.part().is_fake ) {
            continue;
        }
        m_total += vp.part().base.weight();

    }
    m_total += current_chassis_ballast();
    return enchantment_cache.modify_value( enchant_vals::mod::TOTAL_WEIGHT, m_total );
}

void vehicle::init_chassis_ballast( units::mass target_curb_mass )
{
    int struct_cnt = 0;
    units::mass raw_mass = 0_gram;
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        raw_mass += vp.base.weight();
        if( vp.info().location == vpart_location_structure &&
            !vp.info().has_flag( "PROTRUSION" ) ) {
            struct_cnt++;
        }
    }
    initial_structure_count = std::max( 1, struct_cnt );
    if( target_curb_mass > raw_mass ) {
        chassis_ballast_mass = target_curb_mass - raw_mass;
    } else {
        chassis_ballast_mass = 0_gram;
    }
    invalidate_mass();
}

units::mass vehicle::current_chassis_ballast() const
{
    if( chassis_ballast_mass <= 0_gram || initial_structure_count <= 0 ) {
        return 0_gram;
    }
    int cur_struct = 0;
    for( const vehicle_part &vp : parts ) {
        if( !vp.removed && !vp.is_fake &&
            vp.info().location == vpart_location_structure &&
            !vp.info().has_flag( "PROTRUSION" ) ) {
            cur_struct++;
        }
    }
    if( cur_struct <= 0 ) {
        return 0_gram;
    }
    const double ratio = std::clamp( static_cast<double>( cur_struct ) /
                                     static_cast<double>( initial_structure_count ),
                                     0.0, 1.0 );
    return units::from_gram( static_cast<int64_t>(
                                 std::llround( units::to_gram<double>( chassis_ballast_mass ) * ratio ) ) );
}

double vehicle::metric_length() const
{
    const double inv_scale = 1.0 / std::max( 1, grid_scale );
    double min_x = std::numeric_limits<double>::infinity();
    double max_x = -std::numeric_limits<double>::infinity();
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const double cx = static_cast<double>( vp.mount.x() ) * inv_scale;
        const double hx = is_subtile() ? static_cast<double>( effective_sub_size( vp ).x ) / 16.0 : 0.5;
        min_x = std::min( min_x, cx - hx );
        max_x = std::max( max_x, cx + hx );
    }
    if( !std::isfinite( min_x ) || !std::isfinite( max_x ) ) {
        return 1.0;
    }
    return std::max( 0.25, max_x - min_x );
}

double vehicle::metric_width() const
{
    const double inv_scale = 1.0 / std::max( 1, grid_scale );
    double min_y = std::numeric_limits<double>::infinity();
    double max_y = -std::numeric_limits<double>::infinity();
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const double cy = static_cast<double>( vp.mount.y() ) * inv_scale;
        const double hy = is_subtile() ? static_cast<double>( effective_sub_size( vp ).y ) / 16.0 : 0.5;
        min_y = std::min( min_y, cy - hy );
        max_y = std::max( max_y, cy + hy );
    }
    if( !std::isfinite( min_y ) || !std::isfinite( max_y ) ) {
        return 1.0;
    }
    return std::max( 0.25, max_y - min_y );
}

double vehicle::shell_integrity() const
{
    int total_shells = 0;
    double healthy_sum = 0.0;
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        if( vpi.has_flag( VPFLAG_SHELL ) || vpi.location == vpart_location_shell ) {
            total_shells++;
            if( !vp.is_broken() ) {
                healthy_sum += std::clamp( vp.health_percent(), 0.1, 1.0 );
            }
        }
    }
    if( total_shells == 0 ) {
        return 0.0;
    }
    return std::clamp( healthy_sum / static_cast<double>( total_shells ), 0.0, 1.0 );
}

double vehicle::aerodynamic_cd() const
{
    int total_shells = 0;
    double cd_sum = 0.0;
    int exposed_boards = 0;
    int fairings = 0;
    int open_doors = 0;
    int seat_count = 0;
    int windshield_count = 0;
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        if( vpi.has_flag( VPFLAG_SHELL ) || vpi.location == vpart_location_shell ) {
            total_shells++;
            const double panel_cd = vpi.shell_info ? static_cast<double>( vpi.shell_info->drag_coeff ) : 0.35;
            cd_sum += panel_cd;
        }
        if( vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) && vp.open ) {
            open_doors++;
        }
        if( vpi.has_flag( "HALF_BOARD" ) ) {
            fairings++;
        } else if( vpi.has_flag( "FULL_BOARD" ) ) {
            exposed_boards++;
        }
        if( vpi.has_flag( "SEAT" ) || vpi.has_flag( "BED" ) ) {
            seat_count++;
        }
        if( vpi.has_flag( VPFLAG_WINDOW ) && vp.is_available() ) {
            windshield_count++;
        }
    }
    const double integrity = shell_integrity();
    double cd = 0.56;
    if( total_shells > 0 ) {
        const double shell_cd = cd_sum / static_cast<double>( total_shells );
        cd = shell_cd + ( 1.0 - integrity ) * 0.42;
    } else {
        if( fairings > 0 && windshield_count > 0 ) {
            cd = 0.46;
        } else if( exposed_boards > seat_count ) {
            cd = 0.68;
        } else if( seat_count <= 2 && metric_width() <= 1.0 ) {
            cd = 0.58;
        }
    }
    for( const int t_idx : turret_locations ) {
        ( void )t_idx;
        cd += 0.05;
    }
    for( const int s_idx : solar_panels ) {
        ( void )s_idx;
        cd += 0.008;
    }
    cd += 0.16 * static_cast<double>( wind_turbines.size() );
    cd += 0.20 * static_cast<double>( rotors.size() );
    cd += 0.24 * static_cast<double>( sails.size() );
    cd += 0.04 * static_cast<double>( open_doors );
    return std::clamp( cd, 0.18, 1.45 );
}

int vehicle::average_hardness() const
{
    int64_t sum = 0;
    int count = 0;
    for( int i = 0; i < static_cast<int>( parts.size() ); ++i ) {
        const vehicle_part &vp = parts[i];
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        if( vpi.location == vpart_location_structure ||
            vpi.has_flag( VPFLAG_SHELL ) ||
            vpi.location == vpart_location_shell ||
            vpi.has_flag( VPFLAG_ARMOR ) ) {
            sum += effective_part_hardness( i );
            count++;
        }
    }
    if( count == 0 ) {
        return 5;
    }
    return static_cast<int>( std::lround( static_cast<double>( sum ) /
                                          static_cast<double>( count ) ) );
}

void vehicle::rebuild_world_tile_parts()
{
    world_tile_parts.clear();
    for( int i = 0; i < static_cast<int>( parts.size() ); ++i ) {
        const vehicle_part &vp = parts[i];
        if( vp.removed || ( vp.is_fake && !vp.is_active_fake ) ) {
            continue;
        }
        world_tile_parts[vp.precalc[0]].push_back( i );
    }
    for( auto &[tile, indices] : world_tile_parts ) {
        ( void )tile;
        std::sort( indices.begin(), indices.end(), [this]( int a, int b ) {
            return parts[a].info().location->list_order < parts[b].info().location->list_order;
        } );
    }
}

const std::vector<int> &vehicle::parts_at_world_tile( const tripoint_rel_ms &precalc_pos ) const
{
    static const std::vector<int> empty;
    const auto it = world_tile_parts.find( precalc_pos );
    return it != world_tile_parts.end() ? it->second : empty;
}

static int cargo_priority_tier( const vehicle_part &vp )
{
    const vpart_info &vpi = vp.info();
    if( vpi.has_flag( "DOOR" ) || vpi.has_flag( "BOARD_INTERNAL" ) ) {
        return 1;
    }
    if( ( vpi.has_flag( VPFLAG_AISLE ) && !vpi.has_flag( "LOCKABLE_CARGO" ) ) ||
        vpi.has_flag( "PROTRUSION" ) ) {
        return 2;
    }
    if( vpi.has_flag( "SEAT" ) || vpi.has_flag( "BED" ) ) {
        return 3;
    }
    return 4;
}

std::vector<int> vehicle::cargo_parts_at_world_tile( const tripoint_rel_ms &precalc_pos,
        const bool include_cleaner, const bool allow_open_door_forward ) const
{
    std::vector<int> result;
    const auto collect = [&]( const std::vector<int> &candidates, const int min_tier ) {
        for( const int idx : candidates ) {
            if( idx < 0 || idx >= static_cast<int>( parts.size() ) ) {
                continue;
            }
            const vehicle_part &vp = parts[idx];
            if( vp.removed || vp.is_fake || vp.is_broken() ||
                !vp.info().has_flag( VPFLAG_CARGO ) ) {
                continue;
            }
            if( !include_cleaner && vp.is_cleaner_on() ) {
                continue;
            }
            if( cargo_priority_tier( vp ) < min_tier ) {
                continue;
            }
            if( std::find( result.begin(), result.end(), idx ) == result.end() ) {
                result.push_back( idx );
            }
        }
    };

    collect( parts_at_world_tile( precalc_pos ), 0 );

    // On sub-tile vehicles, an open (or smashed) exterior trunk tailgate often
    // occupies a rear overhang world tile one square behind the trunk itself.
    if( result.empty() && allow_open_door_forward && is_subtile() ) {
        for( const int idx : parts_at_world_tile( precalc_pos ) ) {
            const vehicle_part &door_vp = parts[idx];
            if( door_vp.removed || door_vp.is_fake ||
                ( !door_vp.is_broken() && door_vp.open == 0 ) ) {
                continue;
            }
            const vpart_info &dvpi = door_vp.info();
            if( !dvpi.has_flag( "DOOR" ) || dvpi.has_flag( "CABIN_WINDOW" ) ) {
                continue;
            }
            const int dx = door_vp.mount.x() <= 0 ? grid_scale : -grid_scale;
            const tripoint_rel_ms inward_precalc(
                rotate_mount_to_tile( grid_scale, face.dir(), pivot_anchor[0],
                                      door_vp.mount + point( dx, 0 ) ),
                door_vp.mount_level );
            if( inward_precalc != precalc_pos && rl_dist( precalc_pos, inward_precalc ) <= 1 ) {
                collect( parts_at_world_tile( inward_precalc ), 4 );
            }
        }
    }

    std::stable_sort( result.begin(), result.end(), [this]( const int a, const int b ) {
        const vehicle_part &pa = parts[a];
        const vehicle_part &pb = parts[b];
        const bool cleaner_a = pa.is_cleaner_on();
        const bool cleaner_b = pb.is_cleaner_on();
        if( cleaner_a != cleaner_b ) {
            return !cleaner_a;
        }
        const int tier_a = cargo_priority_tier( pa );
        const int tier_b = cargo_priority_tier( pb );
        if( tier_a != tier_b ) {
            return tier_a > tier_b;
        }
        const units::volume size_a = pa.info().size;
        const units::volume size_b = pb.info().size;
        if( size_a != size_b ) {
            return size_a > size_b;
        }
        return false;
    } );
    return result;
}

static bool subtile_boxes_touch_2x( const point_rel_ms &ma, const point &sa, const int za,
                                    const point_rel_ms &mb, const point &sb, const int zb )
{
    if( std::abs( za - zb ) > 1 ) {
        return false;
    }
    const int ax1 = 2 * ma.x() - sa.x;
    const int ax2 = 2 * ma.x() + sa.x;
    const int ay1 = 2 * ma.y() - sa.y;
    const int ay2 = 2 * ma.y() + sa.y;
    const int bx1 = 2 * mb.x() - sb.x;
    const int bx2 = 2 * mb.x() + sb.x;
    const int by1 = 2 * mb.y() - sb.y;
    const int by2 = 2 * mb.y() + sb.y;
    const point overlap( std::min( ax2, bx2 ) - std::max( ax1, bx1 ),
                         std::min( ay2, by2 ) - std::max( ay1, by1 ) );
    if( za != zb ) {
        return overlap.x > 0 && overlap.y > 0;
    }
    return ( overlap.x > 0 && overlap.y >= -1 ) || ( overlap.y > 0 && overlap.x >= -1 );
}

bool vehicle::sub_footprints_touch( const vehicle_part &a, const vehicle_part &b ) const
{
    if( !is_subtile() ) {
        return std::abs( a.mount.x() - b.mount.x() ) +
               std::abs( a.mount.y() - b.mount.y() ) +
               std::abs( a.mount_level - b.mount_level ) <= 1;
    }
    return subtile_boxes_touch_2x( a.mount, effective_sub_size( a ), a.mount_level,
                                   b.mount, effective_sub_size( b ), b.mount_level );
}

bool vehicle::has_adjacent_structure( const tripoint_rel_ms &dp, const vpart_info &vpi ) const
{
    if( !is_subtile() ) {
        if( has_structural_part( dp ) ) {
            return true;
        }
        for( const tripoint &offset : vehicle_structure_neighbors ) {
            if( has_structural_part( dp + offset ) ) {
                return true;
            }
        }
        return false;
    }
    const point target_sz = effective_sub_size( dp.xy(), vpi, std::string{}, dp.z() );
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        if( vp.info().location != vpart_location_structure ||
            vp.has_flag( vp_flag::carried_flag ) ||
            vp.info().has_flag( "PROTRUSION" ) ) {
            continue;
        }
        if( subtile_boxes_touch_2x( dp.xy(), target_sz, dp.z(),
                                    vp.mount, effective_sub_size( vp ), vp.mount_level ) ) {
            return true;
        }
    }
    return false;
}

int vehicle::shell_covering_part( int part_idx ) const
{
    if( part_idx < 0 || part_idx >= static_cast<int>( parts.size() ) ) {
        return -1;
    }
    const vehicle_part &target = parts[part_idx];
    const point target_sz = effective_sub_size( target );
    int best_idx = -1;
    int best_score = -1;
    for( const int s_idx : shells ) {
        if( s_idx < 0 || s_idx >= static_cast<int>( parts.size() ) ) {
            continue;
        }
        const vehicle_part &sp = parts[s_idx];
        if( sp.removed || sp.is_broken() || sp.mount_level != target.mount_level ) {
            continue;
        }
        if( sp.mount == target.mount ||
            ( is_subtile() && subtile_boxes_touch_2x( sp.mount, effective_sub_size( sp ), sp.mount_level,
                    target.mount, target_sz, target.mount_level ) ) ) {
            const int h = sp.info().shell_info
                          ? sp.info().shell_info->hardness
                          : sp.info().hardness;
            const int score = h + ( sp.mount == target.mount ? 1000 : 0 );
            if( score > best_score ) {
                best_score = score;
                best_idx = s_idx;
            }
        }
    }
    return best_idx;
}

int vehicle::effective_part_hardness( int part_idx ) const
{
    if( part_idx < 0 || part_idx >= static_cast<int>( parts.size() ) ) {
        return 1;
    }
    const vehicle_part &vp = parts[part_idx];
    const int base_h = std::max( 1, vp.info().hardness );
    const double hp_factor = vp.is_broken() ? 0.35 : ( 0.60 + 0.40 * vp.health_percent() );
    int best_h = std::max( 1, static_cast<int>( std::lround( base_h * hp_factor ) ) );

    const int armor_idx = part_with_feature( vp.mount_pos3(), "ARMOR", true );
    if( armor_idx >= 0 ) {
        const vehicle_part &ap = parts[armor_idx];
        const int armor_h = static_cast<int>( std::lround(
                std::max( 1, ap.info().hardness ) * ( 0.65 + 0.35 * ap.health_percent() ) ) );
        best_h = std::max( best_h, armor_h );
    }
    const int shell_idx = shell_covering_part( part_idx );
    if( shell_idx >= 0 ) {
        const vehicle_part &sp = parts[shell_idx];
        const int shell_base = sp.info().shell_info
                               ? std::max( sp.info().hardness, sp.info().shell_info->hardness )
                               : sp.info().hardness;
        const int shell_h = static_cast<int>( std::lround(
                std::max( 1, shell_base ) * ( 0.60 + 0.40 * sp.health_percent() ) ) );
        best_h = std::max( best_h, shell_h );
    }
    return best_h;
}

static bool obb_overlaps_obb( const rl_vec2d &ca, const double cos_a, const double sin_a,
                              const double hxa, const double hya,
                              const rl_vec2d &cb, const double cos_b, const double sin_b,
                              const double hxb, const double hyb )
{
    const double dx = cb.x - ca.x;
    const double dy = cb.y - ca.y;
    const double uax = cos_a;
    const double uay = sin_a;
    const double vax = -sin_a;
    const double vay = cos_a;
    const double ubx = cos_b;
    const double uby = sin_b;
    const double vbx = -sin_b;
    const double vby = cos_b;

    const std::array<std::pair<double, double>, 4> axes = { {
            { uax, uay }, { vax, vay }, { ubx, uby }, { vbx, vby }
        }
    };
    for( const auto &[ax, ay] : axes ) {
        const double dist = std::abs( dx * ax + dy * ay );
        const double ra = hxa * std::abs( uax * ax + uay * ay ) +
                          hya * std::abs( vax * ax + vay * ay );
        const double rb = hxb * std::abs( ubx * ax + uby * ay ) +
                          hyb * std::abs( vbx * ax + vby * ay );
        if( dist > ra + rb ) {
            return false;
        }
    }
    return true;
}

bool vehicle::subtile_overlaps_point( const tripoint_abs_ms &world_tile,
                                      const tripoint_rel_ms &dp_this, int part_idx ) const
{
    if( !is_subtile() ) {
        return true;
    }
    if( part_idx < 0 || part_idx >= static_cast<int>( parts.size() ) ) {
        return false;
    }
    const vehicle_part &vp = parts[part_idx];
    if( vp.removed ) {
        return false;
    }
    if( pos_abs().z() + dp_this.z() + vp.precalc[1].z() != world_tile.z() ) {
        return false;
    }
    const rl_vec2d center(
        static_cast<float>( pos_abs().x() + dp_this.x() ) + vp.world_offset[1].x,
        static_cast<float>( pos_abs().y() + dp_this.y() ) + vp.world_offset[1].y );
    const rl_vec2d tile_center( static_cast<float>( world_tile.x() ),
                                static_cast<float>( world_tile.y() ) );
    const point eff_sz = effective_sub_size( vp );
    const double hx = std::max( 0.0625, static_cast<double>( eff_sz.x ) / 16.0 );
    const double hy = std::max( 0.0625, static_cast<double>( eff_sz.y ) / 16.0 );
    return obb_overlaps_obb( center, units::cos( pivot_rotation[1] ), units::sin( pivot_rotation[1] ),
                             hx, hy, tile_center, 1.0, 0.0, 0.48, 0.48 );
}

point_rel_ms vehicle::world_subtile_to_mount( const map &here, const tripoint_bub_ms &tile,
        const point sub ) const
{
    const tripoint_bub_ms origin_bub = pos_bub( here );
    const double wx = static_cast<double>( tile.x() - origin_bub.x() ) +
                      ( static_cast<double>( sub.x ) - 3.5 ) / 8.0;
    const double wy = static_cast<double>( tile.y() - origin_bub.y() ) +
                      ( static_cast<double>( sub.y ) - 3.5 ) / 8.0;
    const units::angle dir = face.dir();
    const double c = units::cos( dir );
    const double s = units::sin( dir );
    const double lx = wx * c + wy * s;
    const double ly = -wx * s + wy * c;
    const int scale = std::max( 1, grid_scale );
    return pivot_anchor[0] + point(
               round_tile_coord( lx * scale ),
               round_tile_coord( ly * scale ) );
}

std::vector<int> vehicle::parts_at_subtile_world( const map &here, const tripoint_bub_ms &tile,
        const point sub, const std::optional<int> deck_filter ) const
{
    std::vector<int> hits;
    const tripoint_bub_ms origin_bub = pos_bub( here );
    const double cx = static_cast<double>( tile.x() - origin_bub.x() ) +
                      ( static_cast<double>( sub.x ) - 3.5 ) / 8.0;
    const double cy = static_cast<double>( tile.y() - origin_bub.y() ) +
                      ( static_cast<double>( sub.y ) - 3.5 ) / 8.0;
    const rl_vec2d cell_center( static_cast<float>( cx ), static_cast<float>( cy ) );
    const double c = units::cos( pivot_rotation[0] );
    const double s = units::sin( pivot_rotation[0] );

    for( int i = 0; i < static_cast<int>( parts.size() ); ++i ) {
        const vehicle_part &vp = parts[i];
        if( vp.removed || ( vp.is_fake && !vp.is_active_fake ) ) {
            continue;
        }
        if( origin_bub.z() + vp.precalc[0].z() != tile.z() ) {
            continue;
        }
        if( deck_filter && vp.mount_level != *deck_filter ) {
            continue;
        }
        if( !is_subtile() ) {
            if( origin_bub.xy() + vp.precalc[0].xy() == tile.xy() ) {
                hits.push_back( i );
            }
            continue;
        }
        const point eff_sz = effective_sub_size( vp );
        const double hx = std::max( 0.0625, static_cast<double>( eff_sz.x ) / 16.0 );
        const double hy = std::max( 0.0625, static_cast<double>( eff_sz.y ) / 16.0 );
        const rl_vec2d vp_center( vp.world_offset[0].x, vp.world_offset[0].y );
        if( obb_overlaps_obb( vp_center, c, s, hx, hy, cell_center, 1.0, 0.0, 0.065, 0.065 ) ) {
            hits.push_back( i );
        }
    }

    std::stable_sort( hits.begin(), hits.end(), [&]( const int a, const int b ) {
        const vehicle_part &pa = parts[a];
        const vehicle_part &pb = parts[b];
        const double da = std::hypot( pa.world_offset[0].x - cx, pa.world_offset[0].y - cy );
        const double db = std::hypot( pb.world_offset[0].x - cx, pb.world_offset[0].y - cy );
        if( std::abs( da - db ) > 0.02 ) {
            return da < db;
        }
        return pa.info().location->list_order > pb.info().location->list_order;
    } );
    return hits;
}

bool vehicle::subtile_overlaps_vehicle( const vehicle &other, const tripoint_rel_ms &dp_this,
                                        const map &/*here*/ ) const
{
    if( !is_subtile() && !other.is_subtile() ) {
        return true;
    }
    const double cos_a = units::cos( pivot_rotation[1] );
    const double sin_a = units::sin( pivot_rotation[1] );
    const double cos_b = units::cos( other.pivot_rotation[0] );
    const double sin_b = units::sin( other.pivot_rotation[0] );
    const double base_ax = static_cast<double>( pos_abs().x() + dp_this.x() );
    const double base_ay = static_cast<double>( pos_abs().y() + dp_this.y() );
    const double base_bx = static_cast<double>( other.pos_abs().x() );
    const double base_by = static_cast<double>( other.pos_abs().y() );

    for( const vehicle_part &va : parts ) {
        if( va.removed || va.is_fake ) {
            continue;
        }
        const vpart_info &va_info = va.info();
        if( va_info.location != vpart_location_structure && !va_info.has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        const point eff_a = effective_sub_size( va );
        const double hxa = is_subtile() ? std::max( 0.0625, eff_a.x / 16.0 ) : 0.49;
        const double hya = is_subtile() ? std::max( 0.0625, eff_a.y / 16.0 ) : 0.49;
        const rl_vec2d ca( static_cast<float>( base_ax + va.world_offset[1].x ),
                           static_cast<float>( base_ay + va.world_offset[1].y ) );
        const int za = pos_abs().z() + dp_this.z() + va.precalc[1].z();
        for( const vehicle_part &vb : other.parts ) {
            if( vb.removed || vb.is_fake ) {
                continue;
            }
            const vpart_info &vb_info = vb.info();
            if( vb_info.location != vpart_location_structure && !vb_info.has_flag( VPFLAG_ROTOR ) ) {
                continue;
            }
            if( other.pos_abs().z() + vb.precalc[0].z() != za ) {
                continue;
            }
            const point eff_b = other.effective_sub_size( vb );
            const double hxb = other.is_subtile() ? std::max( 0.0625, eff_b.x / 16.0 ) : 0.49;
            const double hyb = other.is_subtile() ? std::max( 0.0625, eff_b.y / 16.0 ) : 0.49;
            const rl_vec2d cb( static_cast<float>( base_bx + vb.world_offset[0].x ),
                               static_cast<float>( base_by + vb.world_offset[0].y ) );
            if( std::abs( ca.x - cb.x ) > 1.5 || std::abs( ca.y - cb.y ) > 1.5 ) {
                continue;
            }
            if( obb_overlaps_obb( ca, cos_a, sin_a, hxa, hya,
                                  cb, cos_b, sin_b, hxb, hyb ) ) {
                return true;
            }
        }
    }
    return false;
}

bool vehicle::can_stand_on_part( const int part_idx ) const
{
    if( part_idx < 0 || part_idx >= static_cast<int>( parts.size() ) ) {
        return false;
    }
    const vehicle_part &vp = parts[part_idx];
    if( vp.removed || vp.is_fake || !vp.is_available() ) {
        return false;
    }
    const vpart_info &vpi = vp.info();
    if( vpi.has_flag( VPFLAG_BOARDABLE ) ) {
        return true;
    }
    if( !is_subtile() || vpi.location != vpart_location_structure ||
        !vpi.has_flag( "MOUNTABLE" ) || vpi.has_flag( "PROTRUSION" ) ||
        vpi.has_flag( VPFLAG_OBSTACLE ) ) {
        return false;
    }
    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        if( idx == part_idx ) {
            continue;
        }
        const vehicle_part &other = parts[idx];
        if( other.removed || other.is_fake || !other.is_available() ||
            other.mount_level != vp.mount_level ) {
            continue;
        }
        const vpart_info &opi = other.info();
        if( other.mount == vp.mount && opi.has_flag( VPFLAG_BOARDABLE ) ) {
            return false;
        }
        if( !opi.has_flag( VPFLAG_OBSTACLE ) ||
            ( opi.has_flag( VPFLAG_OPENABLE ) && other.open &&
              !opi.has_flag( "ENGINE_HOOD" ) ) ) {
            continue;
        }
        // A neighboring lid can cover this mount even when it has its own frame.
        const point size = effective_sub_size( other );
        if( 2 * std::abs( other.mount.x() - vp.mount.x() ) <= size.x &&
            2 * std::abs( other.mount.y() - vp.mount.y() ) <= size.y ) {
            return false;
        }
    }
    return true;
}

int vehicle::find_passenger_part( const Character &who ) const
{
    for( int i = 0; i < static_cast<int>( parts.size() ); ++i ) {
        const vehicle_part &vp = parts[i];
        if( !vp.removed && !vp.is_fake && vp.has_flag( vp_flag::passenger_flag ) &&
            vp.passenger_id == who.getID() ) {
            return i;
        }
    }
    const tripoint_abs_ms who_pos = who.pos_abs();
    int frame = -1;
    for( int i = 0; i < static_cast<int>( parts.size() ); ++i ) {
        const vehicle_part &vp = parts[i];
        if( can_stand_on_part( i ) && abs_part_pos( vp ) == who_pos &&
            ( !vp.has_flag( vp_flag::passenger_flag ) || vp.passenger_id == who.getID() ) ) {
            if( vp.info().has_flag( VPFLAG_BOARDABLE ) ) {
                return i;
            }
            if( frame < 0 ) {
                frame = i;
            }
        }
    }
    return frame;
}

static bool segment_hits_subtile_box( const double ax, const double ay,
                                      const double bx, const double by,
                                      const double cx, const double cy,
                                      const double hx, const double hy,
                                      double &t_hit, double min_t = 0.05, double max_t = 0.95 )
{
    const double dx = bx - ax;
    const double dy = by - ay;
    double tmin = min_t;
    double tmax = max_t;
    if( std::abs( dx ) < 1e-6 ) {
        if( ax < cx - hx || ax > cx + hx ) {
            return false;
        }
    } else {
        double t1 = ( cx - hx - ax ) / dx;
        double t2 = ( cx + hx - ax ) / dx;
        if( t1 > t2 ) {
            std::swap( t1, t2 );
        }
        tmin = std::max( tmin, t1 );
        tmax = std::min( tmax, t2 );
        if( tmin > tmax ) {
            return false;
        }
    }
    if( std::abs( dy ) < 1e-6 ) {
        if( ay < cy - hy || ay > cy + hy ) {
            return false;
        }
    } else {
        double t1 = ( cy - hy - ay ) / dy;
        double t2 = ( cy + hy - ay ) / dy;
        if( t1 > t2 ) {
            std::swap( t1, t2 );
        }
        tmin = std::max( tmin, t1 );
        tmax = std::min( tmax, t2 );
        if( tmin > tmax ) {
            return false;
        }
    }
    t_hit = tmin;
    return true;
}

std::vector<int> vehicle::cabin_windows_on_ray( const map &here, const Character &who,
        const tripoint_bub_ms &target ) const
{
    const int seat = find_passenger_part( who );
    if( seat < 0 || target.z() != who.pos_bub( here ).z() ) {
        return {};
    }
    const vehicle_part &from = parts[seat];
    const double scale = std::max( 1, grid_scale );
    const double fx = from.mount.x() / scale;
    const double fy = from.mount.y() / scale;
    const auto [target_x, target_y] = world_dir_to_local( pivot_rotation[0],
                                      point_rel_ms( target.xy() - pos_bub( here ).xy() ) );
    const double tx = target_x + pivot_anchor[0].x() / scale;
    const double ty = target_y + pivot_anchor[0].y() / scale;
    std::vector<std::pair<double, int>> hits;
    for( int i = 0; i < part_count(); ++i ) {
        const vehicle_part &vp = parts[i];
        if( vp.removed || vp.is_fake || !vp.is_available() || vp.open ||
            vp.mount_level != from.mount_level || vp.has_fault( fault_broken_window ) ||
            !vp.info().has_flag( "WINDOW" ) ) {
            continue;
        }
        bool door_open = false;
        for( int at : parts_at_relative( vp.mount_pos3(), true, false ) ) {
            const vehicle_part &door = parts[at];
            if( door.info().has_flag( "DOOR" ) && !door.info().has_flag( "CABIN_WINDOW" ) && door.open ) {
                door_open = true;
                break;
            }
        }
        if( door_open ) {
            continue;
        }
        const point size = effective_sub_size( vp );
        double at = 0;
        if( segment_hits_subtile_box( fx, fy, tx, ty,
                                      vp.mount.x() / scale, vp.mount.y() / scale,
                                      is_subtile() ? std::max( 0.03, size.x / ( 2.0 * scale ) ) : 0.45,
                                      is_subtile() ? std::max( 0.03, size.y / ( 2.0 * scale ) ) : 0.45, at, 0.0, 1.0 ) ) {
            hits.emplace_back( at, i );
        }
    }
    std::sort( hits.begin(), hits.end() );
    std::vector<int> result;
    result.reserve( hits.size() );
    for( const auto &hit : hits ) {
        result.push_back( hit.second );
    }
    return result;
}

static bool is_openable_door_part( const vpart_info &vpi )
{
    return vpi.has_flag( VPFLAG_OPENABLE ) && !vpi.has_flag( "CABIN_WINDOW" ) &&
           !vpi.has_flag( "ENGINE_HOOD" );
}

static constexpr double subtile_walk_clearance = 0.125;

static double interior_walk_clearance( double fx, double fy, double tx, double ty,
                                       double ox, double oy, double hx, double hy )
{
    const auto gap = [&]( double x, double y ) {
        return std::max( { std::abs( x - ox ) - hx, std::abs( y - oy ) - hy, 0.0 } );
    };
    // Walkable anchors may sit next to a partition. Clearance must not engulf
    // those endpoints, while the physical partition still blocks the whole ray.
    return std::max( 0.0, std::min( { subtile_walk_clearance, gap( fx, fy ), gap( tx, ty ) } ) - 1e-6 );
}

int vehicle::find_interior_move_target( int from_part, const point_rel_ms &world_dir,
                                        int &blocking_door_part ) const
{
    blocking_door_part = -1;
    if( from_part < 0 || from_part >= static_cast<int>( parts.size() ) ) {
        return -1;
    }
    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const vehicle_part &from_vp = parts[from_part];
    const auto [lx_raw, ly_raw] = world_dir_to_local( pivot_rotation[0], world_dir );
    const double dir_len = std::hypot( lx_raw, ly_raw );
    if( dir_len < 1e-4 ) {
        return -1;
    }
    const double ulx = lx_raw / dir_len;
    const double uly = ly_raw / dir_len;
    const double fx = static_cast<double>( from_vp.mount.x() ) / scale;
    const double fy = static_cast<double>( from_vp.mount.y() ) / scale;

    int best_target = -1;
    double best_score = -1e9;
    int best_blocked_door = -1;
    double best_blocked_score = -1e9;

    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        if( idx == from_part ) {
            continue;
        }
        const vehicle_part &cand = parts[idx];
        if( cand.removed || cand.is_fake || !cand.is_available() ||
            cand.mount_level != from_vp.mount_level ) {
            continue;
        }
        const vpart_info &vpi = cand.info();
        if( !can_stand_on_part( idx ) ) {
            continue;
        }
        const bool is_openable_door = is_openable_door_part( vpi );
        const bool cand_closed_door = vpi.has_flag( VPFLAG_OBSTACLE ) &&
                                      is_openable_door && !cand.open;
        if( vpi.has_flag( VPFLAG_OBSTACLE ) && !is_openable_door ) {
            continue;
        }
        const double sx = static_cast<double>( cand.mount.x() ) / scale;
        const double sy = static_cast<double>( cand.mount.y() ) / scale;
        const double dx = sx - fx;
        const double dy = sy - fy;
        const double dist = std::hypot( dx, dy );
        if( dist < 0.08 || dist > 1.65 ) {
            continue;
        }
        const double dot = ( dx * ulx + dy * uly ) / dist;
        if( dot < 0.42 ) {
            continue;
        }
        // Check partition obstacles between from_vp and cand
        bool blocked_solid = false;
        int door_blocker = cand_closed_door ? idx : -1;
        double closest_t = cand_closed_door ? 1.0 : 1e9;
        for( int obs_idx = 0; obs_idx < static_cast<int>( parts.size() ); ++obs_idx ) {
            if( obs_idx == idx ) {
                continue;
            }
            const vehicle_part &ovp = parts[obs_idx];
            if( ovp.removed || ovp.is_fake || ovp.is_broken() ||
                ovp.mount_level != from_vp.mount_level ) {
                continue;
            }
            const vpart_info &ovpi = ovp.info();
            if( !ovpi.has_flag( VPFLAG_OBSTACLE ) ) {
                continue;
            }
            if( is_openable_door_part( ovpi ) && ovp.open ) {
                continue;
            }
            if( ovpi.has_flag( VPFLAG_BOARDABLE ) && !is_openable_door_part( ovpi ) &&
                ( ovp.mount == from_vp.mount || ovp.mount == cand.mount ) ) {
                continue;
            }
            const double ox = static_cast<double>( ovp.mount.x() ) / scale;
            const double oy = static_cast<double>( ovp.mount.y() ) / scale;
            const point osz = effective_sub_size( ovp );
            const double hx = osz.x / ( 2.0 * scale );
            const double hy = osz.y / ( 2.0 * scale );
            const double clearance = interior_walk_clearance( fx, fy, sx, sy, ox, oy, hx, hy );
            const double ohx = is_subtile() ? hx + clearance : 0.45;
            const double ohy = is_subtile() ? hy + clearance : 0.45;
            double t_hit = 0.0;
            if( segment_hits_subtile_box( fx, fy, sx, sy, ox, oy, ohx, ohy, t_hit, 0.0, 1.0 ) ) {
                if( is_openable_door_part( ovpi ) ) {
                    if( t_hit < closest_t ) {
                        closest_t = t_hit;
                        door_blocker = obs_idx;
                    }
                } else {
                    blocked_solid = true;
                    break;
                }
            }
        }
        double score = dot - 0.35 * dist;
        if( cand.has_flag( vp_flag::passenger_flag ) ) {
            score -= 0.12;
        }
        if( blocked_solid ) {
            continue;
        }
        if( door_blocker >= 0 ) {
            if( score > best_blocked_score ) {
                best_blocked_score = score;
                best_blocked_door = door_blocker;
            }
            continue;
        }
        if( score > best_score ) {
            best_score = score;
            best_target = idx;
        }
    }
    if( best_target < 0 ) {
        blocking_door_part = best_blocked_door;
    }
    return best_target;
}

int vehicle::find_exit_door_or_blocker( int from_part, const point_rel_ms &world_dir,
                                        bool &blocked_solid ) const
{
    blocked_solid = false;
    if( from_part < 0 || from_part >= static_cast<int>( parts.size() ) ) {
        return -1;
    }
    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const vehicle_part &from_vp = parts[from_part];
    const auto [lx_raw, ly_raw] = world_dir_to_local( pivot_rotation[0], world_dir );
    const double dir_len = std::hypot( lx_raw, ly_raw );
    if( dir_len < 1e-4 ) {
        return -1;
    }
    const double ulx = lx_raw / dir_len;
    const double uly = ly_raw / dir_len;
    const double fx = static_cast<double>( from_vp.mount.x() ) / scale;
    const double fy = static_cast<double>( from_vp.mount.y() ) / scale;
    const double tx = fx + ulx * 1.4;
    const double ty = fy + uly * 1.4;

    int closest_closed_door = -1;
    double closest_closed_t = 1e9;
    bool hit_solid_wall = false;
    double solid_t = 1e9;

    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        const vehicle_part &vp = parts[idx];
        if( vp.removed || vp.is_fake || vp.is_broken() ||
            vp.mount_level != from_vp.mount_level ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        const bool is_door = is_openable_door_part( vpi );
        const bool is_wall = vpi.has_flag( VPFLAG_OBSTACLE );
        if( !is_door && !is_wall ) {
            continue;
        }
        if( is_door && vp.open ) {
            continue;
        }
        const double ox = static_cast<double>( vp.mount.x() ) / scale;
        const double oy = static_cast<double>( vp.mount.y() ) / scale;
        const point eff_sz = effective_sub_size( vp );
        const double hx = eff_sz.x / ( 2.0 * scale );
        const double hy = eff_sz.y / ( 2.0 * scale );
        const double clearance = interior_walk_clearance( fx, fy, tx, ty, ox, oy, hx, hy );
        const double ohx = is_subtile() ? hx + clearance : 0.53;
        const double ohy = is_subtile() ? hy + clearance : 0.53;
        double t_hit = 0.0;
        if( segment_hits_subtile_box( fx, fy, tx, ty, ox, oy, ohx, ohy, t_hit, 0.0, 1.0 ) ) {
            if( is_door ) {
                if( t_hit < closest_closed_t ) {
                    closest_closed_t = t_hit;
                    closest_closed_door = idx;
                }
            } else if( !vpi.has_flag( VPFLAG_BOARDABLE ) ) {
                if( t_hit < solid_t ) {
                    solid_t = t_hit;
                    hit_solid_wall = true;
                }
            }
        }
    }
    if( closest_closed_door >= 0 && closest_closed_t <= solid_t ) {
        return closest_closed_door;
    }
    if( hit_solid_wall ) {
        blocked_solid = true;
    }
    return -1;
}

int vehicle::find_entry_seat_and_door( const tripoint_bub_ms &from_outside, const map &here,
                                       const tripoint_bub_ms &target_tile,
                                       int &blocking_door_part, bool &blocked_solid ) const
{
    blocking_door_part = -1;
    blocked_solid = false;
    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const tripoint_bub_ms origin_bub = pos_bub( here );
    const point_rel_ms rel_from = from_outside.xy() - origin_bub.xy();
    const auto [fx, fy] = world_dir_to_local( pivot_rotation[0], rel_from );
    const double from_lx = fx + static_cast<double>( pivot_anchor[0].x() ) / scale;
    const double from_ly = fy + static_cast<double>( pivot_anchor[0].y() ) / scale;
    const int target_level = target_tile.z() - origin_bub.z();

    const tripoint_rel_ms target_rel = target_tile - origin_bub;
    int best_seat = -1;
    double best_score = -1e9;
    int best_door_blocker = -1;
    double best_door_score = -1e9;
    bool best_was_solid = false;

    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        const vehicle_part &cand = parts[idx];
        if( cand.removed || cand.is_fake || !cand.is_available() ||
            cand.mount_level != target_level || cand.precalc[0] != target_rel ) {
            continue;
        }
        const vpart_info &vpi = cand.info();
        if( !can_stand_on_part( idx ) ) {
            continue;
        }
        const bool is_openable_door = is_openable_door_part( vpi );
        const bool cand_closed_door = vpi.has_flag( VPFLAG_OBSTACLE ) &&
                                      is_openable_door && !cand.open;
        if( vpi.has_flag( VPFLAG_OBSTACLE ) && !is_openable_door ) {
            continue;
        }
        const double sx = static_cast<double>( cand.mount.x() ) / scale;
        const double sy = static_cast<double>( cand.mount.y() ) / scale;
        const double dist_from = std::hypot( sx - from_lx, sy - from_ly );

        // Check perimeter door or wall between player outside and candidate seat
        int closed_door = cand_closed_door ? idx : -1;
        double closed_t = cand_closed_door ? 1.0 : 1e9;
        bool solid_wall = false;
        for( int obs_idx = 0; obs_idx < static_cast<int>( parts.size() ); ++obs_idx ) {
            if( obs_idx == idx ) {
                continue;
            }
            const vehicle_part &ovp = parts[obs_idx];
            if( ovp.removed || ovp.is_fake || ovp.is_broken() ||
                ovp.mount_level != target_level ) {
                continue;
            }
            const vpart_info &ovpi = ovp.info();
            const bool is_door = is_openable_door_part( ovpi );
            const bool is_wall = ovpi.has_flag( VPFLAG_OBSTACLE );
            if( !is_door && !is_wall ) {
                continue;
            }
            if( is_door && ovp.open ) {
                continue;
            }
            const double ox = static_cast<double>( ovp.mount.x() ) / scale;
            const double oy = static_cast<double>( ovp.mount.y() ) / scale;
            const point oeff_sz = effective_sub_size( ovp );
            const double hx = oeff_sz.x / ( 2.0 * scale );
            const double hy = oeff_sz.y / ( 2.0 * scale );
            const double clearance = interior_walk_clearance( from_lx, from_ly, sx, sy, ox, oy, hx, hy );
            const double ohx = is_subtile() ? hx + clearance : 0.53;
            const double ohy = is_subtile() ? hy + clearance : 0.53;
            double t_hit = 0.0;
            if( segment_hits_subtile_box( from_lx, from_ly, sx, sy, ox, oy, ohx, ohy, t_hit, 0.0, 1.0 ) ) {
                if( is_door ) {
                    if( t_hit < closed_t ) {
                        closed_t = t_hit;
                        closed_door = obs_idx;
                    }
                } else if( !ovpi.has_flag( VPFLAG_BOARDABLE ) ) {
                    solid_wall = true;
                }
            }
        }
        if( solid_wall ) {
            best_was_solid = true;
            continue;
        }
        if( closed_door >= 0 ) {
            const double door_score = -dist_from;
            if( best_door_blocker < 0 || door_score > best_door_score ) {
                best_door_score = door_score;
                best_door_blocker = closed_door;
            }
            continue;
        }
        double score = -dist_from;
        if( cand.has_flag( vp_flag::passenger_flag ) ) {
            score -= 0.8;
        }
        if( score > best_score ) {
            best_score = score;
            best_seat = idx;
        }
    }
    if( best_seat < 0 ) {
        if( best_door_blocker >= 0 ) {
            blocking_door_part = best_door_blocker;
        } else if( best_was_solid ) {
            blocked_solid = true;
        }
    }
    return best_seat;
}

int vehicle::find_directional_door_part( const Character &who, const point_rel_ms &world_dir,
        bool want_open ) const
{
    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const int passenger_part = find_passenger_part( who );
    const auto [lx_raw, ly_raw] = world_dir_to_local( pivot_rotation[0], world_dir );
    const double dir_len = std::hypot( lx_raw, ly_raw );

    double ref_x = 0.0;
    double ref_y = 0.0;
    int ref_level = 0;
    if( passenger_part >= 0 ) {
        ref_x = static_cast<double>( parts[passenger_part].mount.x() ) / scale;
        ref_y = static_cast<double>( parts[passenger_part].mount.y() ) / scale;
        ref_level = parts[passenger_part].mount_level;
    } else {
        const tripoint_rel_ms rel_who = who.pos_abs() - pos_abs();
        const auto [wx, wy] = world_dir_to_local( pivot_rotation[0], rel_who.xy() );
        ref_x = wx + static_cast<double>( pivot_anchor[0].x() ) / scale;
        ref_y = wy + static_cast<double>( pivot_anchor[0].y() ) / scale;
        ref_level = rel_who.z();
    }

    int best_part = -1;
    double best_score = -1e9;
    for( int idx = 0; idx < static_cast<int>( parts.size() ); ++idx ) {
        const vehicle_part &vp = parts[idx];
        if( vp.removed || vp.is_fake || !vp.is_available() || vp.mount_level != ref_level ) {
            continue;
        }
        const vpart_info &vpi = vp.info();
        if( !is_openable_door_part( vpi ) ) {
            continue;
        }
        if( want_open ? ( vp.open != 0 ) : ( vp.open == 0 ) ) {
            continue;
        }
        const double dx = static_cast<double>( vp.mount.x() ) / scale - ref_x;
        const double dy = static_cast<double>( vp.mount.y() ) / scale - ref_y;
        const double dist = std::hypot( dx, dy );
        const double max_dist = passenger_part >= 0 ? 1.35 : 1.45;
        if( dist > max_dist ) {
            continue;
        }
        double score = -dist;
        if( dir_len >= 1e-4 && dist >= 0.05 ) {
            const double dot = ( dx * ( lx_raw / dir_len ) + dy * ( ly_raw / dir_len ) ) / dist;
            if( dot < ( passenger_part >= 0 ? 0.60 : 0.55 ) ) {
                continue;
            }
            score += dot * 2.0;
        }
        if( score > best_score ) {
            best_score = score;
            best_part = idx;
        }
    }
    return best_part;
}

units::mass vehicle::weight_on_wheels( map &here ) const
{
    const units::mass vehicle_mass = total_mass( here );
    units::mass animal_mass = 0_gram;
    for( const int e : engines ) {
        const vehicle_part &vp = parts[e];
        if( vp.info().fuel_type == fuel_type_animal ) {
            monster *mon = get_monster( here, e );
            if( mon != nullptr && mon->has_effect( effect_harnessed ) ) {
                animal_mass += mon->get_weight();
            }
        }
    }
    return enchantment_cache.modify_value( enchant_vals::mod::TOTAL_WEIGHT,
                                           vehicle_mass - animal_mass );
}

const point_rel_ms &vehicle::rotated_center_of_mass( map &here ) const
{
    // TODO: Bring back caching of this point
    calc_mass_center( here, true );

    return mass_center_precalc;
}

const point_rel_ms &vehicle::local_center_of_mass( map &here ) const
{
    if( mass_center_no_precalc_dirty ) {
        calc_mass_center( here, false );
    }

    return mass_center_no_precalc;
}

point_rel_ms vehicle::pivot_displacement() const
{
    // precalc_mounts always produces a result that puts the pivot point at (0,0).
    // If the pivot point changes, this artificially moves the vehicle, as the position
    // of the old pivot point will appear to move from (posx+0, posy+0) to some other point
    // (posx+dx,posy+dy) even if there is no change in vehicle position or rotation.
    // This method finds that movement so it can be canceled out when actually moving
    // the vehicle.

    // rotate the old pivot point around the new pivot point with the old rotation angle
    tripoint_rel_ms dp;
    coord_translate( pivot_rotation[0], pivot_anchor[1], pivot_anchor[0], dp );
    return dp.xy();
}

int64_t vehicle::fuel_left( map &here, const itype_id &ftype,
                            const std::function<bool( const vehicle_part & )> &filter ) const
{
    int64_t fl = 0;
    if( ftype == fuel_type_battery ) {
        for( const std::pair<const vehicle *const, float> &pair : search_connected_vehicles( here ) ) {
            const vehicle &veh = *pair.first;
            const float loss = pair.second;
            for( const int part_idx : veh.batteries ) {
                const vehicle_part &vp = veh.parts[part_idx];
                if( vp.ammo_current() != fuel_type_battery || !filter( vp ) ) {
                    continue;
                }
                fl += vp.ammo_remaining( ) * ( 1.0f - loss );
            }
        }
        return fl;
    }

    for( const int i : fuel_containers ) {
        const vehicle_part &part = parts[i];
        if( part.ammo_current() != ftype ||
            // don't count frozen liquid
            ( !part.base.empty() && part.is_tank() &&
              part.base.legacy_front().made_of( phase_id::SOLID ) ) || !filter( part ) ||
            part.has_flag( vp_flag::carried_flag ) ) {
            continue;
        }
        fl += part.ammo_remaining( );
    }

    //muscle engines have infinite fuel
    if( ftype == fuel_type_muscle ) {
        Character *driver = get_driver( here );
        if( !driver || driver->is_dead_state() ) {
            return fl;
        }
        const optional_vpart_position vp = here.veh_at( driver->pos_bub() );

        //if the engine in the tile is a muscle engine, and someone is ready to control this vehicle
        if( vp && &vp->vehicle() == this ) {
            const int p = avail_part_with_feature( vp->part_index(), VPFLAG_ENGINE );
            if( p >= 0 ) {
                const vehicle_part &vp = parts[p];
                const vpart_info &vpi = vp.info();
                if( vp.enabled && vpi.fuel_type == fuel_type_muscle ) {
                    // intact limbs allow using muscle engines from working
                    if( ( vpi.has_flag( "MUSCLE_LEGS" ) && driver->get_working_leg_count() >= 2 ) ||
                        ( vpi.has_flag( "MUSCLE_ARMS" ) && driver->has_two_arms_lifting() ) ) {
                        fl += 10;
                    }
                }
            }
        }
        // As do any other engine flagged as perpetual
    } else if( item( ftype ).has_flag( flag_PERPETUAL ) ) {
        fl += 10;
    }

    return fl;
}

int vehicle::engine_fuel_left( map &here, const vehicle_part &vp ) const
{
    return fuel_left( here, vp.fuel_current() );
}

int vehicle::fuel_capacity( map &here, const itype_id &ftype ) const
{
    if( ftype == fuel_type_battery ) { // batteries get special treatment due to power cables
        int64_t capacity = 0;
        for( const std::pair<const vehicle *const, float> &pair : search_connected_vehicles( here ) ) {
            const vehicle &veh = *pair.first;
            for( const int part_idx : veh.batteries ) {
                const vehicle_part &vp = veh.parts[part_idx];
                capacity += vp.ammo_capacity( fuel_type_battery->ammo->type );
            }
        }
        return capacity;
    }
    const vehicle_part_range vpr = get_all_parts();
    return std::accumulate( vpr.begin(), vpr.end(), int64_t { 0 },
    [&ftype]( const int64_t &lhs, const vpart_reference & rhs ) {
        if( rhs.part().ammo_current() == ftype && ftype->ammo &&
            !rhs.part().has_flag( vp_flag::carried_flag ) ) {
            return lhs + rhs.part().ammo_capacity( ftype->ammo->type );
        }
        return lhs;
    } );
}

int vehicle::drain( map &here, const itype_id &ftype, int amount,
                    const std::function<bool( vehicle_part & )> &filter,
                    bool apply_loss )
{
    return vehicle::drain( &here, ftype, amount, filter, apply_loss );
}

int vehicle::drain( map *here, const itype_id &ftype, int amount,
                    const std::function<bool( vehicle_part & )> &filter,
                    bool apply_loss )
{
    if( ftype == fuel_type_battery ) {
        // Batteries get special handling to take advantage of jumper
        // cables -- discharge_battery knows how to recurse properly
        // (including taking cable power loss into account).
        int remnant = discharge_battery( *here, amount, apply_loss );

        // discharge_battery returns amount of charges that were not
        // found anywhere in the power network, whereas this function
        // returns amount of charges consumed; simple subtraction.
        return amount - remnant;
    }

    int drained = 0;
    for( vehicle_part &p : parts ) {
        if( !filter( p ) ) {
            continue;
        }
        if( amount <= 0 ) {
            break;
        }
        if( p.ammo_current() == ftype ) {
            int qty = p.ammo_consume( amount, here, here->get_bub( abs_part_pos( p ) ) );
            drained += qty;
            amount -= qty;
        }
    }

    invalidate_mass();
    return drained;
}

int vehicle::drain( map &here, const int index, int amount, bool apply_loss )
{
    if( index < 0 || index >= static_cast<int>( parts.size() ) ) {
        debugmsg( "Tried to drain an invalid part index: %d", index );
        return 0;
    }
    vehicle_part &pt = parts[index];
    if( pt.ammo_current() == fuel_type_battery ) {
        //return_true< vehicle_part &> is needed because apply_loss needs to be last arg
        //to not break existing code, but C++ requires you also invoke all optional
        //arguments to the left of any invoked. make sure to change this if the default for
        //filters in the function above ever changes
        return drain( here, fuel_type_battery, amount, return_true< vehicle_part &>, apply_loss );
    }
    if( !pt.is_tank() || !pt.ammo_remaining( ) ) {
        debugmsg( "Tried to drain something without any liquid: %s amount: %d ammo: %d",
                  pt.name(), amount, pt.ammo_remaining( ) );
        return 0;
    }

    const int drained = pt.ammo_consume( amount, &here, bub_part_pos( here, pt ) );
    invalidate_mass();
    return drained;
}

units::power vehicle::basic_consumption( map &here, const itype_id &ftype ) const
{
    units::power fcon = 0_W;
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( !is_engine_type_on( vp, ftype ) ) {
            continue;
        }
        if( vp.ammo_current() == fuel_type_battery && part_epower( vp ) >= 0_W ) {
            fcon -= part_epower( vp ); // Electric engine - use epower instead
        } else if( !is_perpetual_type( vp ) ) {
            fcon += part_vpower_w( here,  vp );
            if( vp.has_fault_flag( "DOUBLE_FUEL_CONSUMPTION" ) ) {
                fcon *= 2;
            }
        }
    }
    return fcon;
}

int vehicle::consumption_per_hour( const itype_id &ftype, units::energy fuel_per_s ) const
{
    item fuel = item( ftype );
    if( fuel_per_s == 0_J || fuel.has_flag( flag_PERPETUAL ) || !engine_on ) {
        return 0;
    }

    units::energy energy_per_h = fuel_per_s * 3600;
    units::energy energy_per_liter = fuel.get_base_material().get_fuel_data().energy;

    return -1000 * energy_per_h / energy_per_liter;
}

double vehicle::operating_altitude( const map &here ) const
{
    const tripoint_bub_ms position = pos_bub( here );
    if( north_america::elevation_active() ) {
        if( const auto flight_height = flight_altitude() ) {
            return *flight_height;
        }
        return north_america::altitude_at( here, position );
    }
    return position.z() * north_america::floor_height_m;
}

units::power vehicle::total_power( map &here, const bool fueled, const bool safe ) const
{
    if( engines.empty() ) {
        return 0_W;
    }
    return total_power_at_altitude( here, fueled, safe, operating_altitude( here ) );
}

units::power vehicle::total_power_at_altitude( map &here, bool fueled, bool safe,
        double altitude_m ) const
{
    const double density = north_america::air_density_ratio_at_height( altitude_m );
    units::power pwr = 0_W;
    int count = 0;

    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( is_engine_on( vp ) && ( !fueled || engine_fuel_left( here, vp ) ) ) {
            int m2c = safe ? vp.info().engine_info->m2c : 100;
            if( vp.has_fault_flag( "REDUCE_ENG_POWER" ) ) {
                m2c *= 0.6;
            }
            units::power output = part_vpower_w( here, vp ) * m2c / 100;
            const vpslot_engine &engine = *vp.info().engine_info;
            if( engine.turbine ) {
                output *= std::min( 1.0, std::pow( density, 0.7 ) );
            } else if( is_engine_type_combustion( vp ) && !vp.info().fuel_type.is_null() &&
                       vp.info().fuel_type->phase != phase_id::SOLID ) {
                const double rated_density = engine.altitude_compensation_m > 0 ?
                                             north_america::air_density_ratio_at_height( engine.altitude_compensation_m ) :
                                             1.0;
                output *= std::min( 1.0, density / rated_density );
            }
            pwr += output;
            count++;
        }
    }

    for( const int p : alternators ) {
        const vehicle_part &vp = parts[p];
        if( is_alternator_on( here, vp ) ) {
            pwr += part_vpower_w( here, vp ); // alternators have negative power
        }
    }
    pwr = std::max( 0_W, pwr );

    if( count > 1 && !uses_road_transmission() && !tags.count( "DRIVELINE_REQUIRED" ) ) {
        pwr = pwr * 4 / ( 4 + count - 1 );
    }
    return pwr;
}

units::power vehicle::wheel_power( map &here, bool fueled, bool safe ) const
{
    if( tags.count( "DRIVELINE_REQUIRED" ) && driven_wheels().empty() ) {
        return 0_W;
    }
    const int gearbox_part = transmission_part();
    if( uses_road_transmission() &&
        ( ( gearbox_part < 0 && tags.count( "TRANSMISSION_REQUIRED" ) ) ||
          ( gearbox_part >= 0 && !parts[gearbox_part].is_available() ) ) ) {
        return 0_W;
    }
    const double gearbox = uses_road_transmission() ? transmission().efficiency : 1.0;
    return total_power( here, fueled, safe ) * gearbox * driveline_efficiency();
}

bool vehicle::is_moving() const
{
    return velocity != 0;
}

bool vehicle::can_use_rails( map &here ) const
{
    // do not allow vehicles without rail wheels or with mixed wheels
    bool can_use = !rail_wheelcache.empty() && wheelcache.size() == rail_wheelcache.size();
    if( !can_use ) {
        return false;
    }
    bool is_wheel_on_rail = false;
    for( int part_index : rail_wheelcache ) {
        // at least one wheel should be on track
        if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_RAIL, bub_part_pos( here, part_index ) ) ) {
            is_wheel_on_rail = true;
            break;
        }
    }
    return is_wheel_on_rail;
}

int vehicle::transmission_part() const
{
    for( int i = 0; i < part_count(); ++i ) {
        if( !parts[i].removed && !parts[i].is_fake && parts[i].info().transmission_info ) {
            return i;
        }
    }
    return -1;
}

const vpslot_transmission &vehicle::transmission() const
{
    // Older saves and mod prototypes retain a usable automatic driveline.
    static const vpslot_transmission legacy;
    const int index = transmission_part();
    return index >= 0 ? *parts[index].info().transmission_info : legacy;
}

bool vehicle::uses_road_transmission() const
{
    if( wheelcache.empty() || is_watercraft() || has_part( "ROTOR" ) || has_part( "BALLOON" ) ||
        has_part( "PROPELLER" ) ) {
        return false;
    }
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( is_engine_type_combustion( vp ) && vp.info().engine_info->rated_rpm > 0 &&
            !vp.info().engine_info->turbine ) {
            return true;
        }
    }
    return false;
}

bool vehicle::has_gear_selector() const
{
    return std::any_of( parts.begin(), parts.end(), []( const vehicle_part & p ) {
        return !p.removed && !p.is_fake && !p.has_flag( vp_flag::carried_flag ) &&
               p.is_available() && p.info().has_flag( "GEAR_SELECTOR" );
    } );
}

void vehicle::configure_driveline( map &here, const std::string &layout,
                                   const std::string &orientation, const std::string &selector )
{
    if( wheelcache.empty() || engines.empty() || is_watercraft() || is_aircraft( here ) ) {
        return;
    }
    int front = std::numeric_limits<int>::min();
    std::map<int, point_rel_ms> axles;
    for( const int p : wheelcache ) {
        const vehicle_part &wheel = parts[p];
        front = std::max( front, wheel.mount.x() );
        axles.emplace( wheel.mount.x(), wheel.mount );
    }
    const point_rel_ms power_mount = parts[engines.front()].mount;
    std::set<int> local_axles;
    for( const int engine : engines ) {
        int local_axle = axles.begin()->first;
        for( const auto &axle : axles ) {
            if( std::abs( axle.first - parts[engine].mount.x() ) <
                std::abs( local_axle - parts[engine].mount.x() ) ) {
                local_axle = axle.first;
            }
        }
        local_axles.insert( local_axle );
    }
    for( const int p : engines ) {
        if( !orientation.empty() && parts[p].info().has_flag( "SELECTABLE_ORIENTATION" ) ) {
            parts[p].direction = orientation == "transverse" ? 90_degrees : 0_degrees;
        }
    }
    bool remote = false;
    for( const auto &axle : axles ) {
        const bool selected = axles.size() == 1 || layout == "AWD" ||
                              ( layout == "FWD" && axle.first == front ) ||
                              ( layout == "RWD" && axle.first != front );
        if( selected ) {
            remote = remote || !local_axles.count( axle.first );
            const int installed = install_part( here, tripoint_rel_ms( axle.second, 0 ),
                                                vpart_axle_differential );
            if( installed < 0 ) {
                debugmsg( "Cannot install differential in prototype %s at %d,%d", name,
                          axle.second.x(), axle.second.y() );
            }
        }
    }
    if( remote ) {
        if( install_part( here, tripoint_rel_ms( power_mount, 0 ), vpart_drive_shaft ) < 0 ) {
            debugmsg( "Cannot install propeller shaft in prototype %s", name );
        }
        const vehicle_part &power_unit = parts[engines.front()];
        const bool transverse = power_unit.info().has_flag( "SELECTABLE_ORIENTATION" ) &&
                                std::abs( units::sin( power_unit.direction ) ) > 0.5;
        if( layout == "AWD" || transverse ) {
            if( install_part( here, tripoint_rel_ms( power_mount, 0 ),
                              vpart_transfer_case ) < 0 ) {
                debugmsg( "Cannot install transfer case in prototype %s", name );
            }
        }
    }
    point_rel_ms control_mount;
    bool found_controls = false;
    for( const vehicle_part &p : parts ) {
        if( !p.removed && p.info().has_flag( "CONTROLS" ) ) {
            control_mount = p.mount;
            found_controls = true;
            break;
        }
    }
    if( found_controls && !has_gear_selector() ) {
        if( install_part( here, tripoint_rel_ms( control_mount, 0 ),
                          vpart_id( selector == "column" ? "gear_shifter_column" : "gear_shifter" ) ) < 0 ) {
            debugmsg( "Cannot install gear selector in prototype %s", name );
        }
    }
    refresh();
}

void vehicle::configure_exhaust( map &here )
{
    if( wheelcache.empty() || is_aircraft( here ) || is_watercraft() || has_part( "EXHAUST_PIPE" ) ) {
        return;
    }
    std::vector<int> sources;
    for( const int engine : engines ) {
        if( parts[engine].mount_level == 0 && is_engine_type_combustion( parts[engine] ) &&
            !parts[engine].is_fake && !parts[engine].has_flag( vp_flag::carried_flag ) ) {
            sources.push_back( engine );
        }
    }
    if( sources.empty() ) {
        return;
    }
    std::vector<int> frames;
    for( int i = 0; i < part_count(); ++i ) {
        const vehicle_part &vp = parts[i];
        if( !vp.removed && !vp.is_fake && vp.mount_level == 0 &&
            !vp.has_flag( vp_flag::carried_flag ) && !vp.info().has_flag( "PROTRUSION" ) &&
            vp.info().location == vpart_location_structure ) {
            frames.push_back( i );
        }
    }
    if( frames.empty() ) {
        return;
    }
    const bool motorcycle = wheelcache.size() == 2 &&
                            parts[wheelcache.front()].mount.y() == parts[wheelcache.back()].mount.y();
    std::vector<int> outlets;
    for( const int muffler : mufflers ) {
        if( parts[muffler].mount_level == 0 && !parts[muffler].is_fake ) {
            outlets.push_back( muffler );
        }
    }
    if( outlets.empty() ) {
        const int engine_y = parts[sources.front()].mount.y();
        const int rear = *std::min_element( frames.begin(), frames.end(), [&]( int a, int b ) {
            const point_rel_ms &pa = parts[a].mount;
            const point_rel_ms &pb = parts[b].mount;
            return pa.x() != pb.x() ? pa.x() < pb.x() :
                   std::abs( pa.y() - engine_y ) < std::abs( pb.y() - engine_y );
        } );
        const int installed = install_part( here, parts[rear].mount_pos3(),
                                            vpart_id( motorcycle ? "muffler_motorcycle" : "muffler" ) );
        if( installed < 0 ) {
            debugmsg( "Cannot install exhaust outlet in prototype %s", name );
            return;
        }
        outlets.push_back( installed );
    }
    std::vector<std::vector<int>> neighbors( frames.size() );
    for( size_t a = 0; a < frames.size(); ++a ) {
        for( size_t b = a + 1; b < frames.size(); ++b ) {
            const point_rel_ms delta = parts[frames[a]].mount - parts[frames[b]].mount;
            if( sub_footprints_touch( parts[frames[a]], parts[frames[b]] ) &&
                std::abs( delta.x() ) + std::abs( delta.y() ) <= ( is_subtile() ? 6 : 1 ) ) {
                neighbors[a].push_back( static_cast<int>( b ) );
                neighbors[b].push_back( static_cast<int>( a ) );
            }
        }
    }
    std::set<int> route;
    std::map<int, int> onward;
    bool short_sections = motorcycle;
    for( const int engine : sources ) {
        int start = -1;
        for( size_t i = 0; i < frames.size(); ++i ) {
            if( parts[frames[i]].mount == parts[engine].mount ) {
                start = static_cast<int>( i );
                break;
            }
        }
        if( start < 0 ) {
            continue;
        }
        std::vector<int> parent( frames.size(), -1 );
        std::queue<int> pending;
        parent[start] = start;
        pending.push( start );
        while( !pending.empty() ) {
            const int current = pending.front();
            pending.pop();
            for( const int next : neighbors[current] ) {
                if( parent[next] < 0 ) {
                    parent[next] = current;
                    pending.push( next );
                }
            }
        }
        for( const int outlet : outlets ) {
            for( size_t i = 0; i < frames.size(); ++i ) {
                if( parts[frames[i]].mount != parts[outlet].mount || parent[i] < 0 ) {
                    continue;
                }
                int current = static_cast<int>( i );
                route.insert( current );
                while( current != start ) {
                    const int previous = parent[current];
                    const point_rel_ms delta = parts[frames[current]].mount - parts[frames[previous]].mount;
                    short_sections = short_sections &&
                                     std::abs( delta.x() ) + std::abs( delta.y() ) <= 4;
                    onward.emplace( previous, current );
                    route.insert( previous );
                    current = previous;
                }
                break;
            }
        }
    }
    const vpart_id pipe( short_sections ? "exhaust_pipe_short" : "exhaust_pipe" );
    for( const int node : route ) {
        const int frame = frames[node];
        const int installed = install_part( here, parts[frame].mount_pos3(), pipe );
        if( installed < 0 ) {
            debugmsg( "Cannot install exhaust pipe in prototype %s at %d,%d", name,
                      parts[frame].mount.x(), parts[frame].mount.y() );
            continue;
        }
        const auto next = onward.find( node );
        if( next != onward.end() &&
            parts[frames[next->second]].mount.y() != parts[frame].mount.y() ) {
            parts[installed].direction = 90_degrees;
        }
    }
}

std::vector<int> vehicle::driven_wheels() const
{
    std::vector<int> healthy;
    std::set<int> axles;
    for( const int p : wheelcache ) {
        const vehicle_part &wheel = parts[p];
        if( wheel.removed || wheel.is_fake || wheel.has_flag( vp_flag::carried_flag ) ) {
            continue;
        }
        axles.insert( wheel.mount.x() );
        if( wheel.is_available() ) {
            healthy.push_back( p );
        }
    }
    if( !tags.count( "DRIVELINE_REQUIRED" ) || axles.empty() ) {
        return healthy;
    }
    const vehicle_part *engine = nullptr;
    for( const int p : engines ) {
        const vehicle_part &candidate = parts[p];
        if( !candidate.has_flag( vp_flag::carried_flag ) && candidate.is_available() &&
            ( !engine || candidate.info().power > engine->info().power ) ) {
            engine = &candidate;
        }
    }
    if( !engine ) {
        return {};
    }
    std::set<int> local_axles;
    for( const int p : engines ) {
        const vehicle_part &source = parts[p];
        if( source.has_flag( vp_flag::carried_flag ) || !source.is_available() ||
            ( engine_on && !is_engine_on( source ) ) ) {
            continue;
        }
        int local_axle = *axles.begin();
        for( const int axle : axles ) {
            if( std::abs( axle - source.mount.x() ) < std::abs( local_axle - source.mount.x() ) ) {
                local_axle = axle;
            }
        }
        local_axles.insert( local_axle );
    }
    std::set<int> differentials;
    std::set<int> live_differentials;
    bool shaft = false;
    bool transfer = false;
    bool transfer_present = false;
    for( const vehicle_part &p : parts ) {
        if( p.removed || p.is_fake || p.has_flag( vp_flag::carried_flag ) || p.mount_level != 0 ) {
            continue;
        }
        if( p.info().has_flag( "DRIVE_DIFFERENTIAL" ) && axles.count( p.mount.x() ) ) {
            differentials.insert( p.mount.x() );
            if( p.is_available() ) {
                live_differentials.insert( p.mount.x() );
            }
        }
        shaft = shaft || ( p.is_available() && p.info().has_flag( "DRIVE_SHAFT" ) );
        if( p.info().has_flag( "TRANSFER_CASE" ) ) {
            transfer_present = true;
            transfer = transfer || p.is_available();
        }
    }
    const bool transverse = engine->info().has_flag( "SELECTABLE_ORIENTATION" ) &&
                            std::abs( units::sin( engine->direction ) ) > 0.5;
    const bool local_driven_axle = std::any_of( differentials.begin(), differentials.end(),
    [&]( int axle ) {
        return local_axles.count( axle ) != 0;
    } );
    const bool remote_drive = shaft && ( transfer ||
                                         ( !local_driven_axle && !transverse && !transfer_present ) );
    std::vector<int> result;
    for( const int p : healthy ) {
        const int axle = parts[p].mount.x();
        if( live_differentials.count( axle ) && ( local_axles.count( axle ) || remote_drive ) ) {
            result.push_back( p );
        }
    }
    return result;
}

std::string vehicle::drive_layout() const
{
    const std::vector<int> driven = driven_wheels();
    if( driven.empty() ) {
        return "disconnected";
    }
    int front = std::numeric_limits<int>::min();
    int rear = std::numeric_limits<int>::max();
    for( const int p : wheelcache ) {
        front = std::max( front, parts[p].mount.x() );
        rear = std::min( rear, parts[p].mount.x() );
    }
    const double middle = ( static_cast<double>( front ) + rear ) / 2;
    bool front_drive = false;
    bool rear_drive = false;
    for( const int p : driven ) {
        front_drive = front_drive || parts[p].mount.x() > middle;
        rear_drive = rear_drive || parts[p].mount.x() <= middle;
    }
    return front_drive && rear_drive ? "AWD" : front_drive ? "FWD" : "RWD";
}

double vehicle::driveline_efficiency() const
{
    if( !tags.count( "DRIVELINE_REQUIRED" ) ) {
        return 1.0;
    }
    bool shaft = false;
    bool transfer = false;
    for( const vehicle_part &p : parts ) {
        if( p.removed || p.is_fake || p.has_flag( vp_flag::carried_flag ) ||
            p.mount_level != 0 || !p.is_available() ) {
            continue;
        }
        shaft = shaft || p.info().has_flag( "DRIVE_SHAFT" );
        transfer = transfer || p.info().has_flag( "TRANSFER_CASE" );
    }
    return 0.97 * ( shaft ? 0.98 : 1.0 ) * ( transfer ? 0.97 : 1.0 );
}

double vehicle::driven_axle_load( map &here, double acceleration ) const
{
    if( !tags.count( "DRIVELINE_REQUIRED" ) || wheelcache.empty() ) {
        return 1.0;
    }
    int front = std::numeric_limits<int>::min();
    int rear = std::numeric_limits<int>::max();
    for( const int p : wheelcache ) {
        front = std::max( front, parts[p].mount.x() );
        rear = std::min( rear, parts[p].mount.x() );
    }
    if( front == rear ) {
        return driven_wheels().empty() ? 0.0 : 1.0;
    }
    const double span = static_cast<double>( front ) - rear;
    const double wheelbase = span / ( is_subtile() ? 8.0 : 1.0 );
    const double static_front = std::clamp( ( local_center_of_mass( here ).x() - rear ) / span,
                                            0.05, 0.95 );
    const double direction = velocity < 0 || ( velocity == 0 && cruise_velocity < 0 ) ? -1 : 1;
    // A representative road-car centre-of-gravity height; axle loads sum to total weight.
    const double transfer = direction * acceleration * 0.55 / ( 9.81 * wheelbase );
    const double front_load = std::clamp( static_front - transfer, 0.05, 0.95 );
    const double middle = ( static_cast<double>( front ) + rear ) / 2;
    int front_wheels = 0;
    int rear_wheels = 0;
    int driven_front = 0;
    int driven_rear = 0;
    for( const int p : wheelcache ) {
        parts[p].mount.x() > middle ? ++front_wheels : ++rear_wheels;
    }
    for( const int p : driven_wheels() ) {
        parts[p].mount.x() > middle ? ++driven_front : ++driven_rear;
    }
    return front_load * driven_front / std::max( 1, front_wheels ) +
           ( 1 - front_load ) * driven_rear / std::max( 1, rear_wheels );
}

double vehicle::driven_wheel_radius() const
{
    double radius = 0;
    int count = 0;
    const std::vector<int> driven = driven_wheels();
    for( int p : driven.empty() ? wheelcache : driven ) {
        const vehicle_part &wheel = parts[p];
        if( wheel.is_available() && wheel.get_base().type->wheel ) {
            const auto &data = wheel.info().wheel_info;
            radius += data && data->tire ? data->tire->diameter_m() / 2.0 :
                      wheel.get_base().type->wheel->diameter * 0.0254 / 2.0;
            ++count;
        }
    }
    return count > 0 ? std::max( 0.1, radius / count ) : 0.3;
}

double vehicle::tire_grip( map &here, bool driven_only ) const
{
    const std::vector<int> wheels = driven_only ? driven_wheels() : wheelcache;
    double grip = 0;
    int count = 0;
    for( const int index : wheels ) {
        const vehicle_part &wheel = parts[index];
        if( !wheel.is_available() || wheel.is_fake || wheel.has_flag( vp_flag::carried_flag ) ) {
            continue;
        }
        const tripoint_bub_ms position = bub_part_pos( here, wheel );
        const bool ice = here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_THICK_ICE, position ) ||
                         here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_THIN_ICE, position );
        double coefficient = ice ? 0.85 * 0.25 : 0.85;
        if( wheel.info().wheel_info && wheel.info().wheel_info->tire ) {
            const vpslot_tire &tire = *wheel.info().wheel_info->tire;
            if( ice ) {
                coefficient = tire.ice_grip;
            } else if( here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_DIGGABLE, position ) ||
                       !here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FLAT, position ) ) {
                coefficient = tire.offroad_grip;
            } else if( here.is_outside( position ) && get_weather().weather_id->rains &&
                       get_weather().weather_id->precip != precip_class::none ) {
                coefficient = tire.wet_grip;
            } else {
                coefficient = tire.dry_grip;
            }
        }
        grip += coefficient;
        ++count;
    }
    return count > 0 ? grip / count : 0.0;
}

int vehicle::engine_redline( const vehicle_part &vp ) const
{
    const vpslot_engine &engine = *vp.info().engine_info;
    return engine.redline_rpm > 0 ? engine.redline_rpm :
           std::max( engine.idle_rpm + 1000, static_cast<int>( engine.rated_rpm * 1.12 ) );
}

double vehicle::engine_rpm( const vehicle_part &vp, double speed_mps, int gear ) const
{
    const vpslot_engine &engine = *vp.info().engine_info;
    if( !engine_on || !is_engine_on( vp ) ) {
        return 0;
    }
    if( speed_mps < 0 ) {
        speed_mps = std::abs( vmiph_to_mps( velocity ) );
    }
    if( !uses_road_transmission() ) {
        return std::max( engine.idle_rpm, engine.rated_rpm ) *
               ( 0.3 + 0.7 * std::clamp( engine_load, 0.0, 1.0 ) );
    }
    const vpslot_transmission &box = transmission();
    gear = gear < 0 ? transmission_gear : gear;
    if( gear == 0 ) {
        return engine.idle_rpm;
    }
    const double wheel_rpm = speed_mps * 60.0 / ( 2.0 * M_PI * driven_wheel_radius() );
    double ratio = box.ratios[std::clamp( gear, 1, static_cast<int>( box.ratios.size() ) ) - 1];
    if( velocity < 0 ) {
        ratio = box.reverse_ratio;
    } else if( box.type == "CVT" ) {
        const double target = engine.idle_rpm + ( engine.rated_rpm - engine.idle_rpm ) *
                              std::clamp( engine_load, 0.15, 1.0 );
        ratio = std::clamp( target / std::max( 1.0, wheel_rpm * box.final_drive ),
                            box.cvt_min_ratio, box.cvt_max_ratio );
    }
    const double launch_rpm = speed_mps < 2.5 && engine_load > 0.6 ?
                              std::min( engine_redline( vp ) * 0.45,
                                        engine.peak_torque_rpm > 0 ? engine.peak_torque_rpm : engine.rated_rpm * 0.65 ) :
                              engine.idle_rpm;
    return std::max( launch_rpm, wheel_rpm * ratio * box.final_drive );
}

double vehicle::wheel_drive_force( map &here, double speed_mps, bool fueled, int gear,
                                   bool safe ) const
{
    if( tags.count( "DRIVELINE_REQUIRED" ) && driven_wheels().empty() ) {
        return 0;
    }
    const double available_power = units::to_watt( total_power( here, fueled, safe ) );
    const bool explicit_gear = gear >= 0;
    const bool reverse = !explicit_gear && velocity < 0;
    gear = explicit_gear ? gear : transmission_gear;
    const double radius = driven_wheel_radius();
    if( !uses_road_transmission() ) {
        return std::max( 0.0, available_power ) * driveline_efficiency() /
               std::max( 2.5, speed_mps );
    }
    const int index = transmission_part();
    if( gear == 0 || ( index >= 0 && !parts[index].is_available() ) ||
        ( index < 0 && tags.count( "TRANSMISSION_REQUIRED" ) ) ) {
        return 0;
    }
    const vpslot_transmission &box = transmission();
    double force = 0;
    double rated_power = 0;
    for( int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( !is_engine_on( vp ) || ( fueled && !engine_fuel_left( here, vp ) ) ) {
            continue;
        }
        const double power = units::to_watt( part_vpower_w( here, vp ) );
        rated_power += power;
        if( !is_engine_type_combustion( vp ) || vp.info().engine_info->rated_rpm <= 0 ) {
            force += power / std::max( 2.5, speed_mps );
            continue;
        }
        const vpslot_engine &engine = *vp.info().engine_info;
        const double redline = engine_redline( vp );
        double ratio = reverse ? box.reverse_ratio :
                       box.ratios[std::clamp( gear, 1, static_cast<int>( box.ratios.size() ) ) - 1];
        const double wheel_rpm = speed_mps * 60.0 / ( 2.0 * M_PI * radius );
        const double continuous = engine.continuous_rpm > 0 ? engine.continuous_rpm : redline * 0.9;
        if( !reverse && box.type == "CVT" ) {
            const double target = safe ? continuous : explicit_gear ? engine.rated_rpm :
                                  engine.idle_rpm + ( engine.rated_rpm - engine.idle_rpm ) *
                                  std::clamp( engine_load, 0.15, 1.0 );
            ratio = std::clamp( target / std::max( 1.0, wheel_rpm * box.final_drive ),
                                box.cvt_min_ratio, box.cvt_max_ratio );
        }
        const double coupled_rpm = std::max( static_cast<double>( engine.idle_rpm ),
                                             wheel_rpm * ratio * box.final_drive );
        if( coupled_rpm >= ( safe ? continuous : redline ) ) {
            continue; // The ignition/fuel limiter cuts drive, rather than destroying the engine.
        }
        const double peak_at = engine.peak_torque_rpm > 0 ? engine.peak_torque_rpm :
                               engine.rated_rpm * 0.65;
        const double rated_torque = power * 60.0 / ( 2.0 * M_PI * engine.rated_rpm );
        const double peak = std::max( rated_torque, engine.peak_torque_nm > 0 ?
                                      engine.peak_torque_nm * power / std::max( 1.0,
                                              static_cast<double>( units::to_watt( vp.info().power ) ) ) :
                                      rated_torque * 1.12 );
        // Clutch/converter slip allows launch; it never multiplies rated engine power.
        const double rpm = std::max( coupled_rpm, std::min( peak_at, redline * 0.45 ) );
        double torque;
        if( rpm < peak_at ) {
            torque = peak * ( 0.6 + 0.4 * std::clamp( ( rpm - engine.idle_rpm ) /
                              std::max( 1.0, peak_at - engine.idle_rpm ), 0.0, 1.0 ) );
        } else if( rpm < engine.rated_rpm ) {
            torque = peak + ( rated_torque - peak ) * ( rpm - peak_at ) /
                     std::max( 1.0, engine.rated_rpm - peak_at );
        } else {
            torque = rated_torque * ( 1.0 - 0.12 * ( rpm - engine.rated_rpm ) /
                                      std::max( 1.0, redline - engine.rated_rpm ) );
        }
        const double wheel_force = torque * ratio * box.final_drive / radius;
        force += std::min( wheel_force, power / std::max( 0.5, speed_mps ) );
    }
    const double condition = rated_power > 0 ? std::clamp( available_power / rated_power, 0.0,
                             1.0 ) : 0;
    return force * condition * box.efficiency * driveline_efficiency() *
           ( explicit_gear ? 1.0 : 1.0 - transmission_shift_loss );
}

double vehicle::transmission_speed_limit( bool safe ) const
{
    if( !uses_road_transmission() ) {
        return std::numeric_limits<double>::max();
    }
    const vpslot_transmission &box = transmission();
    const double ratio = ( box.type == "CVT" ? box.cvt_min_ratio : box.ratios.back() ) *
                         box.final_drive;
    double limit = std::numeric_limits<double>::max();
    for( int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( is_engine_on( vp ) && is_engine_type_combustion( vp ) &&
            vp.info().engine_info->rated_rpm > 0 ) {
            const int continuous = vp.info().engine_info->continuous_rpm;
            const double rpm = safe ? ( continuous > 0 ? continuous : engine_redline( vp ) * 0.9 ) :
                               engine_redline( vp );
            limit = std::min( limit, rpm * 2.0 * M_PI * driven_wheel_radius() / ( 60.0 * ratio ) );
        }
    }
    return limit;
}

bool vehicle::is_manual_transmission() const
{
    return transmission().type == "MT" ||
           ( transmission().type == "AMT" && tags.count( "AMT_MANUAL" ) );
}

void vehicle::set_transmission_manual_mode( bool manual )
{
    if( manual && transmission().type == "AMT" ) {
        tags.insert( "AMT_MANUAL" );
    } else {
        tags.erase( "AMT_MANUAL" );
    }
}

void vehicle::update_transmission( map &here, bool accelerating )
{
    engine_load = accelerating ? std::clamp( std::abs( cruise_velocity - velocity ) / 1200.0,
                  0.15, 1.0 ) : 0.0;
    transmission_shift_loss = last_transmission_shift == calendar::turn ? transmission().shift_seconds :
                              0;
    if( !uses_road_transmission() ) {
        return;
    }
    const vpslot_transmission &box = transmission();
    if( accelerating ) {
        const double speed = std::abs( vmiph_to_mps( velocity ) );
        const double available = units::to_watt( wheel_power( here ) );
        if( available > 0 ) {
            engine_load = std::clamp( engine_load +
                                      propulsion_power_w( here, speed, false, false ) / available, 0.0, 1.0 );
        }
    }
    transmission_gear = std::clamp( transmission_gear, 0, static_cast<int>( box.ratios.size() ) );
    if( !has_gear_selector() ) {
        return;
    }
    if( is_manual_transmission() && !is_autodriving ) {
        return;
    }
    if( box.type == "CVT" ) {
        transmission_gear = 1;
        return;
    }
    if( last_transmission_shift == calendar::turn ) {
        return;
    }
    int selected = std::max( 1, transmission_gear );
    const double speed = std::abs( vmiph_to_mps( velocity ) );
    const double resistance = coeff_air_drag() * speed * speed +
                              coeff_rolling_drag( here ) * ( speed + vehicles::rolling_constant_to_variable );
    const double current_force = wheel_drive_force( here, speed, true, selected );
    const bool power_shift = accelerating && velocity >= 0 &&
                             ( engine_load > 0.65 || current_force < resistance * 1.10 );
    if( power_shift ) {
        double best_force = current_force;
        for( int candidate = 1; candidate <= static_cast<int>( box.ratios.size() ); ++candidate ) {
            const double force = wheel_drive_force( here, speed, true, candidate );
            if( force > best_force * 1.03 ) {
                best_force = force;
                selected = candidate;
            }
        }
    }
    for( int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( !is_engine_on( vp ) || !is_engine_type_combustion( vp ) ) {
            continue;
        }
        const double speed = std::abs( vmiph_to_mps( velocity ) );
        const double redline = engine_redline( vp );
        // Power-limited gears can produce equal force; still shift before the rev limiter.
        const double up = redline * ( power_shift ? 0.94 : 0.45 );
        const double down = redline * ( power_shift ? 0.5 : 0.22 );
        while( selected < static_cast<int>( box.ratios.size() ) &&
               engine_rpm( vp, speed, selected ) > up ) {
            ++selected;
        }
        while( selected > 1 && engine_rpm( vp, speed, selected ) < down &&
               engine_rpm( vp, speed, selected - 1 ) < up * 0.95 ) {
            --selected;
        }
        break;
    }
    if( selected != transmission_gear ) {
        transmission_gear = selected;
        last_transmission_shift = calendar::turn;
        transmission_shift_loss = box.shift_seconds;
    }
}

bool vehicle::shift_transmission( Character &driver, int direction )
{
    if( !uses_road_transmission() || !is_manual_transmission() ||
        ( direction != -1 && direction != 1 ) ) {
        return false;
    }
    if( !has_gear_selector() ) {
        driver.add_msg_if_player( m_warning,
                                  _( "There is no working gear selector.  Install a floor or column shifter before changing gear." ) );
        return false;
    }
    const int next = std::clamp( transmission_gear + direction, 0,
                                 static_cast<int>( transmission().ratios.size() ) );
    if( next == transmission_gear ) {
        return false;
    }
    if( next > 0 ) {
        for( int p : engines ) {
            const vehicle_part &vp = parts[p];
            if( is_engine_on( vp ) && engine_rpm( vp, -1, next ) > engine_redline( vp ) ) {
                driver.add_msg_if_player( m_warning,
                                          _( "That gear is too low for this speed!  "
                                             "Mechanical over-revving can damage the engine; shift up or slow down." ) );
                break;
            }
        }
    }
    transmission_gear = next;
    last_transmission_shift = calendar::turn;
    transmission_shift_loss = transmission().shift_seconds;
    driver.mod_moves( -25 );
    if( next == 0 ) {
        driver.add_msg_if_player( _( "You shift into neutral." ) );
    } else {
        driver.add_msg_if_player( _( "You shift into gear %d." ), next );
    }
    return true;
}

std::string vehicle::engine_sound_state( const vehicle_part &vp ) const
{
    if( last_transmission_shift == calendar::turn ) {
        return "shift";
    }
    if( engine_rpm( vp ) >= engine_redline( vp ) * 0.98 ) {
        return "limiter";
    }
    if( std::abs( velocity ) < 20 || transmission_gear == 0 ) {
        return "idle";
    }
    if( engine_load > 0.6 ) {
        return "acceleration";
    }
    if( engine_load < 0.05 ) {
        return "overrun";
    }
    return "cruise";
}

int vehicle::ground_acceleration( map &here, const bool fueled, int at_vel_in_vmi ) const
{
    if( !( engine_on || skidding ) ) {
        return 0;
    }
    if( uses_road_transmission() || tags.count( "DRIVELINE_REQUIRED" ) ) {
        const double speed = std::abs( vmiph_to_mps( at_vel_in_vmi >= 0 ? at_vel_in_vmi : velocity ) );
        const double own_mass = std::max( 1.0, static_cast<double>( to_kilogram( total_mass( here ) ) ) );
        double mass = own_mass;
        if( is_towing() && tow_data.get_towed() ) {
            mass += to_kilogram( tow_data.get_towed()->total_mass( here ) );
        }
        const double drive = wheel_drive_force( here, speed, fueled );
        const double tire_friction = tire_grip( here );
        double force = std::min( drive, own_mass * 9.81 * tire_friction );
        for( int iteration = 0; iteration < 6; ++iteration ) {
            const double grip = own_mass * 9.81 * tire_friction * driven_axle_load( here, force / mass );
            force = ( force + std::min( drive, grip ) ) / 2;
        }
        return mps_to_vmiph( force / mass );
    }
    int target_vmiph = std::max( { at_vel_in_vmi, 1000, max_velocity( here, fueled ) / 4 } );
    int cmps = vmiph_to_cmps( target_vmiph );
    double weight = to_kilogram( total_mass( here ) );
    if( is_towing() ) {
        vehicle *other_veh = tow_data.get_towed();
        if( other_veh ) {
            weight = weight + to_kilogram( other_veh->total_mass( here ) );
        }
    }
    int engine_power_ratio = units::to_watt( total_power( here, fueled ) ) / weight;
    int accel_at_vel = 100 * 100 * engine_power_ratio / cmps;
    add_msg_debug( debugmode::DF_VEHICLE, "%s: accel at %d vimph is %d", name, target_vmiph,
                   cmps_to_vmiph( accel_at_vel ) );
    return cmps_to_vmiph( accel_at_vel );
}

int vehicle::rotor_acceleration( map &here, const bool fueled, int at_vel_in_vmi ) const
{
    ( void )at_vel_in_vmi;
    if( !( engine_on || is_flying ) ) {
        return 0;
    }
    // Horizontal thrust comes from rotors and/or aircraft propellers.  An airship
    // with no propeller gets no forward acceleration at all, matching CBN.
    const double thrust = total_aircraft_thrust( here, fueled );
    if( thrust <= 0.0 ) {
        return 0;
    }
    const int accel_at_vel = 100 * thrust / to_kilogram( total_mass( here ) );
    return cmps_to_vmiph( accel_at_vel );
}


int vehicle::water_acceleration( map &here, const bool fueled, int at_vel_in_vmi ) const
{
    if( !( engine_on || skidding ) ) {
        return 0;
    }
    int target_vmiph = std::max( { at_vel_in_vmi, 1000, max_water_velocity( here, fueled ) / 4 } );
    int cmps = vmiph_to_cmps( target_vmiph );
    double weight = to_kilogram( total_mass( here ) );
    if( is_towing() ) {
        vehicle *other_veh = tow_data.get_towed();
        if( other_veh ) {
            weight = weight + to_kilogram( other_veh->total_mass( here ) );
        }
    }
    int engine_power_ratio = units::to_watt( total_power( here, fueled ) ) / weight;
    int accel_at_vel = 100 * 100 * engine_power_ratio / cmps;
    add_msg_debug( debugmode::DF_VEHICLE, "%s: water accel at %d vimph is %d", name, target_vmiph,
                   cmps_to_vmiph( accel_at_vel ) );
    return cmps_to_vmiph( accel_at_vel );
}

// cubic equation solution
// don't use complex numbers unless necessary and it's usually not
// see https://math.vanderbilt.edu/schectex/courses/cubic/ for the gory details
static double simple_cubic_solution( double a, double b, double c, double d )
{
    double p = -b / ( 3 * a );
    double q = p * p * p + ( b * c - 3 * a * d ) / ( 6 * a * a );
    double r = c / ( 3 * a );
    double t = r - p * p;
    double tricky_bit = q * q + t * t * t;
    if( tricky_bit < 0 ) {
        double cr = 1.0 / 3.0; // approximate the cube root of a complex number
        std::complex<double> q_complex( q );
        std::complex<double> tricky_complex( std::sqrt( std::complex<double>( tricky_bit ) ) );
        std::complex<double> term1( std::pow( q_complex + tricky_complex, cr ) );
        std::complex<double> term2( std::pow( q_complex - tricky_complex, cr ) );
        std::complex<double> term_sum( term1 + term2 );

        if( imag( term_sum ) < 2 ) {
            return p + real( term_sum );
        } else {
            debugmsg( "cubic solution returned imaginary values" );
            return 0;
        }
    } else {
        double tricky_final = std::sqrt( tricky_bit );
        double term1_part = q + tricky_final;
        double term2_part = q - tricky_final;
        double term1 = std::cbrt( term1_part );
        double term2 = std::cbrt( term2_part );
        return p + term1 + term2;
    }
}

int vehicle::acceleration( map &here, const bool fueled, int at_vel_in_vmi ) const
{
    if( is_watercraft() ) {
        return water_acceleration( here, fueled, at_vel_in_vmi );
    } else if( is_aircraft( here ) && ( is_flying || requested_z_change > 0 ) ) {
        return rotor_acceleration( here, fueled, at_vel_in_vmi );
    }
    return ground_acceleration( here, fueled, at_vel_in_vmi );
}

int vehicle::current_acceleration( map &here, const bool fueled ) const
{
    return acceleration( here, fueled, std::abs( velocity ) );
}

// Ugly physics below:
// maximum speed occurs when all available thrust is used to overcome air/rolling resistance
// sigma F = 0 as we were taught in Engineering Mechanics 301
// engine power is torque * rotation rate (in rads for simplicity)
// torque / wheel radius = drive force at where the wheel meets the road
// velocity is wheel radius * rotation rate (in rads for simplicity)
// air resistance is -1/2 * air density * drag coeff * cross area * v^2
//        and c_air_drag is -1/2 * air density * drag coeff * cross area
// rolling resistance is mass * accel_g * rolling coeff * 0.000225 * ( 33.3 + v )
//        and c_rolling_drag is mass * accel_g * rolling coeff * 0.000225
//        and rolling_constant_to_variable is 33.3
// or by formula:
// max velocity occurs when F_drag = F_wheel
// F_wheel = engine_power / rotation_rate / wheel_radius
// velocity = rotation_rate * wheel_radius
// F_wheel * velocity = engine_power * rotation_rate * wheel_radius / rotation_rate / wheel_radius
// F_wheel * velocity = engine_power
// F_wheel = engine_power / velocity
// F_drag = F_air_drag + F_rolling_drag
// F_air_drag = c_air_drag * velocity^2
// F_rolling_drag = c_rolling_drag * velocity + rolling_constant_to_variable * c_rolling_drag
// engine_power / v = c_air_drag * v^2 + c_rolling_drag * v + 33 * c_rolling_drag
// c_air_drag * v^3 + c_rolling_drag * v^2 + c_rolling_drag * 33.3 * v - engine power = 0
// solve for v with the simplified cubic equation solver
// got it? quiz on Wednesday.
double vehicle::road_speed_limit( map &here, bool fueled, bool safe ) const
{
    const double power = units::to_watt( wheel_power( here, fueled, safe ) );
    if( power <= 0 ) {
        return 0;
    }
    const double air = coeff_air_drag();
    const double rolling = coeff_rolling_drag( here );
    double upper = simple_cubic_solution( air, rolling,
                                          rolling * vehicles::rolling_constant_to_variable, -power );
    if( !uses_road_transmission() ) {
        return std::max( 0.0, upper );
    }
    upper = std::min( upper, transmission_speed_limit( safe ) );
    double lower = 0;
    for( int iteration = 0; iteration < 28; ++iteration ) {
        const double speed = ( lower + upper ) / 2.0;
        const double resistance = air * speed * speed +
                                  rolling * ( speed + vehicles::rolling_constant_to_variable );
        double force = 0;
        for( int gear = 1; gear <= static_cast<int>( transmission().ratios.size() ); ++gear ) {
            force = std::max( force, wheel_drive_force( here, speed, fueled, gear, safe ) );
        }
        if( force >= resistance ) {
            lower = speed;
        } else {
            upper = speed;
        }
    }
    return lower;
}

int vehicle::max_ground_velocity( map &here, const bool fueled ) const
{
    return mps_to_vmiph( road_speed_limit( here, fueled, false ) );
}

// the same physics as ground velocity, but there's no rolling resistance so the math is easy
// F_drag = F_water_drag + F_air_drag
// F_drag = c_water_drag * velocity^2 + c_air_drag * velocity^2
// F_drag = ( c_water_drag + c_air_drag ) * velocity^2
// F_prop = engine_power / velocity
// F_prop = F_drag
// engine_power / velocity = ( c_water_drag + c_air_drag ) * velocity^2
// engine_power = ( c_water_drag + c_air_drag ) * velocity^3
// velocity^3 = engine_power / ( c_water_drag + c_air_drag )
// velocity = cube root( engine_power / ( c_water_drag + c_air_drag ) )
int vehicle::max_water_velocity( map &here, const bool fueled ) const
{
    int total_engine_w = units::to_watt( total_power( here, fueled ) );
    double total_drag = coeff_water_drag( here ) + coeff_air_drag();
    double max_in_mps = std::cbrt( total_engine_w / total_drag );
    add_msg_debug( debugmode::DF_VEHICLE,
                   "%s: power %d, c_air %3.2f, c_water %3.2f, water max_in_mps %3.2f",
                   name, total_engine_w, coeff_air_drag(), coeff_water_drag( here ), max_in_mps );
    return mps_to_vmiph( max_in_mps );
}

int vehicle::max_rotor_velocity( map &here, const bool fueled ) const
{
    // Top speed is reached when all available thrust overcomes air drag:
    // F_thrust = c_air_drag * v^2  ->  v = sqrt( F_thrust / c_air_drag )
    const double thrust = total_aircraft_thrust( here, fueled );
    if( thrust <= 0.0 ) {
        return 0;
    }
    const double max_air_mps = std::sqrt( thrust / coeff_air_drag() );
    if( is_airship( here ) ) {
        // airships are slow, cap their top speed well below rotorcraft
        return std::min( 5001, mps_to_vmiph( max_air_mps ) );
    }
    // helicopters just cannot go over 250mph at very maximum
    // weird things start happening to their rotors if they do.
    // due to the rotor tips going supersonic.
    return std::min( 25501, mps_to_vmiph( max_air_mps ) );
}


int vehicle::max_velocity( map &here, const bool fueled ) const
{
    if( is_flying && is_aircraft( here ) ) {
        return max_rotor_velocity( here, fueled );
    } else if( is_watercraft() ) {
        return max_water_velocity( here, fueled );
    } else {
        return max_ground_velocity( here, fueled );
    }
}

int vehicle::max_reverse_velocity( map &here, const bool fueled ) const
{
    int max_vel = max_velocity( here, fueled );
    if( has_engine_type( fuel_type_battery, true ) ) {
        // Electric motors can go in reverse as well as forward
        return -max_vel;
    } else {
        // All other motive powers do poorly in reverse
        return -max_vel / 4;
    }
}

// the same physics as max_ground_velocity, but with a smaller engine power
int vehicle::safe_ground_velocity( map &here, const bool fueled ) const
{
    return mps_to_vmiph( road_speed_limit( here, fueled, true ) );
}

int vehicle::safe_rotor_velocity( map &here, const bool fueled ) const
{
    const double thrust = total_aircraft_thrust( here, fueled, true );
    if( thrust <= 0.0 ) {
        return 0;
    }
    const double safe_air_mps = std::sqrt( thrust / coeff_air_drag() );
    if( is_airship( here ) ) {
        return std::min( 4501, mps_to_vmiph( safe_air_mps ) );
    }
    return std::min( 22501, mps_to_vmiph( safe_air_mps ) );
}


// the same physics as max_water_velocity, but with a smaller engine power
int vehicle::safe_water_velocity( map &here, const bool fueled ) const
{
    int total_engine_w = units::to_watt( total_power( here, fueled, true ) );
    double total_drag = coeff_water_drag( here ) + coeff_air_drag();
    double safe_in_mps = std::cbrt( total_engine_w / total_drag );
    return mps_to_vmiph( safe_in_mps );
}

int vehicle::safe_velocity( map &here, const bool fueled ) const
{
    if( is_flying && is_aircraft( here ) ) {
        return safe_rotor_velocity( here, fueled );
    } else if( is_watercraft() ) {
        return safe_water_velocity( here, fueled );
    } else {
        return safe_ground_velocity( here, fueled );
    }
}

bool vehicle::do_environmental_effects( map &here ) const
{
    bool needed = false;
    // check for smoking parts
    for( const vpart_reference &vp : get_all_parts() ) {
        /* Only lower blood level if:
         * - The part is outside.
         * - The weather is any effect that would cause the player to be wet. */
        if( vp.part().blood > 0 && here.is_outside( vp.pos_bub( here ) ) ) {
            needed = true;
            if( get_weather().weather_id->rains &&
                get_weather().weather_id->precip != precip_class::very_light ) {
                vp.part().blood--;
            }
        }
    }
    return needed;
}

void vehicle::spew_field( map &here, double joules, int part, field_type_id type,
                          int intensity ) const
{
    if( rng( 1, 10000 ) > joules ) {
        return;
    }
    intensity = std::max( joules / 10000, static_cast<double>( intensity ) );
    const tripoint_bub_ms dest = exhaust_dest( &here, part );
    here.mod_field_intensity( dest, type, intensity );
}

/**
 * Generate noise or smoke from a vehicle with engines turned on
 * load = how hard the engines are working, from 0.0 until 1.0
 * time = how many seconds to generated smoke for
 */
void vehicle::noise_and_smoke( map &here, int load, time_duration time )
{
    static const std::array<std::pair<std::string, int>, 8> sounds = { {
            { translate_marker( "hmm" ), 0 }, { translate_marker( "hummm!" ), 15 },
            { translate_marker( "whirrr!" ), 30 }, { translate_marker( "vroom!" ), 60 },
            { translate_marker( "roarrr!" ), 100 }, { translate_marker( "ROARRR!" ), 140 },
            { translate_marker( "BRRROARRR!" ), 180 }, { translate_marker( "BRUMBRUMBRUMBRUM!" ), INT_MAX }
        }
    };
    const std::string heli_noise = translate_marker( "WUMPWUMPWUMP!" );
    double noise = 0.0;
    std::map<int, std::pair<double, bool>> exhaust_smoke;
    bool combustion = false;

    this->vehicle_noise = 0; // reset noise, in case all combustion engines are dead
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( engine_on && is_engine_on( vp ) && engine_fuel_left( here, vp ) ) {
            // convert current engine load to units of watts/40K
            // then spew more smoke and make more noise as the engine load increases
            int part_watts = units::to_watt( part_vpower_w( here,  vp, true ) );
            double max_stress = static_cast<double>( part_watts / 40000.0 );
            double cur_stress = load / 1000.0 * max_stress;
            // idle stress = 1.0 resulting in nominal working engine noise = engine_noise_factor()
            // and preventing noise = 0
            cur_stress = std::max( cur_stress, 1.0 );
            double part_noise = cur_stress * vp.info().engine_info->noise_factor;

            if( is_engine_type_combustion( vp ) ) {
                combustion = true;
                const auto [exhaust_part, muffle] = get_exhaust_part( p );
                double health = vp.health_percent();
                if( vp.has_fault_flag( "ENG_BACKFIRE" ) ) {
                    health = 0.0;
                }
                if( health < vp.info().engine_info->backfire_threshold && one_in( 50 + 150 * health ) ) {
                    backfire( &here, vp );
                }
                double j = cur_stress * to_turns<int>( time ) * muffle * 1000;

                const bool bad_filter = vp.has_fault_flag( "EXTRA_EXHAUST" );
                if( bad_filter ) {
                    j *= j;
                }

                auto &emission = exhaust_smoke[exhaust_part < 0 ? p : exhaust_part];
                emission.first += j;
                emission.second = emission.second || bad_filter;
                if( tags.count( "EXHAUST_REQUIRED" ) &&
                    ( exhaust_part < 0 || !parts[exhaust_part].info().has_flag( "MUFFLER" ) ) &&
                    calendar::once_every( 30_seconds ) ) {
                    if( Character *driver = vehicle_operator( *this, here ) ) {
                        driver->add_msg_if_player( m_warning,
                                                   _( "The %s's exhaust is leaking near the engine or under the body.  "
                                                      "Repair its exhaust pipes and muffler." ), name );
                    }
                }
                part_noise = ( part_noise + max_stress * 3 + 5 ) * muffle;
            }
            noise = std::max( noise, part_noise ); // Only the loudest engine counts.
        }
    }
    if( !combustion ) {
        return;
    }
    /// TODO: handle other engine types: muscle / animal / wind / coal / ...

    for( const auto &emission : exhaust_smoke ) {
        spew_field( here, emission.second.first, emission.first, fd_smoke,
                    emission.second.second ? fd_smoke->get_max_intensity() : 1 );
    }
    if( is_rotorcraft( here ) ) {
        noise *= 2;
    }
    // Cap engine noise to avoid deafening.
    noise = std::min( noise, 100.0 );
    // Even a vehicle with engines off will make noise traveling at high speeds
    noise = std::max( noise, static_cast<double>( std::fabs( velocity / 500.0 ) ) );
    int lvl = 0;
    if( one_in( 4 ) && rng( 0, 30 ) < noise ) {
        while( noise > sounds[lvl].second ) {
            lvl++;
        }
    }
    add_msg_debug( debugmode::DF_VEHICLE, "VEH NOISE final: %d", static_cast<int>( noise ) );
    vehicle_noise = static_cast<unsigned char>( noise );
    sounds::sound( pos_bub( here ), noise, sounds::sound_t::movement,
                   _( is_rotorcraft( here ) ? heli_noise : sounds[lvl].first ), true );
}

void vehicle::check_flats_do_rim_damage_or_sounds( map &here )
{
    if( wheelcache.empty() || velocity == 0 ) {
        return; // No wheels or (somehow) not moving
    }

    for( int part_num : wheelcache ) {
        vehicle_part &vp = parts[part_num];

        const tripoint_bub_ms part_bub_pos = bub_part_pos( here, vp );

        if( vp.get_base().has_fault( fault_punctured_tires ) ) {
            // Most tire leaks are actually silent or nearly silent! But we don't represent a range of possibilities, so this is a pretty random asspull number.
            const int leaking_sound_vol = 5;
            sounds::sound( part_bub_pos, leaking_sound_vol,
                           sounds::sound_t::sensory,
                           //~Sound of a vehicle's tire rapidly losing air.
                           string_format( _( "hissssssss!" ) ) );

            if( one_in( vp.info().durability ) ) {
                if( vp.fault_set( fault_flat_tire_riding_on_rims ) ) {
                    vp.base.remove_fault( fault_punctured_tires );
                    refresh_pivot( here );
                }
            }
        } else if( vp.get_base().has_fault( fault_flat_tire_riding_on_rims ) ) {
            const int arbitrary_sound_volume = 40;
            sounds::sound( part_bub_pos, arbitrary_sound_volume,
                           sounds::sound_t::destructive_activity,
                           //~Sound of a vehicle's wheel rim grinding against the ground after the rubber tire has gone entirely flat.
                           string_format( _( "sccchrrrrrk!" ) ) );

            if( one_in( vp.info().durability ) ) {
                Character *driver = get_driver( here );
                if( driver == &get_player_character() || get_player_character().sees( here, part_bub_pos ) ) {
                    add_msg( _( "The %s is damaged by driving with a flat!" ), vp.name() );
                }
                // bullshit to work around vehicle::damage_direct() --> vehicle::mod_hp() doing incorrect(??) calculations.
                // Each damage instance should be worth exactly one 'level' of vehicle part damage.
                const int one_damage_level = vp.info().durability *
                                             ( static_cast<double>( itype::damage_scale ) / vp.max_damage() );
                damage_direct( here, vp, one_damage_level );

                // We may have just invalidated the wheelcache, so it is unsafe to continue iterating. (We're inside a for-loop of wheelcache)
                // This puts an upper limit of one vp damage per call to this function (per turn), but whatever.
                return;
            }
        }
    }
}

int vehicle::wheel_area() const
{
    int total_area = 0;
    for( const int wheel_index : wheelcache ) {
        total_area += parts[wheel_index].contact_area();
    }

    return total_area;
}

float vehicle::average_offroad_rating() const
{
    if( wheelcache.empty() ) {
        return 0.0f;
    }
    float total_rating = 0.0f;
    for( const int wheel_index : wheelcache ) {
        const vehicle_part &vp = part( wheel_index );
        total_rating += vp.info().wheel_info->offroad_rating;
    }
    return total_rating / wheelcache.size();
}

static double tile_to_width( int tiles )
{
    if( tiles < 1 ) {
        return 0.1;
    } else if( tiles < 6 ) {
        return 0.5 + 0.4 * tiles;
    } else {
        return 2.5 + 0.15 * ( tiles - 5 );
    }
}

static constexpr int minrow = -122;
static constexpr int maxrow = 122;
namespace
{
struct drag_column {
    int pro = minrow;
    int hboard = minrow;
    int fboard = minrow;
    int aisle = minrow;
    int seat = minrow;
    int exposed = minrow;
    int roof = minrow;
    int shield = minrow;
    int turret = minrow;
    int panel = minrow;
    int windmill = minrow;
    int sail = minrow;
    int rotor = minrow;
    int last = maxrow;
    int lastpart = maxrow;
};
} // namespace

double vehicle::coeff_air_drag() const
{
    if( !coeff_air_dirty ) {
        return coefficient_air_resistance;
    }
    constexpr double air_density = 1.29; // kg/m^3

    if( is_subtile() ) {
        const double width_m = metric_width();
        const double length_m = metric_length();
        double shell_height_sum = 0.0;
        int shell_height_cnt = 0;
        bool has_aisle = false;
        bool has_fullboard = false;
        bool has_roof = false;
        for( const vehicle_part &vp : parts ) {
            if( vp.removed || vp.is_fake ) {
                continue;
            }
            const vpart_info &vpi = vp.info();
            if( ( vpi.has_flag( VPFLAG_SHELL ) || vpi.location == vpart_location_shell ) &&
                vpi.shell_info ) {
                shell_height_sum += static_cast<double>( vpi.shell_info->frontal_height_m );
                shell_height_cnt++;
            }
            if( vpi.has_flag( "AISLE" ) ) {
                has_aisle = true;
            }
            if( vpi.has_flag( "FULL_BOARD" ) ) {
                has_fullboard = true;
            }
            if( vpi.has_flag( "ROOF" ) ) {
                has_roof = true;
            }
        }
        double height_m = shell_height_cnt > 0
                          ? ( shell_height_sum / static_cast<double>( shell_height_cnt ) )
                          : ( has_aisle || has_fullboard ? 1.85 : ( has_roof ? 1.50 : 1.25 ) );
        if( !turret_locations.empty() ) {
            height_m += 0.20;
        }
        if( !solar_panels.empty() ) {
            height_m += 0.05;
        }
        if( !wind_turbines.empty() ) {
            height_m += 0.65;
        }
        if( !rotors.empty() ) {
            height_m += 0.50;
        }
        if( !sails.empty() ) {
            height_m += 0.70;
        }
        double c_air_drag = aerodynamic_cd();
        if( length_m >= 2.0 * width_m ) {
            c_air_drag = std::max( 0.18, c_air_drag * 0.95 );
        }
        if( !balloons.empty() ) {
            c_air_drag += coeff_balloon_drag();
        }
        cached_drag_coeff = c_air_drag;
        cached_shell_integrity = shell_integrity();
        const double cross_area = height_m * width_m;
        add_msg_debug( debugmode::DF_VEHICLE_DRAG,
                       "%s (subtile): height %3.2fm, width %3.2fm, c_air %3.2f, shell %3.2f\n",
                       name, height_m, width_m, c_air_drag, cached_shell_integrity );
        coefficient_air_resistance = std::max( 0.08, c_air_drag * cross_area * 0.5 * air_density );
        coeff_air_dirty = false;
        return coefficient_air_resistance;
    }

    constexpr double c_air_base = 0.25;
    constexpr double c_air_mod = 0.1;
    constexpr double base_height = 1.4;
    constexpr double aisle_height = 0.6;
    constexpr double fullboard_height = 0.5;
    constexpr double roof_height = 0.1;
    constexpr double windmill_height = 0.7;
    constexpr double sail_height = 0.8;
    constexpr double rotor_height = 0.6;

    std::vector < int > structure_indices = all_parts_at_location( vpart_location_structure );
    int width = mount_max.y() - mount_min.y() + 1;
    int length = mount_max.x() - mount_min.x() + 1;
    // a mess of lambdas to make the next bit slightly easier to read
    const auto d_exposed = [&]( const vehicle_part & p ) {
        // if it's not inside, it's a center location, and it doesn't need a roof, it's exposed
        if( p.info().location != vpart_location_center ) {
            return false;
        }
        return !( p.inside || p.info().has_flag( "NO_ROOF_NEEDED" ) ||
                  p.info().has_flag( "WINDSHIELD" ) ||
                  p.info().has_flag( "OPENABLE" ) );
    };

    const auto d_protrusion = [&]( std::vector < int > parts_at ) {
        if( parts_at.size() > 1 ) {
            return false;
        } else {
            return parts[ parts_at.front() ].info().has_flag( "PROTRUSION" );
        }
    };
    const auto d_check_min = [&]( int &value, const vehicle_part & p, bool test ) {
        value = std::min( value, test ? p.mount.x() - mount_min.x() : maxrow );
    };
    const auto d_check_max = [&]( int &value, const vehicle_part & p, bool test ) {
        value = std::max( value, test ? p.mount.x() - mount_min.x() : minrow );
    };

    // raycast down each column. the least drag vehicle has halfboard, windshield, seat with roof,
    // windshield, halfboard and is twice as long as it is wide.
    // find the first instance of each item and compare against the ideal configuration.
    std::vector < drag_column > drag( width );
    for( int p : structure_indices ) {
        if( parts[ p ].removed || parts[ p ].is_fake ) {
            continue;
        }
        int col = parts[ p ].mount.y() - mount_min.y();
        std::vector<int> parts_at = parts_at_relative( parts[ p ].mount_pos3(), true );
        d_check_min( drag[ col ].pro, parts[ p ], d_protrusion( parts_at ) );
        for( int pa_index : parts_at ) {
            const vehicle_part &pa = parts[ pa_index ];
            d_check_max( drag[ col ].hboard, pa, pa.info().has_flag( "HALF_BOARD" ) );
            d_check_max( drag[ col ].fboard, pa, pa.info().has_flag( "FULL_BOARD" ) );
            d_check_max( drag[ col ].aisle, pa, pa.info().has_flag( "AISLE" ) );
            d_check_max( drag[ col ].shield, pa, pa.info().has_flag( "WINDSHIELD" ) &&
                         pa.is_available() );
            d_check_max( drag[ col ].seat, pa, pa.info().has_flag( "SEAT" ) ||
                         pa.info().has_flag( "BED" ) );
            d_check_max( drag[ col ].turret, pa, pa.info().location == vpart_location_on_roof &&
                         !pa.info().has_flag( "SOLAR_PANEL" ) );
            d_check_max( drag[ col ].roof, pa, pa.info().has_flag( "ROOF" ) );
            d_check_max( drag[ col ].panel, pa, pa.info().has_flag( "SOLAR_PANEL" ) );
            d_check_max( drag[ col ].windmill, pa, pa.info().has_flag( "WIND_TURBINE" ) );
            d_check_max( drag[ col ].rotor, pa, pa.info().has_flag( "ROTOR" ) );
            d_check_max( drag[ col ].sail, pa, pa.info().has_flag( "WIND_POWERED" ) );
            d_check_max( drag[ col ].exposed, pa, d_exposed( pa ) );
            d_check_min( drag[ col ].last, pa, pa.info().has_flag( "LOW_FINAL_AIR_DRAG" ) ||
                         pa.info().has_flag( "HALF_BOARD" ) );
            d_check_min( drag[ col ].lastpart, pa, true );
        }
    }
    double height = 0;
    double c_air_drag = 0;
    // tally the results of each row and prorate them relative to vehicle width
    for( drag_column &dc : drag ) {
        // even as m_debug you rarely want to see this
        add_msg_debug( debugmode::DF_VEHICLE_DRAG,
                       "veh %: pro %d, hboard %d, fboard %d, shield %d, seat %d, roof %d, aisle %d, turret %d, panel %d, exposed %d, last %d\n",
                       name, dc.pro, dc.hboard, dc.fboard, dc.shield, dc.seat, dc.roof, dc.aisle, dc.turret, dc.panel,
                       dc.exposed, dc.last );

        double c_air_drag_c = c_air_base;
        // rams in front of the vehicle mildly worsens air drag
        c_air_drag_c += ( dc.pro > dc.hboard ) ? c_air_mod : 0;
        // not having halfboards in front of any windshields or fullboards moderately worsens
        // air drag
        c_air_drag_c += ( std::max( { dc.hboard, dc.fboard, dc.shield } ) != dc.hboard ) ? 2 * c_air_mod :
                        0;
        // not having windshields in front of seats severely worsens air drag
        c_air_drag_c += ( dc.shield < dc.seat ) ? 3 * c_air_mod : 0;
        // missing roofs and open doors severely worsen air drag
        c_air_drag_c += ( dc.exposed > minrow ) ? 3 * c_air_mod : 0;
        // being twice as long as wide mildly reduces air drag
        c_air_drag_c -= ( length >= 2 * width ) ? c_air_mod : 0;
        // trunk doors and halfboards at the tail mildly reduce air drag
        c_air_drag_c -= ( dc.last == dc.lastpart ) ? c_air_mod : 0;
        // turrets severely worsen air drag
        c_air_drag_c += ( dc.turret > minrow ) ? 3 * c_air_mod : 0;
        // having a windmill is terrible for your drag
        c_air_drag_c += ( dc.windmill > minrow ) ? 5 * c_air_mod : 0;
        // rotors are not great for drag!
        c_air_drag_c += ( dc.rotor > minrow ) ? 6 * c_air_mod : 0;
        // having a sail is terrible for your drag
        c_air_drag_c += ( dc.sail > minrow ) ? 7 * c_air_mod : 0;
        c_air_drag += c_air_drag_c;
        // vehicles are 1.4m tall
        double c_height = base_height;
        // plus a bit for a roof
        c_height += ( dc.roof > minrow ) ? roof_height : 0;
        // plus a lot for an aisle
        c_height += ( dc.aisle > minrow ) ?  aisle_height : 0;
        // or fullboards
        c_height += ( dc.fboard > minrow ) ? fullboard_height : 0;
        // and a little for anything on the roof
        c_height += ( dc.turret > minrow ) ? 2 * roof_height : 0;
        // solar panels are better than turrets or floodlights, though
        c_height += ( dc.panel > minrow ) ? roof_height : 0;
        // windmills are tall, too
        c_height += ( dc.windmill > minrow ) ? windmill_height : 0;
        c_height += ( dc.rotor > minrow ) ? rotor_height : 0;
        // sails are tall, too
        c_height += ( dc.sail > minrow ) ? sail_height : 0;
        height += c_height;
    }
    // prorate per row height and c_air_drag
    height /= width;
    c_air_drag /= width;
    if( !shells.empty() ) {
        c_air_drag = std::min( c_air_drag, aerodynamic_cd() );
    }
    cached_drag_coeff = c_air_drag;
    cached_shell_integrity = shell_integrity();
    double cross_area = height * tile_to_width( width );
    add_msg_debug( debugmode::DF_VEHICLE_DRAG,
                   "%s: height %3.2fm, width %3.2fm (%d tiles), c_air %3.2f\n", name, height,
                   tile_to_width( width ), width, c_air_drag );
    if( !balloons.empty() ) {
        c_air_drag += coeff_balloon_drag();
    }
    // F_air_drag = c_air_drag * cross_area * 1/2 * air_density * v^2
    // coeff_air_resistance = c_air_drag * cross_area * 1/2 * air_density
    coefficient_air_resistance = std::max( 0.1, c_air_drag * cross_area * 0.5 * air_density );
    coeff_air_dirty = false;
    return coefficient_air_resistance;
}

double vehicle::coeff_balloon_drag() const
{
    // Matches CBN's effective behaviour: CBN computes pow( volume, 2 / 3 ),
    // where the integer division evaluates the exponent as 0 and leaves a
    // small constant extra drag.  A true 2/3-power frontal-area term would be
    // an order of magnitude too strong for the existing drag model, so keep
    // the same constant as CBN instead of "fixing" the exponent.
    return 1.0;
}

double vehicle::coeff_rolling_drag( map &here ) const
{
    if( !coeff_rolling_dirty ) {
        return coefficient_rolling_resistance;
    }
    constexpr double wheel_ratio = 1.25;
    constexpr double base_wheels = 4.0;
    // SAE J2452 measurements are in F_rr = N * C_rr * 0.000225 * ( v + 33.33 )
    // Don't ask me why, but it's the numbers we have. We want N * C_rr * 0.000225 here,
    // and N is mass * accel from gravity (aka weight)
    constexpr double sae_ratio = 0.000225;
    constexpr double newton_ratio = accel_g * sae_ratio;
    double wheel_factor = 0;
    if( wheelcache.empty() ) {
        wheel_factor = 50;
    } else {
        // should really sum each wheel's c_rolling_resistance * its share of vehicle mass
        for( int wheel : wheelcache ) {
            const vehicle_part &part = parts[wheel];
            const auto &data = part.info().wheel_info;
            if( data && data->tire ) {
                const double reference = sae_ratio * ( vehicles::rolling_constant_to_variable + 22.22 );
                const double base = data->rolling_resistance;
                const double faults = base > 0 ? part.rolling_resistance() / base : 1.0;
                wheel_factor += faults * data->tire->rolling_coefficient / reference;
            } else {
                wheel_factor += part.rolling_resistance();
            }
        }
        // mildly increasing rolling resistance for vehicles with more than 4 wheels and mildly
        // decrease it for vehicles with less
        wheel_factor *= wheel_ratio /
                        ( base_wheels * wheel_ratio - base_wheels + wheelcache.size() );
    }
    coefficient_rolling_resistance = newton_ratio * wheel_factor * to_kilogram( total_mass( here ) );
    coeff_rolling_dirty = false;
    return coefficient_rolling_resistance;
}

double vehicle::water_hull_height( map &here ) const
{
    if( coeff_water_dirty ) {
        coeff_water_drag( here );
    }
    return hull_height;
}

double vehicle::water_draft( map &here ) const
{
    if( coeff_water_dirty ) {
        coeff_water_drag( here );
    }
    return draft_m;
}

bool vehicle::can_float( map &here ) const
{
    if( coeff_water_dirty ) {
        coeff_water_drag( here );
    }
    // Someday I'll deal with submarines, but now, you can only float if you have freeboard
    return draft_m < hull_height;
}

namespace
{
// The existing empirical thrust curve takes horsepower and square feet. Apply
// the fixed-power momentum-theory density correction to its sea-level result.
double propulsor_thrust( units::power power, double disk_area, double altitude_m )
{
    const double horsepower = 0.00134102 * units::to_watt( power );
    if( disk_area <= 0.0 || horsepower <= 0.0 ) {
        return 0.0;
    }
    const double density = north_america::air_density_ratio_at_height( altitude_m );
    return 8.8658 * std::pow( horsepower / disk_area, -0.3107 ) * horsepower * 4.45 *
           std::cbrt( density );
}

constexpr int translational_lift_speed = 1800; // hundredths of mph
constexpr double translational_lift_factor = 1.15;
} // namespace

double vehicle::rotor_disk_area() const
{
    double area = 0.0;
    for( const int rotor : rotors ) {
        const vehicle_part &vp = parts[rotor];
        if( vp.is_fake || !vp.is_available() ) {
            continue;
        }
        const double diameter = ( vp.info().rotor_info->rotor_diameter + vp.info().bonus ) * 3.28084;
        area += ( M_PI / 4 ) * diameter * diameter * vp.health_percent();
    }
    return area;
}

double vehicle::rotor_lift_at_altitude( map &here, bool fueled, bool safe, double altitude_m,
                                        double disk_area ) const
{
    if( disk_area <= 0.0 ) {
        return 0.0;
    }
    return propulsor_thrust( total_power_at_altitude( here, fueled, safe, altitude_m ), disk_area,
                             altitude_m );
}

double vehicle::lift_thrust_of_rotorcraft( map &here, bool fueled, bool safe ) const
{
    if( rotors.empty() ) {
        return 0.0;
    }
    return rotor_lift_at_altitude( here, fueled, safe, operating_altitude( here ), rotor_disk_area() );
}

double vehicle::rotor_ground_effect( const map &here, const tripoint_bub_ms &position,
                                     double altitude_m ) const
{
    int diameter = 0;
    for( const int rotor : rotors ) {
        const vehicle_part &vp = parts[rotor];
        if( !vp.is_fake && vp.is_available() ) {
            diameter = std::max( diameter, vp.info().rotor_info->rotor_diameter + vp.info().bonus );
        }
    }
    if( diameter <= 0 ) {
        return 1.0;
    }

    const bool atlas = north_america::elevation_active();
    double clearance = diameter;
    const int search_depth = static_cast<int>( std::ceil( diameter / north_america::floor_height_m ) );
    for( int z = std::min( position.z(), here.max_z() );
         z >= std::max( here.min_z(), position.z() - search_depth ); --z ) {
        const tripoint_bub_ms below( position.xy(), z );
        if( !here.inbounds( below ) || !here.has_floor( below ) ) {
            continue;
        }
        const double floor = atlas ? north_america::altitude_at( here, below ) :
                             z * north_america::floor_height_m;
        if( altitude_m >= floor ) {
            clearance = std::min( altitude_m - floor, static_cast<double>( diameter ) );
            break;
        }
    }
    return 1.0 + 0.12 * ( 1.0 - clearance / diameter );
}

double vehicle::foward_thrust_of_propellers( map &here, const bool fuelled, const bool safe ) const
{
    double propeller_area_in_feet = 0.0;
    for( const int propeller : propellers ) {
        const vehicle_part &vp = parts[propeller];
        if( vp.is_fake || !vp.is_available() || !vp.info().propeller_info ) {
            continue;
        }
        double diameter_in_feet = ( vp.info().propeller_info->propeller_diameter +
                                    vp.info().bonus ) * 3.28084;
        propeller_area_in_feet += ( M_PI / 4 ) * diameter_in_feet * diameter_in_feet *
                                  vp.health_percent();
    }
    if( propeller_area_in_feet == 0 ) {
        return 0.0;
    }
    const double altitude_m = operating_altitude( here );
    return propulsor_thrust( total_power_at_altitude( here, fuelled, safe, altitude_m ),
                             propeller_area_in_feet, altitude_m );
}

double vehicle::total_aircraft_thrust( map &here, const bool fuelled, const bool safe ) const
{
    return lift_thrust_of_rotorcraft( here, fuelled, safe ) +
           foward_thrust_of_propellers( here, fuelled, safe );
}

bool vehicle::has_sufficient_rotorlift( map &here ) const
{
    if( rotors.empty() ) {
        return false;
    }
    const double height = operating_altitude( here );
    const double lift_factor = std::abs( velocity ) >= translational_lift_speed ?
                               translational_lift_factor :
                               rotor_ground_effect( here, pos_bub( here ), height );
    return rotor_lift_at_altitude( here, true, false, height, rotor_disk_area() ) * lift_factor >
           to_kilogram( total_mass( here ) ) * 9.8;
}

double vehicle::total_balloon_lift() const
{
    // Buoyant lift in newtons. Each balloon part declares a "balloon_height" value
    // which we treat as the effective volume of lifting gas in cubic meters.
    // Net lift of a helium/hydrogen envelope near sea level is roughly 1.1 kg/m^3.
    // Damaged envelopes leak gas, scaling lift down with their remaining health.
    constexpr double net_lift_kg_per_m3 = 1.1;
    double lift_kg = 0.0;
    for( const int balloon : balloons ) {
        const vehicle_part &vp = parts[balloon];
        if( vp.is_fake || !vp.is_available() || !vp.info().balloon_info ) {
            continue;
        }
        lift_kg += vp.info().balloon_info->height * net_lift_kg_per_m3 * vp.health_percent();
    }
    // convert to newtons.
    return lift_kg * 9.8;
}

bool vehicle::has_sufficient_balloonlift( map &here ) const
{
    return total_balloon_lift() * north_america::air_density_ratio_at_height( operating_altitude(
                here ) ) >=
           to_kilogram( total_mass( here ) ) * 9.8;
}

static int flight_part_limit( const std::vector<int> &indices,
                              const std::vector<vehicle_part> &parts, bool rotor )
{
    int ceiling = static_cast<int>( north_america::altitude_limit_m );
    for( const int index : indices ) {
        const vehicle_part &vp = parts[index];
        if( vp.is_fake || vp.removed ) {
            continue;
        }
        ceiling = std::min( ceiling, rotor ? vp.info().rotor_info->max_flight_altitude_m :
                            vp.info().balloon_info->max_flight_altitude_m );
    }
    return ceiling;
}

bool vehicle::can_climb_to( map &here, const tripoint_bub_ms &position, double altitude_m ) const
{
    const double weight = to_kilogram( total_mass( here ) ) * 9.8;
    if( !balloons.empty() && altitude_m <= flight_part_limit( balloons, parts, false ) &&
        total_balloon_lift() * north_america::air_density_ratio_at_height( altitude_m ) > weight ) {
        return true;
    }
    if( rotors.empty() || altitude_m > flight_part_limit( rotors, parts, true ) ) {
        return false;
    }
    const double lift_factor = std::abs( velocity ) >= translational_lift_speed ?
                               translational_lift_factor : rotor_ground_effect( here, position, altitude_m );
    return rotor_lift_at_altitude( here, true, false, altitude_m, rotor_disk_area() ) * lift_factor >
           weight;
}

std::optional<vehicle::flight_limits> vehicle::estimate_flight_limits( map &here ) const
{
    if( rotors.empty() && balloons.empty() ) {
        return std::nullopt;
    }
    const double weight = to_kilogram( total_mass( here ) ) * 9.8;
    const auto find_ceiling = [weight]( int limit, const auto & lift ) -> std::optional<int> {
        int low = -500;
        if( limit < low || lift( low ) <= weight )
        {
            return std::nullopt;
        }
        while( low < limit )
        {
            const int mid = low + ( limit - low + 1 ) / 2;
            if( lift( mid ) > weight ) {
                low = mid;
            } else {
                limit = mid - 1;
            }
        }
        return low;
    };
    const bool rotorcraft = !rotors.empty();
    const double static_buoyancy = total_balloon_lift();
    const int balloon_limit = balloons.empty() ? 0 : flight_part_limit( balloons, parts, false );
    const auto balloon_ceiling = find_ceiling( balloon_limit, [static_buoyancy]( int altitude ) {
        return static_buoyancy * north_america::air_density_ratio_at_height( altitude );
    } );
    if( !rotorcraft ) {
        return flight_limits{ balloon_limit, balloon_ceiling, balloon_ceiling, false };
    }

    const int rotor_limit = flight_part_limit( rotors, parts, true );
    const double disk_area = rotor_disk_area();
    const auto rotor_lift = [&]( int altitude ) {
        return rotor_lift_at_altitude( here, false, false, altitude, disk_area );
    };
    const auto rotor_hover = find_ceiling( rotor_limit, rotor_lift );
    const auto rotor_climb = find_ceiling( rotor_limit, [&]( int altitude ) {
        return rotor_lift( altitude ) * translational_lift_factor;
    } );
    return flight_limits{ std::max( rotor_limit, balloon_limit ),
                          std::max( balloon_ceiling, rotor_climb ),
                          std::max( balloon_ceiling, rotor_hover ), true };
}

bool vehicle::is_airship( map &here ) const
{
    // A lighter-than-air craft floats on its balloons and is steered by propellers.
    // Buoyancy keeps it aloft whether or not a pilot is aboard, so - matching CBN -
    // we do not require a driver here. Without a pilot it simply hovers in place
    // instead of crashing (see issue #74).
    return !balloons.empty() && has_sufficient_balloonlift( here );
}

bool vehicle::is_rotorcraft( map &here ) const
{
    // A genuine rotorcraft: rotors provide enough lift to fly.  Lighter-than-air
    // airships are handled separately by @ref is_airship() so that they do not
    // inherit helicopter logic (hover fuel, rotor efficiency curves, etc.).
    return !rotors.empty() && has_sufficient_rotorlift( here );
}

bool vehicle::is_aircraft( map &here ) const
{
    // Like CBN, flightworthiness depends only on having enough lift, not on a
    // pilot being seated. An unmanned craft with sufficient lift hovers rather
    // than dropping out of the sky.
    return is_rotorcraft( here ) || is_airship( here );
}

bool vehicle::is_flyable() const
{
    return flyable;
}

void vehicle::set_flyable( bool val )
{
    flyable = val;
}

int vehicle::get_z_change() const
{
    return requested_z_change;
}

bool vehicle::would_install_prevent_flyable( const vpart_info &vpinfo, const Character &pc ) const
{
    if( flyable && !rotors.empty() && !( vpinfo.has_flag( "SIMPLE_PART" ) ||
                                         vpinfo.has_flag( "AIRCRAFT_REPAIRABLE_NOPROF" ) ) ) {
        return !pc.has_proficiency( proficiency_prof_aircraft_mechanic );
    } else {
        return false;
    }
}

bool vehicle::would_repair_prevent_flyable( const vehicle_part &vp, const Character &pc ) const
{
    if( flyable && !rotors.empty() ) {
        if( vp.info().has_flag( "SIMPLE_PART" ) ||
            vp.info().has_flag( "AIRCRAFT_REPAIRABLE_NOPROF" ) ) {
            return false;
        } else {
            return !pc.has_proficiency( proficiency_prof_aircraft_mechanic );
        }
    } else {
        return false;
    }
}

bool vehicle::would_removal_prevent_flyable( const vehicle_part &vp, const Character &pc ) const
{
    if( flyable && !rotors.empty() && !vp.info().has_flag( "SIMPLE_PART" ) ) {
        return !pc.has_proficiency( proficiency_prof_aircraft_mechanic );
    } else {
        return false;
    }
}

bool vehicle::is_flying_in_air() const
{
    return is_flying;
}

void vehicle::set_flying( bool new_flying_value )
{
    is_flying = new_flying_value;
    if( !is_flying ) {
        flight_altitude_m.reset();
    }
}

bool vehicle::is_watercraft() const
{
    return in_deep_water || ( in_water && wheelcache.empty() );
}

bool vehicle::is_in_water( bool deep_water ) const
{
    return deep_water ? in_deep_water : in_water;
}

bool vehicle::can_control_in_air( const Character &pc ) const
{
    for( const int index : control_req_parts ) {
        for( const proficiency_id prof : parts[index].info().control_air.proficiencies ) {
            if( pc.get_proficiency_practice( prof ) <= 0.0f ) {
                return false;
            }
        }
        for( const std::pair < string_id < Skill>, int > &skill : parts[index].info().control_air.skills ) {
            if( pc.get_skill_level( skill.first ) < skill.second ) {
                return false;
            }
        }
    }
    return true;
}

bool vehicle::can_control_on_land( const Character &pc ) const
{
    for( const int index : control_req_parts ) {
        for( const proficiency_id prof : parts[index].info().control_land.proficiencies ) {
            if( !pc.has_proficiency( prof ) ) {
                return false;
            }
        }
        for( const std::pair < string_id < Skill>,
             int > &skill : parts[index].info().control_land.skills ) {
            if( pc.get_skill_level( skill.first ) < skill.second ) {
                return false;
            }
        }
    }
    return true;
}

double vehicle::coeff_water_drag( map &here ) const
{
    if( !coeff_water_dirty ) {
        return coefficient_water_resistance;
    }
    int structural_part_count = 0;
    for( int structural_part_idx : all_parts_at_location( vpart_location_structure ) ) {
        const vehicle_part &vp = part( structural_part_idx );
        const vpart_info &vpi = vp.info();
        if( !vp.has_flag( vp_flag::carried_flag ) &&
            !vpi.has_flag( "PROTRUSION" ) ) {
            ++structural_part_count;
        }
    }
    if( structural_part_count == 0 ) {
        // Invalid vehicle.  Return some default values.  Sinks.
        coeff_water_dirty = false;
        hull_height = 0.3;
        draft_m = 1.0;
        coefficient_water_resistance = 1250.0;
        return coefficient_water_resistance;
    }
    double hull_coverage = static_cast < double >( floating.size() ) / structural_part_count;

    int tile_width = mount_max.y() - mount_min.y() + 1;
    double width_m = tile_to_width( tile_width );

    // actual area of the hull in m^2 (handles non-rectangular shapes)
    // footprint area in tiles = tile width * tile length
    // effective footprint percent = # of structure tiles / footprint area in tiles
    // actual hull area in m^2 = footprint percent * length in meters * width in meters
    // length in meters = length in tiles
    // actual area in m = # of structure tiles * length in tiles * width in meters /
    //                    ( length in tiles * width in tiles )
    // actual area in m = # of structure tiles * width in meters / width in tiles
    double actual_area_m = width_m * structural_part_count / tile_width;

    // effective hull area is actual hull area * hull coverage
    double hull_area_m   = actual_area_m * std::max( 0.1, hull_coverage );
    // Treat the hullform as a simple cuboid to calculate displaced depth of
    // water.
    // Apply Archimedes' principle (mass of water displaced is mass of vehicle).
    // area * depth = hull_volume = water_mass / water density
    // water_mass = vehicle_mass
    // area * depth = vehicle_mass / water_density
    // depth = vehicle_mass / water_density / area
    constexpr double water_density = 1000.0; // kg/m^3
    draft_m = to_kilogram( total_mass( here ) ) / water_density / hull_area_m;
    // increase the streamlining as more of the boat is covered in boat boards
    double c_water_drag = 1.25 - hull_coverage;
    // hull height starts at 0.3m and goes up as you add more boat boards
    hull_height = 0.3 + 0.5 * hull_coverage;
    // F_water_drag = c_water_drag * cross_area * 1/2 * water_density * v^2
    // coeff_water_resistance = c_water_drag * cross_area * 1/2 * water_density
    coefficient_water_resistance = c_water_drag * width_m * draft_m * 0.5 * water_density;
    coeff_water_dirty = false;
    return coefficient_water_resistance;
}

float vehicle::k_traction( map &here, float wheel_traction_area ) const
{
    return k_traction( here, wheel_traction_area, weight_on_wheels( here ) );
}

float vehicle::k_traction( map &here, float wheel_traction_area, units::mass mass ) const
{
    if( in_deep_water ) {
        return can_float( here ) ? 1.0f : -1.0f;
    }
    if( is_flying ) {
        return is_aircraft( here ) ? 1.0f : -1.0f;
    }
    if( is_watercraft() && can_float( here ) ) {
        return 1.0f;
    }
    const int area = wheel_area();
    if( area <= 0 ) {
        return is_aircraft( here ) ? 1.0f : 0.1f;
    }

    const float fraction_without_traction = 1.0f - wheel_traction_area / area;
    if( fraction_without_traction == 0 ) {
        return 1.0f;
    }
    const float mass_penalty = fraction_without_traction * to_kilogram( mass );
    float traction = std::min( 1.0f, wheel_traction_area / mass_penalty );
    add_msg_debug( debugmode::DF_VEHICLE, "%s has traction %.2f", name, traction );

    // For now make it easy until it gets properly balanced: add a low cap of 0.1
    return std::max( 0.1f, traction );
}

int vehicle::drag_str_req_at( map &here, const tripoint_bub_ms &tile_pos,
                              units::mass projected_mass ) const
{
    const int max_str = projected_mass / 10_kilogram;
    if( !sufficient_wheel_config() ) {
        return max_str;
    }
    const int n = static_cast < int >( wheelcache.size() );
    const int base = max_str / 10;
    int mc = 0;
    for( const int p : wheelcache ) {
        const tripoint_bub_ms wp = tile_pos + part( p ).precalc[0];
        // Exclude self: at current position the vehicle is on the tile;
        // at a hypothetical position there is no vehicle, so this is a no-op.
        const int mapcost = here.move_cost( wp, this );
        mc += base * mapcost / n;
    }
    const int eff = ( n > 4 || n == 1 ) ? 4 : n;
    int str_req = mc / eff + 1;
    const float wta = here.vehicle_wheel_traction( *this, tile_pos );
    str_req = static_cast < int >( str_req / k_traction( here, wta, projected_mass ) );
    return std::min( str_req, max_str );
}

int vehicle::drag_str_req_at( map &here, const tripoint_bub_ms &tile_pos ) const
{
    return drag_str_req_at( here, tile_pos, total_mass( here ) );
}

units::power vehicle::static_drag( bool actual ) const
{
    bool is_actively_towed = is_towed();
    if( is_actively_towed ) {
        vehicle *towing_veh = tow_data.get_towed_by();
        if( !towing_veh ) {
            is_actively_towed = false;
        } else {
            const int tow_index = get_tow_part();
            if( tow_index == -1 ) {
                is_actively_towed = false;
            } else {
                const int other_tow_index = towing_veh->get_tow_part();
                if( other_tow_index == -1 ) {
                    is_actively_towed = false;
                } else {
                    const tripoint_abs_ms towed_tow_point = abs_part_pos( tow_index );
                    const tripoint_abs_ms tower_tow_point =  towing_veh->abs_part_pos(
                                other_tow_index );
                    is_actively_towed = rl_dist( towed_tow_point, tower_tow_point ) >= 6;
                }
            }
        }
    }

    return extra_drag + ( actual && !engine_on && !is_actively_towed ? -1500_W : 0_W );
}

float vehicle::strain( map &here ) const
{
    if( velocity == 0.0 ) {
        return 0.0f;
    }
    int mv = max_velocity( here );
    int sv = safe_velocity( here );
    if( mv <= sv ) {
        mv = sv + 1;
    }
    if( velocity < sv && velocity > -sv ) {
        return 0;
    } else {
        return static_cast < float >( std::abs( velocity ) - sv ) / static_cast < float >( mv - sv );
    }
}

bool vehicle::sufficient_wheel_config() const
{
    if( wheelcache.empty() ) {
        // No wheels!
        return false;
    } else if( wheelcache.size() == 1 ) {
        if( !part( wheelcache[0] ).info().has_flag( "STABLE" ) ) {
            return false;
        }
        if( is_subtile() ) {
            return metric_length() * metric_width() <= 3.5;
        }
        // Has to be a stable wheel, and one wheel can only support a 1-3 tile vehicle
        if( all_parts_at_location( vpart_location_structure ).size() > 3 ) {
            return false;
        }
    }
    return true;
}

bool vehicle::is_owned_by( const Character &c, bool available_to_take ) const
{
    if( owner.is_null() ) {
        return available_to_take;
    }
    if( !c.get_faction() ) {
        debugmsg( "vehicle::is_owned_by() player %s has no faction", c.disp_name() );
        return false;
    }
    return c.get_faction()->id == get_owner();
}

bool vehicle::is_old_owner( const Character &c, bool available_to_take ) const
{
    if( old_owner.is_null() ) {
        return available_to_take;
    }
    if( !c.get_faction() ) {
        debugmsg( "vehicle::is_old_owner() player %s has no faction", c.disp_name() );
        return false;
    }
    return c.get_faction()->id == get_old_owner();
}

std::string vehicle::get_owner_name() const
{
    if( !g->faction_manager_ptr->get( owner ) ) {
        debugmsg( "vehicle::get_owner_name() vehicle %s has no valid nor null faction id ", disp_name() );
        return _( "no owner" );
    }
    return g->faction_manager_ptr->get( owner )->get_name();
}

void vehicle::set_owner( const Character &c )
{
    if( !c.get_faction() ) {
        debugmsg( "vehicle::set_owner() player %s has no valid faction", c.disp_name() );
        return;
    }
    owner = c.get_faction()->id;
}

bool vehicle::handle_potential_theft( Character const &you, bool check_only, bool prompt )
{
    const map &here = get_map();

    const bool is_owned_by_player =
        is_owned_by( you ) || ( you.is_npc() && !you.is_player_controlled() &&
                                is_owned_by( get_avatar() ) &&
                                you.as_npc()->is_friendly( get_avatar() ) );
    // the vehicle is yours, that's fine.
    if( is_owned_by_player ) {
        return true;
    }
    std::vector < Creature * > witnesses = g->get_creatures_if( [&you, this,
          &here]( Creature const & cr ) {
        Character const *const elem = cr.as_character();
        return elem != nullptr && you.getID() != elem->getID() && is_owned_by( *elem ) &&
               rl_dist( elem->pos_bub( here ), you.pos_bub( here ) ) < MAX_VIEW_DISTANCE &&
               elem->sees( here, you );
    } );
    if( !has_owner() || ( witnesses.empty() && ( has_old_owner() || ( you.is_npc() &&
                          !you.is_player_controlled() ) ) ) ) {
        if( !has_owner() ||
            // if there is a marker for having been stolen, but 15 minutes have passed, then
            // officially transfer ownership
            ( theft_time && calendar::turn - *theft_time > 15_minutes ) ) {
            set_owner( you.get_faction()->id );
            remove_old_owner();
        }
        // No witnesses? then don't need to prompt, we assume the player is in process of stealing it.
        // Ownership transfer checking is handled above, and warnings handled below.
        // This is just to perform interaction with the vehicle without a prompt.
        // It will prompt first-time, even with no witnesses, to inform player it is owned by someone else
        // subsequently, no further prompts, the player should know by then.
        return true;
    }
    // if we are just checking if we could continue without problems, then the rest is assumed false
    if( check_only ) {
        return false;
    }
    // if we got here, there's some theft occurring
    if( prompt ) {
        if( !you.query_yn(
                _( "This vehicle belongs to: %s, there may be consequences if you are observed interacting with it, continue?" ),
                get_owner_name() ) ) {
            return false;
        }
    }
    // set old owner so that we can restore ownership if there are witnesses.
    set_old_owner( get_owner() );
    bool const make_angry = !witnesses.empty() && you.add_faction_warning( get_owner() );
    for( Creature *elem : witnesses ) {
        if( elem->is_npc() ) {
            npc &n = *elem->as_npc();
            n.say( "<witnessed_thievery>", 7 );
            if( make_angry ) {
                n.make_angry();
            }
        }
        // remove the temporary marker for a successful theft, as it was witnessed.
        remove_old_owner();
    }
    // if we got here, then the action will proceed after the previous warning
    return true;
}

bool vehicle::balanced_wheel_config( map &here ) const
{
    // Check center of mass inside wheels convex hull
    const point_rel_ms &com = local_center_of_mass( here );

    // Calculate angle from COM to each wheel
    std::vector < double > angles;
    for( const int &w : wheelcache ) {
        const point_rel_ms &pt = parts[ w ].mount;
        if( pt == com ) {
            // if com coincides with a wheel position, it's on the convex hull
            return true;
        }
        angles.push_back( std::atan2( pt.y() - com.y(), pt.x() - com.x() ) );
    }

    // Find gaps between angles
    std::sort( angles.begin(), angles.end() );
    double max_angle_gap = 0;
    const size_t count = angles.size();
    for( size_t i = 0; i < count; i++ ) {
        const double angle_gap = ( ( i == count - 1 ) ? ( angles[ 0 ] + M_PI * 2 ) : angles[i + 1] ) -
                                 angles[i];
        max_angle_gap = std::max( max_angle_gap, angle_gap );
    }

    // Any gap greater than 180 degrees means the COM is outside the convex hull of the wheels
    return max_angle_gap <= M_PI;
}

bool vehicle::valid_wheel_config( map &here ) const
{
    return sufficient_wheel_config() && balanced_wheel_config( here );
}

float vehicle::steering_effectiveness( map &here ) const
{
    if( in_deep_water ) {
        // I'M ON A BOAT
        return can_float( here ) ? 1.0f : 0.0f;
    }
    if( is_flying ) {
        // I'M IN THE AIR
        return is_aircraft( here ) ? 1.0f : 0.0f;
    }
    // irksome special case for boats in shallow water
    if( is_watercraft() && can_float( here ) ) {
        return 1.0f;
    }

    if( steering.empty() ) {
        return -1.0f; // No steering installed
    }
    // no steering if only steering part is animal harness without animal in it
    const vehicle_part &vp = parts[steering[0]];
    if( steering.size() == 1 && vp.info().fuel_type == fuel_type_animal &&
        !get_harnessed_animal( here ) ) {
        return -2.0f;
    }

    // total_steering_capacity is a sum of its parts. Each wheel contributes proportional to the total amount of wheels.
    // e.g. a 4-wheeled vehicle with 1 wheel at 0 total capacity has 0.25+0.25+0.25+0 = 75% total steering.
    // A 3-wheeled vehicle with wheels at 33%, 67%, and 100% has 0.11 + 0.22 + 0.33 = ~67% total capacity.
    float total_steering_capacity = 0.0f;
    for( const int p : steering ) {
        const vehicle_part &vp = parts[p];
        // Damage linearly degrades capacity.
        float part_steer_capacity = 1.0f - vp.damage_percent();
        // TODO: Wheel faults modify steering in a json way, and not this hardcoded check
        if( vp.get_base().has_fault( fault_punctured_tires ) ) {
            part_steer_capacity *= 0.5f;
        }
        if( vp.get_base().has_fault( fault_flat_tire_riding_on_rims ) ) {
            part_steer_capacity *= 0.1f;
        }
        if( vp.get_base().has_fault( fault_tire_treads ) ) {
            part_steer_capacity *= 0.9f;
        }
        if( !vp.is_available() ) {
            part_steer_capacity = 0.0f;
        }
        total_steering_capacity += ( 1.0f / steering.size() ) * part_steer_capacity;
    }

    if( !wheelcache.empty() && !is_flying && !is_watercraft() ) {
        total_steering_capacity = std::clamp( total_steering_capacity *
                                              static_cast<float>( tire_grip( here, false ) / 0.85 ), 0.0f, 1.0f );
    }
    if( tags.count( "DRIVELINE_REQUIRED" ) && engine_on && engine_load > 0.5 &&
        drive_layout() == "FWD" ) {
        // Front tyres share their friction budget between driving and steering.
        total_steering_capacity *= 1.0 - 0.2 * engine_load *
                                   ( 1.0 - driven_axle_load( here, 2.0 ) );
    }
    return total_steering_capacity;
}

float vehicle::handling_difficulty( map &here ) const
{
    const float steer = std::max( 0.0f, steering_effectiveness( here ) );
    const float tire_traction = wheelcache.empty() || is_flying || is_watercraft() ? 1.0f :
                                std::min( 1.0f, static_cast<float>( tire_grip( here, false ) / 0.85 ) );
    const float ktraction = k_traction( here, here.vehicle_wheel_traction( *this ) ) * tire_traction;
    const float aligned = std::max( 0.0f, 1.0f - ( face_vec() - dir_vec() ).magnitude() );

    // TestVehicle: perfect steering, moving on road at 100 mph (25 tiles per turn) = 0.0
    // TestVehicle but on grass (0.75 friction) = 2.5
    // TestVehicle but with bad steering (0.5 steer) = 5
    // TestVehicle but on fungal bed (0.5 friction) and bad steering = 10
    // TestVehicle but turned 90 degrees during this turn (0 align) = 10
    const float rear_slip = tags.count( "DRIVELINE_REQUIRED" ) && engine_on &&
                            drive_layout() == "RWD" ?
                            std::max( 0.0, engine_load - 0.5 ) * ( 1.0f - aligned ) *
                            ( 1.0f - ktraction ) : 0.0;
    const float diff_mod = ( 1.0f - steer ) + ( 1.0f - ktraction ) + ( 1.0f - aligned ) + rear_slip;
    return enchantment_cache.modify_value( enchant_vals::mod::TURNING_DIFFICULTY,
                                           velocity * diff_mod / vehicles::vmiph_per_tile );
}

units::power vehicle::engine_fuel_usage( const vehicle_part &vp ) const
{
    if( !is_engine_on( vp ) || is_perpetual_type( vp ) ) {
        return 0_W;
    }
    units::power usage = vp.info().energy_consumption;
    usage = enchantment_cache.modify_value( enchant_vals::mod::FUEL_USAGE, usage );
    if( vp.has_fault_flag( "DOUBLE_FUEL_CONSUMPTION" ) ) {
        return usage * 2;
    }
    return usage;
}

std::map < itype_id, units::power > vehicle::fuel_usage() const
{
    std::map < itype_id, units::power > ret;
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( is_perpetual_type( vp ) ) {
            continue;
        }
        ret[vp.fuel_current()] += engine_fuel_usage( vp );
    }
    return ret;
}

units::energy vehicle::drain_energy( const itype_id &ftype, units::energy wanted_energy )
{
    units::energy drained = 0_J;
    for( vehicle_part &p : parts ) {
        if( wanted_energy <= 0_J ) {
            break;
        }

        units::energy consumed = p.consume_energy( ftype, wanted_energy );
        drained += consumed;
        wanted_energy -= consumed;
    }

    invalidate_mass();
    return drained;
}

namespace
{
bool uses_liquid_fuel_model( const vehicle_part &part )
{
    return part.info().engine_info && part.info().has_flag( "E_COMBUSTION" ) &&
           !part.fuel_current().is_null() && item( part.fuel_current() ).made_of( phase_id::LIQUID );
}

constexpr double city_speed_mps = 40.0 / 3.6;
constexpr double highway_speed_mps = 90.0 / 3.6;
constexpr double city_start_acceleration = 0.055;
constexpr double city_distance_share = 0.55;

constexpr double combined_road_cycle( double city, double highway )
{
    return city_distance_share * city + ( 1.0 - city_distance_share ) * highway;
}

double uncalibrated_liquid_fuel_input_w( const vpart_info &data, double shaft_w, double speed_mps )
{
    const vpslot_engine &engine = *data.engine_info;
    const double rated = std::max( 1.0, static_cast<double>( units::to_watt( data.power ) ) );
    const double pressure = std::clamp( shaft_w / rated, 0.0, 1.0 );
    const bool diesel = data.has_flag( "E_DIESEL_FUEL" );
    const double input = units::to_watt( data.energy_consumption );
    const double peak = input > 0 ? std::clamp( rated / input, 0.18, 0.46 ) :
                        diesel ? 0.39 : 0.30;
    if( engine.turbine ) {
        // A gas generator still needs substantial power to sustain combustion at idle.
        return shaft_w / ( peak * ( 0.65 + 0.35 * pressure ) ) + rated * 0.12;
    }
    const double displacement = engine.displacement_ml > 0 ? engine.displacement_ml / 1000.0 :
                                rated / ( diesel ? 45000.0 : 60000.0 );
    const int rated_rpm = engine.rated_rpm > 0 ? engine.rated_rpm : diesel ? 3000 : 5800;
    const double idle_rpm = std::min( 800.0, rated_rpm * 0.3 );
    // Select an approximate operating speed from throttle and road speed rather
    // than assuming all vehicles share one gear ratio.
    const double rpm = idle_rpm + ( rated_rpm - idle_rpm ) *
                       std::clamp( pressure * 0.75 + speed_mps / 95.0, 0.0, 1.0 );
    const double loss = displacement * rpm * ( diesel ? 0.75 : 1.25 );
    const double efficiency = peak * ( 0.65 + 0.35 * std::min( 1.0, pressure * 2.5 ) );
    return ( shaft_w + loss ) / efficiency;
}

double liquid_fuel_input_w( const vehicle_part &part, double shaft_w, double speed_mps, bool road )
{
    const vpart_info &data = part.info();
    const double input = uncalibrated_liquid_fuel_input_w( data, shaft_w, speed_mps );
    const auto &economy = data.engine_info->typical_fuel_economy;
    if( !road || !economy || data.fuel_type.is_null() || !data.fuel_type.is_valid() ) {
        return input;
    }
    const double energy_per_litre = units::to_joule(
                                        item::find_type( data.fuel_type )->get_base_material().get_fuel_data().energy );
    if( energy_per_litre <= 0.0 ) {
        return input;
    }

    // A level road and a representative road vehicle at sea level define the reference cycle.
    const double mass = economy->mass_kg;
    const double rolling_force = mass * accel_g * 0.012;
    const double drag_area = std::clamp( 0.70 * std::sqrt( mass / 1600.0 ), 0.40, 6.0 );
    const double rated = units::to_watt( data.power );
    const auto reference_cycle = [&]( double speed, double start_acceleration ) {
        const double aero_force = 0.5 * 1.225 * drag_area * speed * speed;
        const double shaft = ( rolling_force + aero_force + mass * start_acceleration ) * speed;
        return uncalibrated_liquid_fuel_input_w( data, std::clamp( shaft, 0.0, std::max( rated, 0.0 ) ),
                speed ) * 100000.0 / speed;
    };
    const double energy_per_100km = combined_road_cycle(
                                        reference_cycle( city_speed_mps, city_start_acceleration ),
                                        reference_cycle( highway_speed_mps, 0.0 ) );
    return input * ( economy->litres_per_100km * energy_per_litre / energy_per_100km );
}
} // namespace

double vehicle::propulsion_power_w( map &here, double speed_mps, bool afloat, bool flying ) const
{
    const double drag = coeff_air_drag() + ( afloat ? coeff_water_drag( here ) : 0.0 );
    double demand = drag * speed_mps * speed_mps * speed_mps;
    if( flying ) {
        const double rotor_area_m2 = rotor_disk_area() * 0.09290304;
        if( rotor_area_m2 > 0.0 ) {
            const double weight = units::to_kilogram( total_mass( here ) ) * accel_g;
            const double air_density = 1.225 * north_america::air_density_ratio_at_height(
                                           operating_altitude( here ) );
            const double induced = weight * std::sqrt( weight / ( 2 * air_density * rotor_area_m2 ) );
            demand += induced * ( 1.30 - 0.34 * std::clamp( speed_mps / 32.0, 0.0, 1.0 ) );
        }
    } else if( !afloat ) {
        demand += coeff_rolling_drag( here ) * ( speed_mps + 33.33 ) * speed_mps;
    }
    return demand;
}

std::optional<double> vehicle::combined_liquid_fuel_consumption( map &here ) const
{
    const bool flying = !rotors.empty() && is_aircraft( here );
    const bool afloat = !flying && ( is_watercraft() || ( wheelcache.empty() && !floating.empty() ) );
    const double max_speed = ( flying ? safe_rotor_velocity( here, false ) :
                               afloat ? safe_water_velocity( here, false ) :
                               safe_ground_velocity( here, false ) ) * 0.0044704;
    if( max_speed < 0.5 ) {
        return std::nullopt;
    }
    const double available = std::max( 1.0, static_cast<double>( units::to_watt(
                                           total_power( here, false ) ) ) );
    bool has_liquid = false;
    const auto cycle = [&]( double target_mps, double start_penalty ) {
        const double speed = std::min( target_mps, max_speed );
        const double work = propulsion_power_w( here, speed, afloat, flying ) +
                            start_penalty * units::to_kilogram( total_mass( here ) ) * speed;
        const double duty = std::clamp( work / available, 0.0, 1.0 );
        double litres_per_second = 0;
        for( int index : engines ) {
            const vehicle_part &part = parts[index];
            if( !is_engine_on( part ) || !uses_liquid_fuel_model( part ) ) {
                continue;
            }
            const item fuel( part.fuel_current() );
            const double joules_per_litre = units::to_joule( fuel.get_base_material().get_fuel_data().energy );
            if( joules_per_litre <= 0 ) {
                continue;
            }
            has_liquid = true;
            const double shaft = units::to_watt( part_vpower_w( here, part ) ) * duty;
            const units::power input = units::from_watt( liquid_fuel_input_w( part, shaft, speed,
                                       !flying && !afloat ) );
            const double input_w = units::to_watt( enchantment_cache.modify_value(
                    enchant_vals::mod::FUEL_USAGE, input ) );
            litres_per_second += input_w * ( part.has_fault_flag( "DOUBLE_FUEL_CONSUMPTION" ) ? 2 : 1 ) /
                                 joules_per_litre;
        }
        return litres_per_second * 100000 / speed;
    };
    const double estimate = flying ? cycle( 52.0, 0 ) :
                            afloat ? cycle( 8.0, 0 ) :
                            combined_road_cycle( cycle( city_speed_mps, city_start_acceleration ),
                                    cycle( highway_speed_mps, 0 ) );
    return has_liquid ? std::optional<double>( estimate ) : std::nullopt;
}

void vehicle::consume_fuel( map &here, int load, bool idling )
{
    const double strain_now = strain( here );
    std::map<itype_id, units::power> demand;
    const bool flying = is_flying_in_air() || requested_z_change > 0;
    const bool afloat = !flying && is_watercraft();
    const double speed = std::abs( velocity ) * 0.0044704;
    std::optional<double> liquid_duty;
    for( int index : engines ) {
        const vehicle_part &part = parts[index];
        const itype_id fuel = part.fuel_current();
        if( !is_engine_on( part ) || is_perpetual_type( part ) ||
            ( idling && fuel == fuel_type_battery ) ) {
            continue;
        }
        if( uses_liquid_fuel_model( part ) ) {
            if( !engine_fuel_left( here, part ) ) {
                continue;
            }
            if( !liquid_duty ) {
                const double available = std::max( 1.0, static_cast<double>( units::to_watt(
                                                       total_power( here ) ) ) );
                const double drag = !idling || flying ? propulsion_power_w( here, speed, afloat, flying ) :
                                    0.0;
                const double throttle = flying ? std::max( 0, requested_z_change ) * 0.15 :
                                        load / 1000.0;
                liquid_duty = std::clamp( std::max( drag / available, throttle ), 0.0, 1.0 );
            }
            const double shaft = units::to_watt( part_vpower_w( here, part ) ) * *liquid_duty;
            units::power input = units::from_watt( liquid_fuel_input_w( part, shaft, idling && !flying ?
                                                   0.0 : speed, !flying && !afloat ) );
            input = enchantment_cache.modify_value( enchant_vals::mod::FUEL_USAGE, input );
            demand[fuel] += input * ( part.has_fault_flag( "DOUBLE_FUEL_CONSUMPTION" ) ? 2 : 1 );
        } else {
            demand[fuel] += engine_fuel_usage( part ) * ( load * ( 1 + strain_now * strain_now * 100 ) / 1000 );
        }
    }
    for( const auto &fuel_pr : demand ) {
        const itype_id &ft = fuel_pr.first;
        units::energy to_consume = fuel_pr.second * 1_seconds;
        auto inserted = fuel_used_last_turn.insert( { ft, 0_J } );
        inserted.first->second += to_consume;
        // Only a fraction of a charge can carry over.  Unserved demand after
        // running out of fuel must not be collected when the engine is refilled.
        // Clamp old saved remainders too, before consuming the new fuel supply.
        const units::energy minimum_remainder = std::min( 0_J, 1_J - item( ft ).fuel_energy() );
        units::energy remainder = std::max( fuel_remainder[ ft ], minimum_remainder );
        to_consume -= remainder;

        if( to_consume > 0_J ) {
            fuel_remainder[ ft ] = std::max( drain_energy( ft, to_consume ) - to_consume,
                                             minimum_remainder );
        } else {
            fuel_remainder[ ft ] = -to_consume;
        }
    }
    // Only process muscle power and training things when moving.
    if( idling ) {
        return;
    }
    Character *driver = vehicle_operator( *this, here );
    if( !driver ) {
        return;
    }
    const character_action_guard driver_lifetime( *driver );
    const safe_reference < vehicle > vehicle_lifetime = get_safe_reference();
    bool boating = in_deep_water;

    // if engine is under load, player is actively piloting a vehicle, so train appropriate vehicle proficiency
    if( load > 0 ) {
        practice_pilot_proficiencies( *driver, boating );
        if( !driver_lifetime || !vehicle_lifetime ) {
            return;
        }
        if( is_flying_in_air() ) {
            std::vector < proficiency_id > training;
            for( const int index : control_req_parts ) {
                const auto &proficiencies = parts[index].info().control_air.proficiencies;
                training.insert( training.end(), proficiencies.begin(), proficiencies.end() );
            }
            for( const proficiency_id &prof : training ) {
                if( !driver->has_proficiency( prof ) ) {
                    driver->practice_proficiency( prof, 1_seconds );
                    if( !driver_lifetime || !vehicle_lifetime ) {
                        return;
                    }
                }
            }
        }
    }

    // Remote operation never supplies muscle power from an off-vehicle body.
    if( driver != get_driver( here ) ) {
        return;
    }
    if( load > 0 && fuel_left( here, fuel_type_muscle ) > 0 &&
        driver->has_effect( effect_winded ) ) {
        cruise_velocity = 0;
        if( velocity == 0 ) {
            stop( here );
        }
    }
    // we want this to update the activity level whenever we're using muscle power to move
    if( load > 0 && fuel_left( here, fuel_type_muscle ) > 0 ) {
        driver->set_activity_level( ACTIVE_EXERCISE );
        //do this as a function of current load
        // But only if the player is actually there!
        int eff_load = load / 10;
        int mod = 4 * strain_now; // strain
        const int base_staminaRegen = static_cast < int >
                                      ( get_option < float >( "PLAYER_BASE_STAMINA_REGEN_RATE" ) );
        const int actual_staminaRegen = static_cast < int >( base_staminaRegen *
                                        driver->get_cardiofit() / driver->get_cardio_acc_base() );
        int base_burn = actual_staminaRegen - 3;
        base_burn = std::max( eff_load / 3, base_burn );
        //charge bionics when using muscle engine
        // FIXME: stop initializing new items every time this runs.
        // Can't make it static, itype can change if we quit to menu and load a different set of mods...
        const item muscle( fuel_type_muscle );
        for( const bionic_id &bid : driver->get_bionic_fueled_with_muscle() ) {
            if( driver->has_active_bionic( bid ) ) { // active power gen
                // more pedaling = more power
                driver->mod_power_level( muscle.fuel_energy() *
                                         bid->fuel_efficiency *
                                         load / 1000 );
                mod += eff_load / 5;
            } else { // passive power gen
                driver->mod_power_level( muscle.fuel_energy() *
                                         bid->passive_fuel_efficiency *
                                         load / 1000 );
                mod += eff_load / 10;
            }
        }
        // decreased stamina burn scalable with load
        if( driver->has_active_bionic( bio_jointservo ) ) {
            driver->mod_power_level( units::from_kilojoule( static_cast < std::int64_t >( -std::max(
                                         eff_load / 20, 1 ) ) ) );
            mod -= std::max( eff_load / 5, 5 );
        }

        driver->mod_stamina( -( base_burn + mod ) );
        add_msg_debug( debugmode::DF_VEHICLE, "Load: %d", load );
        add_msg_debug( debugmode::DF_VEHICLE, "Mod: %d", mod );
        add_msg_debug( debugmode::DF_VEHICLE, "Burn: %d", -( base_burn + mod ) );

        // character is actively powering a muscle engine, so train cycling proficiency
        practice_athletic_proficiency( *driver );
    }
}

void practice_pilot_proficiencies( Character &p, bool &boating )
{
    if( !p.has_proficiency( proficiency_prof_driver ) && !boating ) {
        p.practice_proficiency( proficiency_prof_driver, 1_seconds );
    }
    if( !p.has_proficiency( proficiency_prof_boat_pilot ) && boating ) {
        p.practice_proficiency( proficiency_prof_boat_pilot, 1_seconds );
    }
}

void practice_athletic_proficiency( Character &p )
{
    const character_action_guard lifetime( p );
    // Perform athletics practice
    p.practice( skill_swimming, 1 );
    if( !lifetime ) {
        return;
    }

    // We are already a master athlete, practice has no effect
    if( p.has_proficiency( proficiency_prof_athlete_master ) ) {
        return;
    }

    // We have no athletic experience
    if( !p.has_proficiency( proficiency_prof_athlete_basic ) ) {
        p.practice_proficiency( proficiency_prof_athlete_basic, 1_seconds );
        return;
    }
    // We know athletics, but aren't an expert yet
    else if( !p.has_proficiency( proficiency_prof_athlete_expert ) ) {
        p.practice_proficiency( proficiency_prof_athlete_expert, 1_seconds );
        return;
    }
    // We're an expert, so lets practice to become a master athlete
    else {
        p.practice_proficiency( proficiency_prof_athlete_master, 1_seconds );
        return;
    }
}

std::vector < vehicle_part * > vehicle::lights()
{
    std::vector < vehicle_part * > res;
    for( vehicle_part &e : parts ) {
        if( e.enabled && e.is_available() && e.is_light() ) {
            res.push_back( &e );
        }
    }
    return res;
}

units::power vehicle::total_accessory_epower() const
{
    units::power epower = 0_W;
    for( int part : accessories ) {
        const vehicle_part &vp = parts[part];
        if( vp.enabled ) {
            epower += vp.info().epower < 0_W ? part_epower( vp ) : vp.info().epower;
        }
    }
    return epower;
}

std::pair < int, int > vehicle::battery_power_level( ) const
{
    int total_epower_capacity = 0;
    int remaining_epower = 0;

    for( const int bi : batteries ) {
        const vehicle_part &b = parts[bi];
        if( b.is_available() ) {
            remaining_epower += b.ammo_remaining( );
            total_epower_capacity += b.ammo_capacity( ammo_battery );
        }
    }

    return std::make_pair( remaining_epower, total_epower_capacity );
}

std::pair < int, int > vehicle::connected_battery_power_level( const map &here ) const
{
    int total_epower_remaining = 0;
    int total_epower_capacity = 0;

    for( const std::pair < const vehicle *const, float > &pair : search_connected_vehicles( here ) ) {
        int epower_remaining;
        int epower_capacity;
        std::tie( epower_remaining, epower_capacity ) = pair.first->battery_power_level( );
        total_epower_remaining += epower_remaining;
        total_epower_capacity += epower_capacity;
    }

    return std::make_pair( total_epower_remaining, total_epower_capacity );
}

bool vehicle::start_engine( map &here, vehicle_part &vp, bool turn_on )
{
    if( vp.enabled == turn_on ) {
        return false;
    }
    bool res = false;
    if( turn_on ) {
        vp.enabled = true;
        // prevent starting of the faulty engines
        if( !start_engine( here, vp ) ) {
            vp.enabled = false;
        } else {
            res = true;
        }
    } else {
        vp.enabled = false;
        res = true;
    }
    return res;
}

units::power vehicle::total_alternator_epower( map &here ) const
{
    if( !engine_on ) {
        return 0_W;
    }
    units::power epower = 0_W;
    for( const int p : alternators ) {
        const vehicle_part &vp = parts[p];
        if( is_alternator_on( here, vp ) ) {
            epower += part_epower( vp );
        }
    }
    return epower;
}

units::power vehicle::total_engine_epower() const
{
    if( !engine_on ) {
        return 0_W;
    }
    // Engines: can both produce (plasma) or consume (gas, diesel) epower.
    // Gas engines require epower to run for ignition system, ECU, etc.
    // Electric motor consumption not included, see @ref vpart_info::energy_consumption
    units::power epower = 0_W;
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( is_engine_on( vp ) ) {
            epower += part_epower( vp );
        }
    }
    return epower;
}

units::power vehicle::total_solar_epower( map &here ) const
{
    units::power epower = 0_W;
    for( const int p : solar_panels ) {
        const vehicle_part &vp = parts[p];
        const tripoint_bub_ms pos = bub_part_pos( here, vp );
        if( vp.is_unavailable() || !is_sm_tile_outside( here.get_abs( pos ) ) ) {
            continue;
        }

        epower += part_epower( vp );
    }
    // Weather doesn't change much across the area of the vehicle, so just
    // sample it once.
    weather_type_id wtype = current_weather( pos_abs() );
    const float intensity = incident_sun_irradiance( wtype, calendar::turn ) / max_sun_irradiance();
    return epower * intensity;
}

units::power vehicle::total_wind_epower( map &here ) const
{
    const oter_id &cur_om_ter = overmap_buffer.ter( pos_abs_omt() );
    weather_manager &weather = get_weather();
    const w_point weatherPoint = *weather.weather_precise;
    units::power epower = 0_W;
    for( const int p : wind_turbines ) {
        const vehicle_part &vp = parts[p];
        const tripoint_bub_ms pos = bub_part_pos( here, vp );
        if( vp.is_unavailable() || !is_sm_tile_outside( here.get_abs( pos ) ) ) {
            continue;
        }

        int windpower = get_local_windpower( weather.windspeed, cur_om_ter, here.get_abs( pos ),
                                             weather.winddirection, false );
        if( windpower <= ( weather.windspeed / 10.0 ) ) {
            continue;
        }
        epower += part_epower( vp ) * windpower;
    }
    return epower;
}

units::power vehicle::total_water_wheel_epower( map &here ) const
{
    units::power epower = 0_W;
    for( const int p : water_wheels ) {
        const vehicle_part &vp = parts[p];
        const tripoint_bub_ms pos = bub_part_pos( here, vp );
        if( vp.is_unavailable() || !is_sm_tile_over_water( here.get_abs( pos ) ) ) {
            continue;
        }

        epower += part_epower( vp );
    }
    // TODO: river current intensity changes power - flat for now.
    return epower;
}

units::power vehicle::rated_solar_epower() const
{
    units::power epower = 0_W;
    for( const int p : solar_panels ) {
        const vehicle_part &vp = parts[p];
        if( !vp.is_unavailable() ) {
            epower += part_epower( vp );
        }
    }
    return epower;
}

units::power vehicle::rated_wind_epower() const
{
    units::power epower = 0_W;
    for( const int p : wind_turbines ) {
        const vehicle_part &vp = parts[p];
        if( !vp.is_unavailable() ) {
            epower += part_epower( vp );
        }
    }
    return epower;
}

units::power vehicle::rated_water_epower() const
{
    units::power epower = 0_W;
    for( const int p : water_wheels ) {
        const vehicle_part &vp = parts[p];
        if( !vp.is_unavailable() ) {
            epower += part_epower( vp );
        }
    }
    return epower;
}

units::power vehicle::net_battery_charge_rate( map &here, bool include_reactors ) const
{
    return total_engine_epower() + total_alternator_epower( here ) + total_accessory_epower() +
           total_solar_epower( here ) + total_wind_epower( here ) + total_water_wheel_epower( here ) +
           linked_item_epower_this_turn + recharge_epower_this_turn + ( include_reactors ?
                   active_reactor_epower( here ) : 0_W );
}

// Preserve the reactor's internal fuel supply, then fall back to compatible
// liquid tanks on this vehicle. Electrical connections do not carry fuel.
static int reactor_fuel_source( const vehicle &veh, const int reactor )
{
    const vehicle_part &generator = veh.part( reactor );
    if( generator.ammo_remaining() > 0 || !generator.info().has_flag( "USE_TANKS" ) ) {
        return reactor;
    }
    for( const int tank : veh.fuel_containers ) {
        const vehicle_part &source = veh.part( tank );
        if( source.is_available() && !source.is_reactor() && source.contains_liquid() &&
            source.ammo_remaining() > 0 ) {
            // Reuse the generator's own fuel restrictions, including diesel
            // substitutes. Test a single charge, not the tank's entire contents.
            const item fuel( source.ammo_current(), calendar::turn, 1 );
            if( generator.get_base().can_contain( fuel ).success() ) {
                return tank;
            }
        }
    }
    return reactor;
}

units::power vehicle::active_reactor_epower( map &here ) const
{
    units::power reactors_flow = 0_W;
    for( const int p : reactors ) {
        const vehicle_part &vp = parts[p];
        if( vp.enabled && vp.is_available() &&
            ( vp.info().has_flag( flag_PERPETUAL.str() ) ||
              parts[reactor_fuel_source( *this, p )].ammo_remaining() > 0 ) ) {
            reactors_flow += part_epower( vp );
        }
    }

    if( reactors_flow <= 0_W ) {
        return 0_W; // reactors don't output any power
    }

    // Reactors are providing power, but not all of it will really be used.
    // Only count as much power as will be drawn from the reactor to fill the batteries.
    const auto [bat_remaining, bat_capacity] = connected_battery_power_level( here );
    // max power flow into batteries for next turn
    const units::power max_battery_flow = units::from_kilowatt( static_cast < std::int64_t >
                                          ( bat_capacity - bat_remaining ) );
    // power flow by all parts except reactors
    const units::power non_reactor_flow = net_battery_charge_rate( here, false );

    if( non_reactor_flow >= max_battery_flow ) {
        return 0_W; // other parts will fully charge battery without a reactor involved
    }
    // return how much power the reactor will contribute after other parts
    return std::min( reactors_flow, max_battery_flow - non_reactor_flow );
}

units::power vehicle::max_reactor_epower() const
{
    units::power epower = 0_W;
    for( const int p : reactors ) {
        const vehicle_part &vp = parts[p];
        epower += vp.enabled ? part_epower( vp ) : 0_W;
    }
    return epower;
}

void vehicle::update_alternator_load( map &here )
{
    if( !engine_on ) {
        alternator_load = 0;
        return;
    }
    units::power engine_vpower = 0_W;
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( is_engine_on( vp ) && vp.info().has_flag( "E_ALTERNATOR" ) ) {
            engine_vpower += part_vpower_w( here,  vp );
        }
    }

    if( engine_vpower == 0_W ) {
        alternator_load = 0;
        return;
    }

    units::power alternators_power = 0_W;
    for( const int p : alternators ) {
        const vehicle_part &vp = parts[p];
        if( is_alternator_on( here, vp ) ) {
            alternators_power += part_vpower_w( here,  vp );
        }
    }
    alternators_power += extra_drag;

    alternator_load = std::abs( 1000 * alternators_power / engine_vpower );
}

void vehicle::power_parts( map &here )
{
    scoped_power_graph graph( here, *this );
    update_alternator_load( here );
    // Things that drain energy: engines and accessories.
    units::power engine_epower = total_engine_epower();
    units::power epower = engine_epower + total_accessory_epower() + total_alternator_epower( here );

    int delta_energy_bat = power_to_energy_bat( epower, 1_turns );
    Character &player_character = get_player_character();

    if( !reactors.empty() ) {
        // Reactors trigger only on demand -- that is, if they can fill up a battery in the vehicle or any connected vehicles.
        // Check the entire graph of connected vehicles to determine power output.
        int battery_left;
        int battery_capacity;
        std::tie( battery_left, battery_capacity ) = connected_battery_power_level( here );
        int storage_deficit_bat = std::max( 0, battery_capacity - battery_left - delta_energy_bat );
        if( storage_deficit_bat > 0 ) {
            // Still not enough surplus epower to fully charge battery
            // Produce additional epower from any reactors
            bool reactor_working = false;
            bool reactor_online = false;
            for( const int p : reactors ) {
                vehicle_part &vp = parts[p];
                // Check whether the reactor is on. If not, move on.
                if( !vp.enabled ) {
                    continue;
                }
                // Keep track whether or not the vehicle has any reactors activated
                reactor_online = true;
                // the amount of energy the reactor generates each turn
                const int gen_energy_bat = power_to_energy_bat( part_epower( vp ), 1_turns );
                vehicle_part &fuel_source = parts[reactor_fuel_source( *this, p )];
                if( vp.is_unavailable() ) {
                    continue;
                } else if( vp.info().has_flag( flag_PERPETUAL.str() ) ) {
                    reactor_working = true;
                    delta_energy_bat += std::min( storage_deficit_bat, gen_energy_bat );
                } else if( fuel_source.ammo_remaining() > 0 ) {
                    // Efficiency: one unit of fuel is this many units of battery
                    // Note: One battery is 1 kJ
                    const int efficiency = units::to_watt( vp.info().power );
                    const int64_t avail_fuel = static_cast < int64_t >( fuel_source.ammo_remaining() ) * efficiency;
                    const int elem_energy_bat = std::min < int64_t > ( gen_energy_bat, avail_fuel );
                    // Cap output at what we can achieve and utilize
                    const int reactors_output_bat = std::min( elem_energy_bat, storage_deficit_bat );
                    // Fuel consumed in actual units of the resource
                    int fuel_consumed = reactors_output_bat / efficiency;
                    // Remainder has a chance of resulting in more fuel consumption
                    fuel_consumed += x_in_y( reactors_output_bat % efficiency, efficiency ) ? 1 : 0;
                    fuel_source.ammo_consume( fuel_consumed, &here, bub_part_pos( here, fuel_source ) );
                    invalidate_mass();
                    reactor_working = true;
                    delta_energy_bat += reactors_output_bat;
                }
            }

            if( !reactor_working && reactor_online ) {
                // All reactors out of fuel or destroyed
                for( int elem : reactors ) {
                    parts[ elem ].enabled = false;
                }
                if( player_is_driving_this_veh( &here ) || player_character.sees( here, pos_bub( here ) ) ) {
                    add_msg( _( "The %s's reactor dies!" ), name );
                }
            }
        }
    }

    int battery_deficit = 0;
    if( delta_energy_bat > 0 ) {
        // store epower surplus in battery
        charge_battery( here, delta_energy_bat );
    } else if( epower < 0_W ) {
        // draw epower deficit from battery
        battery_deficit = discharge_battery( here, std::abs( delta_energy_bat ) );
    }

    if( battery_deficit != 0 ) {
        // Scoops need a special case since they consume power during actual use
        for( const vpart_reference &vp : get_enabled_parts( "SCOOP" ) ) {
            vp.part().enabled = false;
            vp.part().power_disabled = true;
        }
        // Rechargers need special case since they consume power on demand
        for( const vpart_reference &vp : get_enabled_parts( "RECHARGE" ) ) {
            vp.part().enabled = false;
            vp.part().power_disabled = true;
        }

        for( const vpart_reference &vp : get_enabled_parts( VPFLAG_ENABLED_DRAINS_EPOWER ) ) {
            vehicle_part &pt = vp.part();
            if( part_epower( pt ) < 0_W ) {
                pt.enabled = false;
                pt.power_disabled = true;
            }
        }

        is_alarm_on = false;
        camera_on = false;
        if( player_is_driving_this_veh( &here ) || player_character.sees( here, pos_bub( here ) ) ) {
            add_msg( _( "The %s's battery dies!" ), name );
        }
        if( engine_epower < 0_W ) {
            // Not enough epower to run gas engine ignition system
            engine_on = false;
            if( player_is_driving_this_veh( &here ) || player_character.sees( here, pos_bub( here ) ) ) {
                add_msg( _( "The %s's engine dies!" ), name );
            }
        }
        noise_and_smoke( here, 0, 1_turns ); // refreshes this->vehicle_noise
    }
}
vehicle *vehicle::find_vehicle( const map &here, const tripoint_abs_ms &where )
{
    // Is it in the reality bubble?
    if( const optional_vpart_position vp = here.veh_at( where ) ) {
        return &vp->vehicle();
    }
    // Nope. Load up its submap...
    point_sm_ms_ib veh_in_sm;
    tripoint_abs_sm veh_sm;
    std::tie( veh_sm, veh_in_sm ) = project_remain < coords::sm > ( where );
    const submap *sm = MAPBUFFER.lookup_submap( veh_sm );
    if( sm == nullptr ) {
        return nullptr;
    }

    for( const auto &elem : sm->vehicles ) {
        vehicle *found_veh = elem.get();
        if( veh_in_sm == found_veh->pos ) {
            return found_veh;
        }
    }

    return nullptr;
}

vehicle *vehicle::find_vehicle_by_uid( map &here, const int64_t uid )
{
    if( uid <= 0 ) {
        return nullptr;
    }

    vehicle *found = nullptr;
    for( const wrapped_vehicle &wrapped : here.get_vehicles() ) {
        if( wrapped.v == nullptr || wrapped.v->uid().get_value() != uid ) {
            continue;
        }
        if( found != nullptr && found != wrapped.v ) {
            return nullptr;
        }
        found = wrapped.v;
    }
    return found;
}

vehicle *vehicle::find_vehicle_using_parts( const map &here,  const tripoint_abs_ms &where )
{
    // Is it in the reality bubble?
    if( const optional_vpart_position vp = here.veh_at( where ) ) {
        return &vp->vehicle();
    }
    // Nope. Load up its submap...
    const tripoint_abs_sm veh_sm = project_to < coords::sm > ( where );
    const submap *sm = MAPBUFFER.lookup_submap( veh_sm );
    if( sm == nullptr ) {
        return nullptr;
    }

    for( const auto &elem : sm->vehicles ) {
        vehicle *found_veh = elem.get();
        for( const vpart_reference &vp : found_veh->get_all_parts() ) {
            if( vp.pos_abs() == where ) {
                return found_veh;
            }
        }
    }

    return nullptr;
}

template < typename Vehicle > // Templated to support const and non-const vehicle*
std::map < Vehicle *, float > vehicle::search_connected_vehicles( const map &here, Vehicle *start )
{
    scoped_power_graph *scope = current_power_graph;
    const bool cacheable = scope && scope->terrain == &here && scope->root == start;
    if( cacheable && scope->ready ) {
        std::map<Vehicle *, float> result;
        for( const auto &entry : scope->distances ) {
            result.emplace( const_cast<Vehicle *>( entry.first ), entry.second );
        }
        return result;
    }
    std::map < Vehicle *, float > distances; // distance represents sum of cable losses
    std::vector < Vehicle * > queue;
    const auto can_conduct_power = []( const vehicle & veh ) {
        return !veh.is_appliance() || !veh.cable_ports.empty() || !veh.batteries.empty();
    };

    distances[start] = 0;
    if( !can_conduct_power( *start ) ) {
        return distances;
    }
    queue.emplace_back( start );
    constexpr float infinity_distance = 10000.0f; // should be enough to represent "infinity"

    // Run dijkstra to get shortest distance tree of paths
    // Tree will span from self(root) to other connected vehicles
    // where distance metric is power transfer loss ( resistance to heat inefficiency )
    while( !queue.empty() ) {
        Vehicle *const veh = queue.back();
        queue.pop_back();

        for( const int part_idx : veh->loose_parts ) { // graph "edges" are POWER_TRANSFER parts
            const vehicle_part &vp = veh->part( part_idx );
            const vpart_info &vpi = vp.info();
            if( !vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                continue;
            }

            Vehicle *const v_next = find_vehicle_using_parts( here,  vp.target.second );
            if( !v_next || !can_conduct_power( *v_next ) ) {
                continue;
            }
            // try insert infinity for initial unvisited node distance
            distances.insert( { v_next, infinity_distance } );

            const float loss = units::to_kilowatt < float > ( vpi.epower ) / 100.0f;
            const float new_dist = loss + distances[veh];
            if( distances[v_next] > new_dist ) {
                distances[v_next] = new_dist;
                queue.emplace_back( v_next );
            }
        }
    }
    if( cacheable && distances.size() > 1 ) {
        scope->distances.clear();
        scope->distances.insert( distances.begin(), distances.end() );
        scope->ready = true;
    }
    return distances;
}

void vehicle::translate_cables( const tripoint_rel_ms &offset )
{
    invalidate_power_graphs();
    for( const int part_idx : loose_parts ) {
        vehicle_part &vp = part( part_idx );
        const vpart_info &vpi = vp.info();
        if( !vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            continue;
        }
        vp.target.first += offset;
        vp.target.second += offset;
    }
}

std::map < vehicle *, float > vehicle::search_connected_vehicles( const map &here )
{
    return search_connected_vehicles( here, this );
}

std::map < const vehicle *, float > vehicle::search_connected_vehicles( const map &here ) const
{
    return search_connected_vehicles( here, this );
}

void vehicle::get_connected_vehicles( const map &here, std::unordered_set < vehicle * > &dest )
{
    for( const int part_idx : loose_parts ) {
        const vehicle_part &vp = part( part_idx );
        if( !vp.info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
            continue;
        }
        vehicle *v_next = find_vehicle( here, vp.target.second );
        if( v_next == nullptr ) {
            continue;
        }
        if( dest.find( v_next ) != dest.end() ) {
            continue; // Already found
        }
        dest.insert( v_next );
        v_next->get_connected_vehicles( here, dest );
    }
}

std::map < vpart_reference, float > vehicle::search_connected_batteries( map &here )
{
    std::map < vpart_reference, float > result;

    for( const std::pair < vehicle *const, float > &pair : search_connected_vehicles( here ) ) {
        vehicle *veh = pair.first;
        const float efficiency = pair.second;
        for( const int part_idx : veh->batteries ) {
            const vpart_reference vpr( *veh, part_idx );
            if( vpr.part().is_fake ) {
                continue;
            }
            result.emplace( vpr, efficiency );
        }
    }

    return result;
}

// helper method to calculate power loss weighted by capacity
static double weighted_power_loss( const std::map < vpart_reference, float > &batteries )
{
    double res = 0.0; // sum of power losses
    int64_t total_capacity = 0; // sum of capacity of all batteries
    for( const std::pair < const vpart_reference, float > &pair : batteries ) {
        vehicle_part &vp = pair.first.part();
        const int capacity = vp.ammo_capacity( ammo_battery );
        total_capacity += capacity;
        res += pair.second * capacity;
    }
    return res / total_capacity;
}

// helper method to take a map of batteries, amount of charge, total capacity of batteries
// and distribute given charge_kj over the batteries as evenly as possible
static void distribute_charge_evenly( const std::map < vpart_reference, float > &batteries,
                                      int64_t charge_kj, int64_t total_capacity_kj )
{
    int64_t distributed = 0;
    for( const std::pair < const vpart_reference, float > &pair : batteries ) {
        vehicle_part &vp = pair.first.part();
        const int bat_capacity = vp.ammo_capacity( ammo_battery );
        const float fraction = static_cast < float >( bat_capacity ) / total_capacity_kj;
        const int portion = charge_kj * fraction;
        vp.ammo_set( fuel_type_battery, portion );
        distributed += portion;
    }
    if( distributed < charge_kj ) { // dump indivisible remainder sequentially
        for( const std::pair < const vpart_reference, float > &pair : batteries ) {
            vehicle_part &vp = pair.first.part();
            const int64_t bat_charge = vp.ammo_remaining( );
            const int64_t bat_capacity = vp.ammo_capacity( ammo_battery );
            const int chargeable = std::min( charge_kj - distributed, bat_capacity - bat_charge );
            vp.ammo_set( fuel_type_battery, bat_charge + chargeable );
            distributed += chargeable;
            if( distributed >= charge_kj ) {
                break;
            }
        }
    }
    if( distributed < charge_kj ) { // safeguard, this shouldn't happen
        debugmsg( "no capacity to distribute distribute %d kJ", charge_kj - distributed );
    }
}

bool vehicle::is_battery_available( map &here ) const
{
    for( const std::pair < const vehicle *const, float > &pair : search_connected_vehicles( here ) ) {
        const vehicle &veh = *pair.first;
        for( const int part_idx : veh.batteries ) {
            const vehicle_part &vp = veh.parts[part_idx];
            if( vp.ammo_remaining( ) > 0 ) {
                return true;
            }
        }
    }
    return false;
}

int64_t vehicle::battery_left( map &here, bool apply_loss ) const
{
    int64_t ret = 0;
    for( const std::pair < const vehicle *const, float > &pair : search_connected_vehicles( here ) ) {
        const vehicle &veh = *pair.first;
        const float efficiency = 1.0f - ( apply_loss ? pair.second : 0.0f );
        for( const int part_idx : veh.batteries ) {
            const vehicle_part &vp = veh.parts[part_idx];
            ret += vp.ammo_remaining() * efficiency;
        }
    }
    return ret;
}

int vehicle::charge_battery( map &here, int amount, bool apply_loss )
{
    if( amount < 0 ) {
        debugmsg( "called vehicle::charge_battery(%d), potential bug", amount );
        return amount;
    }
    if( amount == 0 ) {
        return 0;
    }
    const std::map < vpart_reference, float > batteries = search_connected_batteries( here );
    if( batteries.empty() ) {
        return amount;
    }
    const double loss = apply_loss ? weighted_power_loss( batteries ) : 0.0;
    int64_t total_charge = 0; // sum of current charge of all batteries
    int64_t total_capacity = 0; // sum of capacity of all batteries
    for( const std::pair < const vpart_reference, float > &pair : batteries ) {
        vehicle_part &vp = pair.first.part();
        total_charge += vp.ammo_remaining( );
        total_capacity += vp.ammo_capacity( ammo_battery );
    }
    const int64_t chargeable = total_capacity - total_charge;
    int64_t lost_amount = roll_remainder( amount * loss );
    int64_t lossy_amount = amount;
    int64_t charged = amount - lost_amount;
    if( charged > chargeable ) { // no battery capacity to absorb all charge, recalculate loss
        charged = chargeable; // cap at the maximum possible charge
        lost_amount = roll_remainder( charged * loss );
        lossy_amount = charged + lost_amount;
    }
    total_charge += charged;
    const int tried_charging = amount;
    amount -= charged + lost_amount;

    distribute_charge_evenly( batteries, total_charge, total_capacity );

    add_msg_debug( debugmode::DF_VEHICLE,
                   "batteries: %d, loss: %.3f, tried charging: %d kJ, actual charged: %d kJ, usable: %d kJ, lost: %d kJ, excess: %d kJ",
                   batteries.size(), loss, tried_charging, lossy_amount, charged, lost_amount, amount );

    return amount; // non zero if batteries couldn't absorb the entire amount
}

int vehicle::discharge_battery( map &here, int amount, bool apply_loss )
{
    if( amount < 0 ) {
        debugmsg( "called vehicle::discharge_battery(%d), potential bug", amount );
        return amount;
    }
    if( amount == 0 ) {
        return 0;
    }
    const std::map < vpart_reference, float > batteries = search_connected_batteries( here );
    if( batteries.empty() ) {
        return amount;
    }
    const double loss = apply_loss ? weighted_power_loss( batteries ) : 0.0;
    int64_t total_charge = 0; // sum of current charge of all batteries
    int64_t total_capacity = 0; // sum of capacity of all batteries
    for( const std::pair < const vpart_reference, float > &pair : batteries ) {
        vehicle_part &vp = pair.first.part();
        total_charge += vp.ammo_remaining( );
        total_capacity += vp.ammo_capacity( ammo_battery );
    }

    int64_t discharged = amount;
    int64_t lost_amount = roll_remainder( amount * loss );
    int64_t lossy_amount = amount + lost_amount;
    if( lossy_amount > total_charge ) { // not enough available, recalculate loss
        lossy_amount = total_charge; // cap at the maximum possible discharge
        lost_amount = roll_remainder( lossy_amount * loss );
        discharged = lossy_amount - lost_amount;
    }
    total_charge -= lossy_amount;
    const int tried_discharging = amount;
    amount -= discharged;

    distribute_charge_evenly( batteries, total_charge, total_capacity );

    add_msg_debug( debugmode::DF_VEHICLE,
                   "batteries: %d, loss: %.3f, tried discharging: %d kJ, actual discharged: %d kJ, usable: %d kJ, lost: %d kJ, missing: %d kJ",
                   batteries.size(), loss, tried_discharging, lossy_amount, discharged, lost_amount,
                   amount );

    return amount; // non zero if batteries couldn't provide the entire amount
}

void vehicle::do_engine_damage( map &here, vehicle_part &vp, int strain )
{
    if( uses_road_transmission() && is_engine_type_combustion( vp ) &&
        vp.info().engine_info->rated_rpm > 0 ) {
        if( !is_engine_on( vp ) || !engine_fuel_left( here, vp ) ) {
            return;
        }
        const double rpm = engine_rpm( vp );
        const double overrev = rpm / engine_redline( vp ) - 1.03;
        const int continuous = vp.info().engine_info->continuous_rpm > 0 ?
                               vp.info().engine_info->continuous_rpm : engine_redline( vp ) * 0.9;
        // Normal high-load operation is supported. Wear is a gameplay rate, not a
        // manufacturer failure statistic; mechanical overspeed is a separate risk.
        Character *driver = vehicle_operator( *this, here );
        if( overrev > 0 ) {
            const int damage = roll_remainder( std::min( 40.0, overrev * 40.0 ) );
            if( damage > 0 ) {
                if( driver ) {
                    driver->add_msg_if_player( m_bad,
                                               _( "Mechanical over-revving is damaging the %s's engine!  "
                                                  "Shift up or slow down." ), name );
                }
                damage_direct( here, vp, damage );
            }
        } else if( engine_load > 0.95 && rpm > continuous && one_in( 3600 ) ) {
            if( driver ) {
                driver->add_msg_if_player( m_warning,
                                           _( "Sustained high RPM and load are wearing the %s's engine.  "
                                              "Shift up or ease off the accelerator." ), name );
            }
            damage_direct( here, vp, 1 );
        } else if( driver && is_manual_transmission() && transmission_gear > 0 &&
                   rpm > continuous && calendar::once_every( 10_seconds ) ) {
            driver->add_msg_if_player( m_warning,
                                       _( "The %s's engine is running too fast for sustained driving in this gear.  "
                                          "Shift up or slow down." ), name );
        }
        return;
    }
    strain = std::min( 25, strain );
    if( is_engine_on( vp ) && !is_perpetual_type( vp ) && engine_fuel_left( here, vp ) &&
        rng( 1, 100 ) < strain ) {
        const int dmg = rng( 0, strain * 4 );
        damage_direct( here, vp, dmg );
        if( one_in( 2 ) ) {
            add_msg( _( "Your engine emits a high pitched whine." ) );
        } else {
            add_msg( _( "Your engine emits a loud grinding sound." ) );
        }
    }
}

void vehicle::idle( map &here, bool on_map )
{
    avg_velocity = ( velocity + avg_velocity ) / 2;
    if( uses_road_transmission() ) {
        if( cruise_velocity == 0 || transmission_gear == 0 || !engine_on ) {
            engine_load = 0;
        }
        for( int p : engines ) {
            do_engine_damage( here, parts[p], 0 );
        }
    }

    power_parts( here );
    if( on_map && calendar::once_every( 1_minutes ) ) {
        update_vehicle_climate( here, *this );
    }
    Character &player_character = get_player_character();
    if( engine_on && total_power( here ) > 0_W ) {
        // Consume fuel at here only if the vehicle is not thrusting.
        // See the condition under which vehicle::thrust() is called in vehicle::gain_moves().
        if( !( ( vehicle_operator( *this, here ) || tags.count( "IN_CONTROL_OVERRIDE" ) ||
                 is_following || is_patrolling ) &&
               cruise_velocity != 0 && !( uses_road_transmission() && transmission_gear == 0 ) ) ) {
            int idle_rate = alternator_load;
            if( idle_rate < 10 ) {
                idle_rate = 10;    // minimum idle is 1% of full throttle
            }
            if( has_engine_type_not( fuel_type_muscle, true ) ) {
                consume_fuel( here, idle_rate, true );
            }

            if( on_map ) {
                noise_and_smoke( here, idle_rate, 1_turns );
            }
        }
    } else {
        if( engine_on &&
            ( has_engine_type_not( fuel_type_muscle, true ) && has_engine_type_not( fuel_type_animal, true ) &&
              has_engine_type_not( fuel_type_wind, true ) && has_engine_type_not( fuel_type_mana, true ) ) ) {
            add_msg_if_player_sees( pos_bub( here ), _( "The %s's engine dies!" ), name );
        }
        engine_on = false;
    }

    // FIXME/HACK: Always checks buckwheat seeds!
    // Returned string intentionally discarded!
    // TODO: move it to planter function that tries to plant, and maybe cache it there
    // (warm_enough_to_plant() is very expensive)
    if( !planters.empty() && calendar::once_every( 5_minutes ) ) {
        ret_val < void > can_plant = warm_enough_to_plant( player_character.pos_bub(),
                                     itype_seed_buckwheat );
        if( !can_plant.success() ) {
            for( int i : planters ) {
                vehicle_part &vp = parts[ i ];
                if( vp.enabled ) {
                    add_msg_if_player_sees( pos_bub( here ),
                                            _( "The %s's planter turns off due to unsuitable planting conditions." ),
                                            name );
                    vp.enabled = false;
                }
            }
        }
    }

    linked_item_epower_this_turn = 0_W;
    recharge_epower_this_turn = 0_W;
    smart_controller_handle_turn( here );

    if( !on_map ) {
        return;
    } else {
        update_time( here, calendar::turn );
    }

    // Parts emitting fields
    const std::pair < int, double > exhaust_and_muffle = get_exhaust_part();
    for( const int emitter_idx : emitters ) {
        const vehicle_part &pt = parts[emitter_idx];
        if( pt.is_unavailable() || !pt.enabled ) {
            continue;
        }
        const tripoint_bub_ms emitter = bub_part_pos( here, pt );
        // Enclosed stationary heaters deliver heat through the room model.
        if( !( is_appliance() && pt.info().has_flag( "SPACE_HEATER" ) &&
               is_hvac_indoors( here, emitter ) ) ) {
            for( const emit_id &e : pt.info().emissions ) {
                here.emit_field( emitter, e );
            }
        }
        for( const emit_id &e : pt.info().exhaust ) {
            if( exhaust_and_muffle.first == -1 ) {
                here.emit_field( bub_part_pos( here, pt ), e );
            } else {
                here.emit_field( exhaust_dest( &here, exhaust_and_muffle.first ), e );
            }
        }
    }

    tiny_bitset flags = has_parts( { "STEREO", "CHIMES", "CRASH_TERRAIN_AROUND" }, true );

    if( flags.test( 0 ) ) {
        play_music( here );
    }

    if( flags.test( 1 ) ) {
        play_chimes( here );
    }

    if( flags.test( 2 ) ) {
        crash_terrain_around( here );
    }

    if( is_alarm_on ) {
        alarm( here );
    }

    // Notify player about status of all turrets if they're at controls
    bool player_at_controls = !get_parts_at( player_character.pos_abs(), "CONTROLS",
                              part_status_flag::working ).empty();

    for( vehicle_part *turret : turrets() ) {
        item_location base = turret_query( *turret ).base();
        // Notify player about status of a turret if they're on the same tile
        if( player_at_controls || player_character.pos_abs( ) == base.pos_abs() ) {
            base->process( here, &player_character, base.pos_bub( here ) );
        } else {
            base->process( here, nullptr, base.pos_bub( here ) );
        }
    }
}

void vehicle::on_move( map &here )
{
    if( cata_mp::is_client_mode() || on_move_in_progress ) {
        return;
    }
    const auto lifetime = get_safe_reference();
    const auto context = here.get_context_reference();
    const tripoint_abs_ms origin = pos_abs();
    on_move_in_progress = true;
    const on_out_of_scope finish( [lifetime]() {
        if( lifetime ) {
            lifetime->on_move_in_progress = false;
        }
    } );
    const auto current = [&]() {
        return lifetime && context && pos_abs() == origin;
    };
    tiny_bitset part_flags = has_parts( { "TRANSFORM_TERRAIN", "SCOOP", "PLANTER", "REAPER" }, true );
    if( part_flags.test( 0 ) ) {
        transform_terrain( here );
    }
    if( !current() ) {
        return;
    }
    if( part_flags.test( 1 ) ) {
        operate_scoop( here );
    }
    if( !current() ) {
        return;
    }
    if( part_flags.test( 2 ) ) {
        operate_planter( here );
    }
    if( !current() ) {
        return;
    }
    if( part_flags.test( 3 ) ) {
        operate_reaper( here );
    }
    if( !current() ) {
        return;
    }

    Character &pc = get_player_character();
    cata::event e = cata::event::make < event_type::vehicle_moves > (
                        is_passenger( pc ), player_in_control( here, pc ), remote_controlled( pc ),
                        is_flying_in_air(), is_watercraft() && can_float( here ), can_use_rails( here ),
                        is_falling, is_in_water( true ) && !can_float( here ),
                        skidding, velocity, sm_pos.z() );
    get_event_bus().send_with_talker( this, vehicle_operator( *this, here ), e );
}

void vehicle::slow_leak( map &here )
{
    // for each badly damaged tanks (lower than 50% health), leak a small amount
    for( int part : fuel_containers ) {
        vehicle_part &p = parts[part];
        if( !p.is_leaking() || p.ammo_remaining( ) <= 0 ) {
            continue;
        }

        double health = p.health_percent();
        itype_id fuel = p.ammo_current();
        int qty = std::max( ( 0.5 - health ) * ( 0.5 - health ) * p.ammo_remaining( ) / 10, 1.0 );
        point_rel_ms q = coord_translate( p.mount );
        const tripoint_bub_ms dest = pos_bub( here ) + tripoint_rel_ms( q, 0 );

        // damaged batteries self-discharge without leaking, plutonium leaks slurry
        if( fuel != fuel_type_battery && fuel != fuel_type_plutonium_cell ) {
            item leak( fuel, calendar::turn, qty );
            here.add_item_or_charges( dest, leak );
            p.ammo_consume( qty, &here, bub_part_pos( here, p ) );
        } else if( fuel == fuel_type_plutonium_cell ) {
            if( p.ammo_remaining( ) >= PLUTONIUM_CHARGES / 10 ) {
                item leak( itype_plut_slurry_dense, calendar::turn, qty );
                here.add_item_or_charges( dest, leak );
                p.ammo_consume( qty * PLUTONIUM_CHARGES / 10, &here, bub_part_pos( here, p ) );
            } else {
                p.ammo_consume( p.ammo_remaining( ), &here, bub_part_pos( here, p ) );
            }
        } else {
            p.ammo_consume( qty, &here, bub_part_pos( here, p ) );
        }
    }
}

bool vehicle::has_available_electric_engine()
{
    for( const int p : engines ) {
        const vehicle_part &vp = parts[p];
        if( is_engine_type( vp, fuel_type_battery ) && ( vp.is_available() || vp.enabled ) ) {
            return true;
        }
    }
    return false;
}

void vehicle::disable_smart_controller_if_needed()
{
    const auto get_force_smart_controller_off_when_engine_stop = [] {
        std::string force_stop_option = get_option < std::string > ( "FORCE_SMART_CONTROLLER_OFF_ON_ENGINE_STOP" );
        if( force_stop_option == "enabled" )
        {
            return true;
        }
        if( force_stop_option == "disabled" )
        {
            return false;
        }
        if( force_stop_option != "ask" )
        {
            debugmsg( "Unexpected option \"%s\" for \"FORCE_SMART_CONTROLLER_OFF_ON_ENGINE_STOP\"",
                      force_stop_option );
        }
        return query_yn( _( "Smart controller engine may turn on engine back.  Disable it?" ) );
    };

    if( has_enabled_smart_controller && !has_available_electric_engine() &&
        get_force_smart_controller_off_when_engine_stop() ) {
        for( const vpart_reference &vp : get_avail_parts( "SMART_ENGINE_CONTROLLER" ) ) {
            vp.part().enabled = false;
            add_msg( _( "Turned off %s." ), vp.part().name() );
        }
    }
}

void vehicle::make_active( item_location &loc )
{
    item &target = *loc;
    if( loc.where() == item_location::type::vehicle ) {
        if( const vehicle_cursor *cur = loc.veh_cursor() ) {
            if( cur->part >= 0 && cur->part < part_count() && &cur->veh == this ) {
                active_items.add( target, part( cur->part ).mount_pos3() );
                return;
            }
        }
    }
    auto cargo_parts = get_parts_at( loc.pos_abs(), "CARGO", part_status_flag::any );
    if( cargo_parts.empty() ) {
        return;
    }
    // System insures that there is only one part in this vector when no cursor exists.
    vehicle_part *cargo_part = cargo_parts.front();
    active_items.add( target, cargo_part->mount_pos3() );
}

int vehicle::add_charges( map &here, vehicle_part &vp, const item &itm )
{
    if( !itm.count_by_charges() ) {
        debugmsg( "Add charges was called for an item not counted by charges!" );
        return 0;
    }
    const int ret = get_items( vp ).amount_can_fit( itm );
    if( ret == 0 ) {
        return 0;
    }

    item itm_copy = itm;
    itm_copy.charges = ret;
    return add_item( here, vp, itm_copy ) ? ret : 0;
}

std::optional < vehicle_stack::iterator > vehicle::add_item( map &here, vehicle_part &vp,
        const item &itm )
{
    // const int max_weight = ?! // TODO: weight limit, calculation per vpart & vehicle stats, not a hard user limit.
    // add creaking sounds and damage to overloaded vpart, outright break it past a certain point, or when hitting bumps etc
    if( vp.is_broken() ) {
        return std::nullopt;
    }

    if( vp.base.is_gun() ) {
        if( !itm.is_ammo() || !vp.base.ammo_types().count( itm.ammo_type() ) ) {
            return std::nullopt;
        }
    }
    bool charge = itm.count_by_charges();
    vehicle_stack istack = get_items( vp );
    const int to_move = istack.amount_can_fit( itm );
    if( to_move == 0 || ( charge && to_move < itm.charges ) ) {
        return std::nullopt; // @add_charges should be used in the latter case
    }
    if( charge ) {
        item *item_ptr = istack.stacks_with( itm );
        if( item_ptr ) {
            invalidate_mass();
            if( !item_ptr->merge_charges( itm ) ) {
                return std::nullopt;
            } else {
                if( itm.is_emissive() ) {
                    here.set_lightmap_cache_dirty( bub_part_pos( here, vp ).z() );
                }
                return std::optional < vehicle_stack::iterator > ( istack.get_iterator_from_pointer( item_ptr ) );
            }
        }
    }

    item itm_copy = itm;

    if( itm_copy.is_bucket_nonempty() ) {
        // this is a vehicle, so there is only one pocket.
        // so if it will spill, spill all of it
        itm_copy.spill_contents( &here, bub_part_pos( here, vp ) );
    }

    itm_copy.preserve_location( pos_abs() );

    const vehicle_stack::iterator new_pos = vp.items.insert( itm_copy );
    active_items.add( *new_pos, vp.mount_pos3() );
    if( itm_copy.is_emissive() ) {
        here.set_lightmap_cache_dirty( bub_part_pos( here, vp ).z() );
    }

    invalidate_mass();
    return std::optional < vehicle_stack::iterator > ( new_pos );
}

void vehicle::restore_cargo( map &here, vehicle_part &part, std::vector<item> contents )
{
    const int z = bub_part_pos( here, part ).z();
    bool light_changed = std::any_of( part.items.begin(), part.items.end(), []( const item & it ) {
        return it.is_emissive();
    } );
    part.items.clear();
    for( item &it : contents ) {
        light_changed = light_changed || it.is_emissive();
        it.preserve_location( pos_abs() );
        const auto restored = part.items.insert( std::move( it ) );
        active_items.add( *restored, part.mount );
    }
    if( light_changed ) {
        here.set_lightmap_cache_dirty( z );
    }
    invalidate_mass();
}

bool vehicle::remove_item( vehicle_part &vp, item *it )
{
    const cata::colony < item > &veh_items = vp.items;
    const cata::colony < item >::const_iterator iter = veh_items.get_iterator( it );
    if( iter == veh_items.end() ) {
        return false;
    }
    remove_item( vp, iter );
    return true;
}

vehicle_stack::iterator vehicle::remove_item( vehicle_part &vp,
        const vehicle_stack::const_iterator &it )
{
    if( it->is_emissive() ) {
        map &here = get_map();
        here.set_lightmap_cache_dirty( bub_part_pos( here, vp ).z() );
    }
    invalidate_mass();
    return vp.items.erase( it );
}

vehicle_stack vehicle::get_items( vehicle_part &vp )
{
    return vehicle_stack( *this, vp );
}

vehicle_stack vehicle::get_items( const vehicle_part &vp ) const
{
    return const_cast < vehicle & >( *this ).get_items( const_cast < vehicle_part & >( vp ) );
}

std::vector < item > &vehicle::get_tools( vehicle_part &vp )
{
    return vp.tools;
}

const std::vector < item > &vehicle::get_tools( const vehicle_part &vp ) const
{
    return vp.tools;
}

std::map < item, int > vehicle::prepare_tools( map &here, const vehicle_part &vp ) const
{
    std::map < item, int > res;
    for( const std::pair < itype_id, int > &pair : vp.info().get_pseudo_tools() ) {
        if( pair.first.is_valid() && pair.first->has_flag( flag_NEEDS_SUNLIGHT ) ) {
            const tripoint_bub_ms vp_pos = bub_part_pos( here, vp );
            if( !is_sm_tile_outside( here.get_abs( vp_pos ) ) ) {
                continue;
            }
            const weather_type_id wtype = current_weather( pos_abs() );
            if( incident_sun_irradiance( wtype, calendar::turn ) <= irradiance::high ) {
                continue;
            }
        }
        item it( pair.first, calendar::turn );
        prepare_tool( here, it );
        res.emplace( it, pair.second > 0 ? pair.second : -1 );
    }
    for( const item &it_src : vp.tools ) {
        item it( it_src ); // make a copy
        prepare_tool( here, it );
        res.emplace( it, it.invlet > 0 ? it.invlet : 0 );
    }
    return res;
}

void vehicle::place_spawn_items( map &here )
{
    if( !type.is_valid() ) {
        return;
    }

    for( const vehicle_prototype::part_def &pt : type->parts ) {
        if( pt.with_ammo ) {
            int turret = part_with_feature( tripoint_rel_ms( pt.pos, pt.mount_level ), "TURRET", true );
            if( turret >= 0 && x_in_y( pt.with_ammo, 100 ) ) {
                parts[ turret ].ammo_set( random_entry( pt.ammo_types ), rng( pt.ammo_qty.first,
                                          pt.ammo_qty.second ) );
            }
        }
    }

    const float spawn_rate = get_option < float > ( "ITEM_SPAWNRATE" );
    for( const vehicle_item_spawn &spawn : type->item_spawns ) {
        int part = part_with_feature( tripoint_rel_ms( spawn.pos, spawn.mount_level ), "CARGO", false );
        if( part < 0 ) {
            debugmsg( "No CARGO parts at (%d, %d) of %s!", spawn.pos.x(), spawn.pos.y(), name );
        } else {
            vehicle_part &vp = parts[part];
            const bool broken = vp.is_broken();

            std::vector < item > created;
            const int spawn_count = roll_remainder( spawn.chance * std::max( spawn_rate, 1.0f ) / 100.0f );
            for( int i = 0; i < spawn_count; ++i ) {
                // if vehicle part is broken only 50% of items spawn and they will be variably damaged
                if( broken && one_in( 2 ) ) {
                    continue;
                }

                for( const std::pair < itype_id, std::string > &e : spawn.item_ids ) {
                    if( rng_float( 0, 1 ) < spawn_rate ) {
                        item spawn( e.first );
                        if( !e.second.empty() ) {
                            spawn.set_itype_variant( e.second );
                        }
                        item added = spawn.in_its_container();
                        created.push_back( added );
                    }
                }
                for( const item_group_id &e : spawn.item_groups ) {
                    item_group::ItemList group_items = item_group::items_from( e, calendar::start_of_cataclysm,
                                                       spawn_flags::use_spawn_rate );
                    created.insert( created.end(), group_items.begin(), group_items.end() );
                }
            }
            for( item &e : created ) {
                if( e.is_null() ) {
                    continue;
                }
                if( broken && e.mod_damage( rng( 1, e.max_damage() ) ) ) {
                    continue; // we destroyed the item
                }
                if( e.is_tool() || e.is_gun() || e.is_magazine() ) {
                    const std::vector < itype_id > well_defaults = e.magazines_default();
                    const bool is_multi_well = well_defaults.size() > 1;
                    bool spawn_ammo = rng( 0, 99 ) < spawn.with_ammo;
                    bool spawn_mag  = rng( 0, 99 ) < spawn.with_magazine && !e.magazine_integral();
                    if( !is_multi_well ) {
                        spawn_ammo = spawn_ammo && e.ammo_remaining( ) == 0;
                        spawn_mag = spawn_mag && !e.magazine_current();
                    }

                    if( is_multi_well ) {
                        // TODO(multimag): per-well chance keys for vehicle gun-mount initial load.
                        e.dress_magazine_wells( spawn_mag, spawn_ammo );
                    } else if( spawn_mag ) {
                        item mag( e.magazine_default(), e.birthday() );
                        if( spawn_ammo ) {
                            mag.ammo_set( mag.ammo_default() );
                        }
                        e.put_in( mag, pocket_type::MAGAZINE_WELL );
                    } else if( spawn_ammo && e.is_magazine() ) {
                        e.ammo_set( e.ammo_default() );
                    }
                }

                // Copy vehicle owner for items within
                if( has_owner() ) {
                    e.set_owner( get_owner() );
                }

                add_item( here, vp, e );
            }
        }
    }
}

void vehicle::place_zones( map &pmap ) const
{
    if( !type.is_valid() || !has_owner() ) {
        return;
    }
    for( vehicle_prototype::zone_def const &d : type->zone_defs ) {
        const tripoint_abs_ms pt = mount_to_tripoint_abs( tripoint_rel_ms( d.pt, d.mount_level ) );
        mapgen_place_zone( pt, pt, d.zone_type, get_owner(), d.name, d.filter, &pmap );
    }
}

void vehicle::gain_moves( map &here )
{
    const safe_reference < vehicle > lifetime = get_safe_reference();
    fuel_used_last_turn.clear();
    check_falling_or_floating();
    const bool pl_control = vehicle_operator( *this, here ) || tags.count( "IN_CONTROL_OVERRIDE" );
    if( is_moving() || is_falling ) {
        if( !loose_parts.empty() ) {
            shed_loose_parts();
        }
        of_turn = 1 + of_turn_carry;
        const int vslowdown = slowdown( here, velocity );
        if( vslowdown > std::abs( velocity ) ) {
            if( cruise_velocity && pl_control ) {
                velocity = velocity > 0 ? 1 : -1;
            } else {
                stop( here );
            }
        } else if( velocity < 0 ) {
            velocity += vslowdown;
        } else {
            velocity -= vslowdown;
        }
        is_on_ramp = false;
    } else {
        of_turn = .001;
    }
    of_turn_carry = 0;
    // Cruise control follows the actual seated or remote operator.
    if( ( pl_control || is_following || is_patrolling ) && cruise_velocity != velocity ) {
        thrust( here, cruise_velocity > velocity ? 1 : -1 );
    } else if( is_rotorcraft( here ) && is_flying && requested_z_change == 0 && velocity == 0 ) {
        // rotorcraft uses fuel for hover
        thrust( here, 0 );
    }

    if( !lifetime ) {
        return;
    }

    // Force off-map connected vehicles to load by visiting them every time we gain moves.
    // This is expensive so we allow a slightly stale result
    if( calendar::once_every( 5_turns ) ) {
        std::unordered_set < vehicle * > vehs;
        get_connected_vehicles( here, vehs );
    }

    if( check_environmental_effects ) {
        check_environmental_effects = do_environmental_effects( here );
    }

    // turrets which are enabled will try to reload and then automatically fire
    // Turrets which are disabled but have targets set are a special case
    for( vehicle_part *e : turrets() ) {
        if( e->enabled || e->target.second != e->target.first ) {
            automatic_fire_turret( *e );
        }
    }

    if( velocity < 0 ) {
        beeper_sound( here );
    }
}

bool vehicle::decrement_summon_timer( map &here )
{
    if( !summon_time_limit ) {
        return false;
    }
    if( *summon_time_limit <= 0_turns ) {
        for( const vpart_reference &vpr : get_all_parts() ) {
            vehicle_part &vp = vpr.part();
            const tripoint_bub_ms pos = bub_part_pos( here, vp );
            for( item &it : vp.items ) {
                here.add_item_or_charges( pos, it );
            }
            vp.items.clear();
        }
        add_msg_if_player_sees( pos_bub( here ), m_info, _( "Your %s winks out of existence." ), name );
        here.destroy_vehicle( this );
        return true;
    } else {
        *summon_time_limit -= 1_turns;
    }
    return false;
}

void vehicle::suspend_refresh()
{
    // disable refresh and cache recalculation
    no_refresh = true;
    mass_dirty = false;
    mass_center_precalc_dirty = false;
    mass_center_no_precalc_dirty = false;
    coeff_rolling_dirty = false;
    coeff_air_dirty = false;
    coeff_water_dirty = false;
    coeff_air_changed = false;
}

void vehicle::enable_refresh()
{
    // force all caches to recalculate
    no_refresh = false;
    mass_dirty = true;
    mass_center_precalc_dirty = true;
    mass_center_no_precalc_dirty = true;
    coeff_rolling_dirty = true;
    coeff_air_dirty = true;
    coeff_water_dirty = true;
    coeff_air_changed = true;
    refresh( );
}

void vehicle::refresh_active_item_cache()
{
    // Need to manually backfill the active item cache since the part loader can't call its vehicle.
    for( const vpart_reference &vp : get_any_parts( VPFLAG_CARGO ) ) {
        vehicle_stack vs = vp.items();
        auto it = vs.begin();
        auto end = vs.end();
        for( ; it != end; ++it ) {
            active_items.add( *it, vp.mount_pos3() );
        }
    }
}

/**
 * Refreshes all caches and refinds all parts. Used after the vehicle has had a part added or removed.
 * Makes indices of different part types so they're easy to find. Also calculates power drain.
 */
void vehicle::refresh( const bool remove_fakes )
{
    if( no_refresh ) {
        return;
    }

    invalidate_power_graphs();
    if( map_cache_revision != UINT64_MAX ) {
        ++map_cache_revision;
    }
    alternators.clear();
    engines.clear();
    reactors.clear();
    solar_panels.clear();
    wind_turbines.clear();
    sails.clear();
    water_wheels.clear();
    funnels.clear();
    emitters.clear();
    relative_parts.clear();
    loose_parts.clear();
    wheelcache.clear();
    rail_wheelcache.clear();
    rotors.clear();
    balloons.clear();
    propellers.clear();
    steering.clear();

    speciality.clear();
    floating.clear();
    batteries.clear();
    fuel_containers.clear();
    turret_locations.clear();
    mufflers.clear();
    planters.clear();
    accessories.clear();
    cable_ports.clear();
    control_req_parts.clear();
    shells.clear();
    world_tile_parts.clear();

    alternator_load = 0;
    extra_drag = 0_W;
    all_wheels_on_one_axis = true;
    int first_wheel_y_mount = INT_MAX;

    // Used to sort part list so it displays properly when examining
    struct sort_veh_part_vector {
        vehicle *veh;
        inline bool operator()( const int p1, const int p2 ) const {
            return veh->part( p1 ).info().location->list_order < veh->part( p2 ).info().location->list_order;
        }
    } svpv = { this };

    mount_min.x() = 123;
    mount_min.y() = 123;
    mount_max.x() = -123;
    mount_max.y() = -123;

    int railwheel_xmin = INT_MAX;
    int railwheel_ymin = INT_MAX;
    int railwheel_xmax = INT_MIN;
    int railwheel_ymax = INT_MIN;

    has_enabled_smart_controller = false;
    smart_controller_state = std::nullopt;

    bool refresh_done = false;

    // Main loop over all vehicle parts.
    for( const vpart_reference &vp : get_all_parts() ) {
        const size_t p = vp.part_index();
        const vpart_info &vpi = vp.info();
        if( vp.part().removed ) {
            continue;
        }
        refresh_done = true;

        // Build map of point -> all parts in that point
        const point_rel_ms pt{vp.mount_pos()};
        mount_min.x() = std::min( mount_min.x(), pt.x() );
        mount_min.y() = std::min( mount_min.y(), pt.y() );
        mount_max.x() = std::max( mount_max.x(), pt.x() );
        mount_max.y() = std::max( mount_max.y(), pt.y() );

        // This will keep the parts at point pt sorted
        std::vector < int >::iterator vii = std::lower_bound( relative_parts[pt].begin(),
                                            relative_parts[pt].end(),
                                            static_cast < int >( p ), svpv );
        relative_parts[pt].insert( vii, p );

        //If it doesn't leak or it's health is less than 50% then The hull has been breached and the air is leaking out
        if( vpi.has_flag( VPFLAG_FLOATS ) && ( vpi.has_flag( VPFLAG_NO_LEAK ) ||
                                               !( vp.part().health_percent() < vp.part().floating_leak_threshold() ) ) ) {
            floating.push_back( p );
        }

        if( vp.part().is_unavailable() ) {
            continue;
        }
        if( vpi.has_flag( VPFLAG_ALTERNATOR ) ) {
            alternators.push_back( p );
        }
        if( vpi.has_flag( VPFLAG_ENGINE ) ) {
            engines.push_back( p );
        }
        if( vpi.has_flag( VPFLAG_REACTOR ) ) {
            reactors.push_back( p );
        }
        if( vpi.has_flag( VPFLAG_SOLAR_PANEL ) ) {
            solar_panels.push_back( p );
        }
        if( vpi.has_flag( VPFLAG_ROTOR ) ) {
            rotors.push_back( p );
        }
        if( vpi.has_flag( VPFLAG_BALLOON ) ) {
            balloons.push_back( p );
        }
        if( vpi.has_flag( VPFLAG_PROPELLER ) ) {
            propellers.push_back( p );
        }

        if( vp.part().is_battery() && !vp.part().has_flag( vp_flag::carried_flag ) ) {
            batteries.push_back( p );
        }
        if( vp.part().is_fuel_store( false ) ) {
            fuel_containers.push_back( p );
        }
        if( vp.part().is_turret() ) {
            turret_locations.push_back( p );
        }
        if( vpi.has_flag( "WIND_TURBINE" ) ) {
            wind_turbines.push_back( p );
        }
        if( vpi.has_flag( "WIND_POWERED" ) ) {
            sails.push_back( p );
        }
        if( vpi.has_flag( "WATER_WHEEL" ) ) {
            water_wheels.push_back( p );
        }
        if( vpi.has_flag( "FUNNEL" ) ) {
            funnels.push_back( p );
        }
        if( vpi.has_flag( "UNMOUNT_ON_MOVE" ) || vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            loose_parts.push_back( p );
        }
        if( !vpi.emissions.empty() || !vpi.exhaust.empty() ) {
            emitters.push_back( p );
        }
        if( vpi.has_flag( VPFLAG_WHEEL ) ) {
            wheelcache.push_back( p );
        }
        if( vpi.has_flag( "SMART_ENGINE_CONTROLLER" ) && vp.part().enabled ) {
            has_enabled_smart_controller = true;
        }
        if( vpi.has_flag( VPFLAG_WHEEL ) && vpi.has_flag( VPFLAG_RAIL ) ) {
            rail_wheelcache.push_back( p );
            if( first_wheel_y_mount == INT_MAX ) {
                first_wheel_y_mount = vp.part().mount.y();
            }
            if( first_wheel_y_mount != vp.part().mount.y() ) {
                // vehicle have wheels on different axis
                all_wheels_on_one_axis = false;
            }

            railwheel_xmin = std::min( railwheel_xmin, pt.x() );
            railwheel_ymin = std::min( railwheel_ymin, pt.y() );
            railwheel_xmax = std::max( railwheel_xmax, pt.x() );
            railwheel_ymax = std::max( railwheel_ymax, pt.y() );
        }
        if( ( vpi.has_flag( "STEERABLE" ) && part_with_feature( pt, "STEERABLE", true ) != -1 ) ||
            vpi.has_flag( "TRACKED" ) ) {
            // TRACKED contributes to steering effectiveness but
            //  (a) doesn't count as a steering axle for install difficulty
            //  (b) still contributes to drag for the center of steering calculation
            steering.push_back( p );
        }
        if( vpi.has_flag( "SECURITY" ) ) {
            speciality.push_back( p );
        }
        if( vp.part().enabled && vpi.has_flag( "EXTRA_DRAG" ) ) {
            extra_drag += vpi.power;
        }
        if( vpi.has_flag( "EXTRA_DRAG" ) && ( vpi.has_flag( "WIND_TURBINE" ) ||
                                              vpi.has_flag( "WATER_WHEEL" ) ) ) {
            extra_drag += vpi.power;
        }
        if( camera_on && vpi.has_flag( "CAMERA" ) ) {
            vp.part().enabled = true;
        } else if( !camera_on && vpi.has_flag( "CAMERA" ) ) {
            vp.part().enabled = false;
        }
        if( vpi.has_flag( "TURRET" ) && !has_part( abs_part_pos( vp.part() ), "TURRET_CONTROLS" ) ) {
            vp.part().enabled = false;
        }
        if( vpi.has_flag( "MUFFLER" ) ) {
            mufflers.push_back( p );
        }
        if( vpi.has_flag( "PLANTER" ) ) {
            planters.push_back( p );
        }
        if( vpi.has_flag( VPFLAG_ENABLED_DRAINS_EPOWER ) ) {
            accessories.push_back( p );
        }
        if( ( vpi.has_flag( VPFLAG_CABLE_PORTS ) || vpi.has_flag( VPFLAG_APPLIANCE ) ) &&
            !vpi.has_flag( "NO_POWER_CONNECTION" ) ) {
            cable_ports.push_back( p );
        }
        if( vpi.has_control_req() ) {
            control_req_parts.push_back( p );
        }
        if( vpi.has_flag( VPFLAG_SHELL ) || vpi.location == vpart_location_shell ) {
            shells.push_back( p );
        }
    }

    rail_wheel_bounding_box.p1 = point_rel_ms( railwheel_xmin, railwheel_ymin );
    rail_wheel_bounding_box.p2 = point_rel_ms( railwheel_xmax, railwheel_ymax );
    front_left.x() = mount_max.x();
    front_left.y() = mount_min.y();
    front_right = mount_max;

    if( !refresh_done ) {
        mount_min = mount_max = point_rel_ms::zero;
        rail_wheel_bounding_box.p1 = point_rel_ms::zero;
        rail_wheel_bounding_box.p2 = point_rel_ms::zero;
    }

    const auto need_fake_part = [&]( const tripoint_rel_ms & real_mount, const std::string & flag ) {
        int real = part_with_feature( real_mount, flag, false );
        if( real >= 0 && real < part_count() ) {
            return real;
        }
        return -1;
    };
    const auto add_fake_part = [&]( const tripoint_rel_ms & real_mount, const std::string & flag ) {
        // to be eligible for a fake copy, you have to be an obstacle or protrusion
        const int real_index = need_fake_part( real_mount, flag );
        if( real_index < 0 ) {
            return;
        }
        // find neighbor info for current mount
        vpart_edge_info edge_info = get_edge_info( real_mount );
        // add fake mounts based on the edge info
        if( edge_info.is_edge_mount() ) {
            // get a copy of the real part and install it as an inactive fake part
            vehicle_part &part_real = parts.at( real_index );
            if( part_real.has_fake &&
                static_cast < size_t >( part_real.fake_part_at ) < parts.size() ) {
                relative_parts[ parts[ part_real.fake_part_at ].mount].push_back(
                    part_real.fake_part_at );
                return;
            }
            vehicle_part part_fake( parts.at( real_index ) );
            part_real.has_fake = true;
            part_fake.is_fake = true;
            part_fake.fake_part_to = real_index;
            part_fake.mount += edge_info.is_left_edge() ? point::north : point::south;
            if( part_real.info().has_flag( "PROTRUSION" ) ) {
                for( const int vp : parts_at_relative( part_real.mount_pos3(), true, true ) ) {
                    if( parts.at( vp ).is_fake ) {
                        part_fake.fake_protrusion_on = vp;
                        break;
                    }
                }
            }
            int fake_index = parts.size();
            part_real.fake_part_at = fake_index;
            fake_parts.push_back( fake_index );
            relative_parts[ part_fake.mount].push_back( fake_index );
            edges.emplace( real_mount, edge_info );
            parts.push_back( std::move( part_fake ) );
        }
    };
    // re-install fake parts - this could be done in a separate function, but we want to
    // guarantee that the fake parts were removed before being added
    if( remove_fakes && !has_tag( "wreckage" ) && !is_appliance() ) {
        // Calling add_fake_part can change that container, so iterate over a copy instead.
        std::map<tripoint_rel_ms, std::vector<int>> copy_of_relative_parts;
        for( const vpart_reference &vp : get_all_parts() ) {
            copy_of_relative_parts[vp.part().mount_pos3()].push_back( vp.part_index() );
        }
        // add all the obstacles first
        for( const std::pair <const tripoint_rel_ms, std::vector<int>> &rp : copy_of_relative_parts ) {
            add_fake_part( rp.first, "OBSTACLE" );
        }
        // then add protrusions that hanging on top of fake obstacles.

        std::vector < int > current_fakes = fake_parts; // copy, not a reference
        for( const int fake_index : current_fakes ) {
            add_fake_part( parts.at( fake_index ).mount_pos3(), "PROTRUSION" );
        }

        // add fake camera parts so vision isn't blocked by fake parts
        for( const std::pair <const tripoint_rel_ms, std::vector<int>> &rp : copy_of_relative_parts ) {
            add_fake_part( rp.first, "CAMERA" );
        }
        // add fake curtains so vision is correctly blocked
        for( const std::pair <const tripoint_rel_ms, std::vector<int>> &rp : copy_of_relative_parts ) {
            add_fake_part( rp.first, "CURTAIN" );
        }
    } else {
        // Always repopulate fake parts in relative_parts cache since we cleared it.
        for( const int fake_index : fake_parts ) {
            if( parts[fake_index].removed ) {
                continue;
            }
            point_rel_ms pt = parts[fake_index].mount;
            relative_parts[pt].push_back( fake_index );
        }
    }

    // NB: using the _old_ pivot point, don't recalc here, we only do that when moving!
    precalc_mounts( 0, pivot_rotation[0], pivot_anchor[0] );
    // update the fakes, and then repopulate the cache
    update_active_fakes();
    rebuild_world_tile_parts();
    check_environmental_effects = true;
    insides_dirty = true;
    zones_dirty = true;
    coeff_air_dirty = true;
    invalidate_mass();
    occupied_cache_pos = tripoint_abs_ms::invalid;
    refresh_active_item_cache();
}

vpart_edge_info vehicle::get_edge_info( const tripoint_rel_ms &mount ) const
{
    const auto neighbor = [&]( const point & offset ) {
        const auto found = parts_at_relative( mount + offset, true );
        return found.empty() ? -1 : found.front();
    };
    const int forward = neighbor( point::east );
    const int back = neighbor( point::west );
    const int left = neighbor( point::north );
    const int right = neighbor( point::south );
    return vpart_edge_info( forward, back, left, right,
                            left >= 0 && parts[left].info().has_flag( "PROTRUSION" ),
                            right >= 0 && parts[right].info().has_flag( "PROTRUSION" ) );
}

void vehicle::remove_fake_parts( map &here, const bool cleanup )
{
    if( fake_parts.empty() ) {
        edges.clear();
        return;
    }
    for( const int fake_index : fake_parts ) {
        if( fake_index >= part_count() ) {
            debugmsg( "tried to remove fake part at %d but only %zu parts!", fake_index,
                      parts.size() );
            continue;
        }
        vehicle_part &part_fake = parts.at( fake_index );
        int real_index = part_fake.fake_part_to;
        if( real_index >= part_count() ) {
            debugmsg( "tried to remove fake part at %d with real at %d but only %zu parts!",
                      fake_index, real_index, parts.size() );
        } else {
            vehicle_part &part_real = parts.at( real_index );
            part_real.has_fake = false;
            part_real.fake_part_at = -1;
        }
        part_fake.removed = true;
    }
    edges.clear();
    fake_parts.clear();
    if( cleanup ) {
        do_remove_part_actual( &here );
    }
}

const point_rel_ms &vehicle::pivot_point( map &here ) const
{
    if( pivot_dirty ) {
        refresh_pivot( here );
    }

    return pivot_cache;
}

void vehicle::refresh_pivot( map &here ) const
{
    // Const method, but messes with mutable fields
    pivot_dirty = false;

    if( wheelcache.empty() || !valid_wheel_config( here ) ) {
        // No usable wheels, use CoM (dragging)
        pivot_cache = local_center_of_mass( here );
        return;
    }

    // The model here is:
    //
    //  We are trying to rotate around some point (xc,yc)
    //  This produces a friction force / moment from each wheel resisting the
    //  rotation. We want to find the point that minimizes that resistance.
    //
    //  For a given wheel w at (xw,yw), find:
    //   weight(w): a scaling factor for the friction force based on wheel
    //              size, brokenness, steerability/orientation
    //   center_dist: the distance from (xw,yw) to (xc,yc)
    //   centerline_angle: the angle between the X axis and a line through
    //                     (xw,yw) and (xc,yc)
    //
    //  Decompose the force into two components, assuming that the wheel is
    //  aligned along the X axis and we want to apply different weightings to
    //  the in-line vs perpendicular parts of the force:
    //
    //   Resistance force in line with the wheel (X axis)
    //    Fi = weightI(w) * center_dist * sin(centerline_angle)
    //   Resistance force perpendicular to the wheel (Y axis):
    //    Fp = weightP(w) * center_dist * cos(centerline_angle);
    //
    //  Then find the moment that these two forces would apply around (xc,yc)
    //    moment(w) = center_dist * cos(centerline_angle) * Fi +
    //                center_dist * sin(centerline_angle) * Fp
    //
    //  Note that:
    //    cos(centerline_angle) = (xw-xc) / center_dist
    //    sin(centerline_angle) = (yw-yc) / center_dist
    // -> moment(w) = weightP(w)*(xw-xc)^2 + weightI(w)*(yw-yc)^2
    //              = weightP(w)*xc^2 - 2*weightP(w)*xc*xw + weightP(w)*xw^2 +
    //                weightI(w)*yc^2 - 2*weightI(w)*yc*yw + weightI(w)*yw^2
    //
    //  which happily means that the X and Y axes can be handled independently.
    //  We want to minimize sum(moment(w)) due to wheels w=0,1,..., which
    //  occurs when:
    //
    //    sum( 2*xc*weightP(w) - 2*weightP(w)*xw ) = 0
    //     -> xc = (weightP(0)*x0 + weightP(1)*x1 + ...) /
    //             (weightP(0) + weightP(1) + ...)
    //    sum( 2*yc*weightI(w) - 2*weightI(w)*yw ) = 0
    //     -> yc = (weightI(0)*y0 + weightI(1)*y1 + ...) /
    //             (weightI(0) + weightI(1) + ...)
    //
    // so it turns into a fairly simple weighted average of the wheel positions.

    float xc_numerator = 0.0f;
    float xc_denominator = 0.0f;
    float yc_numerator = 0.0f;
    float yc_denominator = 0.0f;

    for( int p : wheelcache ) {
        const vehicle_part &wheel = parts[p];

        // TODO: load on tire?
        const int contact_area = wheel.contact_area();
        float weight_i;  // weighting for the in-line part
        float weight_p;  // weighting for the perpendicular part
        if( wheel.is_broken() || wheel.has_fault_flag( flag_FLAT_TIRE ) ) {
            // broken wheels don't roll on either axis
            weight_i = contact_area * 2.0;
            weight_p = contact_area * 2.0;
        } else if( part_with_feature( wheel.mount_pos3(), "STEERABLE", true ) != -1 ) {
            // Unbroken steerable wheels can handle motion on both axes
            // (but roll a little more easily inline)
            weight_i = contact_area * 0.1;
            weight_p = contact_area * 0.2;
        } else {
            // Regular wheels resist perpendicular motion
            weight_i = contact_area * 0.1;
            weight_p = contact_area;
        }

        xc_numerator += weight_p * wheel.mount.x();
        yc_numerator += weight_i * wheel.mount.y();
        xc_denominator += weight_p;
        yc_denominator += weight_i;
    }

    if( xc_denominator < 0.1 || yc_denominator < 0.1 ) {
        debugmsg( "vehicle::refresh_pivot had a bad weight: xc=%.3f/%.3f yc=%.3f/%.3f",
                  xc_numerator, xc_denominator, yc_numerator, yc_denominator );
        pivot_cache = local_center_of_mass( here );
    } else {
        pivot_cache.x() = std::round( xc_numerator / xc_denominator );
        pivot_cache.y() = std::round( yc_numerator / yc_denominator );
    }
}

void vehicle::do_towing_move( map &here )
{
    if( !no_towing_slack() || velocity <= 0 ) {
        return;
    }
    bool invalidate = false;
    const int tow_index = get_tow_part();
    if( tow_index == -1 ) {
        debugmsg( "tried to do towing move, but no tow part" );
        invalidate = true;
    }
    vehicle *towed_veh = tow_data.get_towed();
    if( !towed_veh ) {
        debugmsg( "tried to do towing move, but towed vehicle doesn't exist." );
        invalidate_towing( here );
        return;
    }
    const int other_tow_index = towed_veh->get_tow_part();
    if( other_tow_index == -1 ) {
        debugmsg( "tried to do towing move but towed vehicle has no towing part" );
        invalidate = true;
    }
    if( invalidate ) {
        invalidate_towing( here,  true );
        return;
    }
    const tripoint_abs_ms tower_tow_point = abs_part_pos( tow_index );
    const tripoint_abs_ms towed_tow_point = towed_veh->abs_part_pos(
            other_tow_index );
    // same as above, but where the pulling vehicle is pulling from
    units::angle towing_veh_angle = towed_veh->get_angle_from_targ( tower_tow_point );
    const bool reverse = towed_veh->tow_data.tow_direction == TOW_BACK;
    int accel_y = 0;
    tripoint_abs_ms vehpos = pos_abs();
    int turn_x = get_turn_from_angle( towing_veh_angle, vehpos, tower_tow_point, reverse );
    if( rl_dist( towed_tow_point, tower_tow_point ) < 6 ) {
        accel_y = reverse ? -1 : 1;
    }
    if( towed_veh->velocity <= velocity && rl_dist( towed_tow_point, tower_tow_point ) >= 7 ) {
        accel_y = reverse ? 1 : -1;
    }
    if( rl_dist( towed_tow_point, tower_tow_point ) >= 12 ) {
        towed_veh->velocity = velocity * 1.8;
        if( reverse ) {
            towed_veh->velocity = -towed_veh->velocity;
        }
    } else {
        towed_veh->velocity = reverse ? -velocity : velocity;
    }

    switch( towed_veh->tow_data.tow_direction ) {
        case TOW_FRONT:
        case TOW_BACK:
            towed_veh->selfdrive( here, turn_x, accel_y );
            break;

        default:
            towed_veh->skidding = true;
            std::vector < tripoint_bub_ms > lineto = line_to( here.get_bub( towed_tow_point ),
                    here.get_bub( tower_tow_point ) );
            tripoint_bub_ms nearby_destination;
            if( lineto.size() >= 2 ) {
                nearby_destination = lineto[1];
            } else {
                nearby_destination = here.get_bub( tower_tow_point );
            }
            const tripoint_rel_ms destination_delta( here.get_bub( tower_tow_point ).xy() -
                    nearby_destination.xy() +
                    tripoint_rel_ms( 0, 0, towed_veh->pos_abs().z() ) );
            const tripoint_rel_ms move_destination( clamp( destination_delta.x(), -1, 1 ),
                                                    clamp( destination_delta.y(), -1, 1 ),
                                                    clamp( destination_delta.z(), -1, 1 ) );
            here.move_vehicle( *towed_veh, move_destination, towed_veh->face );
            towed_veh->move = tileray( destination_delta.xy() );
    }
}

bool vehicle::is_external_part( map *here, const tripoint_bub_ms &part_pt ) const
{
    for( const tripoint_bub_ms &elem : here->points_in_radius( part_pt, 1 ) ) {
        const optional_vpart_position vp = here->veh_at( elem );
        if( !vp ) {
            return true;
        }
        if( &vp->vehicle() != this ) {
            return true;
        }
    }
    return false;
}

bool vehicle::is_external_part( const point_rel_ms &mount ) const
{
    for( int x = -1; x <= 1; x++ ) {
        for( int y = -1; y <= 1; y++ ) {
            if( part_at( mount + point_rel_ms( x, y ) ) ) {
                return true;
            }
        }
    }

    return false;
}

bool vehicle::is_towing() const
{
    bool ret = false;
    if( !tow_data.get_towed() ) {
        return ret;
    } else {
        if( !tow_data.get_towed()->tow_data.get_towed_by() ) {
            debugmsg( "vehicle %s is towing, but the towed vehicle has no tower defined", name );
            return ret;
        }
        ret = true;
    }
    return ret;
}

bool vehicle::is_towed() const
{
    bool ret = false;
    if( !tow_data.get_towed_by() ) {
        return ret;
    } else {
        if( !tow_data.get_towed_by()->tow_data.get_towed() ) {
            debugmsg( "vehicle %s is marked as towed, but the tower vehicle has no towed defined", name );
            return ret;
        }
        ret = true;
    }
    return ret;
}

int vehicle::get_tow_part() const
{
    for( const vpart_reference &vpr : this->get_any_parts( "TOW_CABLE" ) ) {
        return vpr.part_index();
    }
    return -1;
}

bool vehicle::has_tow_attached() const
{
    return get_tow_part() != -1;
}

void vehicle::set_tow_directions()
{
    const int length = mount_max.x() - mount_min.x() + 1;
    const point_rel_ms mount_of_tow = parts[get_tow_part()].mount;
    const point_rel_ms normalized_tow_mount = point_rel_ms( std::abs( mount_of_tow.x() -
            mount_min.x() ),
            std::abs( mount_of_tow.y() - mount_min.y() ) );
    if( length >= 3 ) {
        const int trisect = length / 3;
        if( normalized_tow_mount.x() <= trisect ) {
            tow_data.tow_direction = TOW_BACK;
        } else if( normalized_tow_mount.x() > trisect && normalized_tow_mount.x() <= trisect * 2 ) {
            tow_data.tow_direction = TOW_SIDE;
        } else {
            tow_data.tow_direction = TOW_FRONT;
        }
    } else {
        // its a small vehicle, no danger if it flips around.
        tow_data.tow_direction = TOW_FRONT;
    }
}

bool towing_data::set_towing( vehicle *tower_veh, vehicle *towed_veh )
{
    if( !towed_veh || !tower_veh ) {
        return false;
    }
    towed_veh->tow_data.towed_by = tower_veh;
    tower_veh->tow_data.towing = towed_veh;
    tower_veh->set_tow_directions();
    towed_veh->set_tow_directions();
    return true;
}

void vehicle::invalidate_towing( map &here, bool first_vehicle, Character *remover )
{
    if( !is_towing() && !is_towed() ) {
        return;
    }
    const int tow_cable_idx = get_tow_part();
    if( first_vehicle ) {
        const bool first_veh_is_towing = is_towing();
        vehicle *other_veh = first_veh_is_towing ? tow_data.get_towed() :
                             is_towed() ? tow_data.get_towed_by() : nullptr;
        const int other_tow_cable_idx = other_veh ? other_veh->get_tow_part() : -1;
        const tripoint_rel_ms other_tow_cable_mount = other_veh && other_tow_cable_idx > -1 ?
                other_veh->part( other_tow_cable_idx ).mount_pos3() : tripoint_rel_ms::zero;
        if( other_veh ) {
            other_veh->invalidate_towing( here );
        }
        if( tow_cable_idx > -1 ) {
            vehicle_part &vp = parts[tow_cable_idx];
            item drop = part_to_item( here, vp );
            drop.set_damage( 0 );
            tripoint_bub_ms drop_pos = bub_part_pos( here, vp );
            remove_part( vp );
            if( other_tow_cable_idx > -1 ) {
                drop.reset_link( false );
                drop.link_to( *other_veh, other_tow_cable_mount, link_state::vehicle_tow );
                if( first_veh_is_towing ) {
                    drop.link().source = link_state::no_link;
                    drop.link().target = link_state::vehicle_tow;
                } else {
                    drop.link().source = link_state::vehicle_tow;
                    drop.link().target = link_state::no_link;
                }
            } else {
                drop.reset_link();
            }

            if( remover != nullptr ) {
                if( !drop.has_flag( flag_NO_DROP ) && remover->can_stash( drop ) ) {
                    remover->i_add_or_drop( drop );
                } else {
                    std::list < item > drops{ drop };
                    put_into_vehicle_or_drop( *remover, item_drop_reason::deliberate, drops );
                }
            } else {
                here.add_item_or_charges( drop_pos, drop );
            }
        }
        tow_data.clear_towing();
    } else {
        if( tow_cable_idx > -1 ) {
            vehicle_part &vp = parts[tow_cable_idx];
            remove_part( vp );
        }
        tow_data.clear_towing();
    }
}

// to be called on the towed vehicle
bool vehicle::tow_cable_too_far() const
{
    if( !tow_data.get_towed_by() ) {
        debugmsg( "checking tow cable length on a vehicle that has no towing vehicle" );
        return false;
    }
    int index = get_tow_part();
    if( index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towing_point = abs_part_pos( index );
    if( !tow_data.get_towed_by()->tow_data.get_towed() ) {
        debugmsg( "vehicle %s has data for a towing vehicle, but that towing vehicle does not have %s listed as towed",
                  disp_name(), disp_name() );
        return false;
    }
    int other_index = tow_data.get_towed_by()->get_tow_part();
    if( other_index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towed_point = tow_data.get_towed_by()->abs_part_pos(
                                      other_index );
    if( towing_point == tripoint_abs_ms::zero || towed_point == tripoint_abs_ms::zero ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    return rl_dist( towing_point, towed_point ) >= 25;
}

// the towing cable only starts pulling at a certain distance between the vehicles
// to be called on the towing vehicle
bool vehicle::no_towing_slack() const
{
    if( !tow_data.get_towed() ) {
        return false;
    }
    int index = get_tow_part();
    if( index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towing_point = abs_part_pos( index );
    if( !tow_data.get_towed()->tow_data.get_towed_by() ) {
        debugmsg( "vehicle %s has data for a towed vehicle, but that towed vehicle does not have %s listed as tower",
                  disp_name(), disp_name() );
        return false;
    }
    int other_index = tow_data.get_towed()->get_tow_part();
    if( other_index == -1 ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    tripoint_abs_ms towed_point = tow_data.get_towed()->abs_part_pos( other_index );
    if( towing_point == tripoint_abs_ms::zero || towed_point == tripoint_abs_ms::zero ) {
        debugmsg( "towing data exists but no towing part" );
        return false;
    }
    return rl_dist( towing_point, towed_point ) >= 8;

}

std::optional < vpart_reference > vehicle::get_remote_part( map &here,
        const vehicle_part &vp_local ) const
{
    vehicle *veh = find_vehicle( here, vp_local.target.second );
    // If the target vehicle is still there, ask it to remove its part
    if( veh != nullptr ) {
        const tripoint_abs_ms local_abs = abs_part_pos( vp_local );
        for( const int remote_partnum : veh->loose_parts ) {
            if( veh->parts[remote_partnum].target.first == local_abs &&
                veh->parts[remote_partnum].info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
                return vpart_reference( *veh, remote_partnum );
            }
        }
    }
    return std::nullopt;
}

void vehicle::remove_remote_part( map &here, const vehicle_part &vp_local ) const
{
    const auto part = get_remote_part( here, vp_local );
    if( part ) {
        part->vehicle().remove_part( part->part() );
        // Rebuild vehicle cache to avoid creating an illusion of the remote car.
        here.rebuild_vehicle_level_caches();
    }
}

void vehicle::shed_loose_parts( const trinary shed_cables, map *here, const tripoint_bub_ms *dst )
{
    if( ( here == nullptr && dst != nullptr ) || ( here != nullptr && dst == nullptr ) ) {
        debugmsg( "map and dst have to both be nullptr or both refer to a value" );
        return;
    }

    // remove_part rebuilds the loose_parts vector, so iterate over a copy to preserve
    // power transfer lines that still have some slack to them
    std::vector < int > lp = loose_parts;
    for( const int elem : lp ) {
        vehicle_part &vp_loose = part( elem );
        const vpart_info &vpi_loose = vp_loose.info();
        bool remove_remote = false;
        if( std::find( loose_parts.begin(), loose_parts.end(), elem ) == loose_parts.end() ) {
            // part was removed elsewhere
            continue;
        }
        if( vpi_loose.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            if( shed_cables == trinary::NONE ) {
                // Skip cables if we're only calling shed_loose_parts to remove parts with UNMOUNT_ON_MOVE.
                continue;
            }
            tripoint_abs_ms vp_loose_dst = dst ? here->get_abs( *dst + vp_loose.precalc[1] ) : abs_part_pos(
                                               vp_loose );
            const int distance = rl_dist( vp_loose_dst, vp_loose.target.first );
            const int max_dist = vp_loose.get_base().max_link_length();

            if( distance > max_dist || shed_cables == trinary::ALL ) {
                add_msg_if_player_sees( bub_part_pos( *here, vp_loose ), m_warning,
                                        _( "The %1$s's %2$s was detached!" ), name, vp_loose.name( false ) );
                remove_remote = true;
            } else {
                // cable still has some slack to it, so update the remote part's target and continue.
                const auto remote = get_remote_part( *here, vp_loose );
                if( remote ) {
                    remote->part().target.first = vp_loose_dst;
                    remote->part().target.second =  dst ? here->get_abs( *dst ) : pos_abs();
                }
                continue;
            }
        }
        const item drop = part_to_item( *here, vp_loose );
        if( !magic ) {
            here->add_item_or_charges( bub_part_pos( *here, vp_loose ), drop );
        }

        if( remove_remote ) {
            remove_remote_part( *here, vp_loose );
        }
        remove_part( vp_loose );
    }
}

void vehicle::unlink_cables( map &here, const tripoint_rel_ms &mount, Character &remover,
                             bool unlink_items, bool unlink_tow_cables, bool unlink_power_cords )
{
    if( !unlink_items && !unlink_tow_cables && !unlink_power_cords ) {
        return;
    }
    for( const int index : parts_at_relative( mount, true, false ) ) {
        vehicle_part &part = parts[ index ];

        if( unlink_items && part.has_flag( vp_flag::linked_flag ) ) {
            part.remove_flag( vp_flag::linked_flag );
            part.last_disconnected = calendar::turn;
            linked_item_epower_this_turn = 0_W;
            remover.add_msg_if_player( _( "You detach items connected to the %s." ), part.name( false ) );
        }
        if( unlink_tow_cables && part.info().has_flag( "TOW_CABLE" ) ) {
            bool u_can_stash_tow = remover.can_stash( part.get_base() );
            invalidate_towing( here, true, &remover );
            if( u_can_stash_tow ) {
                remover.add_msg_if_player( _( "You detach the %s and take it." ), part.name( false ) );
            } else {
                remover.add_msg_if_player( _( "You detach the %s and drop it." ), part.name( false ) );
            }
        }
        if( unlink_power_cords && part.info().has_flag( VPFLAG_POWER_TRANSFER ) ) {
            item drop = part_to_item( here, part );
            bool u_can_stash = remover.can_stash( drop );
            if( !magic && !drop.has_flag( flag_NO_DROP ) && remover.i_add_or_drop( drop ) ) {
                if( u_can_stash ) {
                    remover.add_msg_if_player( _( "You detach the %s and take it." ), drop.type_name() );
                } else {
                    remover.add_msg_if_player( _( "You detach the %s and drop it." ), drop.type_name() );
                }
            } else {
                remover.add_msg_if_player( _( "You detached the %s." ), drop.type_name() );
            }
            remove_remote_part( here, part );
            remove_part( part );
        }
    }
}

bool vehicle::enclosed_at( map *here, const tripoint_bub_ms &pos )
{
    return vehicle::enclosed_at( here->get_abs( pos ) );
}

bool vehicle::enclosed_at( const tripoint_abs_ms &pos )
{
    refresh_insides();
    for( const vehicle_part *vp : get_parts_at( pos, "", part_status_flag::working ) ) {
        if( vp->inside && can_stand_on_part( index_of_part( vp ) ) ) {
            return true;
        }
    }
    return false;
}

void vehicle::refresh_insides()
{
    if( !insides_dirty ) {
        return;
    }
    insides_dirty = false;
    const bool subtile = is_subtile();
    for( const vpart_reference &vpr : get_all_parts() ) {
        vehicle_part &vp = vpr.part();
        if( vp.removed ) {
            continue;
        }
        /* If there's no roof, or there is a roof but it's broken, it's outside.
         * (Use short-circuiting || so broken frames don't screw this up) */
        int roof_idx = part_with_feature( vp.mount_pos3(), "ROOF", true );
        if( subtile && roof_idx < 0 && vp.is_available() ) {
            const point vp_sz = effective_sub_size( vp );
            const int vx1 = 2 * vp.mount.x() - vp_sz.x;
            const int vx2 = 2 * vp.mount.x() + vp_sz.x;
            const int vy1 = 2 * vp.mount.y() - vp_sz.y;
            const int vy2 = 2 * vp.mount.y() + vp_sz.y;
            for( int cand_idx = 0; cand_idx < static_cast<int>( parts.size() ); ++cand_idx ) {
                const vehicle_part &cand = parts[cand_idx];
                if( cand.removed || cand.is_fake || cand.mount_level != vp.mount_level ||
                    !cand.is_available() || !cand.info().has_flag( "ROOF" ) ) {
                    continue;
                }
                const point rf_sz = effective_sub_size( cand );
                const int rx1 = 2 * cand.mount.x() - rf_sz.x;
                const int rx2 = 2 * cand.mount.x() + rf_sz.x;
                const int ry1 = 2 * cand.mount.y() - rf_sz.y;
                const int ry2 = 2 * cand.mount.y() + rf_sz.y;
                if( std::min( vx2, rx2 ) > std::max( vx1, rx1 ) &&
                    std::min( vy2, ry2 ) > std::max( vy1, ry1 ) ) {
                    roof_idx = cand_idx;
                    break;
                }
            }
        }
        if( ( roof_idx < 0 ) || !vp.is_available() ) {
            vp.inside = false;
            continue;
        }

        vp.inside = true; // inside if not otherwise
        if( !subtile ) {
            for( const point &offset : four_adjacent_offsets ) { // let's check four neighbor parts
                bool cover = false; // if we aren't covered from sides, the roof at p won't save us
                for( const int near_idx : parts_at_relative( vp.mount_pos3() + offset, true ) ) {
                    const vehicle_part &vp_near = part( near_idx );
                    const vpart_info &vpi_near = vp_near.info();
                    if( !vp_near.is_available() ) {
                        continue; // keep looking
                    }
                    if( vpi_near.has_flag( "ROOF" ) ) { // another roof -- cover
                        cover = true;
                        break;
                    } else if( vpi_near.has_flag( "OBSTACLE" ) ) { // obstacle, like board or windshield or door
                        if( vp_near.inside || ( vpi_near.has_flag( "OPENABLE" ) &&
                                                !vpi_near.has_flag( "ENGINE_HOOD" ) && vp_near.open ) ) {
                            continue; // door and it's open -- can't cover
                        }
                        cover = true;
                        break;
                    }
                    // keep looking, there might be another part in that square
                }
                if( !cover ) {
                    vp.inside = false;
                    break;
                }
            }
            continue;
        }

        // Sub-tile grids place seats, windshields, boards, and perimeter doors several
        // 0.125-tile units apart; check each cardinal outward face against neighboring footprints.
        const vehicle_part &roof_vp = part( roof_idx );
        const point vp_s = effective_sub_size( vp );
        const point rf_s = effective_sub_size( roof_vp );
        const int ax1 = std::min( 2 * vp.mount.x() - vp_s.x, 2 * roof_vp.mount.x() - rf_s.x );
        const int ax2 = std::max( 2 * vp.mount.x() + vp_s.x, 2 * roof_vp.mount.x() + rf_s.x );
        const int ay1 = std::min( 2 * vp.mount.y() - vp_s.y, 2 * roof_vp.mount.y() - rf_s.y );
        const int ay2 = std::max( 2 * vp.mount.y() + vp_s.y, 2 * roof_vp.mount.y() + rf_s.y );

        for( const point &offset : four_adjacent_offsets ) {
            bool cover = false;
            for( const vehicle_part &vp_near : parts ) {
                if( vp_near.removed || vp_near.is_fake || vp_near.mount_level != vp.mount_level ||
                    !vp_near.is_available() || vp_near.mount == vp.mount ) {
                    continue;
                }
                const vpart_info &vpi_near = vp_near.info();
                const bool is_roof = vpi_near.has_flag( "ROOF" );
                const bool is_obs = vpi_near.has_flag( "OBSTACLE" );
                if( !is_roof && !is_obs ) {
                    continue;
                }
                const int d_proj = ( vp_near.mount.x() - vp.mount.x() ) * offset.x +
                                   ( vp_near.mount.y() - vp.mount.y() ) * offset.y;
                if( d_proj <= 0 ) {
                    continue;
                }
                const point ns = effective_sub_size( vp_near );
                const int bx1 = 2 * vp_near.mount.x() - ns.x;
                const int bx2 = 2 * vp_near.mount.x() + ns.x;
                const int by1 = 2 * vp_near.mount.y() - ns.y;
                const int by2 = 2 * vp_near.mount.y() + ns.y;
                if( offset.x != 0 ) {
                    if( std::min( ay2, by2 ) <= std::max( ay1, by1 ) ) {
                        continue;
                    }
                    const int gap = offset.x > 0 ? ( bx1 - ax2 ) : ( ax1 - bx2 );
                    if( gap > 5 ) {
                        continue;
                    }
                } else {
                    if( std::min( ax2, bx2 ) <= std::max( ax1, bx1 ) ) {
                        continue;
                    }
                    const int gap = offset.y > 0 ? ( by1 - ay2 ) : ( ay1 - by2 );
                    if( gap > 5 ) {
                        continue;
                    }
                }
                if( is_roof ) {
                    cover = true;
                    break;
                }
                if( vpi_near.has_flag( "OPENABLE" ) && !vpi_near.has_flag( "ENGINE_HOOD" ) &&
                    vp_near.open ) {
                    continue;
                }
                cover = true;
                break;
            }
            if( !cover ) {
                vp.inside = false;
                break;
            }
        }
    }
}

bool vpart_position::is_inside() const
{
    // TODO: this is a bit of a hack as refresh_insides has side effects
    // this should be called elsewhere and not in a function that intends to just query
    // it's also a no-op if the insides are up to date.
    vehicle().refresh_insides();
    const class vehicle &veh = vehicle();
    if( veh.part( part_index() ).inside ) {
        return true;
    }
    if( veh.is_subtile() ) {
        for( const int idx : veh.parts_at_world_tile( veh.part( part_index() ).precalc[0] ) ) {
            const vehicle_part &vp = veh.part( idx );
            if( vp.inside && veh.can_stand_on_part( idx ) ) {
                return true;
            }
        }
    }
    return false;
}

void vehicle::unboard_all( map &here ) const
{
    std::vector < int > bp = boarded_parts();
    for( const int &i : bp ) {
        here.unboard_vehicle( bub_part_pos( here, i ) );
    }
}

int vehicle::damage( map &here, int p, int dmg, const damage_type_id &type, bool aimed )
{
    if( dmg < 1 ) {
        return dmg;
    }

    p = get_non_fake_part( p );
    const vehicle_part &vp_initial = part( p );
    const std::vector<int> parts_at_mount = parts_at_relative( vp_initial.mount_pos3(), true );
    const std::vector<int> &parts_here = ( !aimed && is_subtile() )
                                         ? parts_at_world_tile( vp_initial.precalc[0] )
                                         : parts_at_mount;
    if( parts_here.empty() ) {
        return dmg; // We ran out of non removed parts at this location already.
    }

    if( !aimed ) {
        bool found_obstacle = false;
        for( const int p_here : parts_here ) {
            const vehicle_part &vp_here = part( p_here );
            const vpart_info &vpi_here = vp_here.info();
            if( vpi_here.has_flag( "OBSTACLE" ) && ( !vpi_here.has_flag( "OPENABLE" ) || !vp_here.open ) ) {
                found_obstacle = true;
                break;
            }
        }
        if( !found_obstacle ) {
            return dmg; // not aimed at this tile and no obstacle here -- fly through
        }
    }

    int target_part = vp_initial.info().has_flag( VPFLAG_ROTOR ) ? p : random_entry( parts_here );

    // Parts integrated inside a door, shell, or board are protected by boards, shells, and closed doors
    if( part( target_part ).info().has_flag( "BOARD_INTERNAL" ) || is_subtile() ) {
        int strongest_board_durability = INT_MIN;
        for( const int part_idx : parts_here ) {
            const vehicle_part &vp_here = parts[part_idx];
            const vpart_info &vpi_here = vp_here.info();
            if( vpi_here.has_flag( "FULL_BOARD" ) || vpi_here.has_flag( "HALF_BOARD" ) ||
                vpi_here.has_flag( VPFLAG_SHELL ) ||
                ( vpi_here.has_flag( "OPENABLE" ) && !vp_here.open ) ) {
                const int eff_dur = vpi_here.durability + vpi_here.hardness * 8;
                if( part( target_part ).info().has_flag( "BOARD_INTERNAL" ) &&
                    eff_dur > strongest_board_durability ) {
                    target_part = part_idx;
                    strongest_board_durability = eff_dur;
                }
            }
        }
    }

    vehicle_part &vp_target = part( target_part );
    const vpart_info &vpi_target = vp_target.info();

    int armor_part = part_with_feature( vp_target.mount_pos3(), "ARMOR", true );
    if( armor_part < 0 && !vpi_target.has_flag( VPFLAG_SHELL ) ) {
        armor_part = shell_covering_part( target_part );
    }
    if( armor_part < 0 || armor_part == target_part ) {
        return damage_direct( here, vp_target, dmg, type );
    }

    vehicle_part &vp_armor = part( armor_part );
    const vpart_info &vpi_armor = vp_armor.info();
    // Covered by armor or shell -- hit both outer protection and inner part, attenuating by reduction/hardness
    int protection = type->no_resist ? 0 : static_cast<int>( vpi_armor.damage_reduction.at( type ) );
    if( vpi_armor.has_flag( VPFLAG_SHELL ) && !type->no_resist ) {
        protection = std::max( protection, vpi_armor.hardness / 2 );
    }
    // Parts on roof aren't protected
    const bool overhead = vpi_target.has_flag( "ROOF" ) ||
                          vpi_target.location == vpart_location_on_roof;
    // Calling damage_direct may remove the damaged part completely, therefore the
    // other index (target_part) becomes wrong if target_part > armor_part.
    // Damaging the part with the higher index first is safe, as removing a part
    // only changes indices after the removed part.
    if( armor_part < target_part ) {
        damage_direct( here, vp_target, overhead ? dmg : std::max( 0, dmg - protection ), type );
        return damage_direct( here, vp_armor, dmg, type );
    } else {
        const int damage_dealt = damage_direct( here, vp_armor, dmg, type );
        damage_direct( here, vp_target, overhead ? dmg : std::max( 0, dmg - protection ), type );
        return damage_dealt;
    }
}

void vehicle::damage_all( map &here, int dmg1, int dmg2, const damage_type_id &type,
                          const point_rel_ms &impact )
{
    if( dmg2 < dmg1 ) {
        std::swap( dmg1, dmg2 );
    }

    if( dmg1 < 1 ) {
        return;
    }

    const double scale = static_cast<double>( std::max( 1, grid_scale ) );
    const double crumple_factor = 1.0 - 0.25 * shell_integrity();

    for( const vpart_reference &vpr : get_all_parts() ) {
        vehicle_part &vp = vpr.part();
        const vpart_info &vpi = vp.info();
        const double dist_m = is_subtile()
                              ? ( std::hypot( static_cast<double>( vp.mount.x() - impact.x() ),
                                              static_cast<double>( vp.mount.y() - impact.y() ) ) / scale )
                              : static_cast<double>( square_dist( vp.mount, impact ) );
        const int distance = 1 + static_cast<int>( std::floor( dist_m ) );
        if( distance > 1 ) {
            int net_dmg = static_cast<int>( std::lround(
                                                ( rng( dmg1, dmg2 ) * crumple_factor ) / ( distance * distance ) ) );
            if( vpi.location != vpart_location_structure || !vpi.has_flag( "PROTRUSION" ) ||
                vpi.has_flag( "SHOCK_IMMUNE" ) || vpi.has_flag( "SHOCK_RESISTANT" ) ) {
                if( vpi.has_flag( "SHOCK_IMMUNE" ) ) {
                    net_dmg = 0;
                    continue;
                }
                if( vpi.has_flag( "SHOCK_RESISTANT" ) ) {
                    net_dmg = std::max( 0, net_dmg - ( vpi.bonus > 0 ? vpi.bonus : 10 ) );
                }
                const int shock_absorber = part_with_feature( vp.mount_pos3(), "SHOCK_ABSORBER", true );
                if( shock_absorber >= 0 ) {
                    const vehicle_part &vp_shock_absorber = part( shock_absorber );
                    net_dmg = std::max( 0, net_dmg - vp_shock_absorber.info().bonus );
                }
            }
            damage_direct( here, vp, net_dmg, type );
        }
    }
}

/**
 * Shifts all parts of the vehicle by the given amounts, and then shifts the
 * vehicle itself in the opposite direction. The end result is that the vehicle
 * appears to have not moved. Useful for re-zeroing a vehicle to ensure that a
 * (0, 0) part is always present.
 * @param delta How much to shift along each axis
 */
void vehicle::shift_parts( map &here, const point_rel_ms &delta )
{
    // Don't invalidate the active item cache's location!
    active_items.subtract_locations( delta );
    for( vehicle_part &elem : parts ) {
        elem.mount -= delta;
    }

    decltype( labels ) new_labels;
    for( const label &l : labels ) {
        new_labels.insert( label( tripoint_rel_ms( l - delta.raw(), l.mount_level ), l.text ) );
    }
    labels = new_labels;

    decltype( loot_zones ) new_zones;
    for( auto const &z : loot_zones ) {
        zone_data zone = z.second;
        zone.set_vehicle_owner( *this );
        new_zones.emplace( z.first - delta.raw(), zone );
    }
    loot_zones = new_zones;

    pivot_anchor[0] -= delta.raw();
    refresh( );
    //Need to also update the map after this
    here.rebuild_vehicle_level_caches();
}

/**
 * Detect if the vehicle is currently missing a 0,0 part, and
 * adjust if necessary.
 * @return bool true if the shift was needed.
 */
bool vehicle::shift_if_needed( map &here )
{
    std::vector < int > vehicle_origin = parts_at_relative( point_rel_ms::zero, true );
    if( !vehicle_origin.empty() && !parts[ vehicle_origin[ 0 ] ].removed ) {
        // Shifting is not needed.
        return false;
    }
    //Find a frame, any frame, to shift to
    for( const vpart_reference &vp : get_all_parts() ) {
        if( vp.info().location == vpart_location_structure
            && !vp.has_feature( "PROTRUSION" )
            && !vp.part().removed ) {
            shift_parts( here, vp.mount_pos() );
            refresh( );
            return true;
        }
    }
    // There are only parts with PROTRUSION left, choose one of them.
    for( const vpart_reference &vp : get_all_parts() ) {
        if( !vp.part().removed ) {
            shift_parts( here, vp.mount_pos() );
            refresh( );
            return true;
        }
    }
    return false;
}

int vehicle::break_off( map &here, vehicle_part &vp, int dmg )
{
    const vpart_info &vpi = vp.info();
    /* Already-destroyed part - chance it could be torn off into pieces.
     * Chance increases with damage, and decreases with part max durability
     * (so lights, etc are easily removed; frames and plating not so much) */
    if( rng( 0, vpi.durability / 10 ) >= dmg ) {
        return dmg;
    }
    const tripoint_bub_ms pos = bub_part_pos( here, vp );
    const auto scatter_parts = [&]( const vehicle_part & pt ) {
        for( const item &piece : pt.pieces_for_broken_part() ) {
            // inside the loop, so each piece goes to a different place
            // TODO: this may spawn items behind a wall
            const tripoint_bub_ms where = random_entry( here.points_in_radius( pos, SCATTER_DISTANCE ) );
            // TODO: balance audit, ensure that less pieces are generated than one would need
            // to build the component (smash a vehicle box that took 10 lumps of steel,
            // find 12 steel lumps scattered after atom-smashing it with a tree trunk)
            if( !magic ) {
                here.add_item_or_charges( where, piece );
            }
        }
    };
    std::unique_ptr < RemovePartHandler > handler_ptr;
    if( g && &reality_bubble() ==
        &here ) { // TODO: Refine logic to determine whether it's mapgen or game play.
        handler_ptr = std::make_unique < DefaultRemovePartHandler > ();
    } else {
        handler_ptr = std::make_unique < MapgenRemovePartHandler > ( here );
    }
    if( vpi.location == vpart_location_structure ) {
        // For structural parts, remove other parts first
        std::vector<int> parts_in_square = parts_at_relative( vp.mount_pos3(), true );
        for( int index = parts_in_square.size() - 1; index >= 0; index-- ) {
            vehicle_part &vp_here = parts[parts_in_square[index]];
            const vpart_info &vpi_here = vp_here.info();
            if( &vp_here == &vp ) {
                continue; // Ignore the frame being destroyed
            } else if( vpi_here.has_flag( "TOW_CABLE" ) ) {
                // Tow cables - remove it in one piece, remove remote part, and remove towing data
                add_msg_if_player_sees( pos, m_bad, _( "The %1$s's %2$s is disconnected!" ), name,
                                        vp_here.name() );
                invalidate_towing( here, true );
            } else if( vpi_here.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                // Electrical cables - remove it in one piece and remove remote part
                add_msg_if_player_sees( pos, m_bad, _( "The %1$s's %2$s is disconnected!" ), name,
                                        vp_here.name() );
                here.add_item_or_charges( pos, part_to_item( here, vp_here ) );
                remove_remote_part( here, vp_here );
            } else if( vp_here.is_broken() ) {
                // Tearing off a broken part - break it up
                add_msg_if_player_sees( pos, m_bad, _( "The %1$s's %2$s breaks into pieces!" ), name,
                                        vp_here.name() );
                scatter_parts( vp_here );
            } else {
                // Intact (but possibly damaged) part - remove it in one piece
                add_msg_if_player_sees( pos, m_bad, _( "The %1$s's %2$s is torn off!" ), name,
                                        vp_here.name() );
                if( !magic ) {
                    here.add_item_or_charges( pos, part_to_item( here, vp_here ) );
                }
            }
            remove_part( vp_here, *handler_ptr );
        }
        // After clearing the frame, remove it.
        add_msg_if_player_sees( pos, m_bad, _( "The %1$s's %2$s is destroyed!" ), name, vp.name() );
        scatter_parts( vp );
        remove_part( vp, *handler_ptr );
        find_and_split_vehicles( here, { index_of_part( &vp, /* include_removed = */ true ) } );
    } else {
        if( vpi.has_flag( "TOW_CABLE" ) ) {
            // Tow cables - remove it in one piece, remove remote part, and remove towing data
            add_msg_if_player_sees( pos, m_bad, _( "The %1$s's %2$s is disconnected!" ), name,
                                    vp.name() );
            invalidate_towing( here, true );
        } else if( vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            // Electrical cables - remove it in one piece and remove remote part
            add_msg_if_player_sees( pos, m_bad, _( "The %1$s's %2$s is disconnected!" ), name,
                                    vp.name() );
            here.add_item_or_charges( pos, part_to_item( here, vp ) );
            remove_remote_part( here, vp );
        } else {
            //Just break it off
            add_msg_if_player_sees( pos, m_bad, _( "The %1$s's %2$s is destroyed!" ), name, vp.name() );
            scatter_parts( vp );
        }
        const tripoint_rel_ms position = vp.mount_pos3();
        remove_part( vp, *handler_ptr );

        // remove parts for which required flags are not present anymore
        if( !vpi.get_flags().empty() ) {
            const std::vector < int > parts_here = parts_at_relative( position, false );
            for( const int part : parts_here ) {
                vehicle_part &vp_here = parts[part];
                const vpart_info &vpi_here = vp_here.info();
                bool remove = false;
                for( const std::string &flag : vpi_here.get_flags() ) {
                    const std::string &required_flag = json_flag::get( flag ).requires_flag();
                    if( !required_flag.empty() ) {
                        remove = true;
                        for( const int elem : parts_here ) {
                            if( parts[elem].info().has_flag( required_flag ) ) {
                                remove = false;
                                continue;
                            }
                        }
                    }
                }
                if( remove ) {
                    if( vpi_here.has_flag( "TOW_CABLE" ) ) {
                        invalidate_towing( here, true );
                    } else {
                        if( vpi_here.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                            remove_remote_part( here, vp_here );
                        }
                        here.add_item_or_charges( pos, part_to_item( here, vp_here ) );
                        remove_part( vp_here, *handler_ptr );
                    }
                }
            }
        }
    }

    return dmg;
}

bool vehicle::explode_fuel( map &here, vehicle_part &vp, const damage_type_id &type )
{
    const itype_id &ft = vp.fuel_current();
    if( ft.is_null() ) {
        return false;
    }
    if( vp.is_broken() ) {
        leak_fuel( here, vp );
    }

    const fuel_explosion_data &data = ft->get_explosion_data();
    if( data.is_empty() ) {
        return false;
    }

    int explosion_chance = type == damage_heat ? data.explosion_chance_hot :
                           data.explosion_chance_cold;
    if( one_in( explosion_chance ) ) {
        get_event_bus().send < event_type::fuel_tank_explodes > ( name );
        const int pow = 120 * ( 1 - std::exp( data.explosion_factor / -5000 *
                                              ( vp.ammo_remaining( ) * data.fuel_size_factor ) ) );
        explosion_handler::explosion( nullptr, bub_part_pos( here, vp ), pow, 0.7, data.fiery_explosion );
        mod_hp( vp, -vp.hp() );
        vp.ammo_unset();
        return true;
    }

    return false;
}

int vehicle::damage_direct( map &here, vehicle_part &vp, int dmg, const damage_type_id &type )
{
    if( vp.removed ) {
        return dmg; // part is already dead
    }
    const vpart_info &vpi = vp.info();
    const tripoint_bub_ms vppos = bub_part_pos( here, vp );
    // Damage invalidates the current automated route, but a projectile impact
    // should not apply the brakes and instantly stop a moving vehicle.
    // Physical collisions still stop autodriving through the collision path.
    if( is_autodriving ) {
        stop_autodriving( false );
    }
    here.memory_cache_dec_set_dirty( vppos, true );
    if( vp.is_broken() ) {
        return break_off( here, vp, dmg );
    }

    // Parts have a minimum threshold to be damaged, durability/10.
    int dmg_threshold = std::min( VEH_PART_DMG_REDUCTION_FROM_DURABILITY_CAP, vpi.durability / 10 );
    if( dmg < dmg_threshold && type != damage_pure ) {
        // Volatile fuel still has a chance to explode.
        if( type == damage_heat && vp.is_fuel_store() ) {
            explode_fuel( here, vp, type );
        } else if( vpi.has_flag( "FRAGILE_COMPONENTS" ) && one_in( 5 ) ) {
            // Then any damage has a chance to cause faults, even if it would be nulled out.
            vp.base.set_random_fault_of_type( "mechanical_damage" );
        }

        return dmg;
    }

    if( !type->no_resist ) {
        dmg -= std::min < int > ( dmg, vpi.damage_reduction.at( type ) );
    }
    int overkill_dmg = dmg - vp.hp();
    if( mod_hp( vp, -dmg ) ) {
        if( is_flyable() && !rotors.empty() && !vpi.has_flag( VPFLAG_SIMPLE_PART ) ) {
            // If we break a part, we can no longer fly the vehicle.
            set_flyable( false );
        }

        insides_dirty = true;
        pivot_dirty = true;

        // destroyed parts lose any contained fuels, battery charges or ammo
        leak_fuel( here, vp );

        for( const item &e : vp.items ) {
            here.add_item_or_charges( vppos, e );
        }
        vp.items.clear();

        invalidate_mass();
        coeff_air_changed = true;

        // update the fake part
        if( vp.has_fake && vp.fake_part_at < static_cast < int >( parts.size() ) ) {
            parts[vp.fake_part_at].base = vp.base;
        }
        // refresh cache in case the broken part has changed the status
        // do not remove fakes parts in case external vehicle part references get invalidated
        refresh( false );
    }

    if( vp.is_fuel_store() ) {
        explode_fuel( here, vp, type );
    } else if( vp.is_broken() && vpi.has_flag( "UNMOUNT_ON_DAMAGE" ) ) {
        const int vp_idx = index_of_part( &vp, /* include_removed = */ true );
        monster *mon = get_monster( here, vp_idx );
        if( mon != nullptr && mon->has_effect( effect_harnessed ) ) {
            mon->remove_effect( effect_harnessed );
        }
        if( vpi.has_flag( "TOW_CABLE" ) ) {
            invalidate_towing( here, true );
        } else {
            item part_as_item = part_to_item( here, vp );
            add_msg_if_player_sees( vppos, m_bad, _( "The %1$s's %2$s is disconnected!" ), name,
                                    vp.name() );
            if( vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                remove_remote_part( here, vp );
                part_as_item.set_damage( 0 );
            } else {
                part_as_item.set_damage( vpi.base_item.obj().damage_max() - 1 );
            }
            if( !magic ) {
                here.add_item_or_charges( vppos, part_as_item );
            }
            if( !g || &reality_bubble() !=
                &here ) { // TODO: Refine logic to determine if this is mapgen or gameplay.
                MapgenRemovePartHandler handler( here );
                remove_part( vp, handler );
            } else {
                remove_part( vp );
            }
        }
    }

    return std::max( overkill_dmg, 0 );
}

void vehicle::leak_fuel( map &here, vehicle_part &pt ) const
{
    // only liquid fuels from non-empty tanks can leak out onto map tiles
    if( !pt.is_tank() || pt.ammo_remaining( ) <= 0 ) {
        return;
    }

    // leak in random directions but prefer closest tiles and avoid walls or other obstacles
    std::vector < tripoint_bub_ms > tiles = closest_points_first( bub_part_pos( here, pt ), 1 );
    tiles.erase( std::remove_if( tiles.begin(), tiles.end(), [&here]( const tripoint_bub_ms & e ) {
        return !here.passable( e );
    } ), tiles.end() );

    // leak up to 1/3 of remaining fuel per iteration and continue until the part is empty
    const itype *fuel = item::find_type( pt.ammo_current() );
    while( !tiles.empty() && pt.ammo_remaining( ) ) {
        int qty = pt.ammo_consume( rng( 0, std::max( pt.ammo_remaining( ) / 3, 1 ) ),
                                   &here, bub_part_pos( here, pt ) );
        if( qty > 0 ) {
            here.add_item_or_charges( random_entry( tiles ), item( fuel, calendar::turn, qty ) );
        }
    }

    pt.ammo_unset();
}

std::map < itype_id, int > vehicle::fuels_left( ) const
{
    std::map < itype_id, int > result;
    for( const vehicle_part &p : parts ) {
        if( p.is_fuel_store() && !p.ammo_current().is_null() && !p.has_flag( vp_flag::carried_flag ) ) {
            result[ p.ammo_current() ] += p.ammo_remaining( );
        }
    }
    return result;
}

std::list < item * > vehicle::fuel_items_left()
{
    std::list < item * > result;
    for( vehicle_part &p : parts ) {
        if( p.is_fuel_store() && !p.ammo_current().is_null() && !p.base.is_container_empty() &&
            !p.has_flag( vp_flag::carried_flag ) ) {
            result.push_back( &p.base.only_item() );
        }
    }
    return result;
}

bool vehicle::is_foldable() const
{
    if( is_appliance() ) {
        return false;
    }
    for( const vehicle_part &vp : real_parts() ) {
        if( vp.get_base().has_var( "tied_down_furniture" ) ) {
            return false;
        }
        if( !vp.info().folded_volume ) {
            return false;
        }
    }
    return true;
}

time_duration vehicle::folding_time() const
{
    const vehicle_part_range vpr = get_all_parts();
    return std::accumulate( vpr.begin(), vpr.end(), time_duration(),
    []( time_duration acc, const vpart_reference & part ) {
        return acc + ( part.part().removed ? time_duration() :
                       part.info().get_folding_time() );
    } );
}

time_duration vehicle::unfolding_time() const
{
    const vehicle_part_range vpr = get_all_parts();
    return std::accumulate( vpr.begin(), vpr.end(), time_duration(),
    []( time_duration acc, const vpart_reference & part ) {
        return acc + ( part.part().removed ? time_duration() :
                       part.info().get_unfolding_time() );
    } );
}

item vehicle::get_folded_item( map &here ) const
{
    item folded( itype_generic_folded_vehicle, calendar::turn );
    const std::vector < std::reference_wrapper < const vehicle_part>> &parts = real_parts();
    try {
        std::ostringstream veh_data;
        JsonOut json( veh_data );
        json.write( parts );
        folded.set_var( "folded_parts", veh_data.str() );
    } catch( const JsonError &e ) {
        debugmsg( "Error storing vehicle: %s", e.c_str() );
        return folded;
    }

    units::volume folded_volume = 0_ml;
    int sum_of_damage = 0;
    int num_of_parts = 0;
    for( const vehicle_part &vp : real_parts() ) {
        folded_volume += vp.info().folded_volume.value_or( 0_ml );
        sum_of_damage += vp.damage();
        num_of_parts++;
    }

    if( num_of_parts == 0 ) {
        debugmsg( "Error storing vehicle: 0 real parts" );
        return folded;
    }

    // snapshot average damage of parts into both item's hp and item variable
    const int avg_part_damage = static_cast < int >( sum_of_damage / num_of_parts );

    folded.set_var( "tracking", tracking_on ? 1 : 0 );
    folded.set_var( "weight", static_cast < double >( to_milligram( total_mass( here ) ) ) );
    folded.set_var( "volume", folded_volume / 250_ml );
    folded.set_var( "name", string_format( _( "folded %s" ), name ) );
    folded.set_var( "vehicle_name", name );
    folded.set_var( "unfolding_time", to_moves < int > ( unfolding_time() ) );
    folded.set_var( "avg_part_damage", avg_part_damage );
    folded.set_damage( avg_part_damage );
    std::string desc = string_format( _( "A folded %s." ), name )
                       .append( "\n\n" )
                       .append( string_format( _( "It will take %s to unfold." ), to_string( unfolding_time() ) ) );
    folded.set_var( "description", desc );

    return folded;
}

bool vehicle::restore_folded_parts( const item &it, bool apply_damage )
{
    const JsonValue jv_parts = json_loader::from_string( it.get_var( "folded_parts" ) );
    deserialize_parts( static_cast < JsonArray >( jv_parts ) );

    // item should have snapshot of average part damage in item var. take difference of current
    // item's damage and snapshotted damage, then randomly apply to parts in chunks to roughly match.
    constexpr int chunk_damage = 400;
    const int avg_part_damage = static_cast < int >( it.get_var( "avg_part_damage", 0.0 ) );
    const int damage_diff = it.damage() - avg_part_damage;
    int damage_to_apply = damage_diff * parts.size();
    if( apply_damage && damage_to_apply > 0 ) {
        add_msg_debug( debugmode::DF_VEHICLE,
                       "unfolding vehicle item with %d damage, damage before folding was %d, "
                       "applying %d damage * %d parts = %d total damage to random parts",
                       it.damage(), avg_part_damage, damage_diff, parts.size(), damage_to_apply );
        std::vector < int > part_sequence;
        int no_damage_applied = 0; // safety from infinite loop (e.g. all parts with flag_UNBREAKABLE)
        while( damage_to_apply > 0 && ( ++no_damage_applied < 100 ) ) {
            if( part_sequence.empty() ) {
                part_sequence = rng_sequence( 16, 0, parts.size() - 1, damage_to_apply );
            }
            const int part_idx = part_sequence.back();
            part_sequence.pop_back();
            if( part_idx >= part_count() ) {
                continue;
            }
            vehicle_part &pt = parts[part_idx];
            if( pt.removed || pt.is_fake ) {
                continue;
            }
            const int start_damage = pt.base.damage();
            pt.base.mod_damage( std::min( chunk_damage, damage_to_apply ) );
            const int applied_damage = pt.base.damage() - start_damage;
            if( applied_damage > 0 ) {
                no_damage_applied = 0;
                damage_to_apply -= applied_damage;
                add_msg_debug( debugmode::DF_VEHICLE, "unfolding applied %d damage to %s %d left to apply",
                               applied_damage, pt.name(), damage_to_apply );
            }
        }
    }

    refresh( );
    face.init( 0_degrees );
    turn_dir = 0_degrees;
    turn( 0_degrees );
    precalc_mounts( 0, pivot_rotation[0], pivot_anchor[0] );
    precalc_mounts( 1, pivot_rotation[1], pivot_anchor[1] );
    last_update = calendar::turn;
    return true;
}

const std::set < tripoint_abs_ms > &vehicle::get_points( const bool force_refresh,
        const bool no_fake ) const
{
    if( force_refresh || occupied_cache_pos != pos_abs() ||
        occupied_cache_direction != face.dir() || occupied_cache_no_fake != no_fake ) {
        occupied_cache_pos = pos_abs();
        occupied_cache_direction = face.dir();
        occupied_cache_no_fake = no_fake;
        occupied_points.clear();
        for( const vehicle_part &vp : parts ) {
            if( !vp.removed && ( !vp.is_fake || ( !no_fake && vp.is_active_fake ) ) ) {
                occupied_points.insert( abs_part_pos( vp ) );
            }
        }
    }

    return occupied_points;
}

void vehicle::part_project_points( const tripoint_rel_ms &dp )
{
    for( int p = 0; p < part_count(); p++ ) {
        vehicle_part &vp = parts.at( p );
        if( vp.removed || !vp.is_real_or_active_fake() ) {
            continue;
        }

        const vpart_info &info = vp.info();
        if( !vp.is_fake && info.location != vpart_location_structure && !info.has_flag( VPFLAG_ROTOR ) ) {
            continue;
        }
        // Coordinates of where part will go due to movement (dx/dy/dz)
        //  and turning (precalc[1])
        vp.next_pos = pos_abs() + dp + vp.precalc[1];
    }
}

std::set < tripoint_abs_ms > vehicle::get_projected_part_points() const
{
    std::set < tripoint_abs_ms > projected_points;

    for( int p = 0; p < part_count(); p++ ) {
        const vehicle_part &vp = parts.at( p );
        projected_points.insert( vp.next_pos );
    }
    return projected_points;
}

std::list < item > vehicle::use_charges( map &here, const vpart_position &vp, const itype_id &type,
        int &quantity, const std::function < bool( const item & ) > &filter, bool in_tools )
{
    std::list < item > ret;
    // HACK: water_faucet pseudo tool gives access to liquids in tanks
    const itype_id veh_tool_type = type.obj().phase > phase_id::SOLID
                                   ? itype_water_faucet
                                   : type;

    // A reserved part is skipped rather than ending the search, so a colocated
    // unreserved one still supplies the tool.
    std::optional < vpart_reference > tool_vp;
    for( const vpart_tool_source &src_tool : vp.get_tools_with_sources( here ) ) {
        if( src_tool.tool.typeId() == veh_tool_type &&
            !get_craft_reservations().vehicle_part_reserved( src_tool.part_base_uid ) ) {
            tool_vp.emplace( vp.vehicle(), src_tool.part_index );
            break;
        }
    }
    if( tool_vp ) {
        const itype_id &tool_fuel_type = type->tool_slot_first_ammo();
        // use the tool's ammo charges
        const itype_id &fuel_type = tool_fuel_type.is_null() ? type : tool_fuel_type;
        item tmp( type, calendar::turn_zero ); // TODO: add a sane birthday arg
        // TODO: Handle water poison when crafting starts respecting it
        tmp.charges = tool_vp->vehicle().drain( here, fuel_type, quantity );
        quantity -= tmp.charges;
        ret.push_back( tmp );
        add_msg_debug( debugmode::DF_VEHICLE, "drained %d %s from %s",
                       tmp.charges, fuel_type.str(), tool_vp->vehicle().name );

        if( quantity == 0 ) {
            return ret;
        }
    }

    if( const std::optional < vpart_reference > cargo_vp = vp.cargo() ) {
        std::list < item > tmp = cargo_vp->items().use_charges( type, quantity, vp.pos_bub( here ), filter,
                                 in_tools );
        ret.splice( ret.end(), tmp );
        if( quantity <= 0 ) {
            return ret;
        }
    }

    return ret;
}

vehicle_part &vpart_reference::part() const
{
    cata_assert( part_index() < static_cast < size_t >( vehicle().part_count() ) );
    return vehicle().part( part_index() );
}

const vpart_info &vpart_reference::info() const
{
    return part().info();
}

vehicle_stack vpart_reference::items() const
{
    return vehicle().get_items( part() );
}

Character *vpart_reference::get_passenger() const
{
    return vehicle().get_passenger( part_index() );
}

bool vpart_position::operator<( const vpart_position &other ) const
{
    const ::vehicle *const v1 = &vehicle();
    const ::vehicle *const v2 = &other.vehicle();
    return std::make_pair( v1, part_index_ ) < std::make_pair( v2, other.part_index_ );
}

point_rel_ms vpart_position::mount_pos() const
{
    return vehicle().part( part_index() ).mount;
}

tripoint_bub_ms vpart_position::pos_bub( const map &here ) const
{
    return vehicle().bub_part_pos( here, part_index() );
}

tripoint_abs_ms vpart_position::pos_abs() const
{
    return vehicle().abs_part_pos( part_index() );
}

bool vpart_reference::has_feature( const std::string &f ) const
{
    return info().has_flag( f );
}

bool vpart_reference::has_feature( const vpart_bitflags f ) const
{
    return info().has_flag( f );
}

static bool is_sm_tile_over_water( const tripoint_abs_ms &real_global_pos )
{
    tripoint_abs_sm smp;
    point_sm_ms_ib p;
    std::tie( smp, p ) = project_remain < coords::sm > ( real_global_pos );
    const submap *sm = MAPBUFFER.lookup_submap( smp );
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

static bool is_sm_tile_outside( const tripoint_abs_ms &real_global_pos )
{
    tripoint_abs_sm smp;
    point_sm_ms_ib p;
    std::tie( smp, p ) = project_remain < coords::sm > ( real_global_pos );
    const submap *sm = MAPBUFFER.lookup_submap( smp );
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

bool vehicle::is_auto_cookable( const item &it )
{
    return it.is_comestible() && !it.get_comestible()->cook_result.is_null() &&
           !it.get_comestible()->cook_result.is_empty();
}

static item *find_unfinished_cookable( item &it )
{
    if( vehicle::is_auto_cookable( it ) ) {
        const islot_comestible &comest = *it.get_comestible();
        const int target_energy_kj = units::to_kilojoule < int > ( comest.cook_cost_energy );
        const int energy_done = std::stoi( it.get_var( "cook_energy_done", "0" ) );

        if( energy_done < target_energy_kj ) {
            return &it;
        }
    }

    for( item *content : it.all_items_top( pocket_type::CONTAINER ) ) {
        item *found = find_unfinished_cookable( *content );
        if( found != nullptr ) {
            return found;
        }
    }
    return nullptr;
}

item *vehicle::auto_cooker_current_item( vehicle_part &vp )
{
    vehicle_stack items = get_items( vp );
    for( item &it : items ) {
        item *found = find_unfinished_cookable( it );
        if( found != nullptr ) {
            return found;
        }
    }
    return nullptr;
}

void vehicle::finish_auto_cooked_item( item &it, const islot_comestible &comest )
{
    item result( comest.cook_result, calendar::turn );
    if( it.count_by_charges() ) {
        result.charges = it.charges;
    }

    result.set_relative_rot( it.get_relative_rot() );

    recipe rec;
    result.inherit_flags( it, rec );
    if( !result.has_flag( flag_NUTRIENT_OVERRIDE ) && !comest.cooks_like.is_empty() ) {
        item component( comest.cooks_like, it.birthday(), 1 );
        result.components.add( component );
        result.recipe_charges = it.count();
    }
    result.set_flag_recursive( flag_COOKED );

    it = result;
}

bool vehicle::advance_auto_cooker_item_once( item &it, int energy_per_turn_kj )
{
    const islot_comestible &comest = *it.get_comestible();
    const int target_energy_kj = units::to_kilojoule < int > ( comest.cook_cost_energy );

    int energy_done = std::stoi( it.get_var( "cook_energy_done", "0" ) );
    const int energy_remaining = target_energy_kj - energy_done;
    if( energy_remaining > 0 ) {
        energy_done += std::min( energy_per_turn_kj, energy_remaining );
    }

    it.set_var( "cook_energy_done", std::to_string( energy_done ) );

    const bool finished = energy_done >= target_energy_kj;
    if( finished ) {
        finish_auto_cooked_item( it, comest );
    }
    return finished;
}

void vehicle::process_auto_cooker_part( map &here, int p )
{
    static_cast < void >( here );
    vehicle_part &vp = parts[p];
    item *current = auto_cooker_current_item( vp );

    if( current == nullptr ) {
        vp.enabled = false;
        add_msg( m_info, _( "The electric cooker has finished and turns off." ) );
        return;
    }

    // The part's epower is drained by power_parts(); here we just advance cooking progress.
    const units::power cook_power = -vp.info().epower;
    const int energy_per_turn_kj = std::max( 1, power_to_energy_bat( cook_power, 1_turns ) );
    advance_auto_cooker_item_once( *current, energy_per_turn_kj );
}

void vehicle::catch_up_auto_cooker( map &here, int p, const time_duration &elapsed )
{
    vehicle_part &vp = parts[p];
    if( !vp.enabled || !vp.info().has_flag( VPFLAG_AUTO_COOKER ) ) {
        return;
    }

    if( to_turns < int > ( elapsed ) <= 0 ) {
        return;
    }

    // Pay the standby/accessory cost for all enabled drains over the elapsed period.
    // The auto-cooker's epower is included here, so its cooking energy is already paid.
    const units::power standby_power = total_accessory_epower();
    if( standby_power < 0_W ) {
        const int standby_energy = std::abs( power_to_energy_bat( standby_power, elapsed ) );
        const int standby_deficit = discharge_battery( here, standby_energy );
        if( standby_deficit > 0 ) {
            // Battery couldn't even cover standby drain. Shut everything down,
            // matching power_parts() behavior when the battery dies.
            for( const vpart_reference &drain_vp : get_enabled_parts( VPFLAG_ENABLED_DRAINS_EPOWER ) ) {
                vehicle_part &pt = drain_vp.part();
                if( part_epower( pt ) < 0_W ) {
                    pt.enabled = false;
                    pt.power_disabled = true;
                }
            }
            return;
        }
    }

    // Gather all unfinished cookable items in one scan (including items inside containers).
    struct pending_item {
        item *it;
        int target_energy_kj;
        int energy_done;
    };
    std::vector < pending_item > pending;
    pending.reserve( 64 );

    const auto gather_pending = [&]( item & it, auto & gather ) -> void {
        if( is_auto_cookable( it ) )
        {
            const islot_comestible &comest = *it.get_comestible();
            const int target_energy_kj = units::to_kilojoule < int > ( comest.cook_cost_energy );
            const int energy_done = std::stoi( it.get_var( "cook_energy_done", "0" ) );

            if( energy_done < target_energy_kj ) {
                pending.push_back( { &it, target_energy_kj, energy_done } );
            }
        }
        for( item *content : it.all_items_top( pocket_type::CONTAINER ) )
        {
            gather( *content, gather );
        }
    };

    {
        vehicle_stack items = get_items( vp );
        for( item &it : items ) {
            gather_pending( it, gather_pending );
        }
    }

    if( pending.empty() ) {
        vp.enabled = false;
        return;
    }

    // Cooking energy available over the elapsed time (already paid via the standby drain above).
    const units::power cook_power = -vp.info().epower;
    int energy_remaining = power_to_energy_bat( cook_power, elapsed );

    // Apply energy to items in order until exhausted.
    for( pending_item &pi : pending ) {
        const int needed = pi.target_energy_kj - pi.energy_done;
        const int applied = std::min( needed, energy_remaining );
        pi.energy_done += applied;
        energy_remaining -= applied;

        pi.it->set_var( "cook_energy_done", std::to_string( pi.energy_done ) );
        if( pi.energy_done >= pi.target_energy_kj ) {
            finish_auto_cooked_item( *pi.it, *pi.it->get_comestible() );
        }
        if( energy_remaining <= 0 ) {
            break;
        }
    }
}

void vehicle::update_time( map &here, const time_point &update_to )
{
    const time_point update_from = last_update;
    if( update_to < update_from || update_from == time_point( 0 ) ) {
        // Special case going backwards in time - that happens
        last_update = update_to;
        return;
    }

    if( sm_pos.z() < 0 ) {
        last_update = update_to;
        return;
    }

    if( update_to >= update_from && update_to - update_from < 1_minutes ) {
        // We don't need to check every turn
        return;
    }
    time_duration elapsed = update_to - last_update;
    last_update = update_to;

    // Weather stuff, only for z-levels >= 0
    // TODO: Have it wash cars from blood?
    if( !funnels.empty() || !solar_panels.empty() || !wind_turbines.empty() || !water_wheels.empty() ) {
        // Get one weather data set per vehicle, they don't differ much across vehicle area
        const weather_sum accum_weather = sum_conditions( update_from, update_to,
                                          pos_abs() );
        // make some reference objects to use to check for reload
        const item water( itype_water );
        const item water_clean( itype_water_clean );

        for( int idx : funnels ) {
            const vehicle_part &pt = parts[idx];

            // we need an unbroken funnel mounted on the exterior of the vehicle
            if( pt.is_unavailable() || !is_sm_tile_outside( abs_part_pos( pt ) ) ) {
                continue;
            }

            // we need an empty tank (or one already containing water) below the funnel
            auto tank = std::find_if( parts.begin(), parts.end(), [&]( const vehicle_part & e ) {
                return pt.mount_pos3() == e.mount_pos3() && e.is_tank() &&
                       ( e.can_reload( water ) || e.can_reload( water_clean ) );
            } );

            if( tank == parts.end() ) {
                continue;
            }

            const double area_in_mm2 = std::pow( pt.info().bonus, 2 ) * M_PI;
            const int qty = roll_remainder( funnel_charges_per_turn( area_in_mm2, accum_weather.rain_amount ) );
            int c_qty = qty + ( tank->can_reload( water_clean ) ?  tank->ammo_remaining( ) : 0 );

            if( qty > 0 ) {
                const std::optional < vpart_reference > vp_purifier = vpart_position( *this, idx )
                        .part_with_tool( here, itype_water_purifier );
                const int64_t per_use = itype_water_purifier->charges_to_use();
                const bool can_purify_all = vp_purifier &&
                                            fuel_left( here, itype_battery ) >=
                                            static_cast < int64_t >( c_qty ) * per_use;

                if( can_purify_all ) {
                    run_legacy_charge_tool_uses( here, itype_water_purifier, c_qty );
                    tank->ammo_set( itype_water_clean, c_qty );
                } else {
                    tank->ammo_set( itype_water, tank->ammo_remaining( ) + qty );
                }
                invalidate_mass();
            }
        }
        if( !solar_panels.empty() ) {
            units::power epower = 0_W;
            for( const int p : solar_panels ) {
                const vehicle_part &vp = parts[p];
                const tripoint_bub_ms pos = bub_part_pos( here, vp );
                if( vp.is_unavailable() || !is_sm_tile_outside( here.get_abs( pos ) ) ) {
                    continue;
                }
                epower += part_epower( vp );
            }
            double intensity = accum_weather.radiant_exposure / max_sun_irradiance() / to_seconds < float >
                               ( elapsed );
            int energy_bat = power_to_energy_bat( epower * intensity, elapsed );
            if( energy_bat > 0 ) {
                add_msg_debug( debugmode::DF_VEHICLE, "%s got %d kJ energy from solar panels", name, energy_bat );
                charge_battery( here, energy_bat );
            }
        }
        if( !wind_turbines.empty() ) {
            // TODO: use accum_weather wind data to backfill wind turbine
            // generation capacity.
            units::power epower = total_wind_epower( here );
            int energy_bat = power_to_energy_bat( epower, elapsed );
            if( energy_bat > 0 ) {
                add_msg_debug( debugmode::DF_VEHICLE, "%s got %d kJ energy from wind turbines", name, energy_bat );
                charge_battery( here, energy_bat );
            }
        }
        if( !water_wheels.empty() ) {
            units::power epower = total_water_wheel_epower( here );
            int energy_bat = power_to_energy_bat( epower, elapsed );
            if( energy_bat > 0 ) {
                add_msg_debug( debugmode::DF_VEHICLE, "%s got %d kJ energy from water wheels", name, energy_bat );
                charge_battery( here, energy_bat );
            }
        }
    }

    // Catch up auto cookers that were running while the vehicle was off-map.
    for( const vpart_reference &vp : get_all_parts() ) {
        if( vp.info().has_flag( VPFLAG_AUTO_COOKER ) && vp.part().enabled ) {
            catch_up_auto_cooker( here, vp.part_index(), elapsed );
        }
    }
}

int vehicle::catchup_off_map_renewables( const time_point &now )
{
    const time_point update_from = last_update;
    if( now <= update_from || update_from == time_point( 0 ) ) {
        last_update = now;
        return 0;
    }

    if( sm_pos.z() < 0 ) {
        last_update = now;
        return 0;
    }

    if( now - update_from < 1_minutes ) {
        return 0;
    }

    if( solar_panels.empty() && wind_turbines.empty() && water_wheels.empty() ) {
        return 0;
    }

    const time_duration elapsed = now - update_from;
    last_update = now;

    int total_energy = 0;
    const weather_sum accum_weather = sum_conditions( update_from, now, pos_abs() );

    if( !solar_panels.empty() ) {
        units::power epower = 0_W;
        for( const int p : solar_panels ) {
            const vehicle_part &vp = parts[p];
            if( vp.is_unavailable() || !is_sm_tile_outside( abs_part_pos( vp ) ) ) {
                continue;
            }
            epower += part_epower( vp );
        }
        double intensity = accum_weather.radiant_exposure / max_sun_irradiance() /
                           to_seconds < float > ( elapsed );
        int energy_bat = power_to_energy_bat( epower * intensity, elapsed );
        if( energy_bat > 0 ) {
            add_msg_debug( debugmode::DF_VEHICLE,
                           "%s off-map got %d kJ from solar panels", name, energy_bat );
            total_energy += energy_bat;
        }
    }

    if( !wind_turbines.empty() ) {
        // Same TODO as update_time: uses current wind, not weather backfill
        const oter_id &cur_om_ter = overmap_buffer.ter( pos_abs_omt() );
        weather_manager &weather = get_weather();
        units::power epower = 0_W;
        for( const int p : wind_turbines ) {
            const vehicle_part &vp = parts[p];
            if( vp.is_unavailable() || !is_sm_tile_outside( abs_part_pos( vp ) ) ) {
                continue;
            }
            int windpower = get_local_windpower( weather.windspeed, cur_om_ter,
                                                 abs_part_pos( vp ),
                                                 weather.winddirection, false );
            if( windpower <= ( weather.windspeed / 10.0 ) ) {
                continue;
            }
            epower += part_epower( vp ) * windpower;
        }
        int energy_bat = power_to_energy_bat( epower, elapsed );
        if( energy_bat > 0 ) {
            add_msg_debug( debugmode::DF_VEHICLE,
                           "%s off-map got %d kJ from wind turbines", name, energy_bat );
            total_energy += energy_bat;
        }
    }

    if( !water_wheels.empty() ) {
        units::power epower = 0_W;
        for( const int p : water_wheels ) {
            const vehicle_part &vp = parts[p];
            if( vp.is_unavailable() || !is_sm_tile_over_water( abs_part_pos( vp ) ) ) {
                continue;
            }
            epower += part_epower( vp );
        }
        int energy_bat = power_to_energy_bat( epower, elapsed );
        if( energy_bat > 0 ) {
            add_msg_debug( debugmode::DF_VEHICLE,
                           "%s off-map got %d kJ from water wheels", name, energy_bat );
            total_energy += energy_bat;
        }
    }

    return total_energy;
}

void vehicle::invalidate_mass()
{
    mass_dirty = true;
    mass_center_precalc_dirty = true;
    mass_center_no_precalc_dirty = true;
    // Anything that affects mass will also affect the pivot
    pivot_dirty = true;
    coeff_rolling_dirty = true;
    coeff_water_dirty = true;
}

void vehicle::calc_mass_center( map &here, bool use_precalc ) const
{
    units::quantity < float, units::mass::unit_type > xf;
    units::quantity < float, units::mass::unit_type > yf;
    units::mass m_total = 0_gram;
    for( const vpart_reference &vp : get_all_parts() ) {
        const size_t i = vp.part_index();
        if( vp.part().removed || vp.part().is_fake ) {
            continue;
        }

        units::mass m_part = 0_gram;
        units::mass m_part_items = 0_gram;
        m_part += vp.part().base.weight();
        for( const item &j : get_items( vp.part() ) ) {
            m_part_items += j.weight();
        }
        for( const item &j : get_tools( vp.part() ) ) {
            m_part_items += j.weight();
        }
        if( vp.part().info().cargo_weight_modifier != 100 ) {
            m_part_items *= static_cast < float >( vp.part().info().cargo_weight_modifier ) / 100.0f;
        }
        if( vp.has_feature( "FURNITURE_TIEDOWN" ) &&
            vp.part().get_base().has_var( "tied_down_furniture" ) ) {
            furn_str_id carried_furniture( vp.part().get_base().get_var( "tied_down_furniture" ) );
            m_part_items += carried_furniture->mass;
        }
        m_part += m_part_items;

        if( vp.has_feature( VPFLAG_BOARDABLE ) || vp.part().has_flag( vp_flag::passenger_flag ) ) {
            const Character *p = get_passenger( i );
            const monster *z = get_monster( here,  i );
            // Sometimes flag is wrongly set, don't crash!
            m_part += p != nullptr ? p->get_weight() : 0_gram;
            m_part += z != nullptr ? z->get_weight() : 0_gram;
        }
        if( use_precalc ) {
            xf += vp.part().precalc[0].x() * m_part;
            yf += vp.part().precalc[0].y() * m_part;
        } else {
            xf += vp.mount_pos().x() * m_part;
            yf += vp.mount_pos().y() * m_part;
        }

        m_total += m_part;
    }

    const units::mass ballast = current_chassis_ballast();
    if( ballast > 0_gram ) {
        if( m_total > 0_gram ) {
            const float cx = xf / m_total;
            const float cy = yf / m_total;
            xf += cx * ballast;
            yf += cy * ballast;
        }
        m_total += ballast;
    }

    mass_cache = m_total;
    mass_dirty = false;

    // If no reall parts remain the weight is zero, and we'd end up with division by zero.
    const float x = mass_cache == 0_gram ? 0 : xf / mass_cache;
    const float y = mass_cache == 0_gram ? 0 : yf / mass_cache;
    if( use_precalc ) {
        mass_center_precalc.x() = std::round( x );
        mass_center_precalc.y() = std::round( y );
    } else {
        mass_center_no_precalc.x() = std::round( x );
        mass_center_no_precalc.y() = std::round( y );
    }

    mass_center_no_precalc_dirty = false;
}

int vehicle::get_passenger_count( bool hostile ) const
{
    int count = 0;
    for( const rider_data &rd : get_riders() ) {
        if( rd.psg->is_npc() && rd.psg->as_npc()->is_enemy() == hostile ) {
            count++;
        }
        if( rd.psg->is_monster() &&
            ( rd.psg->as_monster()->attitude( get_avatar().as_character() ) == monster_attitude::MATT_ATTACK )
            ==
            hostile ) {
            count++;
        }
    }
    return count;
}

bounding_box vehicle::get_bounding_box( bool use_precalc, bool no_fake )
{
    int min_x = INT_MAX;
    int max_x = INT_MIN;
    int min_y = INT_MAX;
    int max_y = INT_MIN;

    face.init( turn_dir );

    precalc_mounts( 0, turn_dir, point_rel_ms::zero );

    for( const tripoint_abs_ms &p : get_points( true, no_fake ) ) {
        point_rel_ms pt;
        if( use_precalc ) {
            const int i_use = 0;
            int part_idx = part_at( ( p - pos_abs() ).xy() );
            if( part_idx < 0 ) {
                continue;
            }
            pt = parts[part_idx].precalc[i_use].xy();
        } else {
            pt = ( p - pos_abs() ).xy();
        }
        if( pt.x() < min_x ) {
            min_x = pt.x();
        }
        if( pt.x() > max_x ) {
            max_x = pt.x();
        }
        if( pt.y() < min_y ) {
            min_y = pt.y();
        }
        if( pt.y() > max_y ) {
            max_y = pt.y();
        }
    }
    bounding_box b;
    b.p1 = point_rel_ms( min_x, min_y );
    b.p2 = point_rel_ms( max_x, max_y );
    return b;
}

vehicle_part &vehicle::part( int part_num )
{
    return parts[part_num];
}

const vehicle_part &vehicle::part( int part_num ) const
{
    return parts[part_num];
}

int vehicle::get_non_fake_part( const int part_num ) const
{
    if( part_num < 0 || part_num >= part_count() ) {
        debugmsg( "get_non_fake_part(%d) returning -1 on '%s', which has %d parts.",
                  part_num, disp_name(), parts.size() );
        return -1;
    }
    const vehicle_part &vp = parts[part_num];
    return vp.is_fake ? vp.fake_part_to : part_num;
}

vehicle_part_range vehicle::get_all_parts() const
{
    return vehicle_part_range( const_cast < vehicle & >( *this ) );
}

int vehicle::part_count() const
{
    return static_cast < int >( parts.size() );
}

int vehicle::part_count_real() const
{
    return std::count_if( parts.begin(), parts.end(),
    []( const vehicle_part & vp ) {
        return !vp.is_fake;
    } );
}

int vehicle::part_count_real_cached() const
{
    return static_cast < int >( parts.size() - fake_parts.size() );
}

std::vector < std::reference_wrapper < const vehicle_part>> vehicle::real_parts() const
{
    std::vector < std::reference_wrapper < const vehicle_part>> ret;
    for( const vehicle_part &vp : parts ) {
        if( vp.removed || vp.is_fake ) {
            continue;
        }
        ret.emplace_back( std::ref( vp ) );
    }
    return ret;
}
std::set < int > vehicle::advance_precalc_mounts( const point_sm_ms &new_pos,
        map *here, const tripoint_bub_ms &src,
        const tripoint_rel_ms &dp, int ramp_offset, const bool adjust_pos,
        std::set < int > parts_to_move )
{
    std::set < int > smzs;
    // when a vehicle part enters the low end of a down ramp, or the high end of an up ramp,
    // it immediately translates down or up a z-level, respectively, ending up on the low
    // end of an up ramp or high end of a down ramp, respectively.  The two ends are set
    // past each other, like so:
    // (side view)  z+1   Rdh RDl
    //              z+0   RUh Rul
    // A vehicle moving left to right on z+1 drives down to z+0 by entering the ramp down low end.
    // A vehicle moving right to left on z+0 drives up to z+1 by entering the ramp up high end.
    // A vehicle moving left to right on z+0 should ideally collide into a wall before entering
    //   the ramp up high end, but even if it does, it briefly transitions to z+1 before returning
    //   to z0 by entering the ramp down low end.
    // A vehicle moving right to left on z+1 drives down to z+0 by entering the ramp down low end,
    //   then immediately returns to z+1 by entering the ramp up high end.
    // When a vehicle's pivot point transitions a z-level via a ramp, all other pre-calc points
    // make the opposite transition, so that points that were above an ascending pivot point are
    // now level with it, and parts that were level with an ascending pivot point are now below
    // it.
    // parts that enter the translation portion of a ramp on the same displacement as the
    // pivot point stay at the same relative z to the pivot point, as the ramp_offset adjustments
    // cancel out.
    // if a vehicle manages move partially up or down a ramp and then veers off course, it
    // can get split across the z-levels and continue moving, enough though large parts of the
    // vehicle are unsupported.  In that case, move the unsupported parts down until they are
    // supported.
    const bool in_flight = flight_altitude() && north_america::elevation_active();
    int index = -1;
    for( vehicle_part &prt : parts ) {
        index += 1;
        if( prt.is_real_or_active_fake() ) {
            here->clear_vehicle_point_from_cache( this, src + prt.precalc[0] );
        }
        // no parts means this is a normal horizontal or vertical move
        if( parts_to_move.empty() ) {
            prt.precalc[0] = prt.precalc[1];
            prt.world_offset[0] = prt.world_offset[1];
            // partial part movement means we're zero-ing out after missing a ramp
        } else if( adjust_pos && parts_to_move.find( index ) == parts_to_move.end() ) {
            prt.precalc[0].z() -= dp.z();
        } else if( !adjust_pos &&  parts_to_move.find( index ) != parts_to_move.end() ) {
            prt.precalc[0].z() += dp.z();
        }
        const tripoint_bub_ms chassis_point = src + dp + prt.precalc[0] -
                                              tripoint( 0, 0, prt.mount_level );
        if( !in_flight && here->has_flag( ter_furn_flag::TFLAG_RAMP_UP, chassis_point ) ) {
            prt.precalc[0].z() += 1;
        } else if( !in_flight && here->has_flag( ter_furn_flag::TFLAG_RAMP_DOWN, chassis_point ) ) {
            prt.precalc[0].z() -= 1;
        }
        prt.precalc[0].z() -= ramp_offset;
        prt.precalc[1].z() = prt.precalc[0].z();
        smzs.insert( prt.precalc[0].z() );
    }
    if( adjust_pos ) {
        if( parts_to_move.empty() ) {
            pivot_anchor[0] = pivot_anchor[1];
            pivot_rotation[0] = pivot_rotation[1];
        }
        pos = new_pos;
    }
    occupied_cache_pos = tripoint_abs_ms::invalid;
    rebuild_world_tile_parts();
    return smzs;
}

vehicle_part_with_fakes_range vehicle::get_all_parts_with_fakes( bool with_inactive ) const
{
    return vehicle_part_with_fakes_range( const_cast < vehicle & >( *this ), with_inactive );
}

item vehicle::part_to_item( map &here, const vehicle_part &vp ) const
{
    item tmp = vp.base;
    tmp.unset_flag( flag_VEHICLE );

    // Cables get special handling: their target coordinates need to remain
    // stored, and if a cable actually drops, it should be half-connected.
    // Tow cables are handled inside of invalidate_towing instead.
    if( tmp.has_flag( flag_CABLE_SPOOL ) && !tmp.has_flag( flag_TOW_CABLE ) ) {
        tmp.reset_link( false );
        const std::optional < vpart_reference > remote = get_remote_part( here, vp );
        if( remote &&
            tmp.link_to( remote->vehicle(), remote->mount_pos3(), link_state::automatic ).success() ) {
            tmp.link().t_abs_pos = vp.target.second;
        } else {
            // The linked vehicle can't be found, so this part shouldn't exist.
            tmp.set_flag( flag_NO_DROP );
        }
    }

    // quantize damage and degradation to the middle of each damage_level so that items will stack nicely
    tmp.set_damage( ( tmp.damage_level() - 0.5 ) * itype::damage_scale );
    if( get_option < bool > ( "VEHICLE_DEGRADATION_WHEN_DAMAGE" ) ) {
        tmp.set_degradation( ( static_cast < double >( tmp.degradation() ) / itype::damage_scale - 0.5 ) *
                             itype::damage_scale );
    }
    return tmp;
}

item vehicle::removed_part( map &here, const vehicle_part &vp ) const
{
    item ret = part_to_item( here, vp );
    if( vp.info().removed_item ) {
        ret.convert( *vp.info().removed_item );
    }
    return ret;
}

bool vehicle::refresh_zones()
{
    if( zones_dirty ) {
        decltype( loot_zones ) new_zones;
        for( auto const &z : loot_zones ) {
            zone_data zone = z.second;
            zone.set_vehicle_owner( *this );
            //Get the global position of the first cargo part at the relative coordinate

            const int part_idx = part_with_feature( z.first, "CARGO", false );
            if( part_idx == -1 ) {
                debugmsg( "Could not find cargo part at %d,%d,%d on vehicle %s for loot zone.  Removing loot zone.",
                          z.first.x(), z.first.y(), z.first.z(), this->name );

                // If this loot zone refers to a part that no longer exists at this location, then its unattached somehow.
                // By continuing here and not adding to new_zones, we effectively remove it
                continue;
            }
            tripoint_abs_ms zone_pos = abs_part_pos( part_idx );
            //Set the position of the zone to that part
            zone.set_position( std::pair < tripoint_abs_ms, tripoint_abs_ms > ( zone_pos, zone_pos ), false,
                               false,
                               true );
            new_zones.emplace( z.first, zone );
        }
        loot_zones = new_zones;
        zones_dirty = false;
        return true;
    }
    return false;
}

std::pair < int, double > vehicle::get_exhaust_part( int engine ) const
{
    if( engine >= 0 && engine < part_count() && tags.count( "EXHAUST_REQUIRED" ) ) {
        std::vector<int> pipes;
        std::set<int> visited;
        std::queue<int> pending;
        for( int i = 0; i < part_count(); ++i ) {
            const vehicle_part &vp = parts[i];
            if( !vp.removed && !vp.is_fake && !vp.has_flag( vp_flag::carried_flag ) && vp.is_available() &&
                vp.mount_level == parts[engine].mount_level && vp.info().has_flag( "EXHAUST_PIPE" ) ) {
                pipes.push_back( i );
                if( vp.mount == parts[engine].mount ) {
                    visited.insert( i );
                    pending.push( i );
                }
            }
        }
        int outlet = -1;
        double attenuation = 1.0;
        int leak = -1;
        int leak_distance = -1;
        while( !pending.empty() ) {
            const int current = pending.front();
            pending.pop();
            const vehicle_part &vp = parts[current];
            const point_rel_ms from_engine = vp.mount - parts[engine].mount;
            const int distance = std::abs( from_engine.x() ) + std::abs( from_engine.y() );
            if( distance > leak_distance ) {
                leak_distance = distance;
                leak = current;
            }
            for( const int muffler : mufflers ) {
                const vehicle_part &silencer = parts[muffler];
                if( !silencer.removed && !silencer.is_fake && !silencer.has_flag( vp_flag::carried_flag ) &&
                    silencer.is_available() && silencer.mount_pos3() == vp.mount_pos3() ) {
                    const double m = 1.0 - ( 1.0 - silencer.info().bonus / 100.0 ) * silencer.health_percent();
                    if( outlet < 0 || m < attenuation ) {
                        outlet = muffler;
                        attenuation = m;
                    }
                }
            }
            for( const int next : pipes ) {
                if( visited.count( next ) ) {
                    continue;
                }
                const point_rel_ms delta = parts[next].mount - vp.mount;
                const point a = vp.info().sub_size;
                const point b = parts[next].info().sub_size;
                const int reach = is_subtile() ? ( std::max( a.x, a.y ) + std::max( b.x, b.y ) ) / 2 : 1;
                if( std::abs( delta.x() ) + std::abs( delta.y() ) <= reach ) {
                    visited.insert( next );
                    pending.push( next );
                }
            }
        }
        return outlet >= 0 ? std::make_pair( outlet, attenuation ) : std::make_pair( leak, 1.0 );
    }
    double muffle = 1.0;
    double m = 0.0;
    int exhaust_part = -1;
    for( int part : mufflers ) {
        const vehicle_part &vp = parts[ part ];
        m = 1.0 - ( 1.0 - vp.info().bonus / 100.0 ) * vp.health_percent();
        if( m < muffle ) {
            muffle = m;
            exhaust_part = part;
        }
    }
    return std::make_pair( exhaust_part, muffle );
}

tripoint_bub_ms vehicle::exhaust_dest( map *here, int part ) const
{
    if( tags.count( "EXHAUST_REQUIRED" ) &&
        ( parts[part].info().has_flag( "EXHAUST_PIPE" ) ||
          ( parts[part].is_engine() && is_engine_type_combustion( parts[part] ) ) ) ) {
        return bub_part_pos( *here, parts[part] );
    }
    point_rel_ms p = parts[part].mount;
    if( is_subtile() ) {
        const int step = ( velocity < 0 ? 1 : -1 ) * std::max( 1, grid_scale );
        for( int i = 0; i < 32; ++i ) {
            const tripoint_rel_ms tile_rel( coord_translate( p ), parts[part].mount_level );
            if( parts_at_world_tile( tile_rel ).empty() ) {
                return pos_bub( *here ) + tile_rel;
            }
            p.x() += step;
        }
        return pos_bub( *here ) + tripoint_rel_ms( coord_translate( p ), parts[part].mount_level );
    }
    // Move back from engine/muffler until we find an open space
    while( relative_parts.find( p ) != relative_parts.end() ) {
        p.x() += ( velocity < 0 ? 1 : -1 );
    }
    point_rel_ms q = coord_translate( p );
    return pos_bub( *here ) + tripoint_rel_ms( q, 0 );
}

void vehicle::add_tag( const std::string &tag )
{
    tags.insert( tag );
}

bool vehicle::has_tag( const std::string &tag ) const
{
    return tags.count( tag ) > 0;
}

template < >
bool vehicle_part_with_feature_range < std::string >::matches( const size_t part ) const
{
    const vehicle_part &vp = this->vehicle().part( part );
    return !vp.removed && !vp.is_fake && vp.info().has_flag( feature_ ) &&
           ( !( part_status_flag::working & required_ ) || !vp.is_broken() ) &&
           ( !( part_status_flag::available & required_ ) || vp.is_available() ) &&
           ( !( part_status_flag::enabled & required_ ) || vp.enabled );
}

template < >
bool vehicle_part_with_feature_range < vpart_bitflags >::matches( const size_t part ) const
{
    const vehicle_part &vp = this->vehicle().part( part );
    return !vp.removed && !vp.is_fake && vp.info().has_flag( feature_ ) &&
           ( !( part_status_flag::working & required_ ) || !vp.is_broken() ) &&
           ( !( part_status_flag::available & required_ ) || vp.is_available() ) &&
           ( !( part_status_flag::enabled & required_ ) || vp.enabled );
}

bool vehicle_part_range::matches( const size_t part ) const
{
    return !this->vehicle().part( part ).is_fake;
}

bool vehicle_part_with_fakes_range::matches( const size_t part ) const
{
    return this->with_inactive_fakes_ ||
           ( static_cast < int >( part ) < this->vehicle().part_count() &&
             this->vehicle().part( part ).is_real_or_active_fake() );
}

void MapgenRemovePartHandler::add_item_or_charges(
    map *here, const tripoint_bub_ms &loc, item it, bool permit_oob )
{
    if( !here->inbounds( loc ) ) {
        if( !permit_oob ) {
            debugmsg( "Tried to put item %s on invalid tile %s during mapgen!",
                      it.tname(), loc.to_string() );
        }
        tripoint_bub_ms copy = loc;
        here->clip_to_bounds( copy );
        cata_assert( here->inbounds( copy ) ); // prevent infinite recursion
        add_item_or_charges( here, copy, std::move( it ), false );
        return;
    }
    here->add_item_or_charges( loc, std::move( it ) );
}

std::unique_ptr < talker > get_talker_for( vehicle &me )
{
    return std::make_unique < talker_vehicle > ( &me );
}
std::unique_ptr < const_talker > get_talker_for( const vehicle &me )
{
    return std::make_unique < talker_vehicle_const > ( &me );
}
std::unique_ptr < talker > get_talker_for( vehicle *me )
{
    return std::make_unique < talker_vehicle > ( me );
}
