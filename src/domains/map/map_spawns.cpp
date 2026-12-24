#include "map_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "domains/systems/rng.h"
#include "domains/creatures/monster_weather_dormancy.h"
#include "domains/character/character.h"
#include "domains/creatures/monster.h"
static const efftype_id effect_fake_common_cold( "fake_common_cold" );
static const efftype_id effect_fake_flu( "fake_flu" );
static const species_id species_FERAL( "FERAL" );


static std::vector<tripoint_bub_ms> collect_group_spawn_locations(
    map &map_self, const tripoint_rel_sm &gp, const mongroup &group,
    ccb::sim::WorldRuntime *rt, bool ignore_sight )
{
    std::vector<tripoint_bub_ms> locations;
    Character *const player_character = rt != nullptr ? rt->primary_character() : nullptr;
    const int s_range = ( rt != nullptr && player_character != nullptr ) ?
                        std::min( HALF_MAPSIZE_X,
                                  player_character->sight_range( ccb::domains::game::light_level( *rt,
                                          player_character->posz() ) ) ) : 0;
    if( !ignore_sight &&
        ( gp.x() == 0 || gp.y() == 0 || gp.x() + 1 == MAPSIZE || gp.y() + 1 == MAPSIZE ) ) {
        ignore_sight = true;
    }
    if( player_character == nullptr || gp.z() != player_character->posz() ) {
        ignore_sight = true;
    }
    const auto allow_on_terrain = [&]( const tripoint_bub_ms & p ) {
        return map_self.passable( p ) && ccb::domains::maps::has_floor_or_water( map_self, p );
    };
    const submap *current_submap = map_self.get_submap_at_grid( gp );
    if( current_submap == nullptr ) {
        debugmsg( "Tried spawn monster group at (%d,%d,%d) but the submap is not loaded", gp.x(), gp.y(),
                  gp.z() );
        return locations;
    }
    bool ignore_terrain_checks = false;
    bool ignore_inside_checks = gp.z() < 0;
    if( current_submap->is_uniform() ) {
        const tripoint_bub_ms upper_left{ SEEX * gp.x(), SEEY * gp.y(), gp.z() };
        if( !allow_on_terrain( upper_left ) ||
            ( !ignore_inside_checks &&
              map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, upper_left ) ) ) {
            const tripoint_abs_ms glp = map_self.get_abs( upper_left );
            dbg( D_WARNING ) << "Empty locations for group " << group.type.str() <<
                             " at uniform submap " << gp.x() << "," << gp.y() << "," << gp.z() <<
                             " global " << glp.x() << "," << glp.y() << "," << glp.z();
            return locations;
        }
        ignore_terrain_checks = true;
        ignore_inside_checks = true;
    }
    creature_tracker *const creatures = rt != nullptr ? rt->creatures() : nullptr;
    for( int x = 0; x < SEEX; ++x ) {
        for( int y = 0; y < SEEY; ++y ) {
            const tripoint_bub_ms fp{ x + SEEX * gp.x(), y + SEEY * gp.y(), gp.z() };
            if( creatures != nullptr && creatures->creature_at( fp ) != nullptr ) {
                continue;
            }
            if( !ignore_terrain_checks && !allow_on_terrain( fp ) ) {
                continue;
            }
            if( !ignore_sight && map_self.sees( player_character->pos_bub(), fp, s_range ) ) {
                continue;
            }
            if( !ignore_inside_checks && map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, fp ) ) {
                continue;
            }
            locations.push_back( fp );
        }
    }
    return locations;
}

