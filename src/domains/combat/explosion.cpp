#include "domains/combat/explosion.h"
#include "sim/combat/combat_pipeline.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated
#include "sim/world/world_runtime.h"
#include "domains/combat/fragment_cloud.h" // IWYU pragma: associated

#include "domains/combat/explosion_split_internal.h"
#include "domains/systems/safe_reference.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/game/world_ops.h"
#include "domains/systems/enums.h"
#include "domains/combat/explosion_light.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/item_factory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/map_simulation_regions.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/mdarray.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/character/player_control.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/rng.h"
#include "domains/systems/screen_shake.h"
#include "domains/map/shadowcasting.h"
#include "domains/systems/sounds.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/combat/vfx_emit.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/map/map_destruction_ops.h"
#include "domains/map/map_items_ops.h"
#include "domains/map/map_pathfinding_ops.h"
#include "domains/map/map_vision_ops.h"
#include "domains/vehicles/vehicle_collision.h"

static const ammo_effect_str_id ammo_effect_NULL_SOURCE( "NULL_SOURCE" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_bullet( "bullet" );
static const damage_type_id damage_heat( "heat" );
static const itype_id fuel_type_none( "null" );
static const ter_str_id ter_t_open_air( "t_open_air" );
static constexpr float fragment_mass = 0.0001f;
static constexpr float fragment_area = 0.00001f;
static constexpr float MIN_EFFECTIVE_VELOCITY = 70.0f;
static constexpr float MIN_FRAGMENT_DENSITY = 0.001f;

namespace
{
//reads shrapnel data as object or int
class shrapnel_reader : public generic_typed_reader<shrapnel_reader>
{
    public:
        shrapnel_data get_next( const JsonValue &val ) const {
            shrapnel_data ret;
            if( val.test_int() ) {
                ret.casing_mass = val.get_int();
                ret.recovery = 0;
                ret.drop = fuel_type_none;
                return ret;
            } else if( val.test_object() ) {
                ret.deserialize( val.get_object() );
                return ret;
            }
            val.throw_error( "shrapnel_reader element must be int or object" );
            return ret;
        }
};
} // namespace

void explosion_data::deserialize( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "power", power );
    optional( jo, was_loaded, "distance_factor", distance_factor, 0.75f );
    optional( jo, was_loaded, "max_noise", max_noise, 90000000 );
    optional( jo, was_loaded, "fire", fire );
    optional( jo, was_loaded, "shrapnel", shrapnel, shrapnel_reader{} );
    optional( jo, was_loaded, "light_effect", light_effect, explosion_light_str_id() );
}

