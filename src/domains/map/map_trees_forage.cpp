#include "map_internal.h"
#include "domains/worldgen/plant_climate.h"
#include "sim/world/world_runtime.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/systems/rng.h"

static const itype_id itype_maple_sap( "maple_sap" );
static const ter_str_id ter_t_stump( "t_stump" );
static const ter_str_id ter_t_tree_maple_tapped( "t_tree_maple_tapped" );
static const ter_str_id ter_t_trunk( "t_trunk" );


void ccb::domains::maps::restock_fruits( map &map_self,  const tripoint_bub_ms &p, const time_duration &time_since_last_actualize )
{
    const ter_t &ter = map_self.ter( p ).obj();
    if( !ter.has_flag( ter_furn_flag::TFLAG_HARVESTED ) ) {
        return; // Already harvestable. Do nothing.
    }
    if( ter.fruit_climate && has_local_fruit_climate( map_self.world(), map_self.get_abs( p ) ) ) {
        const auto ripe = local_fruit_ripe_day( map_self.world(), *ter.fruit_climate,
                                                map_self.get_abs( p ) );
        if( ripe &&
            local_fruit_is_ripe( map_self.world(), *ter.fruit_climate, map_self.get_abs( p ),
                                 calendar::now( map_self.world() ) ) ) {
            const time_duration year = calendar::year_length( map_self.world() );
            const double days = regional_climate::model_year_days;
            const time_duration opening = year * ( *ripe / days );
            const time_duration since_opening = ( time_past_new_year( map_self.world(), calendar::now(
                    map_self.world() ) ) - opening +
                                                  2 * year ) % year;
            if( time_since_last_actualize > since_opening ) {
                map_self.ter_set( p, ter.transforms_into );
            }
        }
        return;
    }
    // Make it harvestable again if the last actualization was during a different season or year.
    const time_point last_touched = calendar::now( map_self.world() ) - time_since_last_actualize;
    if( season_of_year( map_self.world(), calendar::now( map_self.world() ) ) !=
        season_of_year( map_self.world(), last_touched ) ||
        time_since_last_actualize >= calendar::season_length( map_self.world() ) ) {
        map_self.ter_set( p, ter.transforms_into );
    }
}


void ccb::domains::maps::produce_sap( map &map_self,  const tripoint_bub_ms &p, const time_duration &time_since_last_actualize )
{
    if( time_since_last_actualize <= 0_turns ) {
        return;
    }

    if( !( map_self.ter( p ) == ter_t_tree_maple_tapped ) ) {
        return;
    }

    // Amount of maple sap liters produced per season per tap
    static const int maple_sap_per_season = 56;

    // How many turns to produce 1 charge (250 ml) of sap?
    const time_duration producing_length = 0.75 * calendar::season_length( map_self.world() );

    const time_duration turns_to_produce = producing_length / ( maple_sap_per_season * 4 );

    // How long of this time_since_last_actualize have we been in the producing period (late winter, early spring)?
    time_duration time_producing = 0_turns;

    if( time_since_last_actualize >= calendar::year_length( map_self.world() ) ) {
        time_producing = producing_length;
    } else {
        // We are only producing sap on the intersection with the sap producing season.
        const time_duration early_spring_end = 0.5f * calendar::season_length( map_self.world() );
        const time_duration late_winter_start = 3.75f * calendar::season_length( map_self.world() );

        const time_point last_actualize = calendar::now( map_self.world() ) - time_since_last_actualize;
        const time_duration last_actualize_tof = time_past_new_year( map_self.world(), last_actualize );
        bool last_producing = last_actualize_tof >= late_winter_start ||
                              last_actualize_tof < early_spring_end;
        const time_duration current_tof = time_past_new_year( map_self.world(),
                                          calendar::now( map_self.world() ) );
        bool current_producing = current_tof >= late_winter_start ||
                                 current_tof < early_spring_end;

        const time_duration non_producing_length = 3.25 * calendar::season_length( map_self.world() );

        if( last_producing && current_producing ) {
            if( time_since_last_actualize < non_producing_length ) {
                time_producing = time_since_last_actualize;
            } else {
                time_producing = time_since_last_actualize - non_producing_length;
            }
        } else if( !last_producing && !current_producing ) {
            if( time_since_last_actualize > non_producing_length ) {
                time_producing = time_since_last_actualize - non_producing_length;
            }
        } else if( last_producing && !current_producing ) {
            // We hit the end of early spring
            if( last_actualize_tof < early_spring_end ) {
                time_producing = early_spring_end - last_actualize_tof;
            } else {
                time_producing = calendar::year_length( map_self.world() ) - last_actualize_tof + early_spring_end;
            }
        } else if( !last_producing && current_producing ) {
            // We hit the start of late winter
            if( current_tof >= late_winter_start ) {
                time_producing = current_tof - late_winter_start;
            } else {
                time_producing = 0.25f * calendar::season_length( map_self.world() ) + current_tof;
            }
        }
    }

    int new_charges = roll_remainder( map_self.world(),  time_producing / turns_to_produce );
    // Not enough time to produce 1 charge of sap
    if( new_charges <= 0 ) {
        return;
    }

    item sap( itype_maple_sap, calendar::now( map_self.world() ) );

    if( map_self.world() != nullptr && map_self.world()->weather() != nullptr ) {
        ccb::domains::items::set_item_temperature( sap,
                map_self.world()->weather()->get_temperature( p ) );
    }
    sap.charges = new_charges;

    // Is there a proper container?
    map_stack items = map_self.i_at( p );
    for( item &it : items ) {
        if( ccb::domains::items::will_spill( it ) || ccb::domains::items::is_watertight_container( it ) ) {
            const int capacity = ccb::domains::items::get_remaining_capacity_for_liquid( it,  sap, true );
            if( capacity > 0 ) {
                sap.charges = std::min( sap.charges, capacity );

                // The environment might have poisoned the sap with animals passing by, insects, leaves or contaminants in the ground
                sap.poison = ccb::sim::random::chance( map_self.world(),  10 ) ? 1 : 0;

                it.put_in( sap, pocket_type::CONTAINER );
            }
            // Only fill up the first container.
            break;
        }
    }
}


