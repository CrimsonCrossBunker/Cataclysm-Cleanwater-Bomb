#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/fire.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/item_reload.h"
#include "domains/items/itype.h"
#include "domains/map/map_field.h"
#include "sim/world/world_runtime.h"
#include "sim/map/field_rule_registry.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/mapdata.h"
#include "domains/map/maptile_fwd.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle_appliance.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_fields_scent_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vehicle_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/map/map_world_ops.h"
#include "domains/vehicles/vehicle_collision.h"

#include "domains/map/map_field_internal.h"
#include "domains/map/map.h"

static const damage_type_id damage_heat( "heat" );
static const flag_id json_flag_NO_UNLOAD( "NO_UNLOAD" );
static const furn_str_id furn_f_ash( "f_ash" );
static const itype_id itype_ash( "ash" );
static const ter_str_id ter_t_pit( "t_pit" );

using namespace map_field_processing;

void map_field_processing::field_processor_fd_electricity_impl( const tripoint_bub_ms &p,
        field_entry &cur,
        field_proc_data &pd )
{
    // Higher chance of spreading for intense fields
    int current_intensity = cur.get_field_intensity();
    if( ccb::sim::random::chance( pd.here.world(),  current_intensity * 2 ) ) {
        return;
    }

    const int spread_intensity_cap = 3 + std::max( ( current_intensity - 3 ) / 2, 0 );

    std::vector<tripoint_bub_ms> grounded_tiles;
    std::vector<tripoint_bub_ms> tiles_with_creatures;
    std::vector<tripoint_bub_ms> other_tiles;

    bool valid_candidates = false;
    for( const tripoint_bub_ms &dst : points_in_radius( p, 1 ) ) {
        if( !pd.here.inbounds( dst ) ) {
            continue;
        }
        // Skip tiles with intense fields
        const field_type_str_id &field_type = ccb::domains::maps::get_applicable_electricity_field( pd.here,
                                              dst );
        if( field_entry *field = pd.here.get_field( dst, field_type ) ) {
            if( field->get_field_intensity() >= spread_intensity_cap ) {
                continue;
            }
        }

        if( pd.here.impassable( dst ) ) {
            grounded_tiles.push_back( dst );
        } else {
            ccb::sim::WorldRuntime *const wr = pd.here.world();
            if( wr != nullptr && wr->creatures() != nullptr && wr->creatures()->creature_at( dst ) ) {
                tiles_with_creatures.push_back( dst );
            } else {
                other_tiles.push_back( dst );
            }
        }
        valid_candidates = true;
    }

    if( !valid_candidates ) {
        return;
    }

    const bool here_impassable = pd.here.impassable( p );
    int grounded_weight = here_impassable ? 1 : 6;
    int creature_weight = here_impassable ? 5 : 6;
    int other_weight = here_impassable ? 0 : 1;

    std::vector<tripoint_bub_ms> *target_vector = nullptr;
    while( current_intensity > 0 ) {

        if( here_impassable && ccb::sim::random::chance( pd.here.world(),  3 ) ) {
            // Electricity in impassable tiles will find a way to the ground sometimes
            cur.set_field_intensity( --current_intensity );
            continue;
        }

        const int vector_choice = bucket_index_from_weight_list( std::vector<int>( {
            grounded_tiles.empty() ? 0 : grounded_weight,
            tiles_with_creatures.empty() ? 0 : creature_weight,
            other_tiles.empty() ? 0 : other_weight
        } ) );

        switch( vector_choice ) {
            default:
            case 0:
                if( here_impassable && !ccb::sim::random::chance( pd.here.world(),  5 ) ) {
                    return;
                }
                target_vector = &grounded_tiles;
                break;
            case 1:
                target_vector = &tiles_with_creatures;
                break;
            case 2:
                target_vector = &other_tiles;
                break;
        }

        if( target_vector->empty() ) {
            return;
        }

        int vector_index = ccb::sim::random::range( pd.here.world(),  0, target_vector->size() - 1 );
        auto target_it = target_vector->begin() + vector_index;
        tripoint_bub_ms target_point = *target_it;

        const field_type_str_id &field_type = ccb::domains::maps::get_applicable_electricity_field( pd.here,
                                              target_point );

        // Intensify target field if it exists, create a new one otherwise
        if( field_entry *target_field = pd.here.get_field( target_point, field_type ) ) {
            int target_field_intensity = target_field->get_field_intensity();
            target_field->set_field_intensity( ++target_field_intensity );
            if( target_field_intensity >= spread_intensity_cap ) {
                target_vector->erase( target_it );
            }
        } else {
            pd.here.add_field( target_point, field_type, 1, cur.get_field_age() + 1_turns );
        }

        cur.set_field_intensity( --current_intensity );

        if( ccb::sim::random::chance( pd.here.world(),  current_intensity * 2 ) ) {
            // Weaker fields have a harder time spreading
            break;
        }
    }
}