void shrapnel_data::deserialize( const JsonObject &jo )
{
    mandatory( jo, was_loaded, "casing_mass", casing_mass );
    optional( jo, was_loaded, "fragment_mass", fragment_mass, 0.08 ); //differs from header?
    optional( jo, was_loaded, "recovery", recovery );
    optional( jo, was_loaded, "drop", drop, itype_id::NULL_ID() );
}
namespace explosion_handler
{

map *resolve_bubble_map( const map *m, const Creature *critter )
{
    if( m != nullptr && m->world() != nullptr ) {
        return &m->bubble_map();
    }
    if( critter != nullptr && critter->world() != nullptr ) {
        return &critter->bubble_map();
    }
    return nullptr;
}

int ballistic_damage( float velocity, float mass )
{
    // Damage is square root of Joules, dividing by 2000 because it's dividing by 2 and
    // converting mass from grams to kg. The initial term is simply a scaling factor.
    return 4.0 * std::sqrt( ( velocity * velocity * mass ) / 2000.0 );
}
// Calculate cross-sectional area of a steel sphere in cm^2 based on mass of fragment.
static float mass_to_area( const float mass )
{
    // Density of steel in g/cm^3
    constexpr float steel_density = 7.85f;
    float fragment_volume = ( mass / 1000.0 ) / steel_density;
    float fragment_radius = std::cbrt( ( fragment_volume * 3.0f ) / ( 4.0f * M_PI ) );
    return fragment_radius * fragment_radius * M_PI;
}

// Approximate Gurney constant for Composition B and C (in m/s instead of the usual km/s).
// Source: https://en.wikipedia.org/wiki/Gurney_equations#Gurney_constant_and_detonation_velocity
static constexpr double TYPICAL_GURNEY_CONSTANT = 2700.0;
float gurney_spherical( const double charge, const double mass )
{
    return static_cast<float>( std::pow( ( mass / charge ) + ( 3.0 / 5.0 ),
                                         -0.5 ) * TYPICAL_GURNEY_CONSTANT );
}

static void propagate_blast_wave( map *m, const tripoint_bub_ms &p, const float power,
                                  const float distance_factor, const bool fire,
                                  std::set<tripoint_bub_ms> &closed,
                                  std::set<tripoint_bub_ms> &bashed,
                                  std::map<tripoint_bub_ms, float> &dist_map )
{
    const float tile_dist = 1.0f;
    const float diag_dist = trigdist ? M_SQRT2 * tile_dist : 1.0f * tile_dist;
    const float zlev_dist = 2.0f;
    static constexpr std::array<int, 10> x_offset = { -1, 1,  0, 0,  1, -1, -1, 1, 0, 0 };
    static constexpr std::array<int, 10> y_offset = { 0, 0, -1, 1, -1,  1, -1, 1, 0, 0 };
    static constexpr std::array<int, 10> z_offset = { 0, 0,  0, 0,  0,  0,  0, 0, 1, -1 };

    ccb::domains::maps::bash( *m, p, fire ? power : ( 2 * power ), true, false, false );
    std::priority_queue<std::pair<float, tripoint_bub_ms>,
        std::vector<std::pair<float, tripoint_bub_ms>>, pair_greater_cmp_first> open;
    bashed.insert( p );
    open.emplace( 0.0f, p );
    dist_map[p] = 0.0f;

    while( !open.empty() ) {
        const float distance = open.top().first * rng_float( ( m != nullptr ? m->world() : nullptr ),  1.0f,
                               1.2f );
        const tripoint_bub_ms pt = open.top().second;
        open.pop();
        if( closed.count( pt ) != 0 ) {
            continue;
        }
        closed.insert( pt );
        const float force = ccb::sim::combat::DamagePlan::blast_force( power, distance_factor, distance );
        if( force <= 1.0f || ( m->impassable( pt ) && pt != p ) ) {
            continue;
        }
        int empty_neighbors = 0;
        for( size_t i = 0; i < 8; i++ ) {
            const tripoint_bub_ms dest( pt + tripoint_rel_ms( x_offset[i], y_offset[i], z_offset[i] ) );
            if( closed.count( dest ) == 0 && ccb::domains::maps::valid_move( *m, pt, dest, false, true ) ) {
                empty_neighbors++;
            }
        }
        empty_neighbors = std::max( 1, empty_neighbors );
        for( size_t i = 0; i < 10; i++ ) {
            const tripoint_bub_ms dest( pt + tripoint_rel_ms( x_offset[i], y_offset[i], z_offset[i] ) );
            if( closed.count( dest ) != 0 || !m->inbounds( dest ) ) {
                continue;
            }
            if( bashed.count( dest ) == 0 ) {
                bashed.insert( dest );
                const float bash_force =
                    ccb::sim::combat::DamagePlan::blast_bash_force( force, empty_neighbors, fire );
                if( z_offset[i] == 0 ) {
                    ccb::domains::maps::bash( *m, dest, bash_force, true, false, false, nullptr, false );
                } else if( z_offset[i] > 0 ) {
                    ccb::domains::maps::bash( *m, dest, bash_force, true, false, true, nullptr, false );
                } else if( !ccb::domains::maps::valid_move( *m, pt, dest, false, true ) ) {
                    ccb::domains::maps::bash( *m, pt, bash_force, true, false, true, nullptr, false );
                }
            }
            float next_dist = distance + ( ( x_offset[i] == 0 || y_offset[i] == 0 ) ? tile_dist : diag_dist );
            if( z_offset[i] != 0 ) {
                if( !ccb::domains::maps::valid_move( *m, pt, dest, false, true ) ) {
                    continue;
                }
                next_dist += zlev_dist;
            }
            if( dist_map.count( dest ) == 0 || dist_map[dest] > next_dist ) {
                open.emplace( next_dist, dest );
                dist_map[dest] = next_dist;
            }
        }
    }

    for( const tripoint_bub_ms &pos : bashed ) {
        const tripoint_bub_ms below = pos + tripoint::below;
        const ter_t ter_below = m->ter( below ).obj();
        if( m->ter( pos ).id() == ter_t_open_air && ter_below.has_flag( "NATURAL_UNDERGROUND" ) ) {
            m->ter_set( pos, ter_below.roof );
        }
    }
}

static void render_blast_visuals( map *m, const tripoint_bub_ms &p, const float power,
                                  const float distance_factor,
                                  const std::set<tripoint_bub_ms> &closed,
                                  const std::map<tripoint_bub_ms, float> &dist_map,
                                  const explosion_light_str_id &light_effect )
{
    map *bubble_ptr = resolve_bubble_map( m );
    map &bubble_map = bubble_ptr != nullptr ? *bubble_ptr : *m;
    if( !bubble_map.inbounds( m->get_abs( p ) ) ) {
        return;
    }
    std::map<tripoint_bub_ms, nc_color> explosion_colors;
    for( const tripoint_bub_ms &pt : closed ) {
        const tripoint_bub_ms bubble_pos( bubble_map.get_bub( m->get_abs( pt ) ) );
        if( !bubble_map.inbounds( bubble_pos ) || m->impassable( pt ) ) {
            continue;
        }
        const float force = ccb::sim::combat::DamagePlan::blast_force( power, distance_factor,
                            dist_map.at( pt ) );
        const int tier = ccb::sim::combat::DamagePlan::blast_color_tier( force );
        explosion_colors[bubble_pos] = tier == 0 ? c_white : ( tier == 1 ? c_yellow : c_red );
    }
    draw_custom_explosion( explosion_colors, std::nullopt, light_effect,
                           bubble_map.get_bub( m->get_abs( p ) ) );
}

static void apply_blast_character_damage( Character &pl, Creature *mutable_source,
        const tripoint_abs_ms &pt_abs, const float force )
{
    const map *bubble_map = pl.world() ? &pl.bubble_map() :
                            resolve_bubble_map( nullptr, mutable_source );
    if( bubble_map != nullptr && bubble_map->inbounds( pt_abs ) ) {
        pl.add_msg_player_or_npc( m_bad, _( "You're caught in the explosion!" ),
                                  _( "<npcname> is caught in the explosion!" ) );
    }
    struct blastable_part {
        bodypart_id bp;
        float low_mul = 0.0f;
        float high_mul = 0.0f;
        float armor_mul = 0.0f;
    };
    static const std::array<blastable_part, 6> blast_parts = { {
            { bodypart_id( "torso" ), 2.0f, 3.0f, 0.5f },
            { bodypart_id( "head" ),  2.0f, 3.0f, 0.5f },
            { bodypart_id( "leg_l" ), 2.0f, 3.5f, 0.4f },
            { bodypart_id( "leg_r" ), 2.0f, 3.5f, 0.4f },
            { bodypart_id( "arm_l" ), 2.0f, 3.5f, 0.4f },
            { bodypart_id( "arm_r" ), 2.0f, 3.5f, 0.4f },
        }
    };
    for( const blastable_part &blp : blast_parts ) {
        const int part_dam = ccb::sim::random::range( ( bubble_map != nullptr ? bubble_map->world() :
                             nullptr ),  force * blp.low_mul, force * blp.high_mul );
        const std::string hit_part_name = body_part_name_accusative( blp.bp );
        const damage_instance dmg_instance = damage_instance( damage_bash, part_dam, 0, blp.armor_mul );
        const dealt_damage_instance result = pl.deal_damage( mutable_source, blp.bp, dmg_instance );
        const int res_dmg = result.total_damage();
        add_msg_debug( debugmode::DF_EXPLOSION, "%s for %d raw, %d actual", hit_part_name, part_dam,
                       res_dmg );
        if( res_dmg > 0 ) {
            pl.add_msg_if_player( m_bad, _( "Your %1$s is hit for %2$d damage!" ), hit_part_name, res_dmg );
        }
    }
}

// (C1001) Compiler Internal Error on Visual Studio 2015 with Update 2
void do_blast( map *m, const Creature *source, const tripoint_bub_ms &p, const float power,
                      const float distance_factor, const bool fire,
                      const explosion_light_str_id &light_effect )
{
    std::set<tripoint_bub_ms> closed;
    std::set<tripoint_bub_ms> bashed;
    std::map<tripoint_bub_ms, float> dist_map;
    propagate_blast_wave( m, p, power, distance_factor, fire, closed, bashed, dist_map );
    render_blast_visuals( m, p, power, distance_factor, closed, dist_map, light_effect );

    creature_tracker *creatures = ( m != nullptr &&
                                    m->world() != nullptr ) ? m->world()->creatures() : nullptr;
    Creature *mutable_source = ( source == nullptr || creatures == nullptr )
                               ? nullptr
                               : creatures->creature_at( source->pos_abs() );
    for( const tripoint_bub_ms &pt : closed ) {
        const float force = ccb::sim::combat::DamagePlan::blast_force( power, distance_factor,
            dist_map.at( pt ) );
        if( force < 1.0f ) {
            continue;
        }
        if( m->has_items( pt ) ) {
            ccb::domains::maps::smash_items( *m, pt, force, _( "force of the explosion" ) );
        }
        if( fire ) {
            const bool random_ignite = !( force > 10.0f ) &&
                                       ccb::sim::random::ratio( ( source != nullptr ? source->world() : nullptr ),  force, 10.0f );
            const int intensity = ccb::sim::combat::DamagePlan::blast_fire_intensity( force, random_ignite );
            m->add_field( pt, fd_fire, intensity );
        }
        if( const optional_vpart_position vp = m->veh_at( pt ) ) {
            ccb::domains::vehicles::collision::damage( vp->vehicle(), *m, vp->part_index(), force,
                    fire ? damage_heat : damage_bash, false );
        }

        const tripoint_abs_ms pt_abs = m->get_abs( pt );
        Creature *critter = creatures != nullptr ? creatures->creature_at( pt_abs, true ) : nullptr;
        if( critter == nullptr ) {
            continue;
        }
        add_msg_debug( debugmode::DF_EXPLOSION, "Blast hits %s with force %.1f", critter->disp_name(),
                       force );
        if( !critter->apply_blast_character_if_applicable( mutable_source, pt_abs, force ) ) {
            const double dmg = ccb::sim::combat::DamagePlan::blast_non_character_damage_base(
                                   force, critter->get_armor_type( damage_bash, bodypart_id( "torso" ) ) );
            const int actual_dmg = rng_float( ( source != nullptr ? source->world() : nullptr ),  dmg * 2,
                                              dmg * 3 );
            critter->apply_damage( mutable_source, bodypart_id( "torso" ), actual_dmg );
            critter->check_dead_state( m );
            add_msg_debug( debugmode::DF_EXPLOSION, "Blast hits %s for %d damage", critter->disp_name(),
                           actual_dmg );
        }
    }

    if( ccb::sim::combat::default_combat_event_bus().subscriber_count() > 0 ) {
        ccb::sim::combat::CombatEvent ev;
        ev.kind = ccb::sim::combat::CombatEventKind::explosion_blast;
        ev.commit.kind = ccb::sim::combat::CombatKind::explosion;
        const tripoint_abs_ms center_abs = m->get_abs( p );
        ev.commit.origin = { center_abs.x(), center_abs.y(), center_abs.z() };
        ev.commit.impact_pos = ev.commit.origin;
        ev.commit.raw_damage = static_cast<int>( power );
        ccb::sim::combat::default_combat_event_bus().publish( ev );
    }
}

std::vector<tripoint_bub_ms> shrapnel( map *m, const Creature *source,
        const tripoint_bub_ms &src, int power,
        int casing_mass, float per_fragment_mass, int range )
{
    // The gurney equation wants the total mass of the casing.
    const float fragment_velocity = gurney_spherical( power, casing_mass );
    const float frag_mass = per_fragment_mass;
    const float frag_area = mass_to_area( frag_mass );
    int fragment_count = casing_mass / frag_mass;

    // Contains all tiles reached by fragments.
    std::vector<tripoint_bub_ms> distrib;

    projectile proj;
    proj.speed = fragment_velocity;
    proj.range = range;
    proj.proj_effects.insert( ammo_effect_NULL_SOURCE );

    struct local_caches {
        cata::mdarray<fragment_cloud, point_bub_ms> obstacle_cache;
        cata::mdarray<fragment_cloud, point_bub_ms> visited_cache;
    };

    std::unique_ptr<local_caches> caches = std::make_unique<local_caches>();
    cata::mdarray<fragment_cloud, point_bub_ms> &obstacle_cache = caches->obstacle_cache;
    cata::mdarray<fragment_cloud, point_bub_ms> &visited_cache = caches->visited_cache;

    // TODO: Calculate range based on max effective range for projectiles.
    // Basically bisect between 0 and map diameter using shrapnel_calc().
    // Need to update shadowcasting to support limiting range without adjusting initial distance.
    const tripoint_range<tripoint_bub_ms> area = m->points_on_zlevel( src.z() );

    ccb::domains::maps::build_obstacle_cache( *(m),  area.min(), area.max() + tripoint::south_east, obstacle_cache );

    // Shadowcasting normally ignores the origin square,
    // so apply it manually to catch monsters standing on the explosive.
    // This "blocks" some fragments, but does not apply deceleration.
    fragment_cloud initial_cloud = accumulate_fragment_cloud( obstacle_cache[src.x()][src.y()],
    { fragment_velocity, static_cast<float>( fragment_count ), frag_mass, frag_area }, 1 );
    initial_cloud.fragment_mass = frag_mass;
    initial_cloud.fragment_area = frag_area;
    visited_cache[src.x()][src.y()] = initial_cloud;
    visited_cache[src.x()][src.y()].density = static_cast<float>( fragment_count / 2.0 );

    castLightAll<fragment_cloud, fragment_cloud, shrapnel_calc, shrapnel_check,
                 update_fragment_cloud, accumulate_fragment_cloud>
                 ( visited_cache, obstacle_cache, src.xy(), 0, initial_cloud );

    creature_tracker *creatures = ( m != nullptr &&
                                    m->world() != nullptr ) ? m->world()->creatures() : nullptr;
    Creature *mutable_source = ( source == nullptr || creatures == nullptr )
                               ? nullptr
                               : creatures->creature_at( source->pos_abs() );
    // Now visited_caches are populated with density and velocity of fragments.
    for( const tripoint_bub_ms &target : area ) {
        fragment_cloud &cloud = visited_cache[target.x()][target.y()];
        if( cloud.density <= MIN_FRAGMENT_DENSITY ||
            cloud.velocity <= MIN_EFFECTIVE_VELOCITY ) {
            continue;
        }
        distrib.emplace_back( target );
        int damage = ballistic_damage( cloud.velocity, frag_mass );
        const tripoint_abs_ms abs_target = m->get_abs( target );
        Creature *critter = creatures != nullptr ? creatures->creature_at( abs_target ) : nullptr;
        if( damage > 0 && critter && !critter->is_dead_state() ) {
            std::poisson_distribution<> d( cloud.density );
            int hits = d( ccb::sim::random::engine( ( source != nullptr ? source->world() : nullptr ) ) );
            dealt_projectile_attack frag;
            frag.proj = proj;
            frag.shrapnel = true;
            frag.proj.speed = cloud.velocity;
            frag.proj.impact = damage_instance( damage_bullet, damage );

            weakpoint_attack wp_attack;
            wp_attack.type = weakpoint_attack::attack_type::PROJECTILE;
            wp_attack.target = critter;
            wp_attack.accuracy = 0.f;

            for( int i = 0; i < hits; ++i ) {
                frag.missed_by = rng_float( ( source != nullptr ? source->world() : nullptr ),  0.05,
                                            1.0 / critter->ranged_target_size() );
                critter->deal_projectile_attack( m, mutable_source, frag, frag.missed_by, false, wp_attack );

                add_msg_debug( debugmode::DF_EXPLOSION, "Shrapnel hit %s at %d m/s at a distance of %d",
                               critter->disp_name(),
                               frag.proj.speed, rl_dist( src, target ) );
                add_msg_debug( debugmode::DF_EXPLOSION, "Shrapnel dealt %d damage", frag.dealt_dam.total_damage() );
                if( critter->is_dead_state() ) {
                    break;
                }
            }
            auto it = frag.targets_hit[critter];
            const map *bubble_map = resolve_bubble_map( m, critter );
            if( bubble_map != nullptr && bubble_map->inbounds(
                    abs_target ) ) { // Only report on critters in the reality bubble. Should probably be only for visible critters...
                multi_projectile_hit_message( bubble_map->world(), critter, it.first, it.second,
                                              n_gettext( "bomb fragment", "bomb fragments", it.first ) );
            }
        }
        if( m->impassable( target ) ) {
            if( optional_vpart_position vp = m->veh_at( target ) ) {
                ccb::domains::vehicles::collision::damage( vp->vehicle(),  *m, vp->part_index(), damage / 10 );
            } else {
                ccb::domains::maps::bash( *(m),  target, damage / 100, true );
            }
        }
    }

    return distrib;
}

void explosion( const Creature *source, map *here, const tripoint_bub_ms &p, float power, float factor,
                bool fire,
                int casing_mass, float frag_mass )
{
    explosion_data data;
    data.power = power;
    data.distance_factor = factor;
    data.fire = fire;
    data.shrapnel.casing_mass = casing_mass;
    data.shrapnel.fragment_mass = frag_mass;
    explosion( source, here, p, data );
}

} // namespace explosion_handler