void ccb::domains::maps::cut_down_tree( map &map_self,  tripoint_bub_ms p, point_rel_ms dir )
{
    if( !map_self.supports_zlevels() ) {
        debugmsg( "Call to cut_down_tree from a map that doesn't support zlevels." );
        return;
    }

    if( !map_self.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) ) {
        debugmsg( "Call to cut_down_tree on a tile that doesn't contain a tree." );
        return;
    }

    if( map_self.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_NO_STUMP ) ) {
        ccb::domains::maps::bash( map_self,  p, 999, false, false, true );
        // Bashable fields are handled before terrain and prevent the terrain
        // from being bashed.  Retry if the tree survived the first bash.
        if( map_self.ter( p ).obj().has_flag( ter_furn_flag::TFLAG_TREE ) ) {
            ccb::domains::maps::bash( map_self,  p, 999, false, false, true );
        }
        return;
    }

    tripoint_bub_ms to = p + 3 * dir + point( ccb::sim::random::range( map_self.world(),  -1, 1 ),
                         ccb::sim::random::range( map_self.world(),  -1, 1 ) );

    // TODO: make line_to type aware.
    std::vector<tripoint_bub_ms> tree = line_to( p, to, ccb::sim::random::range( map_self.world(),  1,
                                        8 ) );
    bool shattered_tree = false;
    const int bash_strength = 79; // arbitrary bash strength, not enough to ever destroy concrete wall
    const int bash_attempts = 1;
    for( tripoint_bub_ms &elem : tree ) {
        const ter_id original_terrain_at = map_self.ter( elem.xy() );
        bool did_bash_this_loop = false;
        if( !shattered_tree ) {
            // if this terrain is open, it's fine if we don't bash it.
            const bool open_ground = map_self.has_flag( ter_furn_flag::TFLAG_FLAT, elem );
            did_bash_this_loop = true;
            ccb::domains::maps::batter( map_self,  elem, bash_strength, bash_attempts );
            const bool smashed_thru = map_self.ter( elem.xy() ) != original_terrain_at;
            if( ( open_ground || smashed_thru ) && map_self.passable( elem.xy() ) ) {
                map_self.ter_set( elem, ter_t_trunk ); // effectively continues, no further execution this loop.
                continue;                     // but just to be sure :)
            } else {
                shattered_tree = true;
            }
        }
        // completely new if block, instead of if-else. In case we set shattered_tree in this same pass through the for-loop.
        if( shattered_tree ) {
            // Then we do some shuffling to "simulate" the trunk being destroyed.
            // We bash the terrain normally once, and we pretend the trunk itself was bashed by spawning its bash results.
            // But we never set the trunk terrain, because a lower part of the trunk was destroyed.
            if( !did_bash_this_loop ) {
                ccb::domains::maps::batter( map_self,  elem, bash_strength, bash_attempts );
            }
            // safety: trunk might not have bash data! It does right now, but maybe we remove that in the future(??)
            if( ter_t_trunk->bash ) {
                map_self.spawn_items( elem, item_group::items_from( ter_t_trunk->bash->drop_group,
                                      calendar::now( map_self.world() ) ) );
            }
        }
    }
    map_self.ter_set( p, ter_t_stump );
}