void ccb::domains::maps::spawn_monsters_submap_group( map &map_self,  const tripoint_rel_sm &gp,
        mongroup &group,
        bool ignore_sight )
{
    ccb::sim::WorldRuntime *const rt = map_self.world();
    if( group.nemesis_orphaned( rt ) ) {
        group.clear();
        return;
    }
    int pop = group.population;
    std::vector<tripoint_bub_ms> locations =
        collect_group_spawn_locations( map_self, gp, group, rt, ignore_sight );

    if( locations.empty() ) {
        // TODO: what now? there is no possible place to spawn monsters, most
        // likely because the player can see all the places.
        const tripoint_abs_ms glp = map_self.get_abs( tripoint_bub_ms( gp.x() * SEEX, gp.y() * SEEY,
                                    gp.z() ) );
        dbg( D_WARNING ) << "Empty locations for group " << group.type.str() <<
                         " at " << gp.x() << "," << gp.y() << "," << gp.z() <<
                         " global " << glp.x() << "," << glp.y() << "," << glp.z();
        // Just kill the group. It's not like we're removing existing monsters
        // Unless it's a horde - then don't kill it and let it spawn behind a tree or smoke cloud
        if( !group.horde ) {
            group.clear();
        }

        return;
    }

    if( pop ) {
        // Populate the group from its population variable.
        const tripoint_bub_ms origin = rebase_bub( coords::project_to<coords::ms>( gp ) );
        const point_abs_ms spawn_area = map_self.get_abs( origin ).xy();
        for( int m = 0; m < pop; m++ ) {
            std::vector<MonsterGroupResult> spawn_details =
                MonsterGroupManager::GetResultFromGroup( group.type, &pop, nullptr, false, nullptr, false,
                        rt );
            for( const MonsterGroupResult &mgr : spawn_details ) {
                if( !mgr.id ) {
                    continue;
                }
                monster tmp( north_america::regional_monster( rt, mgr.id, spawn_area ) );
                tmp.bind_world( rt );

                // If a monster came from a horde population, configure them to always be willing to rejoin a horde.
                if( group.horde ) {
                    tmp.set_horde_attraction( MHA_ALWAYS );
                }
                for( int i = 0; i < mgr.pack_size; i++ ) {
                    group.monsters.push_back( tmp );
                }
            }
        }
    }

    // Find horde's target submap
    for( monster &tmp : group.monsters ) {
        tmp.bind_world( rt );
        if( tmp.is_nemesis() && group.nemesis_mission_id >= 0 ) {
            tmp.mission_ids.insert( group.nemesis_mission_id );
        }
        for( int tries = 0; tries < 10 && !locations.empty(); tries++ ) {
            const tripoint_bub_ms local_pos = random_entry_removed( rt, locations );
            const tripoint_abs_ms abs_pos = map_self.get_abs( local_pos );
            if( !tmp.can_move_to( local_pos ) ) {
                continue; // target can not contain the monster
            }
            if( group.horde ) {
                // Give monster a random point near horde's expected destination
                const tripoint_sm_ms pos_in_sm( ccb::sim::random::range( rt, 0, SEEX ),
                                                ccb::sim::random::range( rt, 0, SEEY ), local_pos.z() );
                const tripoint_abs_ms rand_dest = project_combine( group.target, pos_in_sm );

                // The monster will wander to the rand_dest for several turns which is determined by the distance and interest
                const int turns = rl_dist( abs_pos, rand_dest ) + group.interest;
                tmp.wander_to( rand_dest, turns );
                add_msg_debug( debugmode::DF_MAP, "%s targeting %s", tmp.disp_name(),
                               tmp.wander_pos.to_string_writable() );
            }

            monster *const placed = rt != nullptr ?
                                    ccb::domains::game::place_critter_at( *rt, make_shared_fast<monster>( tmp ), local_pos ) : nullptr;
            if( placed ) {
                placed->on_load();
                map_self.try_attach_paired_key_to_monster( *placed );
            }
            break;
        }
    }
    // indicates the group is empty, and can be removed later
    group.clear();
}


