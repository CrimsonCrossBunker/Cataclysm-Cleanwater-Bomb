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
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker_vehicle.h"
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
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_vision_ops.h"
#include "sim/world/world_runtime.h"

using namespace ccb::internal::vehicle_split;

static const damage_type_id damage_heat( "heat" );
static const damage_type_id damage_pure( "pure" );

/**
 * Smashes up a vehicle that has already been placed; used for generating
 * very damaged vehicles. Additionally, any spot where two vehicles overlapped
 * (i.e., any spot with multiple frames) will be completely destroyed, as that
 * was the collision point.
 */
void ccb::domains::vehicles::collision::damage_all_parts( vehicle &veh_self,  float hp_percent_loss_min, float hp_percent_loss_max,
                                float percent_of_parts_to_affect, point_rel_ms damage_origin,
                                float damage_size )
{
    for( vehicle_part &part : veh_self.parts ) {
        if( part.is_broken() || part.removed ) {
            continue;
        }

        std::vector<int> parts_in_square = veh_self.parts_at_relative( part.mount_pos3(), true );
        int structures_found = 0;
        for( const int square_part_index : parts_in_square ) {
            const vpart_info &vpi = veh_self.parts[square_part_index].info();
            if( vpi.location == vpart_location_structure ) {
                structures_found++;
            }
        }

        if( structures_found > 1 ) {
            for( int idx : parts_in_square ) {
                vehicle_part &vp = veh_self.parts[idx];
                vp.ammo_unset();
                veh_self.mod_hp( vp, -vp.hp() );
            }
            continue;
        }

        int roll = dice( veh_self.world(),  1, 1000 );
        int pct_af = ( percent_of_parts_to_affect * 1000.0f );
        if( roll < pct_af ) {
            double dist = damage_size == 0.0f ? 1.0f :
                          clamp( 1.0f - trig_dist( damage_origin, part.precalc[0].xy() ) /
                                 damage_size, 0.0f, 1.0f );
            // Drop by 10-120% of max HP (anything over 100 = broken)
            const float roll = rng_float( veh_self.world(),  hp_percent_loss_min * dist,
                                          hp_percent_loss_max * dist );
            if( veh_self.mod_hp( part, -part.info().durability * roll ) ) {
                part.ammo_unset();
            }
        }
    }
}

void ccb::domains::vehicles::collision::smash( vehicle &veh_self,  map &m, float hp_percent_loss_min, float hp_percent_loss_max,
                     float percent_of_parts_to_affect, point_rel_ms damage_origin, float damage_size )
{
    ccb::domains::vehicles::collision::damage_all_parts( veh_self,  hp_percent_loss_min, hp_percent_loss_max,
                      percent_of_parts_to_affect, damage_origin, damage_size );

    std::unique_ptr<RemovePartHandler> handler_ptr;
    for( int p = static_cast<int>( veh_self.parts.size() ) - 1; p >= 0; p-- ) {
        vehicle_part &part = veh_self.parts[p];
        if( part.removed ) {
            continue;
        }
        // OOB parts belong to a neighboring map; leave them alone
        if( !m.inbounds( veh_self.bub_part_pos( m, part ) ) ) {
            continue;
        }
        std::vector<int> parts_here = veh_self.parts_at_relative( part.mount_pos3(), true );
        for( int other_i = static_cast<int>( parts_here.size() ) - 1; other_i >= 0; other_i-- ) {
            int other_p = parts_here[other_i];
            if( p == other_p ) {
                continue;
            }
            vehicle_part &vp1 = veh_self.parts[p];
            vehicle_part &vp2 = veh_self.parts[other_p];
            const vpart_info &vpi1 = vp1.info();
            const vpart_info &vpi2 = vp2.info();

            if( vpi1.id == vpi2.id ||
                ( !vpi1.location.is_empty() && vpi1.location == vpi2.location ) ) {
                if( !handler_ptr ) {
                    if( m.is_reality_bubble() ) {
                        handler_ptr = std::make_unique<DefaultRemovePartHandler>( m );
                    } else {
                        handler_ptr = std::make_unique<MapgenRemovePartHandler>( m );
                    }
                }
                if( part.is_fake ) {
                    ccb::domains::vehicles::topology::remove_part( veh_self,  vp1, *handler_ptr );
                } else {
                    ccb::domains::vehicles::topology::remove_part( veh_self,  vp2, *handler_ptr );
                }
            }
        }
    }
}

