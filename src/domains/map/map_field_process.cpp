#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstddef>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/map/emit.h"
#include "domains/systems/enums.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/map/fire.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/items/itype.h"
#include "domains/map/map_field.h"
#include "sim/world/world_runtime.h"
#include "sim/map/field_rule_registry.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/mapdata.h"
#include "domains/map/maptile_fwd.h"
#include "domains/items/material.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_block.h"
#include "domains/creatures/scent_map.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"
#include "domains/dialogue/talker.h"
#include "domains/combat/teleport.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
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

#include "domains/map/map_field_split_internal.h"

static const damage_type_id damage_bash( "bash" );
static const itype_id itype_rock( "rock" );
static const ter_str_id ter_t_dirt( "t_dirt" );

using namespace map_field_processing;

void ccb::domains::maps::process_fields_in_submap( map &map_self,  submap *const current_submap,
                                    const tripoint_bub_sm &submap, scent_map &scents )
{
    ccb::sim::WorldRuntime *const wr = map_self.world();
    cata_assert( wr != nullptr && wr->overmaps() != nullptr );
    overmapbuffer &omb = *wr->overmaps();
    const oter_id &om_ter = omb.ter( coords::project_to<coords::omt>(
                                map_self.abs_sub + rebase_rel( submap ) ) );
    scent_block sblk( submap, scents );

    // Initialize the map tile wrapper
    maptile map_tile( current_submap, point_sm_ms::zero );
    int &locx = map_tile.pos_.x();
    int &locy = map_tile.pos_.y();
    const point_bub_ms sm_offset = coords::project_to<coords::ms>( submap.xy() );

    field_proc_data pd{
        sblk,
        om_ter,
        map_self,
        map_tile,
        fd_null,
        &( *fd_null )
    };

    // Loop through all tiles in this submap indicated by current_submap
    for( locx = 0; locx < SEEX; locx++ ) {
        for( locy = 0; locy < SEEY; locy++ ) {
            // Get a reference to the field variable from the submap;
            // contains all the pointers to the real field effects.
            field &curfield = current_submap->get_field( { static_cast<int>( locx ), static_cast<int>( locy ) } );

            // when displayed_field_type == fd_null it means that `curfield` has no fields inside
            // avoids instantiating (relatively) expensive map iterator
            if( !curfield.displayed_field_type() ) {
                continue;
            }

            // This is a translation from local coordinates to submap coordinates.
            const tripoint_bub_ms p{sm_offset + rebase_rel( map_tile.pos() ), submap.z()};

            for( auto it = curfield.begin(); it != curfield.end(); ) {
                // Iterating through all field effects in the submap's field.
                field_entry &cur = it->second;
                const int prev_intensity = cur.is_field_alive() ? cur.get_field_intensity() : 0;

                pd.cur_fd_type_id = cur.get_field_type();
                pd.cur_fd_type = &( *pd.cur_fd_type_id );

                // The field might have been killed by processing a neighbor field
                if( prev_intensity == 0 ) {
                    ccb::domains::maps::on_field_modified( map_self,  p, *pd.cur_fd_type );
                    --current_submap->field_count;
                    curfield.remove_field( it++ );
                    continue;
                }

                // Don't process "newborn" fields. This gives the player time to run if they need to.
                const time_point now = calendar::now( map_self.world() );
                if( cur.get_field_age() == 0_turns ) {
                    cur.do_decay( now, map_self.world() );
                    if( !cur.is_field_alive() || cur.get_field_intensity() != prev_intensity ) {
                        ccb::domains::maps::on_field_modified( map_self,  p, *pd.cur_fd_type );
                    }
                    ++it;
                    continue;
                }

                for( const FieldProcessorPtr &proc : pd.cur_fd_type->get_processors() ) {
                    proc( p, cur, pd );
                }

                cur.do_decay( now, map_self.world() );
                if( !cur.is_field_alive() || cur.get_field_intensity() != prev_intensity ) {
                    ccb::domains::maps::on_field_modified( map_self,  p, *pd.cur_fd_type );
                }
                ++it;
            }
        }
    }
    sblk.commit_modifications();
}

