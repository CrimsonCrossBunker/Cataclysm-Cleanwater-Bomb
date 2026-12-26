#include "map_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/vehicles/vehicle_collision.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/calendar.h"

#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/character/character.h"
#include "domains/vehicles/vehicle.h"
#include "domains/creatures/monster.h"
static const furn_str_id furn_f_rubble( "f_rubble" );
static const furn_str_id furn_f_rubble_rock( "f_rubble_rock" );
static const furn_str_id furn_f_wreckage( "f_wreckage" );
static const itype_id itype_nail( "nail" );
static const itype_id itype_pipe( "pipe" );
static const itype_id itype_rock( "rock" );
static const itype_id itype_scrap( "scrap" );
static const itype_id itype_splinter( "splinter" );
static const itype_id itype_steel_chunk( "steel_chunk" );
static const itype_id itype_wire( "wire" );
static const ter_str_id ter_t_dirt( "t_dirt" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static const ter_str_id ter_t_rock_floor( "t_rock_floor" );


// End of 3D flags

// returns 0 if not damageable
int map_common_bash_info::damage_to( const std::map<damage_type_id, int> &str,
                                     bool supported, bool blocked ) const
{
    int min = str_min;
    if( supported && str_min_supported != -1 ) {
        min = str_min_supported;
    }
    if( blocked && str_min_blocked != -1 ) {
        min = str_min_blocked;
    }
    return damage_profile->damage_from( str, min );
}


int map_common_bash_info::hp( bool supported, bool blocked ) const
{
    if( supported  && str_max_supported != -1 ) {
        return str_max_supported;
    }
    if( blocked && str_max_blocked != -1 ) {
        return str_max_blocked;
    }
    return str_max;
}


// Bashable - common function

int ccb::domains::maps::bash_rating_internal( const map &/*map_self*/,
        const std::map<damage_type_id, int> &str,
        const furn_t &furniture, const ter_t &terrain,
        const bool allow_floor, const vehicle *veh, const int part )
{
    bool furn_smash = false;
    bool ter_smash = false;
    ///\EFFECT_STR determines what furniture can be smashed
    if( furniture.id && furniture.bash ) {
        furn_smash = true;
        ///\EFFECT_STR determines what terrain can be smashed
    } else if( terrain.bash && ( !terrain.bash->bash_below || allow_floor ) ) {
        ter_smash = true;
    }

    if( veh != nullptr && vpart_position( const_cast<vehicle &>( *veh ), part ).obstacle_at_part() ) {
        // Monsters only care about rating > 0, NPCs should want to path around cars instead
        return 2; // Should probably be a function of part hp (+armor on tile)
    }

    int damage = 0;
    int hp = 0;
    if( furn_smash ) {
        damage = furniture.bash->damage_to( str );
        hp = furniture.bash->hp();
    } else if( ter_smash ) {
        damage = terrain.bash->damage_to( str );
        hp = terrain.bash->hp();
    } else {
        return -1;
    }

    ///\EFFECT_STR increases smashing damage
    if( damage <= 0 ) {
        return 0;
    } else if( damage > hp ) {
        return 10;
    }

    int ret = ( 10 * damage ) / hp;
    // Round up to 1, so that desperate NPCs can try to bash down walls
    return std::max( ret, 1 );
}


// 3D bashable

bool ccb::domains::maps::is_bashable( const map &map_self,  const tripoint_bub_ms &p,
                                      const bool allow_floor )
{
    if( !map_self.inbounds( p ) ) {
        DebugLog( D_WARNING, D_MAP ) << "Looking for out-of-bounds is_bashable at "
                                     << p.x() << ", " << p.y() << ", " << p.z();
        return false;
    }

    if( map_self.veh_at( p ).obstacle_at_part() ) {
        return true;
    }

    return map_self.is_bashable_ter_furn( p, allow_floor );
}


bool ccb::domains::maps::is_bashable_ter( const map &map_self,  const tripoint_bub_ms &p,
        const bool allow_floor )
{
    const std::optional<map_ter_bash_info> &ter_bash = map_self.ter( p ).obj().bash;
    return ter_bash && ( !ter_bash->bash_below || allow_floor );
}


bool ccb::domains::maps::is_bashable_furn( const map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.has_furn( p ) && map_self.furn( p ).obj().bash;
}


bool map::is_bashable_ter_furn( const tripoint_bub_ms &p, const bool allow_floor ) const
{
    return ccb::domains::maps::is_bashable_furn( *this,  p ) ||
           ccb::domains::maps::is_bashable_ter( *this,  p, allow_floor );
}


int map::bash_strength( const tripoint_bub_ms &p, const bool allow_floor ) const
{
    if( ccb::domains::maps::is_bashable_furn( *this,  p ) ) {
        return furn( p ).obj().bash->str_max;
    }

    if( ccb::domains::maps::is_bashable_ter( *this,  p, allow_floor ) ) {
        return ter( p ).obj().bash->str_max;
    }

    return -1;
}


int map::bash_resistance( const tripoint_bub_ms &p, const bool allow_floor ) const
{
    if( ccb::domains::maps::is_bashable_furn( *this,  p ) ) {
        return furn( p ).obj().bash->str_min;
    }

    if( ccb::domains::maps::is_bashable_ter( *this,  p, allow_floor ) ) {
        return ter( p ).obj().bash->str_min;
    }

    return -1;
}


int ccb::domains::maps::bash_rating( const map &map_self,  const std::map<damage_type_id, int> &str,
                                     const tripoint_bub_ms &p,
                                     const bool allow_floor )
{
    if( !map_self.inbounds( p ) ) {
        DebugLog( D_WARNING, D_MAP ) << "Looking for out-of-bounds is_bashable at "
                                     << p.x() << ", " << p.y() << ", " << p.z();
        return -1;
    }

    if( str.empty() ) {
        return -1;
    }

    const furn_t &furniture = map_self.furn( p ).obj();
    const ter_t &terrain = map_self.ter( p ).obj();
    const optional_vpart_position vp = map_self.veh_at( p );
    vehicle *const veh = vp ? &vp->vehicle() : nullptr;
    const int part = vp ? vp->part_index() : -1;
    return ccb::domains::maps::bash_rating_internal( map_self,  str, furniture, terrain, allow_floor,
            veh, part );
}


// End of 3D bashable

void map::make_rubble( const tripoint_bub_ms &p, const furn_id &rubble_type, const bool items,
                       const ter_id &floor_type, bool overwrite )
{
    if( overwrite ) {
        ter_set( p, floor_type );
        furn_set( p, rubble_type );
    } else {
        // First see if there is existing furniture to destroy
        if( ccb::domains::maps::is_bashable_furn( *this,  p ) ) {
            ccb::domains::maps::destroy_furn( *this,  p, true );
        }
        // Leave the terrain alone unless it interferes with furniture placement
        if( impassable( p ) && ccb::domains::maps::is_bashable_ter( *this,  p ) ) {
            ccb::domains::maps::destroy( *this,  p, true );
        }
        // Check again for new terrain after potential destruction
        if( impassable( p ) ) {
            ter_set( p, floor_type );
        }

        if( !ccb::domains::maps::is_open_air( *this,  p ) ) {
            furn_set( p, rubble_type );
        }
    }

    if( !items || ccb::domains::maps::is_open_air( *this,  p ) ) {
        return;
    }

    //Still hardcoded, but a step up from the old stuff due to being in only one place
    const time_point now = calendar::now( world() );
    if( rubble_type == furn_f_wreckage ) {
        item chunk( itype_steel_chunk, now );
        item scrap( itype_scrap, now );
        add_item_or_charges( p, chunk );
        add_item_or_charges( p, scrap );
        if( ccb::sim::random::chance( world(),  5 ) ) {
            item pipe( itype_pipe, now );
            item wire( itype_wire, now );
            add_item_or_charges( p, pipe );
            add_item_or_charges( p, wire );
        }
    } else if( rubble_type == furn_f_rubble_rock ) {
        item rock( itype_rock, now );
        int rock_count = ccb::sim::random::range( world(),  1, 3 );
        for( int i = 0; i < rock_count; i++ ) {
            add_item_or_charges( p, rock );
        }
    } else if( rubble_type == furn_f_rubble ) {
        item splinter( itype_splinter, now );
        int splinter_count = ccb::sim::random::range( world(),  2, 8 );
        for( int i = 0; i < splinter_count; i++ ) {
            add_item_or_charges( p, splinter );
        }
        spawn_item( p, itype_nail, 1, ccb::sim::random::range( world(),  20, 50 ) );
    }
}


int ccb::domains::maps::collapse_check( const map &map_self,  const tripoint_bub_ms &p )
{
    const bool collapses = map_self.has_flag( ter_furn_flag::TFLAG_COLLAPSES, p );
    const bool supports_roof = map_self.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p );

    if( map_self.has_flag( ter_furn_flag::TFLAG_SINGLE_SUPPORT, p ) ) {
        // We should definitely collapse if there's no support below, and
        // given that a single wall as a support below isn't sufficient, a tree
        // is deemed not to be sufficient either.
        return 0;
    }

    int num_supports = p.z() == map_self.max_z() ? 0 : -5;
    // if there's support below, things are less likely to collapse
    if( p.z() > map_self.min_z() ) {
        const tripoint_bub_ms &pbelow = p + tripoint::below;
        for( const tripoint_bub_ms &tbelow : map_self.points_in_radius( pbelow, 1 ) ) {
            if( map_self.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, tbelow ) ) {
                num_supports += 1;
                if( map_self.has_flag( ter_furn_flag::TFLAG_WALL, tbelow ) ) {
                    num_supports += 2;
                }
                if( tbelow == pbelow ) {
                    num_supports += 2;
                }
            }
        }
    }

    for( const tripoint_bub_ms &t : map_self.points_in_radius( p, 1 ) ) {
        if( p == t ) {
            continue;
        }

        if( collapses ) {
            if( map_self.has_flag( ter_furn_flag::TFLAG_COLLAPSES, t ) ) {
                num_supports++;
            } else if( map_self.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, t ) ) {
                num_supports += 2;
            }
        } else if( supports_roof ) {
            if( map_self.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, t ) ) {
                if( map_self.has_flag( ter_furn_flag::TFLAG_WALL, t ) ) {
                    num_supports += 4;
                } else if( !map_self.has_flag( ter_furn_flag::TFLAG_COLLAPSES, t ) ) {
                    num_supports += 3;
                }
            }
        }
    }

    return 1.7 * num_supports;
}