void ccb::domains::vehicles::fuel::do_engine_damage( vehicle &veh_self,  map &here, vehicle_part &vp, int strain )
{
    strain = std::min( 25, strain );
    if( ccb::domains::vehicles::fuel::is_engine_on( veh_self,  vp ) && !ccb::domains::vehicles::fuel::is_perpetual_type( veh_self,  vp ) && ccb::domains::vehicles::fuel::engine_fuel_left( veh_self,  here, vp ) &&
        ccb::sim::random::range( here.world(),  1, 100 ) < strain ) {
        const int dmg = ccb::sim::random::range( here.world(),  0, strain * 4 );
        ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp, dmg );
        if( ccb::sim::random::chance( here.world(),  2 ) ) {
            ccb::sim::messages::push( here.world(),  _( "Your engine emits a high pitched whine." ) );
        } else {
            ccb::sim::messages::push( here.world(),  _( "Your engine emits a loud grinding sound." ) );
        }
    }
}

int ccb::domains::vehicles::collision::damage( vehicle &veh_self,  map &here, int p, int dmg, const damage_type_id &type, bool aimed )
{
    if( dmg < 1 ) {
        return dmg;
    }

    p = veh_self.get_non_fake_part( p );
    const vehicle_part &vp_initial = veh_self.part( p );
    const std::vector<int> parts_here = veh_self.parts_at_relative( vp_initial.mount_pos3(), true );
    if( parts_here.empty() ) {
        return dmg; // We ran out of non removed parts at this location already.
    }

    if( !aimed ) {
        bool found_obstacle = false;
        for( const int p_here : parts_here ) {
            const vehicle_part &vp_here = veh_self.part( p_here );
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

    int target_part = vp_initial.info().has_flag( VPFLAG_ROTOR ) ? p : random_entry( here.world(),
                      parts_here );

    // Parts integrated inside a door or board are protected by boards and closed doors
    if( veh_self.part( target_part ).info().has_flag( "BOARD_INTERNAL" ) ) {
        int strongest_board_durability = INT_MIN;
        for( const int part : parts_here ) {
            const vehicle_part &vp_here = veh_self.parts[part];
            const vpart_info &vpi_here = vp_here.info();
            if( vpi_here.has_flag( "FULL_BOARD" ) || vpi_here.has_flag( "HALF_BOARD" ) ||
                ( vpi_here.has_flag( "OPENABLE" ) && !vp_here.open ) ) {
                if( vpi_here.durability > strongest_board_durability ) {
                    target_part = part;
                    strongest_board_durability = vpi_here.durability;
                }
            }
        }
    }

    vehicle_part &vp_target = veh_self.part( target_part );
    const vpart_info &vpi_target = vp_target.info();

    const int armor_part = veh_self.part_with_feature( vp_initial.mount_pos3(), "ARMOR", true );
    if( armor_part < 0 ) { // Not covered by armor -- damage part
        return ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp_target, dmg, type );
    }

    vehicle_part &vp_armor = veh_self.part( armor_part );
    const vpart_info &vpi_armor = vp_armor.info();
    // Covered by armor -- hit both armor and part, but reduce damage by armor's reduction
    const int protection = type->no_resist ? 0 : vpi_armor.damage_reduction.at( type );
    // Parts on roof aren't protected
    const bool overhead = vpi_target.has_flag( "ROOF" ) ||
                          vpi_target.location == vpart_location_on_roof;
    // Calling damage_direct may remove the damaged part completely, therefore the
    // other index (target_part) becomes wrong if target_part > armor_part.
    // Damaging the part with the higher index first is safe, as removing a part
    // only changes indices after the removed part.
    if( armor_part < target_part ) {
        ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp_target, overhead ? dmg : dmg - protection, type );
        return ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp_armor, dmg, type );
    } else {
        const int damage_dealt = ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp_armor, dmg, type );
        ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp_target, overhead ? dmg : dmg - protection, type );
        return damage_dealt;
    }
}

