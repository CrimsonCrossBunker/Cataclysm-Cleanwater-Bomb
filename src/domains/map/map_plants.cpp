#include "map_internal.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "domains/items/item_thermal_ops.h"

static const itype_id itype_maple_sap( "maple_sap" );
static const ter_str_id ter_t_stump( "t_stump" );
static const ter_str_id ter_t_tree_maple_tapped( "t_tree_maple_tapped" );
static const ter_str_id ter_t_trunk( "t_trunk" );


void ccb::domains::maps::grow_terrain_plant( map &map_self,  const tripoint_bub_ms &p )
{
    const ter_t &terrain = map_self.ter( p ).obj();
    const terrain_growth_state *const state = ccb::domains::maps::get_terrain_growth( map_self,  p );
    if( !terrain.terrain_growth || state == nullptr ) {
        return;
    }

    const float crop_growth_speed = ::get_option<float>( "CROP_GROWTH_SPEED" );
    const time_duration elapsed = calendar::turn - state->fertilized_at;
    const time_duration effective_elapsed = elapsed * terrain.terrain_growth->growth_multiplier *
                                            crop_growth_speed;
    if( effective_elapsed >= terrain.terrain_growth->growth_time ) {
        map_self.ter_set( p, terrain.terrain_growth->transform );
    }
}


void ccb::domains::maps::grow_plant( map &map_self,  const tripoint_bub_ms &p )
{
    ccb::domains::maps::grow_plant( map_self,  p, &get_avatar() );
}


