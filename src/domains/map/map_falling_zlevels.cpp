#include "map_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_armor_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/character/player_control.h"
#include "sim/world/world_session_hooks.h"
#include "sim/world/world_runtime.h"

#include <set>

#include "domains/game/world_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
static const bionic_id bio_shock_absorber( "bio_shock_absorber" );
static const damage_type_id damage_bash( "bash" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_slow_descent( "slow_descent" );
static const efftype_id effect_strengthened_gravity( "strengthened_gravity" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_weakened_gravity( "weakened_gravity" );
static const flag_id json_flag_JETPACK( "JETPACK" );
static const flag_id json_flag_LEVITATION( "LEVITATION" );
static const json_character_flag json_flag_ONE_STORY_FALL( "ONE_STORY_FALL" );
static const json_character_flag json_flag_WALL_CLING( "WALL_CLING" );


bool ccb::domains::maps::has_floor( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.supports_zlevels() || p.z() < -OVERMAP_DEPTH + 1 || p.z() > OVERMAP_HEIGHT ) {
        return true;
    }
    if( !map_self.inbounds( p ) ) {
        return true;
    }
    return !map_self.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p ) &&
           !map_self.has_flag( ter_furn_flag::TFLAG_NO_FLOOR_WATER, p );
}


bool ccb::domains::maps::has_floor_or_water( const map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.supports_zlevels() || p.z() < -OVERMAP_DEPTH + 1 || p.z() > OVERMAP_HEIGHT ) {
        return true;
    }
    if( !map_self.inbounds( p ) ) {
        return true;
    }
    return !map_self.has_flag( ter_furn_flag::TFLAG_NO_FLOOR, p );
}


bool ccb::domains::maps::supports_above( const map &map_self,  const tripoint_bub_ms &p )
{
    const const_maptile tile = map_self.maptile_at( p );
    const ter_t &ter = tile.get_ter_t();
    if( ter.movecost == 0 ) {
        return true;
    }

    const furn_id &frn_id = tile.get_furn();
    if( frn_id != furn_str_id::NULL_ID() ) {
        const furn_t &frn = frn_id.obj();
        if( frn.movecost < 0 ) {
            return true;
        }
    }

    return map_self.veh_at( p ).has_value();
}


bool ccb::domains::maps::has_floor_or_support( const map &map_self,  const tripoint_bub_ms &p )
{
    const tripoint_bub_ms below( p.xy(), p.z() - 1 );
    return !ccb::domains::maps::valid_move( map_self,  p, below, false, true );
}


bool ccb::domains::maps::has_vehicle_floor( const map &map_self,  const tripoint_bub_ms &p )
{
    return map_self.veh_at( p ).part_with_feature( "BOARDABLE", false ) ||
           map_self.veh_at( p ).part_with_feature( "OBSTACLE", false );
}


void ccb::domains::maps::drop_everything( map &map_self,  const tripoint_bub_ms &p )
{
    // Creature has their own gravity check
    ccb::domains::maps::drop_creature( map_self,  p );

    // TODO: Should be more nuance here, only low density items/furniture should float on water etc
    if( !ccb::domains::maps::has_floor_or_water( map_self,  p ) ) {
        ccb::domains::maps::drop_furniture( map_self,  p );
        ccb::domains::maps::drop_items( map_self,  p );
        ccb::domains::maps::drop_vehicle( map_self,  p );
        ccb::domains::maps::drop_fields( map_self,  p );
    }
}