void ccb::domains::vehicles::collision::damage_all( vehicle &veh_self,  map &here, int dmg1, int dmg2, const damage_type_id &type,
                          const point_rel_ms &impact )
{
    if( dmg2 < dmg1 ) {
        std::swap( dmg1, dmg2 );
    }

    if( dmg1 < 1 ) {
        return;
    }

    for( const vpart_reference &vpr : veh_self.get_all_parts() ) {
        vehicle_part &vp = vpr.part();
        const vpart_info &vpi = vp.info();
        const int distance = 1 + square_dist( vp.mount, impact );
        if( distance > 1 ) {
            int net_dmg = ccb::sim::random::range( here.world(),  dmg1, dmg2 ) / ( distance * distance );
            if( vpi.location != vpart_location_structure || !vpi.has_flag( "PROTRUSION" ) ||
                vpi.has_flag( "SHOCK_IMMUNE" ) || vpi.has_flag( "SHOCK_RESISTANT" ) ) {
                if( vpi.has_flag( "SHOCK_IMMUNE" ) ) {
                    net_dmg = 0;
                    continue;
                }
                if( vpi.has_flag( "SHOCK_RESISTANT" ) ) {
                    net_dmg = std::max( 0, net_dmg - ( vpi.bonus > 0 ? vpi.bonus : 10 ) );
                }
                const int shock_absorber = veh_self.part_with_feature( vp.mount_pos3(), "SHOCK_ABSORBER", true );
                if( shock_absorber >= 0 ) {
                    const vehicle_part &vp_shock_absorber = veh_self.part( shock_absorber );
                    net_dmg = std::max( 0, net_dmg - vp_shock_absorber.info().bonus );
                }
            }
            ccb::domains::vehicles::collision::damage_direct( veh_self,  here, vp, net_dmg, type );
        }
    }
}