static double compute_boiler_fuel_grams( const item &fuel, const units::mass old_weight,
        const units::mass new_weight, const int old_burnt, const bool destroyed )
{
    if( fuel.count_by_charges() ) {
        return units::to_gram( old_weight - new_weight );
    }
    if( !destroyed && fuel.burnt <= old_burnt ) {
        return 0.0;
    }
    // Non-charge items only lose item mass when burning destroys them.
    const int threshold = std::max(
                              1, 3 * static_cast<int>( ccb::domains::items::base_volume( fuel ) / 250_ml ) );
    const int progress = destroyed ? threshold : std::min( threshold, fuel.burnt );
    const double fraction = static_cast<double>( std::max( 0, progress - old_burnt ) ) / threshold;
    return units::to_gram( old_weight ) * fraction;
}

static void fire_burn_items_on_tile( map &here, const tripoint_bub_ms &p, const field_entry &cur,
                                     const bool can_spread, const bool wood_boiler,
                                     int &smoke, time_duration &time_added )
{
    map_stack items_here = here.i_at( p );
    std::vector<item> new_content;
    for( auto it = items_here.begin(); it != items_here.end(); ) {
        if( ccb::domains::items::will_explode_in_fire( *it ) ) {
            item copy = *it;
            it = items_here.erase( it );
            if( ccb::domains::items::detonate( copy, p, new_content ) ) {
                it = items_here.begin();
            }
        } else {
            ++it;
        }
    }

    fire_data frd( cur.get_field_intensity(), !can_spread );
    const int max_consume = cur.get_field_intensity() * 2;
    int consumed = 0;
    double boiler_fuel_grams = 0.0;

    for( auto fuel = items_here.begin(); fuel != items_here.end() && consumed < max_consume; ) {
        const units::mass old_weight = fuel->weight( false );
        const int old_burnt = fuel->burnt;
        const float old_fuel = frd.fuel_produced;
        const bool destroyed = ccb::domains::items::burn( *fuel, frd, calendar::now( here.world() ) );
        const units::mass new_weight = destroyed ? 0_gram : fuel->weight( false );
        if( old_weight != new_weight ) {
            ccb::domains::maps::create_burnproducts( here, p, *fuel, old_weight - new_weight );
        }
        if( wood_boiler && frd.fuel_produced > old_fuel ) {
            boiler_fuel_grams += compute_boiler_fuel_grams(
                                     *fuel, old_weight, new_weight, old_burnt, destroyed );
        }
        if( destroyed ) {
            if( !fuel->has_flag( json_flag_NO_UNLOAD ) ) {
                for( item *it : fuel->all_items_top() ) {
                    if( !ccb::domains::items::is_irremovable( *it ) ) {
                        new_content.emplace_back( *it );
                    }
                }
            }
            fuel = items_here.erase( fuel );
            consumed++;
        } else {
            ++fuel;
        }
    }

    here.spawn_items( p, new_content );
    smoke = roll_remainder( here.world(),  frd.smoke_produced );
    time_added = 1_turns * roll_remainder( here.world(),  frd.fuel_produced );
    if( boiler_fuel_grams > 0.0 ) {
        record_wood_boiler_burn( here, p, boiler_fuel_grams );
    }
}