void ccb::domains::maps::grow_plant( map &map_self,  const tripoint_bub_ms &p, Character *grower )
{
    const furn_t &initial_furn = map_self.furn( p ).obj();
    if( !initial_furn.has_flag( ter_furn_flag::TFLAG_PLANT ) ) {
        return;
    }
    // Can't use item_stack::only_item() since there might be fertilizer
    map_stack items = map_self.i_at( p );
    map_stack::iterator seed = std::find_if( items.begin(), items.end(), []( const item & it ) {
        return it.is_seed();
    } );

    if( seed == items.end() ) {
        // No seed there anymore, we don't know what kind of plant it was.
        // TODO: Fix point types
        const tripoint_abs_ms ms_pos( map_self.get_abs( p ) );
        const tripoint_abs_sm sm_pos = project_to<coords::sm>( ms_pos );
        const oter_id ot = overmap_buffer.ter( project_to<coords::omt>( ms_pos ) );
        dbg( D_ERROR ) << "plant furniture has no seed item.  "
                       << "furniture: " << initial_furn.id.str()
                       << ", submap absolute: " << sm_pos
                       << ", map square absolute: " << ms_pos
                       << ", class map map square relative: " << p
                       << ", overmap terrain: " << ot.id().str()
        << ", other items: " << enumerate_as_string( items, []( const item & it ) {
            return it.display_name();
        } );
        map_self.i_clear( p );
        // Preserve the base (usually tilled earth) instead of reverting to bare
        // ground, so old saves or corrupted tiles remain farmable rather than
        // instantly requiring new tilling and triggering a planting fetch loop.
        if( initial_furn.plant ) {
            map_self.furn_set( p, initial_furn.plant->base );
        } else {
            map_self.furn_set( p, furn_str_id::NULL_ID() );
        }
        return;
    }

    const std::vector<std::pair<flag_id, time_duration>> &growth_stages =
        seed->type->seed->get_growth_stages();

    // Cache world options once per call; they are read repeatedly below.
    const float crop_growth_speed = ::get_option<float>( "CROP_GROWTH_SPEED" );
    const float crop_water_consumption = ::get_option<float>( "CROP_WATER_CONSUMPTION" );
    const bool crop_overgrown_enabled = ::get_option<bool>( "CROP_OVERGROWN_ENABLED" );

    // Water / irrigation handling.  Irrigable furniture/plants consume water daily to grow faster.
    // We simulate day-by-day and switch furniture/growth_multiplier when the plant advances stages.
    time_duration effective_growth_time = 0_seconds;
    const int initial_max_water = iexamine::get_plant_max_water( initial_furn );
    if( seed->type->seed->climate && seed->type->seed->get_harvest_stage_idx() > 0 ) {
        effective_growth_time = update_crop_climate( map_self, p, *seed, initial_furn, crop_growth_speed,
            crop_water_consumption );
    } else if( initial_max_water > 0 ) {
        const time_point last_check = iexamine::get_plant_last_water_check( *seed );
        if( !seed->has_var( "seed_effective_growth_turns" ) ||
            last_check == time_point::from_turn( 0 ) ) {
            // Old saves / first actualization: estimate effective growth time (base growth
            // units) from current age, applying both the furniture multiplier and the world
            // crop-growth-speed option so mapgen plants catch up consistently with player-grown
            // crops.  Clamp to at least the threshold of the current stage so we never regress
            // a plant that already visually advanced.
            effective_growth_time = ccb::domains::items::age( *(seed) ) * initial_furn.plant->growth_multiplier *
                                    crop_growth_speed;
            const int current_stage_idx = iexamine::get_plant_current_stage_idx( map_self, p,
                growth_stages );
            const time_duration min_effective_for_stage =
                iexamine::get_plant_stage_threshold( *seed->type->seed, current_stage_idx );
            if( effective_growth_time < min_effective_for_stage ) {
                // Never let effective time fall below the current furniture stage,
                // even when CROP_GROWTH_SPEED < 1.0.  Future growth still respects
                // the world speed option; this just preserves already-visible progress.
                effective_growth_time = min_effective_for_stage;
            }
            iexamine::set_plant_water( *seed, 0 );
            iexamine::set_plant_last_water_check( *seed, calendar::turn );
            iexamine::set_plant_effective_growth_turns( *seed,
                    to_turns<int>( effective_growth_time ) );
        } else {
            const time_duration elapsed = calendar::turn - last_check;
            const int elapsed_days = to_days<int>( elapsed );
            int effective_growth_turns = iexamine::get_plant_effective_growth_turns( *seed );
            effective_growth_time = time_duration::from_turns( effective_growth_turns );

            if( elapsed_days > 0 ) {
                const int base_daily_consumption = iexamine::get_seed_water_consumption( *seed );
                int current_water = iexamine::get_plant_water( *seed );

                // Determine starting stage index from current furniture flag.
                int current_stage_idx = iexamine::get_plant_current_stage_idx( map_self, p,
                    growth_stages );

                // Cumulative stage thresholds are precomputed during item finalize.
                const std::vector<time_duration> &stage_thresholds =
                    seed->type->seed->get_cumulative_stage_thresholds();

                furn_id current_furn_id = map_self.furn( p );

                for( int day = 0; day < elapsed_days; ++day ) {
                    const furn_t &current_furn = current_furn_id.obj();
                    const int max_water = iexamine::get_plant_max_water( current_furn );
                    const float base_mult = current_furn.plant ?
                                            current_furn.plant->growth_multiplier : 1.0f;
                    const float consumption_mult = iexamine::get_plant_water_consumption_multiplier(
                                                       current_furn );
                    const int daily_consumption = std::max( 1,
                                                            static_cast<int>( base_daily_consumption * consumption_mult *
                                                                crop_water_consumption ) );

                    // Rainwater collection for outdoor irrigable planters.
                    if( !ccb::domains::maps::is_roofed( map_self,  p ) ) {
                        const weather_type_id w = current_weather( map_self.get_abs( p ),
                            last_check + day * 1_days );
                        const int rain_water = iexamine::rain_water_for_weather( w );
                        if( rain_water > 0 ) {
                            current_water = std::min( max_water, current_water + rain_water );
                        }
                    }

                    // Proportional irrigation bonus: partial water gives partial bonus.
                    const float water_ratio = std::min( 1.0f,
                                                        static_cast<float>( current_water ) /
                                                        daily_consumption );
                    const float water_bonus = 1.0f +
                                              irrigation::MAX_IRRIGATION_GROWTH_BONUS * water_ratio;
                    const int consumed = std::min( current_water, daily_consumption );
                    current_water -= consumed;
                    effective_growth_time += 1_days * base_mult * crop_growth_speed *
                                             water_bonus;

                    // Advance through as many stages as today's effective growth allows.
                    while( current_stage_idx + 1 < static_cast<int>( growth_stages.size() ) &&
                           effective_growth_time >= stage_thresholds[current_stage_idx] ) {
                        const furn_t &cf = current_furn_id.obj();
                        current_stage_idx++;
                        if( cf.plant && !cf.plant->transform.is_null() ) {
                            current_furn_id = furn_id( cf.plant->transform );
                        }
                    }
                }

                iexamine::set_plant_water( *seed, current_water );
                iexamine::set_plant_last_water_check( *seed,
                                                      last_check + elapsed_days * 1_days );
                iexamine::set_plant_effective_growth_turns( *seed,
                        to_turns<int>( effective_growth_time ) );
            }
        }
    } else {
        // Non-irrigated plants accumulate effective growth time scaled by the
        // furniture multiplier and the world crop-growth-speed option.  Keep the
        // authoritative effective-growth-time variable in sync so helpers that
        // rely on it agree with the stage computed here.
        const time_point last_check = iexamine::get_plant_last_water_check( *seed );
        const time_duration elapsed = last_check == time_point::from_turn( 0 )
                                      ? ccb::domains::items::age( *(seed) ) : calendar::turn - last_check;
        if( seed->has_var( "seed_effective_growth_turns" ) ) {
            effective_growth_time = time_duration::from_turns(
                                        iexamine::get_plant_effective_growth_turns( *seed ) );
            effective_growth_time += elapsed * initial_furn.plant->growth_multiplier *
                                     crop_growth_speed;
        } else {
            // Old saves: estimate effective growth time (base growth units) from age,
            // applying both the furniture multiplier and the world crop-growth-speed option
            // so mapgen plants catch up consistently with player-grown crops.  Clamp to the
            // current furniture stage threshold so we never regress a plant that already
            // visually advanced before this variable existed.
            effective_growth_time = ccb::domains::items::age( *(seed) ) * initial_furn.plant->growth_multiplier *
                                    crop_growth_speed;
            const int current_stage_idx = iexamine::get_plant_current_stage_idx( map_self, p,
                growth_stages );
            const time_duration min_effective_for_stage =
                iexamine::get_plant_stage_threshold( *seed->type->seed, current_stage_idx );
            if( effective_growth_time < min_effective_for_stage ) {
                // Never let effective time fall below the current furniture stage,
                // even when CROP_GROWTH_SPEED < 1.0.  Future growth still respects
                // the world speed option; this just preserves already-visible progress.
                effective_growth_time = min_effective_for_stage;
            }
        }
        iexamine::set_plant_last_water_check( *seed, calendar::turn );
        iexamine::set_plant_effective_growth_turns( *seed, to_turns<int>( effective_growth_time ) );
    }

    flag_id current_stage = flag_id( io::enum_to_string<ter_furn_flag>
                                     ( ter_furn_flag::TFLAG_GROWTH_SEED ) );
    flag_id target_stage = flag_id( io::enum_to_string<ter_furn_flag>
                                    ( ter_furn_flag::TFLAG_GROWTH_SEED ) );
    time_duration time_to_grow_to_this_stage = 0_seconds;

    for( const auto &pair : growth_stages ) {
        if( map_self.has_flag_furn( pair.first.str(), p ) ) {
            current_stage = pair.first;
        }
        if( effective_growth_time >= time_to_grow_to_this_stage ) {
            target_stage = pair.first;
        } // Don't break the loop for the case where time has been rewound.
        // Advance to the time of the next stage for the next iteration.
        time_to_grow_to_this_stage += pair.second;
    }

    const auto check_flag = []( const std::string & to_check ) {
        return [&to_check]( const auto & pair_flag_and_dur ) {
            return pair_flag_and_dur.first.str() == to_check;
        };
    };

    const int start_stage_idx = static_cast<int>( std::distance(
            growth_stages.begin(),
            std::find_if( growth_stages.begin(), growth_stages.end(),
                          check_flag( current_stage.str() ) ) ) );

    const int target_stage_idx = static_cast<int>( std::distance(
            growth_stages.begin(),
            std::find_if( growth_stages.begin(), growth_stages.end(),
                          check_flag( target_stage.str() ) ) ) );

    const int mature_stage_idx = iexamine::get_plant_mature_stage_idx( *seed->type->seed );
    const int overgrown_stage_idx = iexamine::get_plant_overgrown_stage_idx( *seed->type->seed );

    const bool overgrown_enabled = crop_overgrown_enabled &&
                                   !initial_furn.has_flag( "NO_CROP_OVERGROWTH" );
    // When overgrowth is disabled, clamp growth at the stage just before
    // overgrown (usually harvest), not at mature.  Mature is too early and
    // would prevent harvesting entirely.
    const int max_allowed_stage_idx = overgrown_enabled || overgrown_stage_idx < 0
                                      ? static_cast<int>( growth_stages.size() ) - 1
                                      : overgrown_stage_idx - 1;
    const int clamped_target_stage_idx = std::min( target_stage_idx, max_allowed_stage_idx );

    const int stages_to_advance = clamped_target_stage_idx - start_stage_idx;

    add_msg_debug( debugmode::DF_MAP,
                   "Checking growth on a %s, aged %s. Current stage: %s. Target stage: %s. Advancing %d stages.",
                   // Human readable time please. '7863287 s' from to_string_writable() is not a reasonable output.
                   //NOLINTNEXTLINE(cata-translations-in-debug-messages)
                   seed->tname(), to_string( ccb::domains::items::age( *(seed) ) ), current_stage.c_str(), target_stage.c_str(),
                   stages_to_advance );

    if( stages_to_advance <= 0 ) {
        // We don't have the logic to reverse growth transforms, so leave the stage as is on a time rewind.
        return;
    }

    std::optional<character_action_guard> lifetime;
    if( grower ) {
        lifetime.emplace( *grower );
    }
    const auto context = map_self.get_context_reference();
    const int64_t original_seed = seed->uid().get_value();
    const itype_id original_type = seed->typeId();
    const auto current_original_seed = [&]() -> item * {
        if( ( lifetime && !*lifetime ) || !context )
        {
            return nullptr;
        }
        item *current = iexamine::get_seed_at( map_self, p );
        return current && current->uid().get_value() == original_seed &&
        current->typeId() == original_type ? current : nullptr;
    };

    for( int i = 0; i < stages_to_advance; i++ ) {
        const int old_stage_idx = start_stage_idx + i;
        const int new_stage_idx = start_stage_idx + i + 1;
        if( new_stage_idx > max_allowed_stage_idx ) {
            break;
        }

        // EOCs from the previous iteration may have modified the tile; refresh the seed.
        item *current_seed = current_original_seed();
        if( current_seed == nullptr ) {
            break;
        }

        // Refresh the item stack each iteration in case EOCs changed it.
        items = map_self.i_at( p );

        // Remove fertilizer if any
        map_stack::iterator fertilizer = std::find_if( items.begin(), items.end(), []( const item & it ) {
            return it.has_flag( flag_FERTILIZER );
        } );
        if( fertilizer != items.end() ) {
            items.erase( fertilizer );
        }
        // spawn appropriate amount of rot_spawn, equivalent to number of times we iterate this loop
        ccb::domains::maps::rotten_item_spawn( map_self,  *current_seed, tripoint_bub_ms( p ) );
        current_seed = current_original_seed();
        if( !current_seed || !map_self.furn( p )->plant ) {
            break;
        }
        // Get an updated reference to the furniture each time we go through this loop, to make sure we transform each step in turn
        const furn_t &current_furn = map_self.furn( p ).obj();
        map_self.furn_set( p, furn_str_id( current_furn.plant->transform ) );

        // EOCs may move or remove the seed; refresh it after the furniture transform.
        current_seed = current_original_seed();
        if( current_seed == nullptr ) {
            break;
        }

        const std::string old_stage = growth_stages[old_stage_idx].first.str();
        const std::string new_stage = growth_stages[new_stage_idx].first.str();

        const furn_id advanced_furniture = map_self.furn( p );
        if( grower ) {
            iexamine::run_plant_lifecycle_event(
                "grow", *grower, map_self, p, *current_seed, old_stage, new_stage );
        }
        current_seed = current_original_seed();
        if( !current_seed || map_self.furn( p ) != advanced_furniture ) {
            break;
        }

        if( grower && mature_stage_idx >= 0 && old_stage_idx < mature_stage_idx &&
            new_stage_idx >= mature_stage_idx ) {
            iexamine::run_plant_lifecycle_event(
                "mature", *grower, map_self, p, *current_seed, old_stage, new_stage );
            current_seed = current_original_seed();
            if( !current_seed || map_self.furn( p ) != advanced_furniture ) {
                break;
            }
        }

        if( grower && overgrown_stage_idx >= 0 && old_stage_idx < overgrown_stage_idx &&
            new_stage_idx >= overgrown_stage_idx ) {
            iexamine::run_plant_lifecycle_event(
                "overgrow", *grower, map_self, p, *current_seed, old_stage, new_stage );
        }
    }
}