static void field_processor_upgrade_intensity( const tripoint_bub_ms &, field_entry &cur,
        field_proc_data &pd )
{
    // Upgrade field intensity
    const field_intensity_level &int_level = cur.get_intensity_level();
    if( int_level.intensity_upgrade_chance > 0 &&
        int_level.intensity_upgrade_duration > 0_turns &&
        calendar::once_every( pd.here.world(), int_level.intensity_upgrade_duration ) &&
        ccb::sim::random::chance( pd.here.world(),  int_level.intensity_upgrade_chance ) ) {
        cur.mod_field_intensity( 1 );
    }
}

static void field_processor_underwater_dissipation( const tripoint_bub_ms &, field_entry &cur,
        field_proc_data &pd )
{
    // Dissipate faster in water
    if( pd.map_tile.get_ter_t().has_flag( ter_furn_flag::TFLAG_SWIMMABLE ) ) {
        cur.mod_field_age( pd.cur_fd_type->underwater_age_speedup );
    }
}

static void field_processor_fd_acid( const tripoint_bub_ms &p, field_entry &cur,
                                     field_proc_data &pd )
{
    //cur_fd_type_id == fd_acid
    if( p.z() <= -OVERMAP_DEPTH ) {
        return;
    }

    // Try to fall by a z-level
    tripoint_bub_ms dst = p + tripoint::below;
    if( ccb::domains::maps::valid_move( pd.here,  p, dst, true, true ) ) {
        field_entry *acid_there = pd.here.get_field( dst, fd_acid );
        if( !acid_there ) {
            pd.here.add_field( dst, fd_acid, cur.get_field_intensity(), cur.get_field_age() );
        } else {
            // Math can be a bit off,
            // but "boiling" falling acid can be allowed to be stronger
            // than acid that just lies there
            const int sum_intensity = cur.get_field_intensity() + acid_there->get_field_intensity();
            const int new_intensity = std::min( 3, sum_intensity );
            // No way to get precise elapsed time, let's always reset
            // Allow falling acid to last longer than regular acid to show it off
            const time_duration new_age = -1_minutes * ( sum_intensity - new_intensity );
            acid_there->set_field_intensity( new_intensity );
            acid_there->set_field_age( new_age );
        }

        // Set ourselves up for removal
        cur.set_field_intensity( 0 );
    }

    // TODO: Allow spreading to the sides if age < 0 && intensity == 3
}

static void field_processor_fd_extinguisher( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    //  if( cur_fd_type_id == fd_extinguisher )
    if( field_entry *fire_here = pd.map_tile.find_field( fd_fire ) ) {
        // extinguisher fights fire in 1:1 ratio
        const int min_int = std::min( fire_here->get_field_intensity(), cur.get_field_intensity() );
        ccb::domains::maps::mod_field_intensity( pd.here,  p, fd_fire, -min_int );
        cur.mod_field_intensity( -min_int );
    }
}

static void field_processor_apply_slime( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    // if( cur_fd_type.apply_slime_factor > 0 )
    pd.sblk.apply_slime( p, cur.get_field_intensity() * pd.cur_fd_type->apply_slime_factor );
}

// Spread gaseous fields
void field_processor_spread_gas( const tripoint_bub_ms &p, field_entry &cur, field_proc_data &pd )
{
    // if( cur.gas_can_spread() )
    ccb::domains::maps::spread_gas( pd.here,  cur, p, pd.cur_fd_type->percent_spread, pd.cur_fd_type->outdoor_age_speedup,
                        pd.sblk, pd.om_ter );
}

static void field_processor_fd_fungal_haze( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    // if( cur_fd_type_id == fd_fungal_haze ) {
    if( ccb::sim::random::chance( pd.here.world(),  10 - 2 * cur.get_field_intensity() ) ) {
        // Haze'd terrain
        fungal_effects().spread_fungus( pd.here, p );
    }
}

