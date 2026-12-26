#include "map_internal.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/player_control.h"
#include "domains/game/world_ops.h"
#include "domains/movement/vertical_movement_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/systems/messages.h"
#include "domains/systems/rng.h"
#include "domains/worldgen/north_america_elevation.h"
#include "sim/world/world_runtime.h"
#include "domains/character/character.h"
#include "domains/creatures/monster.h"

static const bionic_id bio_shock_absorber( "bio_shock_absorber" );
static const efftype_id effect_psi_stunned( "psi_stunned" );
static const efftype_id effect_slow_descent( "slow_descent" );
static const efftype_id effect_strengthened_gravity( "strengthened_gravity" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_weakened_gravity( "weakened_gravity" );
static const flag_id json_flag_JETPACK( "JETPACK" );
static const flag_id json_flag_LEVITATION( "LEVITATION" );
static const json_character_flag json_flag_ONE_STORY_FALL( "ONE_STORY_FALL" );
static const json_character_flag json_flag_WALL_CLING( "WALL_CLING" );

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
        ccb::sim::messages::push( rt, m_bad, _( "You fall down under %s!" ), critter->disp_name() );
    } else {
        critter->setpos( map_self, random_entry( rt, valid ) );
    }
    return true;
}

void resolve_character_fall_landing( map &map_self, Character &you,
                                     const character_action_guard &lifetime,
                                     tripoint_bub_ms &where, const tripoint_abs_ms &landing,
                                     int height )
{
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

void trace_vertical_fall( map &map_self, creature_tracker *creatures,
                          tripoint_bub_ms &where, int &height )
{
    tripoint_bub_ms below( where + tripoint_rel_ms::below );
    while( ccb::domains::maps::valid_move( map_self, where, below, false, true ) ) {
        where.z()--;
        if( creatures != nullptr && creatures->creature_at( where ) != nullptr ) {
            where.z()++;
            break;
        }
        below.z()--;
        height++;
    }
}

bool resolve_impassable_fall_landing( map &map_self, const Creature &c,
                                      creature_tracker *creatures,
                                      tripoint_bub_ms &where, int &height )
{
    if( height <= 0 || !map_self.impassable( where ) ) {
        return true;
    }

    const double weight_kg = std::max( 0.0, to_kilogram( c.get_weight() ) );
    const double impact_energy = weight_kg * 9.8 * ( height * 2.5 );
    const int bash_str = std::max( 1, static_cast<int>( std::sqrt( impact_energy ) / 4.0 ) );
    ccb::domains::maps::bash( map_self, where, bash_str, false, false, false );
    if( !map_self.impassable( where ) ) {
        trace_vertical_fall( map_self, creatures, where, height );
        if( !map_self.impassable( where ) ) {
            return true;
        }
    }

    std::vector<tripoint_bub_ms> solid_candidates;
    std::vector<tripoint_bub_ms> open_candidates;
    for( const tripoint_bub_ms &pt : map_self.points_in_radius( where, 1 ) ) {
        if( pt == where || !map_self.inbounds( pt ) || map_self.impassable( pt ) ) {
            continue;
        }
        if( creatures != nullptr && creatures->creature_at( pt ) != nullptr ) {
            continue;
        }
        if( ccb::domains::maps::has_floor_or_water( map_self, pt ) ) {
            solid_candidates.push_back( pt );
        } else {
            open_candidates.push_back( pt );
        }
    }

    if( !solid_candidates.empty() ) {
        where = random_entry( map_self.world(), solid_candidates );
        return true;
    }
    if( !open_candidates.empty() ) {
        where = random_entry( map_self.world(), open_candidates );
        trace_vertical_fall( map_self, creatures, where, height );
        if( !map_self.impassable( where ) ) {
            return true;
        }
    }

    // Surrounded by solid walls with no passable landing spot: do not embed the creature
    // inside an impassable obstacle (stop above it if falling from higher up).
    where.z()++;
    height = std::max( 0, height - 1 );
    return height > 0;
}

bool can_scroll_fall_window( const map &map_self, const Creature &c )
{
    const Character *ch = c.as_character();
    if( ch == nullptr || !map_self.supports_zlevels() ||
        !north_america::elevation_active( map_self.world() ) ) {
        return false;
    }
    const ccb::sim::WorldRuntime *const rt = ch->world() != nullptr ?
            ch->world() : map_self.world();
    if( rt == nullptr || rt->primary_character() != ch ) {
        return false;
    }
    return rt->controls() != nullptr ? rt->controls()->controlled( *ch ) :
           ch->has_native_player_control();
}

bool should_scroll_fall_below( const map &map_self, const Creature &c,
                               const tripoint_bub_ms &where )
{
    return where.z() == map_self.min_z() &&
           ccb::domains::maps::is_open_air( map_self, where ) &&
           can_scroll_fall_window( map_self, c );
}

bool character_clings_nearby_wall( const map &map_self, Character &you,
                                   const tripoint_bub_ms &p )
{
    if( !you.has_flag( json_flag_WALL_CLING ) ) {
        return false;
    }
    for( const auto &wall : map_self.points_in_radius( p, 1, 0 ) ) {
        if( wall != p && map_self.impassable( wall ) &&
            !map_self.has_flag( "UNCLINGABLE", wall ) ) {
            you.add_msg_player_or_npc( _( "You cling to the nearby wall." ),
                                       _( "<npcname> clings to the wall." ) );
            return true;
        }
    }
    return false;
}

bool trace_next_fall_segment( map &map_self, Character &you,
                              creature_tracker *creatures,
                              tripoint_bub_ms &where, int &seg_height )
{
    if( !should_scroll_fall_below( map_self, you, where ) ) {
        return false;
    }
    const tripoint_bub_ms below = where + tripoint_rel_ms::below;
    if( !map_self.ensure_z_in_window( below ) ) {
        return false;
    }
    seg_height = 0;
    trace_vertical_fall( map_self, creatures, where, seg_height );
    if( seg_height == 0 ) {
        if( creatures == nullptr ||
            !displace_monster_under_falling_player( map_self, you, *creatures,
                    where + tripoint_rel_ms::below ) ) {
            return false;
        }
        seg_height = 1;
        where.z()--;
    }
    return resolve_impassable_fall_landing( map_self, you, creatures, where, seg_height );
}

bool complete_character_fall( map &map_self, Character &you,
                              const tripoint_bub_ms &p, const tripoint_bub_ms &where_in, int height )
{
    const character_action_guard lifetime( you );
    if( !lifetime || character_clings_nearby_wall( map_self, you, p ) ) {
        return false;
    }
    ccb::sim::WorldRuntime *const rt = you.world() != nullptr ? you.world() : map_self.world();
    const bool player_controlled = rt != nullptr && rt->controls() != nullptr ?
                                   rt->controls()->controlled( you ) : you.has_native_player_control();
    creature_tracker *const creatures = rt != nullptr ? rt->creatures() : nullptr;
    tripoint_bub_ms where = where_in;
    int seg_height = height;
    int total_height = 0;
    while( seg_height > 0 ) {
        const tripoint_abs_ms landing = map_self.get_abs( where );
        // Remote players use the same vertical costs and move hooks as the host.
        if( player_controlled && rt != nullptr ) {
            ccb::domains::movement::move_falling_character( you, -seg_height );
        } else {
            you.setpos( map_self, where );
        }
        if( !lifetime || you.pos_abs() != landing ) {
            return true;
        }
        total_height += seg_height;
        where = map_self.get_bub( landing );
        if( !trace_next_fall_segment( map_self, you, creatures, where, seg_height ) ) {
            break;
        }
    }

    if( player_controlled && total_height > 0 ) {
        you.add_msg_if_player( m_bad, n_gettext( "You fall down %d story!", "You fall down %d stories!",
                               total_height ),
                               total_height );
    }
    const tripoint_abs_ms final_landing = map_self.get_abs( where );
    resolve_character_fall_landing( map_self, you, lifetime, where, final_landing, total_height );
    return true;
}

} // namespace