void ccb::domains::maps::drop_furniture( map &map_self,  const tripoint_bub_ms &p )
{
    const furn_id &frn = map_self.furn( p );
    if( frn == furn_str_id::NULL_ID() || frn->has_flag( ter_furn_flag::TFLAG_FLOATS_IN_AIR ) ) {
        return;
    }

    enum support_state {
        SS_NO_SUPPORT = 0,
        SS_BAD_SUPPORT, // TODO: Implement bad, shaky support
        SS_GOOD_SUPPORT,
        SS_FLOOR, // Like good support, but bash floor instead of tile below
        SS_CREATURE
    };

    // Checks if the tile:
    // has floor (supports unconditionally)
    // has support below
    // has unsupporting furniture below (bad support, things should "slide" if possible)
    // has no support and thus allows things to fall through
    const auto check_tile = [&map_self]( const tripoint_bub_ms & pt ) {
        if( ccb::domains::maps::has_floor_or_water( map_self,  pt ) ) {
            return SS_FLOOR;
        }

        tripoint_bub_ms below_dest( pt.xy(), pt.z() - 1 );
        if( ccb::domains::maps::supports_above( map_self,  below_dest ) ) {
            return SS_GOOD_SUPPORT;
        }

        const furn_id &frn_id = map_self.furn( below_dest );
        if( frn_id != furn_str_id::NULL_ID() ) {
            const furn_t &frn = frn_id.obj();
            // Allow crushing tiny/nocollide furniture
            if( !frn.has_flag( ter_furn_flag::TFLAG_TINY ) &&
                !frn.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) ) {
                return SS_BAD_SUPPORT;
            }
        }

        creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() : nullptr;
        if( creatures != nullptr && creatures->creature_at( below_dest ) != nullptr ) {
            // Smash a critter
            return SS_CREATURE;
        }

        return SS_NO_SUPPORT;
    };

    tripoint_bub_ms current( point_bub_ms( p.xy() ), p.z() + 1 );
    support_state last_state = SS_NO_SUPPORT;
    while( last_state == SS_NO_SUPPORT ) {
        current.z()--;
        // Check current tile
        last_state = check_tile( current );
    }

    if( current == p ) {
        // Nothing happened
        if( last_state != SS_FLOOR ) {
            ccb::domains::maps::support_dirty( map_self,  current );
        }

        return;
    }

    map_self.furn_set( p, furn_str_id::NULL_ID() );
    map_self.furn_set( current, frn );

    // If it's sealed, we need to drop items with it
    const furn_t &frn_obj = frn.obj();
    if( frn_obj.has_flag( ter_furn_flag::TFLAG_SEALED ) && map_self.has_items( p ) ) {
        map_stack old_items = map_self.i_at( p );
        map_stack new_items = map_self.i_at( current );
        for( const item &it : old_items ) {
            new_items.insert( it );
        }

        map_self.i_clear( p );
    }

    // Approximate weight/"bulkiness" based on strength to drag
    int weight;
    if( frn_obj.has_flag( ter_furn_flag::TFLAG_TINY ) ||
        frn_obj.has_flag( ter_furn_flag::TFLAG_NOCOLLIDE ) ) {
        weight = 5;
    } else {
        weight = frn_obj.is_movable() ? frn_obj.move_str_req : 20;
    }

    if( frn_obj.has_flag( ter_furn_flag::TFLAG_ROUGH ) ||
        frn_obj.has_flag( ter_furn_flag::TFLAG_SHARP ) ) {
        weight += 5;
    }

    // TODO: Balance this.
    int dmg = weight * ( p.z() - current.z() );

    if( last_state == SS_FLOOR ) {
        // Bash the same tile twice - once for furniture, once for the floor
        ccb::domains::maps::bash( map_self,  current, dmg, false, false, true );
        ccb::domains::maps::bash( map_self,  current, dmg, false, false, true );
    } else if( last_state == SS_BAD_SUPPORT || last_state == SS_GOOD_SUPPORT ) {
        ccb::domains::maps::bash( map_self,  current, dmg, false, false, false );
        tripoint_bub_ms below{ current + tripoint::below };
        ccb::domains::maps::bash( map_self,  below, dmg, false, false, false );
    } else if( last_state == SS_CREATURE ) {
        const std::string &furn_name = frn_obj.name();
        ccb::domains::maps::bash( map_self,  current, dmg, false, false, false );
        tripoint_bub_ms below{ current + tripoint::below };
        creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() : nullptr;
        Creature *critter = creatures != nullptr ? creatures->creature_at( below ) : nullptr;
        if( critter == nullptr ) {
            debugmsg( "drop_furniture couldn't find creature at %d,%d,%d",
                      below.x(), below.y(), below.z() );
            return;
        }

        critter->add_msg_player_or_npc( m_bad, _( "Falling %s hits you!" ),
                                        _( "Falling %s hits <npcname>" ),
                                        furn_name );
        // TODO: A chance to dodge/uncanny dodge
        if( critter->has_multi_part_anatomy() ) {
            // FIXME: Hardcoded damage types
            critter->deal_damage( nullptr, bodypart_id( "torso" ), damage_instance( damage_bash,
                                  ccb::sim::random::range( map_self.world(),  dmg / 3, dmg ),
                                  0, 0.5f ) );
            critter->deal_damage( nullptr, bodypart_id( "head" ),  damage_instance( damage_bash,
                                  ccb::sim::random::range( map_self.world(),  dmg / 3, dmg ),
                                  0, 0.5f ) );
            critter->deal_damage( nullptr, bodypart_id( "leg_l" ), damage_instance( damage_bash,
                                  ccb::sim::random::range( map_self.world(),  dmg / 2, dmg ),
                                  0, 0.4f ) );
            critter->deal_damage( nullptr, bodypart_id( "leg_r" ), damage_instance( damage_bash,
                                  ccb::sim::random::range( map_self.world(),  dmg / 2, dmg ),
                                  0, 0.4f ) );
            critter->deal_damage( nullptr, bodypart_id( "arm_l" ), damage_instance( damage_bash,
                                  ccb::sim::random::range( map_self.world(),  dmg / 2, dmg ),
                                  0, 0.4f ) );
            critter->deal_damage( nullptr, bodypart_id( "arm_r" ), damage_instance( damage_bash,
                                  ccb::sim::random::range( map_self.world(),  dmg / 2, dmg ),
                                  0, 0.4f ) );
        } else {
            // TODO: Monster's armor and size - don't crush hulks with chairs
            critter->apply_damage( nullptr, bodypart_id( "torso" ), ccb::sim::random::range( map_self.world(),
                                   dmg, dmg * 2 ) );
        }
    }

    // Re-queue for another check, in case bash destroyed something
    ccb::domains::maps::support_dirty( map_self,  current );
}