// there is still some odd behavior here and there and you can get floating chunks of
// unsupported floor, but this is much better than it used to be
void ccb::domains::maps::collapse_at( map &map_self,  const tripoint_bub_ms &p, const bool silent,
                                      const bool was_supporting,
                                      const bool destroy_pos )
{
    const bool supports = was_supporting || map_self.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p );
    const bool wall_tree = was_supporting || map_self.has_flag( ter_furn_flag::TFLAG_WALL, p ) ||
                           map_self.has_flag( ter_furn_flag::TFLAG_TREE, p );
    // don't bash again if the caller already bashed here
    if( destroy_pos ) {
        ccb::domains::maps::destroy( map_self,  p, silent );
        ccb::domains::maps::crush( map_self,  p );
        map_self.make_rubble( p );
    }
    const bool still_supports = map_self.has_flag( ter_furn_flag::TFLAG_SUPPORTS_ROOF, p );

    // If something supporting the roof collapsed, see what else collapses
    if( supports && !still_supports ) {
        for( const tripoint_bub_ms &t : map_self.points_in_radius( p, 1 ) ) {
            // If z-levels are off, tz == t, so we end up skipping a lot of stuff to avoid bugs.
            const tripoint_bub_ms &tz = t + tripoint::above;
            const bool collapse_above = ccb::sim::random::chance( map_self.world(),
                                        ccb::domains::maps::collapse_check( map_self,  tz ) );

            if( map_self.supports_zlevels() && wall_tree && collapse_above ) {
                ccb::domains::maps::collapse_at( map_self,  tz, silent );

                // this tile used to support a roof, now it doesn't, which means there is only
                // open air above us
                map_self.furn_set( tz, furn_str_id::NULL_ID() );
                map_self.ter_set( tz, ter_t_open_air );
                creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                                    nullptr;
                Creature *critter = creatures != nullptr ? creatures->creature_at( tz ) : nullptr;
                if( critter != nullptr ) {
                    ccb::domains::maps::creature_on_trap( map_self,  *critter );
                }
            }
        }
    }
    // it would be great to check if collapsing ceilings smashed through the floor, but
    // that's not handled for now
}