static bool fire_burn_terrain_and_fall( map &here, const tripoint_bub_ms &p, field_entry &cur,
                                        const ter_t &ter, const furn_t &frn, const int windpower,
                                        int &smoke, time_duration &time_added )
{
    using ccb::sim::map::FireBurnPlan;
    if( ter.has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ) {
        cur.set_field_age( cur.get_field_age() + 4_minutes );
    }

    const int intensity = cur.get_field_intensity();
    const auto add_flammable_feed = [&]( const bool hard ) {
        time_added += 1_turns * FireBurnPlan::terrain_fuel_turns( intensity, hard );
        smoke += FireBurnPlan::terrain_smoke( windpower );
    };

    if( ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_FLAMMABLE ) ) {
        add_flammable_feed( false );
        if( intensity > 1 && ccb::sim::random::chance( here.world(),  200 - intensity * 50 ) ) {
            ccb::domains::maps::bash( here, p, 999, false, true, true );
        }
    } else if( ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_FLAMMABLE_HARD ) &&
               ccb::sim::random::chance( here.world(),  3 ) ) {
        add_flammable_feed( true );
        if( intensity > 1 && ccb::sim::random::chance( here.world(),  200 - intensity * 50 ) ) {
            ccb::domains::maps::bash( here, p, 999, false, true, true );
        }
    } else if( ter.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ) {
        add_flammable_feed( false );
        if( intensity > 1 && ccb::sim::random::chance( here.world(),  200 - intensity * 50 ) ) {
            ccb::domains::maps::bash( here, p, 999, false, true, true );
            here.spawn_item( p, itype_ash, 1, ccb::sim::random::range( here.world(),  10, 1000 ) );
        }
    } else if( frn.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ) {
        add_flammable_feed( false );
        if( intensity > 1 && ccb::sim::random::chance( here.world(),  200 - intensity * 50 ) ) {
            here.furn_set( p, furn_f_ash );
            here.add_item_or_charges( p, item( itype_ash ) );
        }
    } else if( ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) && p.z() > here.min_z() ) {
        const tripoint_bub_ms dst = p + tripoint::below;
        if( ccb::domains::maps::valid_move( here, p, dst, true, true ) ) {
            maptile dst_tile = ccb::domains::maps::maptile_at_internal( here, dst );
            field_entry *fire_there = dst_tile.find_field( ::fd_fire );
            if( !fire_there ) {
                here.add_field( dst, ::fd_fire, 1, 0_turns, true, cur.get_effect_source() );
                cur.mod_field_intensity( -1 );
            } else {
                int new_intensity = std::max( intensity, fire_there->get_field_intensity() );
                if( new_intensity < 3 && intensity == fire_there->get_field_intensity() ) {
                    new_intensity++;
                }
                if( fire_there->get_field_intensity() < 3 || ccb::sim::random::chance( here.world(),  10 ) ) {
                    cur.set_field_intensity( intensity - 1 );
                }
                fire_there->set_field_intensity( new_intensity );
            }
            return true;
        }
    }
    return false;
}