void ccb::domains::maps::drop_items( map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.has_items( p ) ) {
        return;
    }

    map_stack items = map_self.i_at( p );
    // TODO: Make items check the volume tile below can accept
    // rather than disappearing if it would be overloaded

    tripoint_bub_ms below( p );
    int max_height_fallen = 0;
    while( !ccb::domains::maps::has_floor_or_water( map_self,  below ) ) {
        below.z()--;
        max_height_fallen++;
    }

    if( below == p ) {
        return;
    }

    float damage_total = 0.0f;
    for( item &i : items ) {
        units::mass wt_dropped = i.weight();

        if( max_height_fallen <= 0 ) {
            debugmsg( "Tried to calculate damage for falling item, but item somehow fell less than one z-level!" );
            max_height_fallen = 1;
        }
        creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() : nullptr;
        Creature *creature_below = creatures != nullptr ? creatures->creature_at( below ) : nullptr;
        double height_fallen = max_height_fallen;
        if( creature_below ) {
            // Discount most of the first z-level's falling distance, depending on how big the creature is
            // Characters (player/NPC) are normally medium, which is 0.5 or standing about 1.2m tall.
            // This is shorter than the average adult, but it's an *okay* approximation.
            height_fallen -= occupied_tile_fraction( creature_below->get_size() );
        }
        // in meters, assuming one z-level is ~2.5m.
        const double distance_to_fall = height_fallen * 2.5;

        // in meters per second (squared).
        const double gravity_acceleration_constant = 9.8;

        // in seconds.
        double falling_time = sqrt( 2 * distance_to_fall / gravity_acceleration_constant );

        // in meters per second.
        double velocity_at_impact = gravity_acceleration_constant * falling_time;

        // in joules.
        double impact_energy = to_kilogram( wt_dropped ) * std::pow( velocity_at_impact, 2.0 ) / 2.0;

        // in faces smashed (parts per hundred).
        double damage = sqrt( impact_energy );
        damage_total += damage;

        map_self.add_item_or_charges( below, i );

        // Bash creature standing below
        if( creature_below ) {
            // creature's dodge modifier
            float dodge_mod = creature_below->dodge_roll();

            // Most of the threat comes from the projectile going very fast before it enters a creature's vertical FOV
            // or e.g. it fell from so high up that there was no indication of something coming down before it (possibly) hits
            float hit_mod = velocity_at_impact / ( dodge_mod + 5 );

            int creature_hit_chance = ccb::sim::random::range( map_self.world(),  0, 100 );
            double avoid_chance = hit_mod * occupied_tile_fraction( creature_below->get_size() );
            // We use sqrt here because it trends back towards 1. Spectacularly low hit_mod will still have SOME chance to hit while
            // hits of >1 avoid_chance are not always going to strike the head
            creature_hit_chance /= sqrt( avoid_chance );
            bodypart_id hit_part;
            if( creature_hit_chance < 15 ) {
                hit_part = creature_below->get_random_body_part_of_type( bp_type::head );
            } else if( creature_hit_chance < 30 ) {
                hit_part = creature_below->get_random_body_part_of_type( bp_type::torso );
            } else if( creature_hit_chance < 90 ) {
                hit_part = creature_below->get_random_body_part_of_type( bp_type::arm );
            } else if( creature_hit_chance < 100 ) {
                hit_part = creature_below->get_random_body_part_of_type( bp_type::leg );
            } else {
                add_msg_if_player_sees( map_self.world(), creature_below->pos_bub(),
                                        _( "Falling %1$s misses %2$s!" ), i.tname(),
                                        creature_below->disp_name() );
            }
            // Did we hit at all? Then run the message.
            if( creature_hit_chance < 100 ) {
                if( hit_part.is_valid() && creature_below->has_multi_part_anatomy() ) {
                    //~First positional argument: Item name. Second: Name of a person (e.g. "Jane") or player (e.g. "you"). Third: Body part name, accusative.
                    const std::string msg = _( "Falling %1$s hits %2$s on the %3$s for %4$i damage!" );
                    add_msg_if_player_sees( map_self.world(), creature_below->pos_bub(), msg,
                                            i.tname(), creature_below->disp_name(), hit_part->accusative, static_cast<int>( damage ) );
                } else {
                    add_msg_if_player_sees( map_self.world(), creature_below->pos_bub(),
                                            _( "Falling %1$s hits %2$s for %3$i damage!" ),
                                            i.tname(), creature_below->disp_name(), static_cast<int>( damage ) );
                }
                // FIXME: Hardcoded damage type!
                creature_below->deal_damage( nullptr, hit_part, damage_instance( damage_bash, damage ) );
            }
        }

        // Bash items at bottom since currently bash_items only bash glass items
        // FIXME: Hardcoded damage type!
        int chance = static_cast<int>( 200 * ccb::domains::items::resist( i,  damage_bash, true ) / damage + 1 );
        if( ccb::sim::random::chance( map_self.world(),  chance ) ) {
            ccb::domains::items::inc_damage( i );
        }
    }

    // Bash terain, furniture and vehicles on tile below
    ccb::domains::maps::bash( map_self,  below, damage_total / 2 );
    map_self.i_clear( p );
}