namespace
{

void smash_item_with_wheel( map &map_self, const tripoint_bub_ms &p, map_stack::iterator &i,
                            int &power, const float material_factor, vehicle &veh,
                            std::string &damaged_item_name, int &items_damaged,
                            int &items_destroyed )
{
    const double relative_mass = static_cast<double>( i->weight().value() ) / static_cast<double>
                                 ( veh.total_mass( map_self ).value() );
    const double remaining_velocity_factor = std::clamp( ( 1.0 - ( relative_mass / 2.0 ) ), 0.0, 1.0 );
    veh.velocity = veh.velocity * remaining_velocity_factor;
    power -= material_factor;

    if( i->is_corpse() && ccb::domains::items::can_revive( *i ) ) {
        damaged_item_name = i->tname();
        items_damaged++;
        items_destroyed++;
        const mtype_id corpse_type = ccb::domains::items::get_corpse_mon( *i )->id;
        i = map_self.i_rem( p, i );
        monster mon( corpse_type );
        mon.bind_world( map_self.world() );
        mon.set_hp( mon.get_hp_max() * -2 );
        mon.setpos( map_self.get_abs( p ) );
        mdeath::splatter( &map_self, mon );
        return;
    }
    if( ccb::domains::items::is_salvageable( *i ) ) {
        item_location there( map_cursor( map_self, p ), &*i );
        std::map<itype_id, int> salvage = salvage_actor::salvage_results( there, /*efficiency =*/ 0.1,
                                          calendar::now( map_self.world() ) );
        i = map_self.i_rem( p, i );
        for( std::pair<const itype_id, int> pair : salvage ) {
            map_self.add_item_or_charges( p, item( pair.first ), pair.second );
        }
        return;
    }
    if( ccb::sim::random::chance( map_self.world(),  5 ) ) {
        const point_rel_ms move_to( ccb::sim::random::range( map_self.world(),  0, 1 ),
                                    ccb::sim::random::range( map_self.world(),  0, 1 ) );
        if( move_to != point_rel_ms() ) {
            map_self.add_item( p + move_to, *i );
            i = map_self.i_rem( p, i );
            return;
        }
    }
    i++;
}

void smash_item_non_wheel( map &map_self, const tripoint_bub_ms &p, map_stack::iterator &i,
                           int &power, const float material_factor,
                           std::string &damaged_item_name, int &items_damaged,
                           int &items_destroyed, std::vector<item> &contents )
{
    const float volume_factor = std::max<float>( 40, i->volume() / 250_ml );
    float damage_chance = 10.0f * power / volume_factor;
    bool item_was_damaged = false;
    const bool by_charges = i->count_by_charges();

    if( by_charges ) {
        damage_chance *= ccb::domains::items::charges_per_volume( *i, 250_ml );
        while( ( damage_chance > material_factor ||
                 ccb::sim::random::ratio( map_self.world(),  damage_chance, material_factor ) ) &&
               i->charges > 0 ) {
            i->charges--;
            damage_chance -= material_factor;
            item_was_damaged = true;
        }
    } else {
        const field_type_id type_blood = i->is_corpse() ? ccb::domains::items::get_mtype(
                                             *i )->bloodType() :
                                         fd_null;
        while( damage_chance > material_factor ||
               ccb::sim::random::ratio( map_self.world(),  damage_chance, material_factor ) ) {
            ccb::domains::maps::add_splash( map_self, type_blood, p, 1, damage_chance );
            damage_chance -= material_factor;
            item_was_damaged = true;
            if( i->damage() < i->max_damage() ) {
                ccb::domains::items::inc_damage( *i );
            } else {
                break;
            }
        }
    }
    power -= material_factor;

    if( item_was_damaged ) {
        if( items_damaged == 0 ) {
            damaged_item_name = i->tname();
        }
        items_damaged++;
        if( i->damage() == i->max_damage() || ( by_charges && i->charges == 0 ) ) {
            for( item *elem : i->all_items_top() ) {
                if( !ccb::domains::items::is_irremovable( *elem ) ) {
                    contents.emplace_back( *elem );
                }
            }
            i = map_self.i_rem( p, i );
            items_destroyed++;
        } else {
            i++;
        }
    } else {
        i++;
    }
}

void report_smashed_items( map &map_self, const tripoint_bub_ms &p,
                           const std::string &cause_message, const vehicle *veh,
                           const int items_damaged, const int items_destroyed,
                           const std::string &damaged_item_name,
                           const std::vector<std::string> &wheel_damage_messages )
{
    ccb::sim::WorldRuntime *const rt = map_self.world();
    map *const bubble = rt != nullptr ? rt->primary_map() : nullptr;
    if( bubble != nullptr ) {
        map &bubble_map = *bubble;
        if( items_destroyed > 1 ) {
            add_msg_if_player_sees( rt, bubble_map.get_bub( map_self.get_abs( p ) ), m_bad,
                                    _( "The %s destroys several items!" ), cause_message );
        } else if( items_destroyed == 1 && items_damaged == 1 ) {
            add_msg_if_player_sees( rt, bubble_map.get_bub( map_self.get_abs( p ) ), m_bad,
                                    //~ %1$s: the cause of destruction, %2$s: destroyed item name
                                    _( "The %1$s destroys the %2$s!" ), cause_message,
                                    damaged_item_name );
        } else if( items_damaged > 1 ) {
            add_msg_if_player_sees( rt, bubble_map.get_bub( map_self.get_abs( p ) ), m_bad,
                                    _( "The %s damages several items." ), cause_message );
        } else if( items_damaged == 1 ) {
            add_msg_if_player_sees( rt, bubble_map.get_bub( map_self.get_abs( p ) ), m_bad,
                                    //~ %1$s: the cause of damage, %2$s: damaged item name
                                    _( "The %1$s damages the %2$s." ),
                                    cause_message,
                                    damaged_item_name );
        }
    }

    const Character *const player_character = rt != nullptr ? rt->primary_character() : nullptr;
    const bool player_is_driver = veh != nullptr && player_character != nullptr &&
                                  player_character == veh->get_driver( map_self );
    const bool player_sees_damage = player_character != nullptr &&
                                    player_character->sees( map_self, p );
    if( !wheel_damage_messages.empty() && ( player_is_driver || player_sees_damage ) ) {
        for( const std::string &msg : wheel_damage_messages ) {
            ccb::sim::messages::push( rt,  m_bad, msg );
        }
    }
}

} // namespace