void ccb::domains::maps::spawn_monsters_submap( map &map_self,  const tripoint_rel_sm &gp,
        bool ignore_sight, bool spawn_nonlocal )
{
    const tripoint_abs_sm submap_pos( gp + map_self.abs_sub.xy() );
    ccb::sim::WorldRuntime *const rt = map_self.world();
    overmapbuffer *const omb = rt != nullptr ? rt->overmaps() : nullptr;
    if( omb != nullptr ) {
        // Load unloaded monsters
        omb->spawn_monster( submap_pos, spawn_nonlocal );
        // Only spawn new monsters after existing monsters are loaded.
        std::vector<mongroup *> groups = omb->groups_at( submap_pos );
        for( mongroup *&mgp : groups ) {
            ccb::domains::maps::spawn_monsters_submap_group( map_self,  gp, *mgp, ignore_sight );
        }
    }

    submap *const current_submap = map_self.get_submap_at_grid( gp );
    if( current_submap == nullptr ) {
        debugmsg( "Tried spawn monsters at (%d,%d,%d) but the submap is not loaded", gp.x(), gp.y(),
                  gp.z() );
        return;
    }
    const tripoint_bub_ms gp_ms = rebase_bub( coords::project_to<coords::ms>( gp ) );

    std::vector<spawn_point> remaining_spawns;
    // The list of spawns on the submap might be updated while we are iterating it.
    // For example, `monster::on_load` -> `monster::try_reproduce` calls `map::add_spawn`.
    // Therefore, this intentionally uses old-school indexed for-loop with re-check against `.size()` each step.
    // NOLINTNEXTLINE(modernize-loop-convert)
    for( size_t sp_i = 0; sp_i < current_submap->spawns.size(); ++sp_i ) {
        const spawn_point i = current_submap->spawns[sp_i]; // intentional copy
        const tripoint_bub_ms center = gp_ms + rebase_rel( i.pos );
        const tripoint_range<tripoint_bub_ms> points = map_self.points_in_radius( center, 3 );
        int unplaced = 0;

        for( int j = 0; j < i.count; j++ ) {
            monster tmp( i.mission_id > 0 ? i.type : north_america::regional_monster(
                             rt, i.type, map_self.get_abs( center ).xy() ) );
            tmp.bind_world( rt );

            if( tmp.type->in_species( species_FERAL ) ) {
                if( ccb::sim::random::chance( map_self.world(),  100 ) ) {
                    // Same chances and duration of flu vs. cold as for the player.
                    if( ccb::sim::random::chance( map_self.world(),  6 ) ) {
                        tmp.add_effect( effect_fake_flu, ccb::sim::random::range( map_self.world(),  3_days, 10_days ) );
                    } else {
                        tmp.add_effect( effect_fake_common_cold, ccb::sim::random::range( map_self.world(),  1_days,
                                        14_days ) );
                    }
                }
            }

            mission *found_mission = ( i.mission_id > 0 && rt != nullptr && rt->missions() != nullptr ) ?
                                     rt->missions()->find( i.mission_id ) : nullptr;
            if( i.mission_id > 0 ) {
                if( found_mission != nullptr ) {
                    tmp.mission_ids = { i.mission_id };
                }
            }
            if( i.name.has_value() ) {
                tmp.unique_name = i.name.value();
            }
            if( i.friendly ) {
                tmp.make_pet();
            }
            if( !i.data.ammo.empty() ) {
                for( std::pair<itype_id, jmapgen_int> ap : i.data.ammo ) {
                    tmp.ammo.emplace( ap.first, ap.second.get() );
                }
            } else {
                tmp.ammo = tmp.type->starting_ammo;
            }

            monster *placed = rt != nullptr ?
                              ccb::domains::game::place_critter_at_or_within(
                                  *rt, make_shared_fast<monster>( tmp ),
                                  &map_self, center, points ) : nullptr;
            if( placed == nullptr && i.mission_id > 0 && rt != nullptr ) {
                const tripoint_range<tripoint_bub_ms> wide_points =
                    map_self.points_in_radius( center, 10 );
                placed = ccb::domains::game::place_critter_at_or_within(
                             *rt, make_shared_fast<monster>( tmp ),
                             &map_self, center, wide_points );
            }
            // CCB: mapgen spawns must catch up with world time, as 0.G/0.H did by calling on_load()
            // right here. The 0.I spawn-placement rework dropped that call, so in a world started
            // long after the Cataclysm freshly generated monsters stayed unevolved until the
            // reality bubble reloaded them. Only run the evolution catch-up (not the whole
            // on_load()) and leave mission targets alone so MGOAL_KILL_MONSTERS still sees its
            // original target type.
            if( placed != nullptr ) {
                if( i.mission_id > 0 && found_mission != nullptr &&
                    found_mission->get_type().goal == MGOAL_KILL_MONSTERS ) {
                    found_mission->register_kill_needed();
                }
                if( i.mission_id <= 0 ) {
                    placed->try_upgrade( false );
                }
                ccb::domains::creatures::initialize_weather_exposure( *placed );
            } else if( i.mission_id > 0 ) {
                ++unplaced;
            }
        }
        if( unplaced > 0 ) {
            spawn_point pending = i;
            pending.count = unplaced;
            remaining_spawns.push_back( std::move( pending ) );
        }
    }
    current_submap->spawns = std::move( remaining_spawns );
}


void map::spawn_monsters( bool ignore_sight, bool spawn_nonlocal,
                          const map_simulation_regions *regions )
{
    const int zmin = grid_view_.zlevels() ? min_z() : abs_sub.z();
    const int zmax = grid_view_.zlevels() ? max_z() : abs_sub.z();
    tripoint_rel_sm gp;
    int &gx = gp.x();
    int &gy = gp.y();
    int &gz = gp.z();
    for( gz = zmin; gz <= zmax; gz++ ) {
        for( gx = 0; gx < grid_view_.mapsize(); gx++ ) {
            for( gy = 0; gy < grid_view_.mapsize(); gy++ ) {
                if( !regions || regions->owns( *this, abs_sub.xy() + gp ) ) {
                    ccb::domains::maps::spawn_monsters_submap( *this,  gp, ignore_sight, spawn_nonlocal );
                }
            }
        }
    }
}


void ccb::domains::maps::clear_spawns( map &map_self )
{
    for( submap *&smap : map_self.grid_view().raw_grid() ) {
        smap->spawns.clear();
    }
}