void ccb::domains::maps::drop_vehicle( map &map_self,  const tripoint_bub_ms &p )
{
    const optional_vpart_position vp = map_self.veh_at( p );
    if( !vp ) {
        return;
    }
    vp->vehicle().is_falling = true;
    map_self.set_seen_cache_dirty( p );
}


void ccb::domains::maps::drop_fields( map &map_self,  const tripoint_bub_ms &p )
{
    field &fld = map_self.field_at( p );
    if( fld.field_count() == 0 ) {
        return;
    }

    const tripoint_bub_ms below = p + tripoint::below;
    for( const auto &iter : fld ) {
        const field_entry &entry = iter.second;
        // For now only drop cosmetic fields, which don't warrant per-turn check
        // Active fields "drop themselves"
        if( entry.get_field_type()->accelerated_decay ) {
            map_self.add_field( below, entry.get_field_type(), entry.get_field_intensity(), entry.get_field_age() );
            map_self.remove_field( p, entry.get_field_type() );
        }
    }
}


void ccb::domains::maps::drop_creature( map &map_self,  const tripoint_bub_ms &p )
{
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() : nullptr;
    monster *mon_at_p = creatures != nullptr ? creatures->creature_at<monster>( p ) : nullptr;
    if( mon_at_p ) {
        mon_at_p->gravity_check( ( &map_self ) );
        // Handle character potentially standing on monster ("zed walking")
        ccb::domains::maps::drop_creature( map_self,  p + tripoint_rel_ms::above );
        return;
    }
    Character *char_at_p = creatures != nullptr ? creatures->creature_at<Character>( p ) : nullptr;
    if( char_at_p ) {
        char_at_p->gravity_check( ( &map_self ) );
    }
}