void ccb::domains::maps::drop_creature( map &map_self, const tripoint_bub_ms &p )
{
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    monster *mon_at_p = creatures != nullptr ? creatures->creature_at<monster>( p ) : nullptr;
    if( mon_at_p ) {
        mon_at_p->gravity_check( ( &map_self ) );
        // Handle character potentially standing on monster ("zed walking")
        ccb::domains::maps::drop_creature( map_self, p + tripoint_rel_ms::above );
        return;
    }
    Character *char_at_p = creatures != nullptr ? creatures->creature_at<Character>( p ) : nullptr;
    if( char_at_p ) {
        char_at_p->gravity_check( ( &map_self ) );
    }
}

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
    creature_tracker *const creatures = map_self.world() != nullptr ? map_self.world()->creatures() :
                                        nullptr;
    trace_vertical_fall( map_self, creatures, where, height );
    if( height == 0 && should_scroll_fall_below( map_self, *c, where ) ) {
        Character *you = c->as_character();
        if( you != nullptr && character_clings_nearby_wall( map_self, *you, p ) ) {
            return false;
        }
        if( map_self.ensure_z_in_window( where + tripoint_rel_ms::below ) ) {
            trace_vertical_fall( map_self, creatures, where, height );
        }
    }

    if( height == 0 ) {
        const tripoint_bub_ms below( where + tripoint_rel_ms::below );
        if( creatures == nullptr ||
            !displace_monster_under_falling_player( map_self, *c, *creatures, below ) ) {
            return false;
        }
        height++;
        where.z()--;
    }

    if( !resolve_impassable_fall_landing( map_self, *c, creatures, where, height ) ) {
        return false;
    }

    c->add_msg_if_npc( _( "<npcname> falls down a level!" ) );
    Character *you = dynamic_cast<Character *>( c );
    if( you == nullptr ) {
        c->setpos( map_self, where );
        if( c->has_effect( effect_weakened_gravity ) ) {
            height = std::max( 0, height - 1 );
        }
        if( c->has_effect( effect_strengthened_gravity ) ) {
            height += 1;
        }
        c->impact( height * 10, where );
        return true;
    }

    return complete_character_fall( map_self, *you, p, where, height );
}