// Process npc complaints moved to player_in_field

static void field_processor_extra_radiation( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    // Apply radiation
    const field_intensity_level &ilevel = cur.get_intensity_level();
    if( ilevel.extra_radiation_max > 0 ) {
        int extra_radiation = ccb::sim::random::range( pd.here.world(),  ilevel.extra_radiation_min,
                              ilevel.extra_radiation_max );
        ccb::domains::maps::adjust_radiation( pd.here,  p, extra_radiation );
    }
}

void field_processor_wandering_field( const tripoint_bub_ms &p, field_entry &cur,
                                      field_proc_data &pd )
{
    // Apply wandering fields from vents
    const field_type_id wandering_field_type_id = pd.cur_fd_type->wandering_field;
    for( const tripoint_bub_ms &pnt : points_in_radius( p,
            cur.get_field_intensity() - 1 ) ) {
        field &wandering_field = pd.here.get_field( pnt );
        field_entry *tmpfld = wandering_field.find_field( wandering_field_type_id );
        if( tmpfld && tmpfld->get_field_intensity() < cur.get_field_intensity() ) {
            ccb::domains::maps::mod_field_intensity( pd.here,  pnt, wandering_field_type_id, 1 );
        } else {
            pd.here.add_field( pnt, wandering_field_type_id, cur.get_field_intensity() );
        }
    }
}

void field_processor_fd_fire_vent( const tripoint_bub_ms &p, field_entry &cur, field_proc_data &pd )
{
    if( cur.get_field_intensity() > 1 ) {
        if( ccb::sim::random::chance( pd.here.world(),  3 ) ) {
            cur.set_field_intensity( cur.get_field_intensity() - 1 );
        }
        ccb::domains::maps::create_hot_air( pd.here,  p, cur.get_field_intensity() );
    } else {
        pd.here.add_field( p, fd_flame_burst, 3, cur.get_field_age() );
        cur.set_field_intensity( 0 );
    }
}

//TODO extract common logic from this and field_processor_fd_fire_vent
void field_processor_fd_flame_burst( const tripoint_bub_ms &p, field_entry &cur,
                                     field_proc_data &pd )
{
    if( cur.get_field_intensity() > 1 ) {
        cur.set_field_intensity( cur.get_field_intensity() - 1 );
        ccb::domains::maps::create_hot_air( pd.here,  p, cur.get_field_intensity() );
    } else {
        pd.here.add_field( p, fd_fire_vent, 3, cur.get_field_age() );
        cur.set_field_intensity( 0 );
    }
}

void field_processor_monster_spawn( const tripoint_bub_ms &p, field_entry &cur,
                                    field_proc_data &pd )
{
    const field_intensity_level &int_level = cur.get_intensity_level();
    int monster_spawn_chance = int_level.monster_spawn_chance;
    int monster_spawn_count = int_level.monster_spawn_count;
    if( monster_spawn_count > 0 && monster_spawn_chance > 0 &&
        ccb::sim::random::chance( pd.here.world(),  monster_spawn_chance ) ) {
        for( ; monster_spawn_count > 0; monster_spawn_count-- ) {
            std::vector<MonsterGroupResult> spawn_details =
                MonsterGroupManager::GetResultFromGroup( int_level.monster_spawn_group, &monster_spawn_count,
                        nullptr, false, nullptr, false, pd.here.world() );
            for( const MonsterGroupResult &mgr : spawn_details ) {
                if( !mgr.id ) {
                    continue;
                }
                if( const std::optional<tripoint_bub_ms> spawn_point =
                        random_point( pd.here.world(),  points_in_radius( p, int_level.monster_spawn_radius ),
                [&pd]( const tripoint_bub_ms & n ) {
                return pd.here.passable_through( n );
                } ) ) {
                    const tripoint_bub_ms pt = spawn_point.value();
                    pd.here.add_spawn( mgr, pt );
                }
            }
        }
    }
}