void ccb::domains::maps::restock_fruits( map &map_self,  const tripoint_bub_ms &p, const time_duration &time_since_last_actualize )
{
    const ter_t &ter = map_self.ter( p ).obj();
    if( !ter.has_flag( ter_furn_flag::TFLAG_HARVESTED ) ) {
        return; // Already harvestable. Do nothing.
    }
    if( ter.fruit_climate && has_local_fruit_climate( map_self.get_abs( p ) ) ) {
        const auto ripe = local_fruit_ripe_day( *ter.fruit_climate, map_self.get_abs( p ) );
        if( ripe && local_fruit_is_ripe( *ter.fruit_climate, map_self.get_abs( p ), calendar::turn ) ) {
            const time_duration year = calendar::year_length();
            const double days = regional_climate::model_year_days;
            const time_duration opening = year * ( *ripe / days );
            const time_duration since_opening = ( time_past_new_year( calendar::turn ) - opening +
                                                  2 * year ) % year;
            if( time_since_last_actualize > since_opening ) {
                map_self.ter_set( p, ter.transforms_into );
            }
        }
        return;
    }
    // Make it harvestable again if the last actualization was during a different season or year.
    const time_point last_touched = calendar::turn - time_since_last_actualize;
    if( season_of_year( calendar::turn ) != season_of_year( last_touched ) ||
        time_since_last_actualize >= calendar::season_length() ) {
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
    const time_duration producing_length = 0.75 * calendar::season_length();

    const time_duration turns_to_produce = producing_length / ( maple_sap_per_season * 4 );

    // How long of this time_since_last_actualize have we been in the producing period (late winter, early spring)?
    time_duration time_producing = 0_turns;

    if( time_since_last_actualize >= calendar::year_length() ) {
        time_producing = producing_length;
    } else {
        // We are only producing sap on the intersection with the sap producing season.
        const time_duration early_spring_end = 0.5f * calendar::season_length();
        const time_duration late_winter_start = 3.75f * calendar::season_length();

        const time_point last_actualize = calendar::turn - time_since_last_actualize;
        const time_duration last_actualize_tof = time_past_new_year( last_actualize );
        bool last_producing = last_actualize_tof >= late_winter_start ||
                              last_actualize_tof < early_spring_end;
        const time_duration current_tof = time_past_new_year( calendar::turn );
        bool current_producing = current_tof >= late_winter_start ||
                                 current_tof < early_spring_end;

        const time_duration non_producing_length = 3.25 * calendar::season_length();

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
                time_producing = calendar::year_length() - last_actualize_tof + early_spring_end;
            }
        } else if( !last_producing && current_producing ) {
            // We hit the start of late winter
            if( current_tof >= late_winter_start ) {
                time_producing = current_tof - late_winter_start;
            } else {
                time_producing = 0.25f * calendar::season_length() + current_tof;
            }
        }
    }

    int new_charges = roll_remainder( time_producing / turns_to_produce );
    // Not enough time to produce 1 charge of sap
    if( new_charges <= 0 ) {
        return;
    }

    item sap( itype_maple_sap, calendar::turn );

    ccb::domains::items::set_item_temperature( sap,  get_weather().get_temperature( p ) );
    sap.charges = new_charges;

    // Is there a proper container?
    map_stack items = map_self.i_at( p );
    for( item &it : items ) {
        if( ccb::domains::items::will_spill( it ) || ccb::domains::items::is_watertight_container( it ) ) {
            const int capacity = ccb::domains::items::get_remaining_capacity_for_liquid( it,  sap, true );
            if( capacity > 0 ) {
                sap.charges = std::min( sap.charges, capacity );

                // The environment might have poisoned the sap with animals passing by, insects, leaves or contaminants in the ground
                sap.poison = one_in( 10 ) ? 1 : 0;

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

    tripoint_bub_ms to = p + 3 * dir + point( rng( -1, 1 ), rng( -1, 1 ) );

    // TODO: make line_to type aware.
    std::vector<tripoint_bub_ms> tree = line_to( p, to, rng( 1, 8 ) );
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
                map_self.spawn_items( elem, item_group::items_from( ter_t_trunk->bash->drop_group, calendar::turn ) );
            }
        }
    }
    map_self.ter_set( p, ter_t_stump );
}
