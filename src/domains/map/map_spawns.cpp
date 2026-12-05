#include "map_internal.h"
#include "sim/world/world_runtime.h"
#include "domains/game/world_ops.h"
#include "rng.h"
static const efftype_id effect_fake_common_cold( "fake_common_cold" );
static const efftype_id effect_fake_flu( "fake_flu" );
static const species_id species_FERAL( "FERAL" );


void ccb::domains::maps::spawn_monsters_submap_group( map &map_self,  const tripoint_rel_sm &gp, mongroup &group,
                                       bool ignore_sight )
{
    if( group.nemesis_orphaned() ) {
        group.clear();
        return;
    }
    ccb::sim::WorldRuntime *const rt = map_self.world();
    Character *const player_character = rt != nullptr ? rt->primary_character() : nullptr;
    const int s_range = ( rt != nullptr && player_character != nullptr ) ?
                        std::min( HALF_MAPSIZE_X,
                                  player_character->sight_range( ccb::domains::game::light_level( *rt,
                                          player_character->posz() ) ) ) : 0;
    int pop = group.population;
    std::vector<tripoint_bub_ms> locations;
    if( !ignore_sight ) {
        // If the submap is one of the outermost submaps, assume that monsters are
        // invisible there.
        if( gp.x() == 0 || gp.y() == 0 || gp.x() + 1 == MAPSIZE || gp.y() + 1 == MAPSIZE ) {
            ignore_sight = true;
        }
    }

    if( player_character == nullptr || gp.z() != player_character->posz() ) {
        // Note: this is only OK because 3D vision isn't a thing yet. 3D vision is a thing! Is this still OK?
        ignore_sight = true;
    }

    const auto allow_on_terrain = [&]( const tripoint_bub_ms & p ) {
        // TODO: flying creatures should be allowed to spawn without a floor,
        // but the new creature is created *after* determining the terrain, so
        // we can't check for it here.
        return map_self.passable( p ) && ccb::domains::maps::has_floor_or_water( map_self,  p );
    };

    // If the submap is uniform, we can skip many checks
    const submap *current_submap = map_self.get_submap_at_grid( gp );
    if( current_submap == nullptr ) {
        debugmsg( "Tried spawn monster group at (%d,%d,%d) but the submap is not loaded", gp.x(), gp.y(),
                  gp.z() );
        return;
    }
    bool ignore_terrain_checks = false;
    bool ignore_inside_checks = gp.z() < 0;
    if( current_submap->is_uniform() ) {
        const tripoint_bub_ms upper_left{ SEEX * gp.x(), SEEY * gp.y(), gp.z()};
        if( !allow_on_terrain( upper_left ) ||
            ( !ignore_inside_checks && map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, upper_left ) ) ) {
            const tripoint_abs_ms glp = map_self.get_abs( tripoint_bub_ms( gp.x() * SEEX, gp.y() * SEEY, gp.z() ) );
            dbg( D_WARNING ) << "Empty locations for group " << group.type.str() <<
                                " at uniform submap " << gp.x() << "," << gp.y() << "," << gp.z() <<
                                " global " << glp.x() << "," << glp.y() << "," << glp.z();
            return;
        }

        ignore_terrain_checks = true;
        ignore_inside_checks = true;
    }

    creature_tracker *const creatures = rt != nullptr ? rt->creatures() : nullptr;
    for( int x = 0; x < SEEX; ++x ) {
        for( int y = 0; y < SEEY; ++y ) {
            point_bub_ms f( x + SEEX * gp.x(), y + SEEY * gp.y() );
            tripoint_bub_ms fp{ f, gp.z()};
            if( creatures != nullptr && creatures->creature_at( fp ) != nullptr ) {
                continue; // there is already some creature
            }

            if( !ignore_terrain_checks && !allow_on_terrain( fp ) ) {
                continue; // solid area, impassable
            }

            if( !ignore_sight && map_self.sees( player_character->pos_bub(), fp, s_range ) ) {
                continue; // monster must spawn outside the viewing range of the player
            }

            if( !ignore_inside_checks && map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_INDOORS, fp ) ) {
                continue; // monster must spawn outside.
            }

            locations.push_back( fp );
        }
    }

    if( locations.empty() ) {
        // TODO: what now? there is no possible place to spawn monsters, most
        // likely because the player can see all the places.
        const tripoint_abs_ms glp = map_self.get_abs( tripoint_bub_ms( gp.x() * SEEX, gp.y() * SEEY, gp.z() ) );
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
            }
            break;
        }
    }
    // indicates the group is empty, and can be removed later
    group.clear();
}


void ccb::domains::maps::spawn_monsters_submap( map &map_self,  const tripoint_rel_sm &gp, bool ignore_sight, bool spawn_nonlocal )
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

    // The list of spawns on the submap might be updated while we are iterating it.
    // For example, `monster::on_load` -> `monster::try_reproduce` calls `map::add_spawn`.
    // Therefore, this intentionally uses old-school indexed for-loop with re-check against `.size()` each step.
    // NOLINTNEXTLINE(modernize-loop-convert)
    for( size_t sp_i = 0; sp_i < current_submap->spawns.size(); ++sp_i ) {
        const spawn_point i = current_submap->spawns[sp_i]; // intentional copy
        const tripoint_bub_ms center = gp_ms + rebase_rel( i.pos );
        const tripoint_range<tripoint_bub_ms> points = map_self.points_in_radius( center, 3 );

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

            if( i.mission_id > 0 && rt != nullptr && rt->missions() != nullptr ) {
                mission *found_mission = rt->missions()->find( i.mission_id );
                if( found_mission != nullptr ) {
                    tmp.mission_ids = { i.mission_id };
                    if( found_mission->get_type().goal == MGOAL_KILL_MONSTERS ) {
                        found_mission->register_kill_needed();
                    }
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

            // This can fail, but there isn't much we can do about it if it does. We could output some
            // kind of info message, but, again, it's unlikely to result in anything that can be acted on.
            monster *const placed = rt != nullptr ?
                ccb::domains::game::place_critter_at_or_within( *rt, make_shared_fast<monster>( tmp ),
                        &map_self, center, points ) : nullptr;
            // CCB: mapgen spawns must catch up with world time, as 0.G/0.H did by calling on_load()
            // right here. The 0.I spawn-placement rework dropped that call, so in a world started
            // long after the Cataclysm freshly generated monsters stayed unevolved until the
            // reality bubble reloaded them. Only run the evolution catch-up (not the whole
            // on_load()) and leave mission targets alone so MGOAL_KILL_MONSTERS still sees its
            // original target type.
            if( placed != nullptr && i.mission_id <= 0 ) {
                placed->try_upgrade( false );
            }
        }
    }
    current_submap->spawns.clear();
}


void map::spawn_monsters( bool ignore_sight, bool spawn_nonlocal,
                          const map_simulation_regions *regions )
{
    const int zmin = grid_view_.zlevels() ? -OVERMAP_DEPTH : abs_sub.z();
    const int zmax = grid_view_.zlevels() ? OVERMAP_HEIGHT : abs_sub.z();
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