static void field_processor_fd_push_items( const tripoint_bub_ms &p, field_entry &,
        field_proc_data &pd )
{
    map_stack items = pd.here.i_at( p );
    ccb::sim::WorldRuntime *const wr = pd.here.world();
    if( wr == nullptr || wr->creatures() == nullptr ) {
        return;
    }
    creature_tracker &creatures = *wr->creatures();
    for( auto pushee = items.begin(); pushee != items.end(); ) {
        if( pushee->typeId() != itype_rock ||
            ccb::domains::items::age( *( pushee ), calendar::now( pd.here.world() ) ) < 1_turns ) {
            pushee++;
        } else {
            std::vector<tripoint_bub_ms> valid;
            for( const tripoint_bub_ms &dst : points_in_radius( p, 1 ) ) {
                if( dst != p && pd.here.get_field( dst, fd_push_items ) ) {
                    valid.push_back( dst );
                }
            }
            if( !valid.empty() ) {
                item tmp = *pushee;
                ccb::domains::items::set_age( tmp,  0_turns, calendar::now( pd.here.world() ) );
                pushee = items.erase( pushee );
                tripoint_bub_ms newp = random_entry( pd.here.world(),  valid );
                pd.here.add_item_or_charges( newp, tmp );
                const tripoint_abs_ms impact = pd.here.get_abs( newp );
                if( Character *const target = creatures.creature_at<Character>( impact ) ) {
                    target->add_msg_player_or_npc( m_bad, _( "A %1$s hits you!" ),
                                                   _( "A %1$s hits <npcname>!" ), tmp.tname() );
                    target->deal_damage( nullptr, target->get_random_body_part(),
                                         damage_instance( damage_bash, 6 ) );
                    target->check_dead_state( &pd.here );
                } else if( monster *const mon = creatures.creature_at<monster>( impact ) ) {
                    mon->apply_damage( nullptr, bodypart_id( "torso" ),
                                       6 - mon->get_armor_type( damage_bash, bodypart_id( "torso" ) ) );
                    add_msg_if_player_sees( pd.here.world(), newp, _( "A %1$s hits the %2$s!" ),
                                            tmp.tname(), mon->name() );
                    mon->check_dead_state( &pd.here );
                }
            } else {
                pushee++;
            }
        }
    }
}

static void field_processor_fd_shock_vent( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    if( cur.get_field_intensity() > 1 ) {
        if( ccb::sim::random::chance( pd.here.world(),  5 ) ) {
            cur.set_field_intensity( cur.get_field_intensity() - 1 );
        }
    } else {
        cur.set_field_intensity( 3 );
        int num_bolts = ccb::sim::random::range( pd.here.world(),  3, 6 );
        for( int i = 0; i < num_bolts; i++ ) {
            point_rel_ms dir;
            while( dir == point_rel_ms::zero ) {
                dir = { ccb::sim::random::range( pd.here.world(),  -1, 1 ), ccb::sim::random::range( pd.here.world(),  -1, 1 ) };
            }
            int dist = ccb::sim::random::range( pd.here.world(),  4, 12 );
            point_bub_ms bolt = p.xy();
            for( int n = 0; n < dist; n++ ) {
                bolt += dir;
                pd.here.add_field( tripoint_bub_ms( bolt, p.z() ), fd_electricity,
                                   ccb::sim::random::range( pd.here.world(),  2, 3 ) );
                if( ccb::sim::random::chance( pd.here.world(),  4 ) ) {
                    if( dir.x() == 0 ) {
                        dir.x() = ccb::sim::random::range( pd.here.world(),  0, 1 ) * 2 - 1;
                    } else {
                        dir.x() = 0;
                    }
                }
                if( ccb::sim::random::chance( pd.here.world(),  4 ) ) {
                    if( dir.y() == 0 ) {
                        dir.y() = ccb::sim::random::range( pd.here.world(),  0, 1 ) * 2 - 1;
                    } else {
                        dir.y() = 0;
                    }
                }
            }
        }
    }
}