bool Character::apply_blast_character_if_applicable( Creature *source, const tripoint_abs_ms &pt,
        float force )
{
    explosion_handler::apply_blast_character_damage( *this, source, pt, force );
    return true;
}

// This is only ever used to zero the cloud values, which is what makes it work.
fragment_cloud &fragment_cloud::operator=( const float &value )
{
    velocity = value;
    density = value;

    return *this;
}

bool fragment_cloud::operator==( const fragment_cloud &that ) const
{
    return velocity == that.velocity && density == that.density;
}

bool operator<( const fragment_cloud &us, const fragment_cloud &them )
{
    return us.density < them.density && us.velocity < them.velocity;
}

// Projectile velocity in air. See https://fas.org/man/dod-101/navy/docs/es310/warheads/Warheads.htm
// for a writeup of this exact calculation.
fragment_cloud shrapnel_calc( const fragment_cloud &initial,
                              const fragment_cloud &cloud,
                              const int &distance )
{
    // SWAG coefficient of drag.
    constexpr float Cd = 1.5f;
    fragment_cloud new_cloud;
    new_cloud.velocity = initial.velocity * std::exp( -cloud.velocity * ( (
                             Cd * initial.fragment_area * distance ) /
                         ( 2.0f * initial.fragment_mass ) ) );
    // Two effects, the accumulated proportion of blocked fragments,
    // and the inverse-square dilution of fragments with distance.
    new_cloud.density = ( initial.density * cloud.density ) / ( distance * distance );
    return new_cloud;
}
bool shrapnel_check( const fragment_cloud &cloud, const fragment_cloud &intensity )
{
    return cloud.density > 0.0 && intensity.velocity > MIN_EFFECTIVE_VELOCITY &&
           intensity.density > MIN_FRAGMENT_DENSITY;
}