void ccb::domains::maps::support_dirty( map &map_self,  const tripoint_bub_ms &p )
{
    if( !map_self.supports_zlevels() || !map_self.inbounds( p ) ) {
        return;
    }
    ccb::sim::WorldRuntime *const rt = map_self.world();
    const ccb::sim::session::IMpSessionHooks *const hooks = rt != nullptr ? rt->mp_hooks() : nullptr;
    if( hooks != nullptr && hooks->has_regions( *rt ) && map_self.has_loaded_submap( p ) ) {
        const tripoint_abs_ms absolute = map_self.get_abs( p );
        const tripoint_abs_sm sm_pos = project_to<coords::sm>( absolute );
        map *const primary = rt->primary_map();
        const map *const owner = primary != nullptr ?
                                 hooks->loaded_map_at_sm(
                                     *rt, *primary,
                                     ccb::protocol::world_coord{ sm_pos.x(), sm_pos.y(), sm_pos.z() } ) :
                                 nullptr;
        if( owner && owner->unsafe_get_submap_at( owner->get_bub( absolute ) ) ==
            map_self.unsafe_get_submap_at( p ) ) {
            hooks->insert_pending_support(
                *rt, ccb::protocol::world_coord{ absolute.x(), absolute.y(), absolute.z() } );
            return;
        }
    }
    map_self.support_cache_dirty.insert( p );
}


void ccb::domains::maps::process_falling( map &map_self )
{
    CATA_PROFILE_SCOPE();
    if( !map_self.supports_zlevels() ) {
        map_self.support_cache_dirty.clear();
        return;
    }

    ccb::sim::WorldRuntime *const rt = map_self.world();
    const ccb::sim::session::IMpSessionHooks *const hooks = rt != nullptr ? rt->mp_hooks() : nullptr;
    if( hooks != nullptr && map_self.is_reality_bubble() && hooks->has_regions( *rt ) ) {
        // Local queues can contain work scheduled just before a view joined.
        // Collect all due cells before dropping anything. A drop can enqueue
        // another cell for the next pass.
        std::set<tripoint_abs_ms> due;
        for( const ccb::protocol::world_coord &coord : hooks->take_pending_support( *rt ) ) {
            due.insert( tripoint_abs_ms( coord.x, coord.y, coord.z ) );
        }
        hooks->visit_resident_maps( *rt, map_self, [&]( map & view ) {
            for( const tripoint_bub_ms &p : view.support_cache_dirty ) {
                due.insert( view.get_abs( p ) );
            }
            view.support_cache_dirty.clear();
        } );
        for( const tripoint_abs_ms &absolute : due ) {
            const tripoint_abs_sm sm_pos = project_to<coords::sm>( absolute );
            map *const owner = hooks->loaded_map_at_sm(
                                   *rt, map_self,
                                   ccb::protocol::world_coord{ sm_pos.x(), sm_pos.y(), sm_pos.z() } );
            if( !owner ) {
                continue;
            }
            std::optional<swap_map> context;
            if( owner != (&map_self) ) {
                context.emplace( *owner );
            }
            const tripoint_bub_ms p = owner->get_bub( absolute );
            ccb::domains::maps::build_floor_cache( *(owner),  p.z() );
            ccb::domains::maps::drop_everything( *(owner),  p );
        }
        return;
    }

    if( !map_self.support_cache_dirty.empty() ) {
        add_msg_debug( debugmode::DF_MAP, "Checking %d tiles for falling objects",
                       map_self.support_cache_dirty.size() );
        // We want the cache to stay constant, but falling can change it
        std::set<tripoint_bub_ms> last_cache = std::move( map_self.support_cache_dirty );
        map_self.support_cache_dirty.clear();
        for( const tripoint_bub_ms &p : last_cache ) {
            if( map_self.inbounds( p ) ) {
                ccb::domains::maps::drop_everything( map_self,  p );
            }
        }
    }
}