static void fire_boost_or_grow_intensity(
    const ccb::sim::WorldRuntime *world,
    std::array<std::pair<tripoint_bub_ms, maptile>, 8> &neighs,
    const std::vector<size_t> &neighbour_vec, field_entry &cur,
    const bool sheltered, const int windpower, const bool in_pit, int &adjacent_fires )
{
    if( cur.get_field_intensity() > 1 && ccb::sim::random::chance( world,  3 ) ) {
        const bool use_all = sheltered || windpower < 5;
        const size_t total = use_all ? neighs.size() : neighbour_vec.size();
        const size_t end_it = static_cast<size_t>( ccb::sim::random::range( world,  0, total - 1 ) );
        for( size_t i = ( end_it + 1 ) % total, count = 0;
             count != total && cur.get_field_age() < 0_turns;
             i = ( i + 1 ) % total, count++ ) {
            maptile &dst = neighs[use_all ? i : neighbour_vec[i]].second;
            field_entry *dstfld = dst.find_field( ::fd_fire );
            if( dstfld &&
                ( dstfld->get_field_intensity() <= cur.get_field_intensity() ||
                  dstfld->get_field_age() > cur.get_field_age() ) &&
                ( in_pit == ( dst.get_ter() == ter_t_pit ) ) ) {
                if( dstfld->get_field_intensity() < 2 ) {
                    dstfld->mod_field_intensity( 1 );
                }
                dstfld->mod_field_age( -5_minutes );
                cur.set_field_age( cur.get_field_age() + 5_minutes );
            }
            if( dstfld ) {
                adjacent_fires++;
            }
        }
    } else if( cur.get_field_age() < 0_turns && cur.get_field_intensity() < 3 ) {
        const int age_minutes = to_minutes<int>( cur.get_field_age() );
        if( cur.get_field_age() >= -500_minutes ) {
            for( auto &neigh : neighs ) {
                if( neigh.second.get_field().find_field( ::fd_fire ) ) {
                    adjacent_fires++;
                }
            }
        }
        const int maximum_intensity =
            ccb::sim::map::FireBurnPlan::max_fire_intensity( age_minutes, adjacent_fires );
        if( cur.get_field_intensity() < maximum_intensity && cur.get_field_age() < 0_turns ) {
            cur.set_field_intensity( cur.get_field_intensity() + 1 );
            cur.set_field_age( cur.get_field_age() + 10_minutes * cur.get_field_intensity() );
        }
    }
}