void update_fragment_cloud( fragment_cloud &update, const fragment_cloud &new_value, quadrant )
{
    update = std::max( update, new_value );
}

fragment_cloud accumulate_fragment_cloud( const fragment_cloud &cumulative_cloud,
        const fragment_cloud &current_cloud, const int &distance )
{
    // Velocity is the cumulative and continuous decay of speed,
    // so it is accumulated the same way as light attenuation.
    // Density is the accumulation of discrete attenuation events encountered in the traversed squares,
    // so each term is added to the series via multiplication.
    return fragment_cloud( ( ( distance - 1 ) * cumulative_cloud.velocity + current_cloud.velocity ) /
                           distance,
                           cumulative_cloud.density * current_cloud.density );
}

float explosion_data::expected_range( float ratio ) const
{
    if( power <= 0.0f || distance_factor >= 1.0f || distance_factor <= 0.0f ) {
        return 0.0f;
    }

    // The 1.1 is because actual power drops at roughly that rate
    return std::log( ratio ) / std::log( distance_factor / 1.1f );
}

float explosion_data::power_at_range( float dist ) const
{
    if( power <= 0.0f || distance_factor >= 1.0f || distance_factor <= 0.0f ) {
        return 0.0f;
    }

    // The 1.1 is because actual power drops at roughly that rate
    return power * std::pow( distance_factor / 1.1f, dist );
}