int ccb::domains::vehicles::collision::break_off( vehicle &veh_self,  map &here, vehicle_part &vp, int dmg )
{
    const vpart_info &vpi = vp.info();
    /* Already-destroyed part - chance it could be torn off into pieces.
     * Chance increases with damage, and decreases with part max durability
     * (so lights, etc are easily removed; frames and plating not so much) */
    if( ccb::sim::random::range( here.world(),  0, vpi.durability / 10 ) >= dmg ) {
        return dmg;
    }
    const tripoint_bub_ms pos = veh_self.bub_part_pos( here, vp );
    const ccb::sim::WorldRuntime *const wr = here.world() != nullptr ? here.world() :
            veh_self.world();
    const auto scatter_parts = [&]( const vehicle_part & pt ) {
        for( const item &piece : pt.pieces_for_broken_part( calendar::now( here.world() ) ) ) {
            // inside the loop, so each piece goes to a different place
            // TODO: this may spawn items behind a wall
            const tripoint_bub_ms where = random_entry( here.world(),  here.points_in_radius( pos,
                                          SCATTER_DISTANCE ) );
            // TODO: balance audit, ensure that less pieces are generated than one would need
            // to build the component (smash a vehicle box that took 10 lumps of steel,
            // find 12 steel lumps scattered after atom-smashing it with a tree trunk)
            if( !veh_self.magic ) {
                here.add_item_or_charges( where, piece );
            }
        }
    };
    std::unique_ptr < RemovePartHandler > handler_ptr;
    if( here.is_reality_bubble() ) { // TODO: Refine logic to determine whether it's mapgen or game play.
        handler_ptr = std::make_unique < DefaultRemovePartHandler > ( here );
    } else {
        handler_ptr = std::make_unique < MapgenRemovePartHandler > ( here );
    }
    if( vpi.location == vpart_location_structure ) {
        // For structural parts, remove other parts first
        std::vector<int> parts_in_square = veh_self.parts_at_relative( vp.mount_pos3(), true );
        for( int index = parts_in_square.size() - 1; index >= 0; index-- ) {
            vehicle_part &vp_here = veh_self.parts[parts_in_square[index]];
            const vpart_info &vpi_here = vp_here.info();
            if( &vp_here == &vp ) {
                continue; // Ignore the frame being destroyed
            } else if( vpi_here.has_flag( "TOW_CABLE" ) ) {
                // Tow cables - remove it in one piece, remove remote part, and remove towing data
                add_msg_if_player_sees( wr, pos, m_bad, _( "The %1$s's %2$s is disconnected!" ),
                                        veh_self.name, vp_here.name() );
                ccb::domains::vehicles::kinematics::invalidate_towing( veh_self,  here, true );
            } else if( vpi_here.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                // Electrical cables - remove it in one piece and remove remote part
                add_msg_if_player_sees( wr, pos, m_bad, _( "The %1$s's %2$s is disconnected!" ),
                                        veh_self.name, vp_here.name() );
                here.add_item_or_charges( pos, ccb::domains::vehicles::topology::part_to_item( veh_self,  here, vp_here ) );
                ccb::domains::vehicles::topology::remove_remote_part( veh_self,  here, vp_here );
            } else if( vp_here.is_broken() ) {
                // Tearing off a broken part - break it up
                add_msg_if_player_sees( wr, pos, m_bad, _( "The %1$s's %2$s breaks into pieces!" ),
                                        veh_self.name, vp_here.name() );
                scatter_parts( vp_here );
            } else {
                // Intact (but possibly damaged) part - remove it in one piece
                add_msg_if_player_sees( wr, pos, m_bad, _( "The %1$s's %2$s is torn off!" ),
                                        veh_self.name, vp_here.name() );
                if( !veh_self.magic ) {
                    here.add_item_or_charges( pos, ccb::domains::vehicles::topology::part_to_item( veh_self,  here, vp_here ) );
                }
            }
            ccb::domains::vehicles::topology::remove_part( veh_self,  vp_here, *handler_ptr );
        }
        // After clearing the frame, remove it.
        add_msg_if_player_sees( wr, pos, m_bad, _( "The %1$s's %2$s is destroyed!" ), veh_self.name,
                                vp.name() );
        scatter_parts( vp );
        ccb::domains::vehicles::topology::remove_part( veh_self,  vp, *handler_ptr );
        ccb::domains::vehicles::topology::find_and_split_vehicles( veh_self,  here, { veh_self.index_of_part( &vp, /* include_removed = */ true ) } );
    } else {
        if( vpi.has_flag( "TOW_CABLE" ) ) {
            // Tow cables - remove it in one piece, remove remote part, and remove towing data
            add_msg_if_player_sees( wr, pos, m_bad, _( "The %1$s's %2$s is disconnected!" ),
                                    veh_self.name, vp.name() );
            ccb::domains::vehicles::kinematics::invalidate_towing( veh_self,  here, true );
        } else if( vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
            // Electrical cables - remove it in one piece and remove remote part
            add_msg_if_player_sees( wr, pos, m_bad, _( "The %1$s's %2$s is disconnected!" ),
                                    veh_self.name, vp.name() );
            here.add_item_or_charges( pos, ccb::domains::vehicles::topology::part_to_item( veh_self,  here, vp ) );
            ccb::domains::vehicles::topology::remove_remote_part( veh_self,  here, vp );
        } else {
            //Just break it off
            add_msg_if_player_sees( wr, pos, m_bad, _( "The %1$s's %2$s is destroyed!" ),
                                    veh_self.name, vp.name() );
            scatter_parts( vp );
        }
        const tripoint_rel_ms position = vp.mount_pos3();
        ccb::domains::vehicles::topology::remove_part( veh_self,  vp, *handler_ptr );

        // remove parts for which required flags are not present anymore
        if( !vpi.get_flags().empty() ) {
            const std::vector < int > parts_here = veh_self.parts_at_relative( position, false );
            for( const int part : parts_here ) {
                vehicle_part &vp_here = veh_self.parts[part];
                const vpart_info &vpi_here = vp_here.info();
                bool remove = false;
                for( const std::string &flag : vpi_here.get_flags() ) {
                    const std::string &required_flag = json_flag::get( flag ).requires_flag();
                    if( !required_flag.empty() ) {
                        remove = true;
                        for( const int elem : parts_here ) {
                            if( veh_self.parts[elem].info().has_flag( required_flag ) ) {
                                remove = false;
                                continue;
                            }
                        }
                    }
                }
                if( remove ) {
                    if( vpi_here.has_flag( "TOW_CABLE" ) ) {
                        ccb::domains::vehicles::kinematics::invalidate_towing( veh_self,  here, true );
                    } else {
                        if( vpi_here.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                            ccb::domains::vehicles::topology::remove_remote_part( veh_self,  here, vp_here );
                        }
                        here.add_item_or_charges( pos, ccb::domains::vehicles::topology::part_to_item( veh_self,  here, vp_here ) );
                        ccb::domains::vehicles::topology::remove_part( veh_self,  vp_here, *handler_ptr );
                    }
                }
            }
        }
    }

    return dmg;
}