void ccb::domains::maps::smash_items( map &map_self,  const tripoint_bub_ms &p, int power,
                                      const std::string &cause_message,
                                      vehicle_part *vp_wheel, vehicle *veh )
{
    if( !map_self.has_items( p ) || map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_PLANT, p ) ) {
        return;
    }

    int items_damaged = 0;
    int items_destroyed = 0;
    std::string damaged_item_name;

    std::vector<item> contents;
    map_stack items = map_self.i_at( p );
    std::vector<std::string> wheel_damage_messages;

    for( auto i = items.begin(); i != items.end() && power > 0; ) {
        if( i->made_of( phase_id::LIQUID ) ) {
            i++;
            continue;
        }

        if( vp_wheel != nullptr &&
            vehicle::hit_probability( *i, vp_wheel ) < rng_float( map_self.world(),  0.0, 1.0 ) ) {
            continue;
        }

        if( vp_wheel != nullptr ) {
            ccb::domains::vehicles::collision::damage_wheel_on_item( *veh, vp_wheel, *i,
                    &wheel_damage_messages );
        }

        if( i->active ) {
            if( i->type->get_use( "explosion" ) != nullptr ) {
                const iuse_actor *actor = i->type->get_use( "explosion" )->get_actor_ptr();
                if( actor != nullptr && actor->explosion_safe_range().has_value() ) {
                    i++;
                    continue;
                }
            }
        }

        const float material_factor = ccb::domains::items::chip_resistance( *i, true );
        if( power < material_factor ) {
            i++;
            continue;
        }

        if( veh && vp_wheel ) {
            smash_item_with_wheel( map_self, p, i, power, material_factor, *veh,
                                   damaged_item_name, items_damaged, items_destroyed );
            continue;
        }

        smash_item_non_wheel( map_self, p, i, power, material_factor, damaged_item_name,
                              items_damaged, items_destroyed, contents );
    }

    report_smashed_items( map_self, p, cause_message, veh, items_damaged, items_destroyed,
                          damaged_item_name, wheel_damage_messages );

    for( const item &it : contents ) {
        map_self.add_item_or_charges( p, it );
    }
}


ter_str_id ccb::domains::maps::get_roof( const map &map_self,  const tripoint_bub_ms &p,
        const bool allow_air )
{
    // This function should not be called from the 2D mode
    // Just use t_dirt instead
    cata_assert( map_self.supports_zlevels() );

    if( p.z() < map_self.min_z() || ( p.z() <= map_self.min_z() && map_self.z_origin() == 0 ) ) {
        // Could be magma/"void" instead
        return ter_t_rock_floor;
    }

    const ter_t &ter_there = map_self.ter( p ).obj();
    const ter_str_id &roof = ter_there.roof;
    if( !roof ) {
        // No roof
        // Not acceptable if the tile is not passable
        if( !allow_air ) {
            return ter_t_dirt;
        }

        return ter_t_open_air;
    }
    if( roof == ter_str_id::NULL_ID() ) {
        debugmsg( "map::get_new_floor: %d,%d,%d has invalid roof type %s",
                  p.x(), p.y(), p.z(), roof.c_str() );
        return ter_t_dirt;
    }

    if( p.z() == -1 && roof == ter_t_rock_floor ) {
        // HACK: A hack to work around not having a "solid earth" tile
        return ter_t_dirt;
    }

    return roof;
}