static void field_processor_fd_acid_vent( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    if( cur.get_field_intensity() > 1 ) {
        if( cur.get_field_age() >= 1_minutes ) {
            cur.set_field_intensity( cur.get_field_intensity() - 1 );
            cur.set_field_age( 0_turns );
        }
    } else {
        cur.set_field_intensity( 3 );
        for( const tripoint_bub_ms &t : points_in_radius( p, 5 ) ) {
            const field_entry *acid = pd.here.get_field( t, fd_acid );
            if( acid && acid->get_field_intensity() == 0 ) {
                int new_intensity = 3 - rl_dist( p, t ) / 2 + ( ccb::sim::random::chance( pd.here.world(),
                                    3 ) ? 1 : 0 );
                if( new_intensity > 3 ) {
                    new_intensity = 3;
                }
                if( new_intensity > 0 ) {
                    pd.here.add_field( t, fd_acid, new_intensity );
                }
            }
        }
    }
}

void field_processor_fd_incendiary( const tripoint_bub_ms &p, field_entry &cur,
                                    field_proc_data &pd )
{
    // Needed for variable scope
    tripoint_bub_ms dst( p + point( ccb::sim::random::range( pd.here.world(),  -1, 1 ),
                                    ccb::sim::random::range( pd.here.world(),  -1, 1 ) ) );

    if( pd.here.has_flag( ter_furn_flag::TFLAG_FLAMMABLE, dst ) ||
        pd.here.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_ASH, dst ) ||
        pd.here.has_flag( ter_furn_flag::TFLAG_FLAMMABLE_HARD, dst ) ) {
        pd.here.add_field( dst, fd_fire, 1 );
    }

    // Check piles for flammable items and set those on fire
    if( ccb::domains::maps::flammable_items_at( pd.here,  dst ) ) {
        pd.here.add_field( dst, fd_fire, 1 );
    }

    ccb::domains::maps::create_hot_air( pd.here,  p, cur.get_field_intensity() );
}

static void field_processor_make_rubble( const tripoint_bub_ms &p, field_entry &,
        field_proc_data &pd )
{
    // if( cur_fd_type.legacy_make_rubble )
    // Legacy Stuff
    pd.here.make_rubble( p );
}

static void field_processor_fd_fungicidal_gas( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    // Check the terrain and replace it accordingly to simulate the fungus dieing off
    const ter_t &ter = pd.map_tile.get_ter_t();
    const furn_t &frn = pd.map_tile.get_furn_t();
    const int intensity = cur.get_field_intensity();
    if( ter.has_flag( ter_furn_flag::TFLAG_FUNGUS ) &&
        ccb::sim::random::chance( pd.here.world(),  10 / intensity ) ) {
        pd.here.ter_set( p, ter_t_dirt );
    }
    if( frn.has_flag( ter_furn_flag::TFLAG_FUNGUS ) &&
        ccb::sim::random::chance( pd.here.world(),  10 / intensity ) ) {
        pd.here.furn_set( p, furn_str_id::NULL_ID() );
    }
}

static void field_processor_fire_reactions( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    const int fire_intensity = cur.get_field_intensity();
    for( const std::pair<const field_type_id, field_entry> &entry : pd.map_tile.get_field() ) {
        const field_type &other_type = entry.first.obj();
        const field_type::fire_reaction_data &reaction = other_type.fire_reaction;
        if( other_type.has_fire ) {
            continue;
        }
        if( reaction.clear_at > 0 && fire_intensity >= reaction.clear_at ) {
            pd.here.remove_field( p, entry.first );
        } else if( reaction.degrade_at > 0 && reaction.interval > 0_turns &&
                   fire_intensity >= reaction.degrade_at &&
                   calendar::once_every( pd.here.world(), reaction.interval ) ) {
            ccb::domains::maps::mod_field_intensity( pd.here,  p, entry.first, -1 );
        }
    }
}