bool ccb::domains::vehicles::collision::explode_fuel( vehicle &veh_self,  map &here, vehicle_part &vp, const damage_type_id &type )
{
    const itype_id &ft = vp.fuel_current();
    if( ft.is_null() ) {
        return false;
    }
    if( vp.is_broken() ) {
        ccb::domains::vehicles::fuel::leak_fuel( veh_self,  here, vp );
    }

    const fuel_explosion_data &data = ft->get_explosion_data();
    if( data.is_empty() ) {
        return false;
    }

    int explosion_chance = type == damage_heat ? data.explosion_chance_hot :
                           data.explosion_chance_cold;
    if( ccb::sim::random::chance( here.world(),  explosion_chance ) ) {
        const ccb::sim::WorldRuntime *const wr = veh_self.world() != nullptr ? veh_self.world() :
                here.world();
        if( wr != nullptr && wr->events() != nullptr ) {
            wr->events()->send<event_type::fuel_tank_explodes>( veh_self.name );
        }
        const int pow = 120 * ( 1 - std::exp( data.explosion_factor / -5000 *
                                              ( vp.ammo_remaining( ) * data.fuel_size_factor ) ) );
        explosion_handler::explosion( nullptr, &here, veh_self.bub_part_pos( here, vp ), pow, 0.7,
                                      data.fiery_explosion );
        veh_self.mod_hp( vp, -vp.hp() );
        vp.ammo_unset();
        return true;
    }

    return false;
}