namespace
{

bool displace_monster_under_falling_player( map &map_self, const Creature &c,
        creature_tracker &creatures, const tripoint_bub_ms &below )
{
    const Character *ch = c.as_character();
    ccb::sim::WorldRuntime *const rt = ch != nullptr ?
                                       ( ch->world() != nullptr ? ch->world() : map_self.world() ) : map_self.world();
    if( ch == nullptr || !( rt != nullptr && rt->controls() != nullptr ?
                            rt->controls()->controlled( *ch ) : ch->has_native_player_control() ) ) {
        return false;
    }
    // Only player-controlled characters can land on and displace a zombie.
    Creature *critter = creatures.creature_at( below, true );
    if( critter == nullptr || critter->has_multi_part_anatomy() ) {
        return false;
    }

    std::vector<tripoint_bub_ms> valid;
    for( const tripoint_bub_ms &pt : map_self.points_in_radius( below, 1 ) ) {
        if( rt != nullptr && ccb::domains::game::is_empty( *rt, pt ) ) {
            valid.push_back( pt );
        }
    }

    if( valid.empty() ) {
        critter->setpos( c.pos_abs() );
        ccb::sim::messages::push( rt,  m_bad, _( "You fall down under %s!" ), critter->disp_name() );
    } else {
        critter->setpos( map_self, random_entry( rt,  valid ) );
    }
    return true;
}

void resolve_character_fall_landing( map &map_self, Character &you,
                                     const character_action_guard &lifetime,
                                     tripoint_bub_ms &where, const tripoint_abs_ms &landing,
                                     int height )
{
    if( you.get_size() == creature_size::tiny ) {
        height = std::max( 0, height - 1 );
    }

    if( you.has_flag( json_flag_ONE_STORY_FALL ) ) {
        height = std::max( 0, height - 1 );
    }

    if( you.has_effect( effect_weakened_gravity ) ) {
        height = std::max( 0, height - 1 );
    }

    if( you.has_effect( effect_strengthened_gravity ) ) {
        height += 1;
    }

    const bool can_slow_fall = ccb::domains::character::can_fly( you );
    if( !lifetime || you.pos_abs() != landing ) {
        return;
    }
    if( can_slow_fall ) {
        you.add_msg_player_or_npc( _( "You spread your wings to slow your fall." ),
                                   _( "<npcname> spreads their wings to slow their fall." ) );
        height = std::max( 0, height - 2 );
    }

    item jetpack = ccb::domains::character::item_worn_with_flag( you, json_flag_JETPACK );

    if( ccb::domains::character::has_active_bionic( you, bio_shock_absorber ) ) {
        you.add_msg_if_player( m_info,
                               _( "You hit the ground hard, but your grav chute handles the impact admirably!" ) );
    } else if( !jetpack.is_null() ) {
        if( ccb::domains::items::ammo_sufficient( jetpack, &you ) ) {
            you.add_msg_player_or_npc( _( "You ignite your %s and use it to break the fall." ),
                                       _( "<npcname> uses their %s to break the fall." ), jetpack.tname() );
            ccb::domains::items::activation_consume( jetpack, 1, you.pos_bub(), &you );
        } else {
            you.add_msg_if_player( m_bad,
                                   _( "You attempt to break the fall with your %s but it is out of fuel!" ), jetpack.tname() );
            you.impact( height * 30, where );
        }
    } else {
        you.impact( height * 30, where );
    }

    if( !lifetime || you.pos_abs() != landing ) {
        return;
    }
    where = map_self.get_bub( landing );
    if( map_self.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, where ) ) {
        ccb::domains::character::set_underwater( you, true );
        if( ccb::sim::WorldRuntime *const rt = you.world() != nullptr ? you.world() : map_self.world() ) {
            ccb::domains::game::water_affect_items( *rt, you );
        }
        if( !lifetime ) {
            return;
        }
        you.add_msg_player_or_npc( _( "You dive into water." ), _( "<npcname> dives into water." ) );
    }
}

} // namespace