int explosion_data::safe_range() const
{
    const float ratio = 1 / power / 2;
    return expected_range( ratio ) + 1;
}

namespace explosion_handler
{

void draw_explosion( const tripoint_bub_ms &p, const int radius, const nc_color &col )
{
    ccb::sim::session::draw_explosion(
        { p.x(), p.y(), p.z() }, radius,
        { col.to_color_pair_index(), col.is_bold(), col.is_blink() } );
}

void draw_custom_explosion(
    const std::map<tripoint_bub_ms, nc_color> &area,
    const std::optional<std::string> &tile_id,
    const explosion_light_str_id &light_effect,
    const std::optional<tripoint_bub_ms> &epicenter,
    const bool circular_shockwave,
    const std::optional<tripoint_bub_ms> &shock_target,
    const double arc_degrees )
{
    ccb::sim::session::CustomExplosionDrawParams params;
    params.area.reserve( area.size() );
    for( const auto &[pt, col] : area ) {
        params.area.push_back( {
            { pt.x(), pt.y(), pt.z() },
            { col.to_color_pair_index(), col.is_bold(), col.is_blink() }
        } );
    }
    params.tile_id = tile_id;
    params.light_effect_id = light_effect.str();
    if( epicenter.has_value() ) {
        params.epicenter = { epicenter->x(), epicenter->y(), epicenter->z() };
    }
    params.circular_shockwave = circular_shockwave;
    if( shock_target.has_value() ) {
        params.shock_target = { shock_target->x(), shock_target->y(), shock_target->z() };
    }
    params.arc_degrees = arc_degrees;
    ccb::sim::session::draw_custom_explosion( params );
}

} // namespace explosion_handler
