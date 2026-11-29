#include "map_internal.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_thermal_ops.h"
#include "domains/vehicles/vehicle_collision.h"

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

int ccb::domains::maps::bash_rating_internal( const map &/*map_self*/, const std::map<damage_type_id, int> &str,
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

bool ccb::domains::maps::is_bashable( const map &map_self,  const tripoint_bub_ms &p, const bool allow_floor )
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


bool ccb::domains::maps::is_bashable_ter( const map &map_self,  const tripoint_bub_ms &p, const bool allow_floor )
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
    return ccb::domains::maps::is_bashable_furn( *this,  p ) || ccb::domains::maps::is_bashable_ter( *this,  p, allow_floor );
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


int ccb::domains::maps::bash_rating( const map &map_self,  const std::map<damage_type_id, int> &str, const tripoint_bub_ms &p,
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
    return ccb::domains::maps::bash_rating_internal( map_self,  str, furniture, terrain, allow_floor, veh, part );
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
    if( rubble_type == furn_f_wreckage ) {
        item chunk( itype_steel_chunk, calendar::turn );
        item scrap( itype_scrap, calendar::turn );
        add_item_or_charges( p, chunk );
        add_item_or_charges( p, scrap );
        if( one_in( 5 ) ) {
            item pipe( itype_pipe, calendar::turn );
            item wire( itype_wire, calendar::turn );
            add_item_or_charges( p, pipe );
            add_item_or_charges( p, wire );
        }
    } else if( rubble_type == furn_f_rubble_rock ) {
        item rock( itype_rock, calendar::turn );
        int rock_count = rng( 1, 3 );
        for( int i = 0; i < rock_count; i++ ) {
            add_item_or_charges( p, rock );
        }
    } else if( rubble_type == furn_f_rubble ) {
        item splinter( itype_splinter, calendar::turn );
        int splinter_count = rng( 2, 8 );
        for( int i = 0; i < splinter_count; i++ ) {
            add_item_or_charges( p, splinter );
        }
        spawn_item( p, itype_nail, 1, rng( 20, 50 ) );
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

    int num_supports = p.z() == OVERMAP_DEPTH ? 0 : -5;
    // if there's support below, things are less likely to collapse
    if( p.z() > -OVERMAP_DEPTH ) {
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
void ccb::domains::maps::collapse_at( map &map_self,  const tripoint_bub_ms &p, const bool silent, const bool was_supporting,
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
            const bool collapse_above = one_in( ccb::domains::maps::collapse_check( map_self,  tz ) );

            if( map_self.supports_zlevels() && wall_tree && collapse_above ) {
                ccb::domains::maps::collapse_at( map_self,  tz, silent );

                // this tile used to support a roof, now it doesn't, which means there is only
                // open air above us
                map_self.furn_set( tz, furn_str_id::NULL_ID() );
                map_self.ter_set( tz, ter_t_open_air );
                Creature *critter = get_creature_tracker().creature_at( tz );
                if( critter != nullptr ) {
                    ccb::domains::maps::creature_on_trap( map_self,  *critter );
                }
            }
        }
    }
    // it would be great to check if collapsing ceilings smashed through the floor, but
    // that's not handled for now
}


void ccb::domains::maps::smash_items( map &map_self,  const tripoint_bub_ms &p, int power, const std::string &cause_message,
                       vehicle_part *vp_wheel, vehicle *veh )
{
    if( !map_self.has_items( p ) || map_self.has_flag_ter_or_furn( ter_furn_flag::TFLAG_PLANT, p ) ) {
        return;
    }

    // Keep track of how many items have been damaged, and what the first one is
    bool item_was_damaged = false;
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

        if( vp_wheel != nullptr && vehicle::hit_probability( *i, vp_wheel ) < rng_float( 0.0, 1.0 ) ) {
            // The wheel missed the item.
            continue;
        }

        if( vp_wheel != nullptr ) {
            ccb::domains::vehicles::collision::damage_wheel_on_item( *(veh),  vp_wheel, *i, &wheel_damage_messages );
        }

        if( i->active ) {
            // Get the explosion item actor
            if( i->type->get_use( "explosion" ) != nullptr ) {
                const iuse_actor *actor = i->type->get_use( "explosion" )->get_actor_ptr();
                if( actor != nullptr && actor->explosion_safe_range().has_value() ) {
                    // If we're looking at another bomb, don't blow it up early for now.
                    // i++ here because we aren't iterating in the loop header.
                    i++;
                    continue;
                }
            }
        }

        const float material_factor = ccb::domains::items::chip_resistance( *(i),  true );
        if( power < material_factor ) {
            i++;
            continue;
        }

        if( veh && vp_wheel ) {
            const double relative_mass = static_cast<double>( i->weight().value() ) / static_cast<double>
                                         ( veh->total_mass( map_self ).value() );
            // Make sure our velocity doesn't flip signs. i.e. we don't "bounce" off an object, even one that's more than 2.0x as heavy as our vehicle.
            const double remaining_velocity_factor = std::clamp( ( 1.0 - ( relative_mass / 2.0 ) ), 0.0, 1.0 );
            // Wheel runs over object --> Vehicle loses some speed
            veh->velocity = veh->velocity * remaining_velocity_factor;

            // Always reduce power of remaining wheel damage.
            power -= material_factor;

            // Wheels running over items can do one of three things to the item:
            // For non-pulped corpses, they can gib the corpse.
            // For salvageable items, they salvage them, at extreme loss. e.g. a pile of sticks can be turned into scattered "splintered wood"
            // For all other items they are either ejected (rarely) or the wheels roll over them (do nothing).
            if( i->is_corpse() && ccb::domains::items::can_revive( *(i) ) ) {
                damaged_item_name = i->tname();
                items_damaged++;
                items_destroyed++;
                const mtype_id corpse_type = ccb::domains::items::get_corpse_mon( *(i) )->id;
                // Remove the corpse first, to make sure we have space for the resulting gibs.
                i = map_self.i_rem( p, i );
                // Extremely funny implementation: Making a fake monster and splattering it.
                monster mon( corpse_type );
                mon.set_hp( mon.get_hp_max() * -2 );
                mon.setpos( map_self.get_abs( p ) );
                mdeath::splatter( (&map_self), mon );
                continue;
            } else if( ccb::domains::items::is_salvageable( *(i) ) ) {
                item_location there( map_cursor( p ), &*i );
                std::map<itype_id, int> salvage = salvage_actor::salvage_results( there, /*efficiency =*/ 0.1 );
                i = map_self.i_rem( p, i ); // Remove item we just fake "cut up" and preserve our iterator
                for( std::pair<const itype_id, int> pair : salvage ) {
                    map_self.add_item_or_charges( p, item( pair.first ), pair.second );
                }
            } else {
                // Small chance: Eject item away from wheel
                if( one_in( 5 ) ) {
                    point_rel_ms move_to( rng( 0, 1 ), rng( 0, 1 ) );
                    if( move_to != point_rel_ms() ) {  // Don't "move" to the same tile, always an adjacent one
                        map_self.add_item( p + move_to, *i );
                        i = map_self.i_rem( p, i );
                        continue;
                    }
                }
                // Nothing happens! Item stays where it is, vehicle keeps rolling with its remaining velocity.
                i++;
            }
            continue;
        }

        // The volume check here pretty much only influences corpses and very large items
        const float volume_factor = std::max<float>( 40, i->volume() / 250_ml );
        float damage_chance = 10.0f * power / volume_factor;
        // Example:
        // Power 40 (just below C4 epicenter) vs plank
        // damage_chance = 10 * 40 / 40 = 10, material_factor = 8
        // Will deal 1 damage, then 20% chance for another point
        // Power 20 (grenade minus shrapnel) vs glass bottle
        // 10 * 20 / 40 = 5 vs 1
        // 5 damage (destruction)

        const bool by_charges = i->count_by_charges();
        // See if they were damaged
        if( by_charges ) {
            damage_chance *= ccb::domains::items::charges_per_volume( *(i),  250_ml );
            while( ( damage_chance > material_factor ||
                     x_in_y( damage_chance, material_factor ) ) &&
                   i->charges > 0 ) {
                i->charges--;
                damage_chance -= material_factor;
                // We can't increment items_damaged directly because a single item can be damaged more than once
                item_was_damaged = true;
            }
        } else {
            const field_type_id type_blood = i->is_corpse() ? ccb::domains::items::get_mtype( *(i) )->bloodType() : fd_null;
            while( damage_chance > material_factor || x_in_y( damage_chance, material_factor ) ) {
                ccb::domains::maps::add_splash( map_self,  type_blood, p, 1, damage_chance );
                damage_chance -= material_factor;
                item_was_damaged = true;
                if( i->damage() < i->max_damage() ) {
                    ccb::domains::items::inc_damage( *(i) );
                } else {
                    break;
                }
            }
        }
        power -= material_factor;

        // If an item was damaged, increment the counter and set it as most recently damaged.
        if( item_was_damaged ) {
            // If this is the first item to be damaged, store its name in damaged_item_name.
            if( items_damaged == 0 ) {
                damaged_item_name = i->tname();
            }
            // Increment the counter, and reset the flag.
            items_damaged++;
            item_was_damaged = false;
            // Remove them if they were damaged too much
            // Only call this if we actually damaged something, so a corpse that
            // was already at max_damage level can be removed correctly.
            if( i->damage() == i->max_damage() || ( by_charges && i->charges == 0 ) ) {
                // But save the contents, except for irremovable gunmods
                for( item *elem : i->all_items_top() ) {
                    if( !ccb::domains::items::is_irremovable( *(elem) ) ) {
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

    // Let the player know that the item was damaged if they can see it.
    map &bubble_map = reality_bubble();

    if( items_destroyed > 1 ) {
        add_msg_if_player_sees( bubble_map.get_bub( map_self.get_abs( p ) ), m_bad,
                                _( "The %s destroys several items!" ), cause_message );
    } else if( items_destroyed == 1 && items_damaged == 1 ) {
        add_msg_if_player_sees( bubble_map.get_bub( map_self.get_abs( p ) ), m_bad,
                                //~ %1$s: the cause of destruction, %2$s: destroyed item name
                                _( "The %1$s destroys the %2$s!" ), cause_message,
                                damaged_item_name );
    } else if( items_damaged > 1 ) {
        add_msg_if_player_sees( bubble_map.get_bub( map_self.get_abs( p ) ), m_bad,
                                _( "The %s damages several items." ), cause_message );
    } else if( items_damaged == 1 ) {
        add_msg_if_player_sees( bubble_map.get_bub( map_self.get_abs( p ) ), m_bad,
                                //~ %1$s: the cause of damage, %2$s: damaged item name
                                _( "The %1$s damages the %2$s." ),
                                cause_message,
                                damaged_item_name );
    }

    const bool player_is_driver = veh != nullptr && &get_player_character() == veh->get_driver( map_self );
    const bool player_sees_damage = get_player_character().sees( map_self, p );

    if( !wheel_damage_messages.empty() && ( player_is_driver || player_sees_damage ) ) {
        for( const std::string &msg : wheel_damage_messages ) {
            add_msg( m_bad, msg );
        }
    }

    for( const item &it : contents ) {
        map_self.add_item_or_charges( p, it );
    }
}


ter_str_id ccb::domains::maps::get_roof( const map &map_self,  const tripoint_bub_ms &p, const bool allow_air )
{
    // This function should not be called from the 2D mode
    // Just use t_dirt instead
    cata_assert( map_self.supports_zlevels() );

    if( p.z() <= -OVERMAP_DEPTH ) {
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