// TODO: Should be moved to submap or Creature?
bool ccb::domains::maps::try_fall( map &map_self, const tripoint_bub_ms &p, Creature *c )
{
    if( c == nullptr ) {
        return false;
    }
    // A character moving between seats is temporarily unboarded. Vehicle
    // support still prevents falling, including the zero-height case which
    // would otherwise push a monster below aside and drop through the deck.
    if( ccb::domains::maps::has_vehicle_floor( map_self, p ) ) {
        return false;
    }

    if( c->has_effect_with_flag( json_flag_LEVITATION ) && !c->has_effect( effect_slow_descent )
        && !c->has_effect( effect_stunned ) && !c->has_effect( effect_psi_stunned ) ) {
        return false;
    }

    int height = 0;
    tripoint_bub_ms where( p );
    tripoint_bub_ms below( where + tripoint_rel_ms::below );
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() : nullptr;
    while( ccb::domains::maps::valid_move( map_self, where, below, false, true ) ) {
        where.z()--;
        if( creatures != nullptr && creatures->creature_at( where ) != nullptr ) {
            where.z()++;
            break;
        }

        below.z()--;
        height++;
    }

    if( height == 0 ) {
        if( creatures == nullptr ||
            !displace_monster_under_falling_player( map_self, *c, *creatures, below ) ) {
            return false;
        }
        height++;
        where.z()--;
    }

    c->add_msg_if_npc( _( "<npcname> falls down a level!" ) );
    Character *you = dynamic_cast<Character *>( c );
    if( you == nullptr ) {
        c->setpos( map_self, where );
        if( c->get_size() == creature_size::tiny ) {
            height = std::max( 0, height - 1 );
        }
        if( c->has_effect( effect_weakened_gravity ) ) {
            height = std::max( 0, height - 1 );
        }
        if( c->has_effect( effect_strengthened_gravity ) ) {
            height += 1;
        }
        c->impact( height * 10, where );
        return true;
    }

    const character_action_guard lifetime( *you );
    if( !lifetime ) {
        return false;
    }
    const tripoint_abs_ms landing = map_self.get_abs( where );
    if( you->has_flag( json_flag_WALL_CLING ) && ccb::domains::maps::is_wall_adjacent( map_self, p ) ) {
        you->add_msg_player_or_npc( _( "You attach yourself to the nearby wall." ),
                                    _( "<npcname> clings to the wall." ) );
        return false;
    }

    ccb::sim::WorldRuntime *const rt = you->world() != nullptr ? you->world() : map_self.world();
    if( rt != nullptr && rt->controls() != nullptr ?
        rt->controls()->controlled( *you ) : you->has_native_player_control() ) {
        you->add_msg_if_player( m_bad, n_gettext( "You fall down %d story!", "You fall down %d stories!",
                                height ),
                                height );
        // Remote players use the same vertical costs and move hooks as the host.
        if( rt != nullptr ) {
            ccb::domains::game::vertical_move( *rt, *you, -height, true );
        } else {
            you->setpos( map_self, where );
        }
    } else {
        you->setpos( map_self, where );
    }
    if( !lifetime || you->pos_abs() != landing ) {
        return true;
    }

    resolve_character_fall_landing( map_self, *you, lifetime, where, landing, height );
    return true;
}


bool ccb::domains::maps::is_cornerfloor( const map &map_self,  const tripoint_bub_ms &p )
{
    if( map_self.impassable( p ) ) {
        return false;
    }
    std::set<tripoint_bub_ms> impassable_adjacent;
    for( const tripoint_bub_ms &pt : map_self.points_in_radius( p, 1 ) ) {
        if( map_self.impassable( pt ) ) {
            impassable_adjacent.insert( pt );
        }
    }
    if( !impassable_adjacent.empty() ) {
        //to check if a floor is a corner we first search if any of its diagonal adjacent points is impassable
        std::set< tripoint_bub_ms> diagonals = { p + tripoint::north_east, p + tripoint::north_west, p + tripoint::south_east, p + tripoint::south_west };
        for( const tripoint_bub_ms &impassable_diagonal : diagonals ) {
            if( impassable_adjacent.count( impassable_diagonal ) != 0 ) {
                //for every impassable diagonal found, we check if that diagonal terrain has at least two impassable neighbors that also neighbor point p
                int f = 0;
                for( const tripoint_bub_ms &l : map_self.points_in_radius( impassable_diagonal, 1 ) ) {
                    if( impassable_adjacent.count( l ) != 0 ) {
                        f++;
                    }
                    if( f > 2 ) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}