static void field_processor_fd_last_known( const tripoint_bub_ms &p, field_entry &cur,
        field_proc_data &pd )
{
    ( void )pd;
    ccb::sim::WorldRuntime *const wr = pd.here.world();
    Creature *const loc_creature = ( wr != nullptr && wr->creatures() != nullptr ) ?
                                   wr->creatures()->creature_at( p, false ) : nullptr;
    // Remove field when duration expires or non-player creature enters
    if( cur.get_field_age() > 5_seconds ||
        ( loc_creature != nullptr &&
          ( wr == nullptr || wr->primary_avatar() == nullptr || loc_creature != &wr->u() ) ) ) {
        cur.set_field_intensity( 0 );
    }
}

std::vector<FieldProcessorPtr> map_field_processing::processors_for_type( const field_type &ft )
{
    std::vector<FieldProcessorPtr> processors;

    const bool intensity_upgrade_chance = std::any_of( ft.intensity_levels.begin(),
                                          ft.intensity_levels.end(),
    []( const field_intensity_level & elem ) {
        return elem.intensity_upgrade_chance > 0;
    } );
    const bool extra_radiation = std::any_of( ft.intensity_levels.begin(), ft.intensity_levels.end(),
    []( const field_intensity_level & elem ) {
        return elem.extra_radiation_max > 0;
    } );

    const bool has_monster_spawn_chance = std::any_of( ft.intensity_levels.begin(),
                                          ft.intensity_levels.end(),
    []( const field_intensity_level & elem ) {
        return elem.monster_spawn_chance > 0 && elem.monster_spawn_count > 0;
    } );

    if( intensity_upgrade_chance ) {
        processors.push_back( &field_processor_upgrade_intensity );
    }
    if( ft.underwater_age_speedup != 0_turns ) {
        processors.push_back( &field_processor_underwater_dissipation );
    }
    if( ft.apply_slime_factor > 0 ) {
        processors.push_back( &field_processor_apply_slime );
    }
    if( ft.gas_can_spread() ) {
        processors.push_back( &field_processor_spread_gas );
    }
    // Apply radiation
    if( extra_radiation ) {
        processors.push_back( &field_processor_extra_radiation );
    }
    // Apply wandering fields from vents
    if( ft.wandering_field ) {
        processors.push_back( &field_processor_wandering_field );
    }
    if( has_monster_spawn_chance ) {
        processors.push_back( &field_processor_monster_spawn );
    }
    // legacy
    if( ft.legacy_make_rubble ) {
        processors.push_back( &field_processor_make_rubble );
    }

    // Per-type processors:
    if( ft.id == fd_acid ) {
        processors.push_back( &field_processor_fd_acid );
    }
    if( ft.id == fd_extinguisher ) {
        processors.push_back( &field_processor_fd_extinguisher );
    }
    if( ft.id == fd_fire ) {
        processors.push_back( &field_processor_fd_fire );
    }
    if( ft.id == fd_fungal_haze ) {
        processors.push_back( &field_processor_fd_fungal_haze );
    }
    if( ft.id == fd_fire_vent ) {
        processors.push_back( &field_processor_fd_fire_vent );
    }
    if( ft.id == fd_flame_burst ) {
        processors.push_back( &field_processor_fd_flame_burst );
    }
    if( ft.id == fd_electricity || ft.id == fd_electricity_unlit ) {
        processors.push_back( &map_field_processing::field_processor_fd_electricity_impl );
    }
    if( ft.id == fd_push_items ) {
        processors.push_back( &field_processor_fd_push_items );
    }
    if( ft.id == fd_shock_vent ) {
        processors.push_back( &field_processor_fd_shock_vent );
    }
    if( ft.id == fd_acid_vent ) {
        processors.push_back( &field_processor_fd_acid_vent );
    }
    if( ft.id == fd_incendiary ) {
        processors.push_back( &field_processor_fd_incendiary );
    }
    if( ft.id == fd_fungicidal_gas ) {
        processors.push_back( &field_processor_fd_fungicidal_gas );
    }
    if( ft.id == fd_last_known ) {
        processors.push_back( &field_processor_fd_last_known );
    }
    if( ft.has_fire ) {
        processors.push_back( &field_processor_fire_reactions );
    }

    return processors;
}