static void fire_spread_to_neighbors(
    map &here, const tripoint_bub_ms &p, field_entry &cur,
    std::array<std::pair<tripoint_bub_ms, maptile>, 8> &neighs,
    const std::vector<size_t> &neighbour_vec, const bool sheltered,
    const int windpower, const bool can_spread, const bool in_pit )
{
    if( ( cur.get_field_intensity() == 3 ||
          here.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) ) && p.z() < here.max_z() ) {
        const tripoint_bub_ms dst_p = p + tripoint::above;
        maptile dst = ccb::domains::maps::maptile_at_internal( here, dst_p );
        const ter_t &dst_ter = dst.get_ter_t();
        if( dst_ter.has_flag( ter_furn_flag::TFLAG_NO_FLOOR ) ||
            dst_ter.has_flag( ter_furn_flag::TFLAG_FLAMMABLE ) ||
            dst_ter.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH ) ||
            dst_ter.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_HARD ) ) {
            if( field_entry *nearfire = dst.find_field( ::fd_fire ) ) {
                nearfire->mod_field_age( -2_turns );
            } else {
                here.add_field( dst_p, ::fd_fire, 1, 0_turns, true, cur.get_effect_source() );
            }
        }
    }

    const bool use_all = sheltered || windpower < 5;
    const size_t total = use_all ? neighs.size() : neighbour_vec.size();
    const size_t end_i = static_cast<size_t>( ccb::sim::random::range( here.world(),  0, total - 1 ) );
    for( size_t i = ( end_i + 1 ) % total, count = 0; count != total; i = ( i + 1 ) % total, count++ ) {
        if( ccb::sim::random::chance( here.world(),  cur.get_field_intensity() * 2 ) ) {
            continue;
        }
        if( !use_all && neighbour_vec.empty() ) {
            continue;
        }
        const size_t idx = use_all ? i : neighbour_vec[i];
        tripoint_bub_ms &dst_p = neighs[idx].first;
        maptile &dst = neighs[idx].second;
        if( dst.find_field( ::fd_fire ) ) {
            continue;
        }

        field_entry *nearwebfld = dst.find_field( fd_web );
        const int spread_chance = ccb::sim::map::FireBurnPlan::spread_chance_percent(
                                      cur.get_field_intensity(), nearwebfld != nullptr );
        const ter_t &dster = dst.get_ter_t();
        const furn_t &dsfrn = dst.get_furn_t();
        const int power = cur.get_field_intensity() + ccb::sim::random::chance( here.world(),  5 );
        if( can_spread && ccb::sim::random::range( here.world(),  1, 100 ) < spread_chance &&
            ( in_pit == ( dster.id.id() == ter_t_pit ) ) &&
            (
                ( power >= 2 && ter_furn_has_flag( dster, dsfrn, ter_furn_flag::TFLAG_FLAMMABLE ) &&
                  ccb::sim::random::chance( here.world(),  2 ) ) ||
                ( power >= 2 && ter_furn_has_flag( dster, dsfrn, ter_furn_flag::TFLAG_FLAMMABLE_ASH ) &&
                  ccb::sim::random::chance( here.world(),  2 ) ) ||
                ( power >= 3 && ter_furn_has_flag( dster, dsfrn, ter_furn_flag::TFLAG_FLAMMABLE_HARD ) &&
                  ccb::sim::random::chance( here.world(),  5 ) ) ||
                nearwebfld ||
                ( ccb::sim::random::chance( here.world(),  5 ) && dst.get_item_count() > 0 &&
                  ccb::domains::maps::flammable_items_at( here, p + eight_horizontal_neighbors[i] ) )
            ) ) {
            if( here.add_field( dst_p, ::fd_fire, 1, 2_minutes, true, cur.get_effect_source() ) ) {
                cur.set_field_age( cur.get_field_age() + 1_minutes );
            }
            if( nearwebfld ) {
                nearwebfld->set_field_intensity( 0 );
            }
        }
    }
}

static void fire_emit_smoke_and_hot_air( map &here, const tripoint_bub_ms &p,
        const field_entry &cur, const ter_t &ter, const furn_t &frn,
        const bool wood_boiler, const int windpower, const int smoke, const int adjacent_fires )
{
    if( !wood_boiler && !ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_SUPPRESS_SMOKE ) &&
        ccb::sim::random::range( here.world(),  0, 100 - windpower ) <= smoke &&
        ccb::sim::random::range( here.world(),  3, 35 ) < cur.get_field_intensity() * 10 ) {
        bool smoke_up = p.z() < here.max_z();
        if( smoke_up ) {
            const tripoint_bub_ms up{ p + tripoint::above };
            if( here.has_flag_ter( ter_furn_flag::TFLAG_NO_FLOOR, up ) ) {
                here.add_field( up, fd_smoke, ccb::sim::random::range( here.world(),  1,
                                cur.get_field_intensity() ), 0_turns, false );
            } else {
                smoke_up = false;
            }
        }
        if( !smoke_up ) {
            here.add_field( p, fd_smoke, cur.get_field_intensity(), 0_turns, false );
        }
    }
    if( adjacent_fires < 5 && ccb::sim::random::range( here.world(),  0, 4 - adjacent_fires ) ) {
        ccb::domains::maps::create_hot_air( here, p, cur.get_field_intensity() );
    }
}