int ccb::domains::vehicles::collision::damage_direct( vehicle &veh_self,  map &here, vehicle_part &vp, int dmg, const damage_type_id &type )
{
    if( vp.removed ) {
        return dmg; // part is already dead
    }
    const vpart_info &vpi = vp.info();
    const tripoint_bub_ms vppos = veh_self.bub_part_pos( here, vp );
    // Damage invalidates the current automated route, but a projectile impact
    // should not apply the brakes and instantly stop a moving vehicle.
    // Physical collisions still stop autodriving through the collision path.
    if( veh_self.is_autodriving ) {
        ccb::domains::vehicles::autopilot::stop_autodriving( veh_self,  false );
    }
    ccb::domains::maps::memory_cache_dec_set_dirty( here,  vppos, true );
    if( vp.is_broken() ) {
        return ccb::domains::vehicles::collision::break_off( veh_self,  here, vp, dmg );
    }

    // Parts have a minimum threshold to be damaged, durability/10.
    int dmg_threshold = std::min( VEH_PART_DMG_REDUCTION_FROM_DURABILITY_CAP, vpi.durability / 10 );
    if( dmg < dmg_threshold && type != damage_pure ) {
        // Volatile fuel still has a chance to explode.
        if( type == damage_heat && vp.is_fuel_store() ) {
            ccb::domains::vehicles::collision::explode_fuel( veh_self,  here, vp, type );
        } else if( vpi.has_flag( "FRAGILE_COMPONENTS" ) && ccb::sim::random::chance( here.world(),  5 ) ) {
            // Then any damage has a chance to cause faults, even if it would be nulled out.
            ccb::domains::items::set_random_fault_of_type( vp.base,  "mechanical_damage" );
        }

        return dmg;
    }

    if( !type->no_resist ) {
        dmg -= std::min < int > ( dmg, vpi.damage_reduction.at( type ) );
    }
    int overkill_dmg = dmg - vp.hp();
    if( veh_self.mod_hp( vp, -dmg ) ) {
        if( veh_self.is_flyable() && !veh_self.rotors.empty() && !vpi.has_flag( VPFLAG_SIMPLE_PART ) ) {
            // If we break a part, we can no longer fly the vehicle.
            ccb::domains::vehicles::kinematics::set_flyable( veh_self,  false );
        }

        veh_self.insides_dirty = true;
        veh_self.pivot_dirty = true;

        // destroyed parts lose any contained fuels, battery charges or ammo
        ccb::domains::vehicles::fuel::leak_fuel( veh_self,  here, vp );

        for( const item &e : vp.items ) {
            here.add_item_or_charges( vppos, e );
        }
        vp.items.clear();

        ccb::domains::vehicles::kinematics::invalidate_mass( veh_self );
        veh_self.coeff_air_changed = true;

        // update the fake part
        if( vp.has_fake && vp.fake_part_at < static_cast < int >( veh_self.parts.size() ) ) {
            veh_self.parts[vp.fake_part_at].base = vp.base;
        }
        // refresh cache in case the broken part has changed the status
        // do not remove fakes parts in case external vehicle part references get invalidated
        veh_self.refresh( false );
    }

    if( vp.is_fuel_store() ) {
        ccb::domains::vehicles::collision::explode_fuel( veh_self,  here, vp, type );
    } else if( vp.is_broken() && vpi.has_flag( "UNMOUNT_ON_DAMAGE" ) ) {
        const int vp_idx = veh_self.index_of_part( &vp, /* include_removed = */ true );
        monster *mon = veh_self.get_monster( here, vp_idx );
        if( mon != nullptr && mon->has_effect( effect_harnessed ) ) {
            mon->remove_effect( effect_harnessed );
        }
        if( vpi.has_flag( "TOW_CABLE" ) ) {
            ccb::domains::vehicles::kinematics::invalidate_towing( veh_self,  here, true );
        } else {
            item part_as_item = ccb::domains::vehicles::topology::part_to_item( veh_self,  here, vp );
            add_msg_if_player_sees( here.world() != nullptr ? here.world() : veh_self.world(),
                                    vppos, m_bad, _( "The %1$s's %2$s is disconnected!" ),
                                    veh_self.name, vp.name() );
            if( vpi.has_flag( VPFLAG_POWER_TRANSFER ) ) {
                ccb::domains::vehicles::topology::remove_remote_part( veh_self,  here, vp );
                part_as_item.set_damage( 0 );
            } else {
                part_as_item.set_damage( vpi.base_item.obj().damage_max() - 1 );
            }
            if( !veh_self.magic ) {
                here.add_item_or_charges( vppos, part_as_item );
            }
            if( !here.is_reality_bubble() ) { // TODO: Refine logic to determine if this is mapgen or gameplay.
                MapgenRemovePartHandler handler( here );
                ccb::domains::vehicles::topology::remove_part( veh_self,  vp, handler );
            } else {
                DefaultRemovePartHandler handler( here );
                ccb::domains::vehicles::topology::remove_part( veh_self,  vp, handler );
            }
        }
    }

    return std::max( overkill_dmg, 0 );
}

void ccb::domains::vehicles::fuel::leak_fuel( const vehicle &veh_self,  map &here, vehicle_part &pt )
{
    // only liquid fuels from non-empty tanks can leak out onto map tiles
    if( !pt.is_tank() || pt.ammo_remaining( ) <= 0 ) {
        return;
    }

    // leak in random directions but prefer closest tiles and avoid walls or other obstacles
    std::vector < tripoint_bub_ms > tiles = closest_points_first( veh_self.bub_part_pos( here, pt ), 1 );
    tiles.erase( std::remove_if( tiles.begin(), tiles.end(), [&here]( const tripoint_bub_ms & e ) {
        return !here.passable( e );
    } ), tiles.end() );

    // leak up to 1/3 of remaining fuel per iteration and continue until the part is empty
    const itype *fuel = item::find_type( pt.ammo_current() );
    while( !tiles.empty() && pt.ammo_remaining( ) ) {
        int qty = pt.ammo_consume( ccb::sim::random::range( here.world(),  0,
                                   std::max( pt.ammo_remaining( ) / 3, 1 ) ),
                                   &here, veh_self.bub_part_pos( here, pt ) );
        if( qty > 0 ) {
            here.add_item_or_charges( random_entry( here.world(),  tiles ), item( fuel,
                                      calendar::now( veh_self.world() ),
                                      qty ) );
        }
    }

    pt.ammo_unset();
}