void field_processor_fd_fire( const tripoint_bub_ms &p, field_entry &cur, field_proc_data &pd )
{
    map &here = pd.here;
    maptile &map_tile = pd.map_tile;
    const oter_id om_ter = pd.om_ter;

    cur.set_field_age( std::max( -24_hours, cur.get_field_age() ) );
    ccb::sim::WorldRuntime *const wr = here.world();
    cata_assert( wr != nullptr && wr->weather() != nullptr );
    const bool sheltered = ccb::domains::game::is_sheltered( *wr, p );
    weather_manager &weather = *wr->weather();
    const int winddirection = weather.winddirection;
    const int windpower = get_local_windpower( &here, weather.windspeed, om_ter, here.get_abs( p ),
                          winddirection, sheltered );
    const ter_t &ter = map_tile.get_ter_t();
    const furn_t &frn = map_tile.get_furn_t();

    const bool is_sealed = ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_SEALED ) &&
                           !ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_ALLOW_FIELD_EFFECT );
    int smoke = 0;
    time_duration time_added = 0_turns;
    const bool wood_boiler = has_wood_boiler( here, p );
    const bool can_spread = !wood_boiler &&
                            !ter_furn_has_flag( ter, frn, ter_furn_flag::TFLAG_FIRE_CONTAINER );
    // A contained fire does not consume the terrain beneath its firebox.
    const bool can_burn = can_spread && ( ter.is_flammable() || frn.is_flammable() );

    if( !is_sealed && map_tile.get_item_count() > 0 ) {
        fire_burn_items_on_tile( here, p, cur, can_spread, wood_boiler, smoke, time_added );
    }

    int part;
    if( vehicle *veh = ccb::domains::maps::veh_at_internal( here, p, part ) ) {
        if( !wood_boiler ) {
            ccb::domains::vehicles::collision::damage(
                *veh, here, part,
                ccb::sim::map::FireBurnPlan::vehicle_heat_damage( cur.get_field_intensity() ),
                damage_heat, true );
        }
    }
    if( can_burn &&
        fire_burn_terrain_and_fall( here, p, cur, ter, frn, windpower, smoke, time_added ) ) {
        return;
    }

    if( time_added != 0_turns ) {
        cur.set_field_age( cur.get_field_age() - time_added );
    } else if( can_burn ) {
        cur.mod_field_age( 10_seconds * cur.get_field_intensity() );
    }

    auto neighs = ccb::domains::maps::get_neighbors( here, p );
    auto maptiles = ccb::domains::maps::get_wind_blockers( here, winddirection, p );
    const maptile &remove_tile = std::get<0>( maptiles );
    const maptile &remove_tile2 = std::get<1>( maptiles );
    const maptile &remove_tile3 = std::get<2>( maptiles );
    std::vector<size_t> neighbour_vec;
    neighbour_vec.reserve( neighs.size() );
    const size_t end_it = static_cast<size_t>( ccb::sim::random::range( here.world(),  0,
                          neighs.size() - 1 ) );
    for( size_t i = ( end_it + 1 ) % neighs.size(), count = 0;
         count != neighs.size(); i = ( i + 1 ) % neighs.size(), count++ ) {
        const maptile &neigh = neighs[i].second;
        if( ( neigh.pos().x() != remove_tile.pos().x() && neigh.pos().y() != remove_tile.pos().y() ) ||
            ( neigh.pos().x() != remove_tile2.pos().x() && neigh.pos().y() != remove_tile2.pos().y() ) ||
            ( neigh.pos().x() != remove_tile3.pos().x() && neigh.pos().y() != remove_tile3.pos().y() ) ||
            ccb::sim::random::ratio( here.world(),  1, std::max( 2, windpower ) ) ) {
            neighbour_vec.push_back( i );
        }
    }

    const bool in_pit = ter.id.id() == ter_t_pit;
    int adjacent_fires = 0;
    if( can_spread ) {
        fire_boost_or_grow_intensity( here.world(), neighs, neighbour_vec, cur, sheltered, windpower,
                                      in_pit,
                                      adjacent_fires );
    }
    fire_spread_to_neighbors( here, p, cur, neighs, neighbour_vec, sheltered, windpower, can_spread,
                              in_pit );
    fire_emit_smoke_and_hot_air( here, p, cur, ter, frn, wood_boiler, windpower, smoke,
                                 adjacent_fires );
}
