#include "explosion.h"
#include "sim/combat/combat_pipeline.h"
#include "sim/session/viewport_presentation_port.h" // IWYU pragma: associated
#include "sim/world/world_runtime.h"
#include "fragment_cloud.h" // IWYU pragma: associated

#include <safe_reference.h>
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

#include "bodypart.h"
#include "calendar.h"
#include "cata_scope_helpers.h"
#include "cata_utility.h"
#include "character.h"
#include "character_action_guard.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "damage.h"
#include "debug.h"
#include "domains/game/world_ops.h"
#include "enums.h"
#include "explosion_light.h"
#include "field_type.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "generic_factory.h"
#include "item.h"
#include "item_factory.h"
#include "item_location.h"
#include "itype.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "map.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "map_simulation_regions.h"
#include "mapdata.h"
#include "math_defines.h"
#include "mdarray.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mp_world_session.h"
#include "mtype.h"
#include "npc.h"
#include "options.h"
#include "player_control.h"
#include "point.h"
#include "projectile.h"
#include "rng.h"
#include "screen_shake.h"
#include "shadowcasting.h"
#include "sounds.h"
#include "translations.h"
#include "type_id.h"
#include "units.h"
#include "vehicle.h"
#include "vfx_emit.h"
#include "vpart_position.h"
#include "weakpoint.h"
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

static const efftype_id effect_blind( "blind" );
static const efftype_id effect_deaf( "deaf" );
static const efftype_id effect_emp( "emp" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_teleglow( "teleglow" );

static const fault_id fault_emp_reboot( "fault_emp_reboot" );

static const flag_id json_flag_BLIND( "BLIND" );
static const flag_id json_flag_FLASH_PROTECTION( "FLASH_PROTECTION" );
static const flag_id json_flag_NO_UNWIELD( "NO_UNWIELD" );

static const furn_str_id furn_f_machinery_electronic( "f_machinery_electronic" );

static const itype_id fuel_type_none( "null" );
static const itype_id itype_e_handcuffs( "e_handcuffs" );

static const json_character_flag json_flag_EMP_ENERGYDRAIN_IMMUNE( "EMP_ENERGYDRAIN_IMMUNE" );
static const json_character_flag json_flag_EMP_IMMUNE( "EMP_IMMUNE" );
static const json_character_flag json_flag_GLARE_RESIST( "GLARE_RESIST" );
static const json_character_flag json_flag_HIGH_GLARE( "HIGH_GLARE" );
static const json_character_flag json_flag_IMMUNE_HEARING_DAMAGE( "IMMUNE_HEARING_DAMAGE" );

static const mongroup_id GROUP_NETHER( "GROUP_NETHER" );

static const species_id species_ROBOT( "ROBOT" );

static const ter_str_id ter_t_card_industrial( "t_card_industrial" );
static const ter_str_id ter_t_card_military( "t_card_military" );
static const ter_str_id ter_t_card_reader_broken( "t_card_reader_broken" );
static const ter_str_id ter_t_card_science( "t_card_science" );
static const ter_str_id ter_t_door_metal_locked( "t_door_metal_locked" );
static const ter_str_id ter_t_floor( "t_floor" );
static const ter_str_id ter_t_open_air( "t_open_air" );

static const trait_id trait_LEG_TENT_BRACE( "LEG_TENT_BRACE" );
static const trait_id trait_PER_SLIME( "PER_SLIME" );
static const trait_id trait_PER_SLIME_OK( "PER_SLIME_OK" );

static const trap_str_id tr_goo( "tr_goo" );
static const trap_str_id tr_portal( "tr_portal" );

// Global to smuggle data into shrapnel_calc() function without replicating it across entire map.
// Mass in kg
static float fragment_mass = 0.0001f;
// Cross-sectional area in cm^2
static float fragment_area = 0.00001f;
// Minimum velocity resulting in skin perforation according to https://www.ncbi.nlg->m.nih.gov/pubmed/7304523
static constexpr float MIN_EFFECTIVE_VELOCITY = 70.0f;
// Pretty arbitrary minimum density.  1/100 chance of a fragment passing through the given square.
static constexpr float MIN_FRAGMENT_DENSITY = 0.001f;


namespace
{
map *resolve_bubble_map( const map *m, const Creature *critter = nullptr )
{
    if( m != nullptr && m->world() != nullptr ) {
        return &m->bubble_map();
    }
    if( critter != nullptr && critter->world() != nullptr ) {
        return &critter->bubble_map();
    }
    return nullptr;
}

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
static void do_blast( map *m, const Creature *source, const tripoint_bub_ms &p, const float power,
                      const float distance_factor, const bool fire,
                      const explosion_light_str_id &light_effect = explosion_light_str_id() )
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

static std::vector<tripoint_bub_ms> shrapnel( map *m, const Creature *source,
        const tripoint_bub_ms &src, int power,
        int casing_mass, float per_fragment_mass, int range = -1 )
{
    // The gurney equation wants the total mass of the casing.
    const float fragment_velocity = gurney_spherical( power, casing_mass );
    fragment_mass = per_fragment_mass;
    fragment_area = mass_to_area( fragment_mass );
    int fragment_count = casing_mass / fragment_mass;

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
    { fragment_velocity, static_cast<float>( fragment_count ) }, 1 );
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
        int damage = ballistic_damage( cloud.velocity, fragment_mass );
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

// Blocks activation of maps loaded by process_explosions. Activation would trigger a recursive
// activation of whatever caused the explosion triggering the map loading, leading to a recursive
// death spiral. Activation could also trigger further explosions leading to a cascade effect which
// is also undesirable. Such explosions should not be triggered recursively, but by a direct action.
static bool process_explosions_in_progress = false;

bool explosion_processing_active()
{
    return process_explosions_in_progress;
}

queued_explosion::queued_explosion( const Creature *source, const tripoint_abs_ms &pos,
                                    const explosion_data &data )
    : source( source ? const_cast<Creature *>( source )->get_safe_reference()
              : safe_reference<Creature>() )
    , pos( pos )
    , data( data ) {}

void explosion( const Creature *source, map *here, const tripoint_bub_ms &p,
                const explosion_data &ex )
{
    if( here == nullptr ) {
        return;
    }
    _explosions.emplace_back( source, here->get_abs( p ), ex );
}

void _make_explosion( map *m, const Creature *source, const tripoint_bub_ms &p,
                      const explosion_data &ex )
{
    if( cata::lua_platform::has_native_hook(
            "on_explosion_start" ) ) {
        const tripoint_abs_ms position = m->get_abs( p );
        cata::lua_platform::dispatch_native_hook(
        "on_explosion_start", {
            {
                "position",
                cata::lua_platform::native_callback_point {
                    "abs_ms", tripoint_rel_ms( position.x(), position.y(), position.z() )
                }
            },
            { "power", static_cast<double>( ex.power ) },
            { "source", source }
        } );
    }

    map *bubble_ptr = resolve_bubble_map( m );
    map &bubble_map = bubble_ptr != nullptr ? *bubble_ptr : *m;

    if( bubble_map.inbounds( m->get_abs( p ) ) ) {
        tripoint_bub_ms bubble_pos = bubble_map.get_bub( m->get_abs( p ) );
        int noise = ex.power * ( ex.fire ? 2 : 10 );
        noise = ( noise > ex.max_noise ) ? ex.max_noise : noise;

        if( noise >= 30 ) {
            sounds::sound( m->world(), bubble_pos, noise, sounds::sound_t::combat,
                           _( "a huge explosion!" ), false, "explosion", "huge" );
        } else if( noise >= 4 ) {
            sounds::sound( m->world(), bubble_pos, noise, sounds::sound_t::combat,
                           _( "an explosion!" ), false, "explosion", "default" );
        } else if( noise > 0 ) {
            sounds::sound( m->world(), bubble_pos, 3, sounds::sound_t::combat,
                           _( "a loud pop!" ), false, "explosion", "small" );
        }

        // Sound-driven screen shake: feed the loudness as heard at the player (raw
        // noise attenuated by distance, same shape as the sound system's falloff).
        // Measure the distance in absolute map coordinates so it stays correct when
        // the blast is on a map other than the player's reality bubble (bubble_pos
        // and pos_bub() can be in different bubble frames). The shake itself is
        // gated/scaled by options inside the helper.
        if( m != nullptr && m->world() != nullptr ) {
            const Character &player_character = m->world()->player();
            const int heard = noise - rl_dist( player_character.pos_abs(), m->get_abs( p ) );
            maybe_trigger_screen_shake_from_sound( heard );
        }
    }

    if( ex.distance_factor >= 1.0f ) {
        debugmsg( "called game::explosion with factor >= 1.0 (infinite size)" );
    } else if( ex.distance_factor > 0.0f && ex.power > 0.0f ) {
        // Power rescaled to mean grams of TNT equivalent, this scales it roughly back to where
        // it was before until we re-do blasting power to be based on TNT-equivalent directly.
        do_blast( m, source, p, ex.power / 15.0, ex.distance_factor, ex.fire, ex.light_effect );
    }

    const shrapnel_data &shr = ex.shrapnel;
    if( shr.casing_mass > 0 ) {
        std::vector<tripoint_bub_ms> shrapnel_locations = shrapnel( m, source, p, ex.power, shr.casing_mass,
                shr.fragment_mass );

        // If explosion drops shrapnel...
        if( shr.recovery > 0 && !shr.drop.is_null() ) {

            // Extract only passable tiles affected by shrapnel
            std::vector<tripoint_bub_ms> tiles;
            for( const tripoint_bub_ms &e : shrapnel_locations ) {
                if( m->passable( e ) ) {
                    tiles.push_back( e );
                }
            }
            const itype *fragment_drop = item_controller->find_template( shr.drop );
            int qty = shr.casing_mass * std::min( 1.0, shr.recovery / 100.0 ) /
                      to_gram( fragment_drop->weight );
            // Truncate to a random selection
            std::shuffle( tiles.begin(), tiles.end(),
                          ccb::sim::random::engine( ( source != nullptr ? source->world() : nullptr ) ) );
            tiles.resize( std::min( static_cast<int>( tiles.size() ), qty ) );

            for( const tripoint_bub_ms &e : tiles ) {
                m->add_item_or_charges( e, item( shr.drop, calendar::now( m->world() ), item::solitary_tag{} ) );
            }
        }
    }
}

void flashbang( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p, const Creature *immune,
                const int radius )
{

    auto penalize_char = []( map & here, Character & guy, const tripoint_bub_ms & p,
    const int radius )->void {

        int dist = rl_dist( guy.pos_bub(), p );
        if( dist <= radius )
        {
            if( !guy.has_flag( json_flag_IMMUNE_HEARING_DAMAGE ) &&
                !guy.worn_with_flag( flag_PARTIAL_DEAF ) &&
                !guy.worn_with_flag( flag_DEAF ) ) {
                guy.add_effect( effect_deaf, time_duration::from_turns( radius * 5 - dist * 4 ) );
            }
            if( here.sees( guy.pos_bub(), p, radius ) ) {
                int flash_mod = 0;
                int dur_mod = 1;
                if( guy.has_trait( trait_PER_SLIME ) ) {
                    if( ccb::sim::random::chance( guy.world(),  2 ) ) {
                        flash_mod = radius / 2.6f; // Yay, you weren't looking!
                    }
                } else if( guy.has_trait( trait_PER_SLIME_OK ) ) {
                    flash_mod = radius; // Just retract those and extrude fresh eyes
                } else if( guy.has_flag( json_flag_GLARE_RESIST ) ) {
                    flash_mod = radius / 1.3f;
                } else if( guy.has_flag( json_flag_HIGH_GLARE ) ) {
                    flash_mod /= 2;
                    dur_mod = 2;
                } else if( guy.worn_with_flag( json_flag_BLIND ) ||
                           guy.worn_with_flag( json_flag_FLASH_PROTECTION ) ) {
                    flash_mod = radius / 2.6f; // Not really proper flash protection, but better than nothing
                }
                guy.add_env_effect( effect_blind, bodypart_id( "eyes" ),
                                    ( radius * 1.5f - flash_mod - dist ) / 2,
                                    time_duration::from_turns( 10 - dist ) * dur_mod );
            }
        }
    };

    map &here = rt.current_map();
    // Blinding white light overlay (flashbang_blast: single near-opaque white stop,
    // long hold, strong screen shake, no shockwave). Replaces the legacy expanding
    // white circle — play_vfx routes through the modern overlay on tiles and the
    // legacy shell animation on curses, so a single call covers both and we no
    // longer draw the old animation and the overlay back to back.
    if( options_manager::get_option<bool>( rt.options(), "ANIMATIONS" ) ) {
        vfx_emit e;
        e.shape = vfx_shape::disc;
        e.origin = p;
        e.target = p;
        e.radius = std::max( 1, radius );
        e.light = explosion_lights::flashbang_blast;
        play_vfx( e, here );
    }

    Character &you = rt.player();
    if( &you != immune && rl_dist( you.pos_bub(), p ) <= radius ) {
        penalize_char( here, you, p, radius );
    }

    if( rt.creatures() != nullptr ) {
        for( npc &guy : rt.creatures()->all_npcs() ) {
            if( &guy != immune ) {
                penalize_char( here, guy, p, radius );
            }
        }

        for( monster &critter : rt.creatures()->all_monsters() ) {
            if( &critter == immune || critter.type->in_species( species_ROBOT ) ||
                critter.has_flag( mon_flag_FLASHBANGPROOF ) ) {
                continue;
            }
            // TODO: can the following code be called for all types of creatures
            int dist = rl_dist( critter.pos_bub(), p );
            if( dist <= radius ) {
                if( dist <= radius / 2 ) {
                    critter.add_effect( effect_stunned, time_duration::from_turns( radius / 0.8f - dist ) );
                }
                if( critter.has_flag( mon_flag_SEES ) && here.sees( critter.pos_bub(), p, radius ) ) {
                    critter.add_effect( effect_blind, time_duration::from_turns( radius * 2.5f - dist ) );
                }
                if( critter.has_flag( mon_flag_HEARS ) ) {
                    critter.add_effect( effect_deaf, time_duration::from_turns( radius * 7.5f - dist * 4 ) );
                }
            }
        }
    }
    sounds::sound( &rt, p, 120, sounds::sound_t::combat, _( "a huge boom!" ), false,
                   "misc", "flashbang" );
}

void shockwave( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p, int radius, int force,
                int stun, int dam_mult, const Creature *immune )
{
    draw_explosion( p, radius, c_blue );

    sounds::sound( &rt, p, force * force * dam_mult / 2, sounds::sound_t::combat,
                   _( "Crack!" ), false, "misc", "shockwave" );

    if( rt.creatures() != nullptr ) {
        for( monster &critter : rt.creatures()->all_monsters() ) {
            if( &critter == immune || critter.posz() != p.z() ) {
                continue;
            }
            if( rl_dist( critter.pos_bub(), p ) <= radius ) {
                ccb::sim::messages::push( &rt, _( "%s is caught in the shockwave!" ), critter.name() );
                ccb::domains::game::knockback( rt, p, critter.pos_bub(), force, stun, dam_mult );
            }
        }
        // TODO: combine the two loops and the case for avatar using all_creatures()
        for( npc &guy : rt.creatures()->all_npcs() ) {
            if( &guy == immune || guy.posz() != p.z() ||
                ( ( guy.world() != nullptr && guy.world()->controls() != nullptr ?
                    guy.world()->controls()->controlled( guy ) : guy.has_native_player_control() ) &&
                  guy.has_trait( trait_LEG_TENT_BRACE ) &&
                  ccb::domains::character::is_barefoot( guy ) ) ) {
                continue;
            }
            if( rl_dist( guy.pos_bub(), p ) <= radius ) {
                ccb::sim::messages::push( &rt, _( "%s is caught in the shockwave!" ), guy.get_name() );
                ccb::domains::game::knockback( rt, p, guy.pos_bub(), force, stun, dam_mult );
            }
        }
    }
    Character &player_character = rt.player();
    if( rl_dist( player_character.pos_bub(), p ) <= radius && &player_character != immune &&
        ( !player_character.has_trait( trait_LEG_TENT_BRACE ) ||
          !ccb::domains::character::is_barefoot( player_character ) ) ) {
        ccb::sim::messages::push( &rt, m_bad, _( "You're caught in the shockwave!" ) );
        ccb::domains::game::knockback( rt, p, player_character.pos_bub(), force, stun, dam_mult );
    }
}

void scrambler_blast( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p )
{
    if( monster *const mon_ptr = rt.creatures()->creature_at<monster>( p ) ) {
        monster &critter = *mon_ptr;
        if( critter.has_flag( mon_flag_ELECTRONIC ) ) {
            critter.make_friendly();
        }
        ccb::sim::messages::push( &rt,  m_warning, _( "The %s sparks and begins searching for a target!" ),
                 critter.name() );
    }
}

static void emp_affect_monster( map &here, const tripoint_bub_ms &p, monster &critter,
                                const bool sight )
{
    if( critter.has_flag( mon_flag_ELECTRONIC ) ) {
        const int size_bucket = critter.get_size() == creature_size::tiny ? 0 :
                                ( critter.get_size() == creature_size::small ? 1 : 2 );
        const int deact_chance = ccb::sim::combat::DamagePlan::emp_deactivation_chance( size_bucket );
        const itype_id mon_item_id = critter.type->revert_to_itype;
        if( !mon_item_id.is_empty() && deact_chance != 0 &&
            ccb::sim::random::chance( here.world(),  deact_chance ) ) {
            if( sight ) {
                ccb::sim::messages::push( here.world(),  _( "The %s beeps erratically and deactivates!" ),
                                          critter.name() );
            }
            here.add_item_or_charges( p, critter.to_item() );
            for( auto &ammodef : critter.ammo ) {
                if( ammodef.second > 0 ) {
                    here.spawn_item( p, ammodef.first, 1, ammodef.second, calendar::now( here.world() ) );
                }
            }
            if( here.world() != nullptr && here.world()->creatures() != nullptr ) {
                here.world()->creatures()->remove( critter );
            }
        } else {
            if( sight ) {
                ccb::sim::messages::push( here.world(),  _( "The EMP blast fries the %s!" ), critter.name() );
            }
            const int dam = dice( here.world(),  10, 10 );
            critter.apply_damage( nullptr, bodypart_id( "torso" ), dam );
            critter.check_dead_state( &here );
            if( !critter.is_dead() && ccb::sim::random::chance( here.world(),  6 ) ) {
                critter.make_friendly();
            }
        }
    } else if( critter.has_flag( mon_flag_ELECTRIC_FIELD ) ) {
        if( !critter.has_effect( effect_emp ) ) {
            if( sight ) {
                ccb::sim::messages::push( here.world(),  m_good,
                                          _( "The %s's electrical field momentarily goes out!" ), critter.name() );
            }
            critter.add_effect( effect_emp, 3_minutes );
        } else {
            const int dam = dice( here.world(),  3, 5 );
            if( sight ) {
                ccb::sim::messages::push( here.world(),  m_good,
                                          _( "The %s's disabled electrical field reverses polarity!" ),
                                          critter.name() );
                ccb::sim::messages::push( here.world(),  m_good, _( "It takes %d damage." ), dam );
            }
            critter.add_effect( effect_emp, 1_minutes );
            critter.apply_damage( nullptr, bodypart_id( "torso" ), dam );
            critter.check_dead_state( &here );
        }
    } else if( sight ) {
        ccb::sim::messages::push( here.world(),  _( "The %s is unaffected by the EMP blast." ),
                                  critter.name() );
    }
}

static void emp_affect_character( Character &affected )
{
    const character_action_guard lifetime( affected );
    if( affected.get_power_level() > 0_kJ &&
        !affected.has_flag( json_flag_EMP_IMMUNE ) &&
        !affected.has_flag( json_flag_EMP_ENERGYDRAIN_IMMUNE ) ) {
        affected.add_msg_player_or_npc( m_bad, _( "The EMP blast drains your power." ),
                                        _( "The EMP blast drains <npcname>'s power." ) );
        const int max_drain = affected.get_power_level() > 1000_kJ ? 1000 :
                              units::to_kilojoule( affected.get_power_level() );
        ccb::domains::character::mod_power_level( affected,
                units::from_kilojoule( static_cast<std::int64_t>( -ccb::sim::random::range( affected.world(),
                                       1 + max_drain / 3, max_drain ) ) ) );
    }
    item_location weapon = affected.get_wielded_item();
    if( weapon && weapon->typeId() == itype_e_handcuffs && weapon->charges > 0 ) {
        weapon->unset_flag( json_flag_NO_UNWIELD );
        weapon->charges = 0;
        weapon->active = false;
        affected.add_msg_player_or_npc( m_good,
                                        _( "The %s on your wrists spark briefly, then release your hands!" ),
                                        _( "The %s on <npcname>'s wrists spark briefly, then release their hands!" ),
                                        weapon->tname() );
    }
    for( item_location &it : affected.all_items_loc() ) {
        if( !lifetime ) {
            break;
        }
        if( !it ) {
            continue;
        }
        if( it->has_flag( flag_ELECTRONIC ) && !it->is_broken() &&
            !affected.has_flag( json_flag_EMP_IMMUNE ) ) {
            affected.add_msg_player_or_npc( m_bad, _( "The EMP blast fries your %s!" ),
                                            _( "The EMP blast fries <npcname>'s %s!" ), it->tname() );
            it->deactivate();
            if( !lifetime ) {
                break;
            }
            if( !it ) {
                continue;
            }
            item &electronic_item = *it.get_item();
            if( options_manager::get_option<bool>( affected.world() != nullptr ? affected.world()->options()
                    : nullptr, "GAME_EMP" ) ) {
                ccb::domains::items::set_fault( electronic_item, fault_emp_reboot );
            } else {
                ccb::domains::items::set_random_fault_of_type( electronic_item, "shorted" );
            }
        }
    }
}

void emp_blast( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p )
{
    map &here = rt.current_map();
    Character &player_character = rt.player();
    const bool sight = player_character.sees( here, p );
    if( here.has_flag( ter_furn_flag::TFLAG_CONSOLE, p ) ) {
        if( sight ) {
            ccb::sim::messages::push( &rt,  _( "The %s is rendered non-functional!" ), here.tername( p ) );
        }
        here.furn_set( p, furn_f_machinery_electronic );
        return;
    }
    const ter_id &t = here.ter( p );
    if( t == ter_t_card_science || t == ter_t_card_military || t == ter_t_card_industrial ) {
        const int rn = ccb::sim::random::range( &rt,  1, 100 );
        if( rn > 92 || rn < 40 ) {
            if( sight ) {
                ccb::sim::messages::push( &rt,  _( "The card reader is rendered non-functional." ) );
            }
            here.ter_set( p, ter_t_card_reader_broken );
        }
        if( rn > 80 ) {
            if( sight ) {
                ccb::sim::messages::push( &rt,  _( "The nearby doors slide open!" ) );
            }
            for( const tripoint_bub_ms &pos : here.points_in_radius( p, 3 ) ) {
                if( here.ter( pos ) == ter_t_door_metal_locked ) {
                    here.ter_set( pos, ter_t_floor );
                }
            }
        }
        if( rn >= 40 && rn <= 80 && sight ) {
            ccb::sim::messages::push( &rt,  _( "Nothing happens." ) );
        }
    }
    if( monster *const mon_ptr = rt.creatures()->creature_at<monster>( p ) ) {
        emp_affect_monster( here, p, *mon_ptr, sight );
    }
    if( Character *affected = rt.creatures()->creature_at<Character>( p ) ) {
        emp_affect_character( *affected );
    }
    for( item &it : here.i_at( p ) ) {
        if( it.has_flag( flag_ELECTRONIC ) && !it.is_broken() ) {
            if( sight ) {
                ccb::sim::messages::push( &rt,  _( "The EMP blast fries the %s!" ), it.tname() );
            }
            it.deactivate();
            item_location loc = item_location( map_cursor( here, p ), &it );
            if( options_manager::get_option<bool>( rt.options(),  "GAME_EMP" ) ) {
                ccb::domains::items::set_fault( it, fault_emp_reboot, true, nullptr );
            } else {
                ccb::domains::items::set_random_fault_of_type( it, "shorted", true, nullptr );
            }
            ccb::domains::maps::make_active( here, loc );
        }
    }
    if( ccb::sim::combat::default_combat_event_bus().subscriber_count() > 0 ) {
        ccb::sim::combat::CombatEvent ev;
        ev.kind = ccb::sim::combat::CombatEventKind::emp_pulse;
        ev.commit.kind = ccb::sim::combat::CombatKind::emp;
        const tripoint_abs_ms abs_p = here.get_abs( p );
        ev.commit.origin = { abs_p.x(), abs_p.y(), abs_p.z() };
        ev.commit.impact_pos = ev.commit.origin;
        ccb::sim::combat::default_combat_event_bus().publish( ev );
    }
}
void resonance_cascade( ccb::sim::WorldRuntime &rt, const tripoint_bub_ms &p )
{
    Character &player_character = rt.player();
    const time_duration maxglow = time_duration::from_turns( 100 - 5 * trig_dist( p,
                                  player_character.pos_bub() ) );
    if( maxglow > 0_turns ) {
        const time_duration minglow = std::max( 0_turns, time_duration::from_turns( 60 - 5 * trig_dist( p,
                                                player_character.pos_bub() ) ) );
        player_character.add_effect( effect_teleglow, ccb::sim::random::range( &rt,
                                     minglow, maxglow ) * 100 );
    }
    int startx = p.x() < 8 ? 0 : p.x() - 8;
    int endx = p.x() + 8 >= SEEX * 3 ? SEEX * 3 - 1 : p.x() + 8;
    int starty = p.y() < 8 ? 0 : p.y() - 8;
    int endy = p.y() + 8 >= SEEY * 3 ? SEEY * 3 - 1 : p.y() + 8;
    tripoint_bub_ms dest( startx, starty, p.z() );
    map &here = rt.current_map();
    for( int &i = dest.x(); i <= endx; i++ ) {
        for( int &j = dest.y(); j <= endy; j++ ) {
            switch( ccb::sim::random::range( &rt, 1, 80 ) ) {
                case 1:
                case 2:
                    emp_blast( rt, dest );
                    break;
                case 3:
                case 4:
                case 5:
                    for( int k = i - 1; k <= i + 1; k++ ) {
                        for( int l = j - 1; l <= j + 1; l++ ) {
                            field_type_id type = fd_null;
                            switch( ccb::sim::random::range( &rt, 1, 7 ) ) {
                                case 1:
                                    type = fd_blood;
                                    break;
                                case 2:
                                    type = fd_bile;
                                    break;
                                case 3:
                                case 4:
                                    type = fd_slime;
                                    break;
                                case 5:
                                    type = fd_fire;
                                    break;
                                case 6:
                                case 7:
                                    type = fd_nuke_gas;
                                    break;
                            }
                            if( !ccb::sim::random::chance( &rt, 3 ) ) {
                                here.add_field( { k, l, p.z()}, type, 3 );
                            }
                        }
                    }
                    break;
                case  6:
                case  7:
                case  8:
                case  9:
                case 10:
                    here.trap_set( dest, tr_portal );
                    break;
                case 11:
                case 12:
                    here.trap_set( dest, tr_goo );
                    break;
                case 13:
                case 14:
                case 15: {
                    std::vector<MonsterGroupResult> spawn_details =
                        MonsterGroupManager::GetResultFromGroup( GROUP_NETHER, nullptr, nullptr, false, nullptr, false,
                                &rt );
                    for( const MonsterGroupResult &mgr : spawn_details ) {
                        ccb::domains::game::place_critter_at( rt, mgr.id, dest );
                    }
                }
                break;
                case 16:
                case 17:
                case 18:
                    ccb::domains::maps::destroy( here,  dest );
                    break;
                case 19:
                    explosion( &player_character, &here, dest, ccb::sim::random::range( &rt, 1, 10 ),
                               ccb::sim::random::range( &rt, 0,
                                                        1 ) * ccb::sim::random::range( &rt, 0, 6 ),
                               ccb::sim::random::chance( &rt, 4 ) );
                    break;
                default:
                    break;
            }
        }
    }
}

void process_explosions( ccb::sim::WorldRuntime &rt )
{
    if( _explosions.empty() ) {
        return;
    }

    // Need to copy and clear this vector before processing the explosions.
    // Part of processing in `_make_explosion` is handing out shrapnel damage,
    // which might kill monsters. That might have all sorts of consequences,
    // such as running eocs, loading new maps (via eoc) or other explosions
    // being added. There is therefore a chance that we might recursively
    // enter this function again during explosion processing, and we need to
    // guard against references becoming invalidated either by items being
    // added to the vector, or us clearing it here.
    std::vector<queued_explosion> explosions_copy( _explosions );
    _explosions.clear();

    for( const queued_explosion &ex : explosions_copy ) {
        const int safe_range = ex.data.safe_range();
        map &cur_map = rt.current_map();
        map *primary_ptr = resolve_bubble_map( &cur_map );
        map &primary = primary_ptr != nullptr ? *primary_ptr : cur_map;
        const auto *session = rt.multiplayer_session();
        const tripoint_abs_sm center = project_to<coords::sm>( ex.pos );
        map &terrain = ( session != nullptr && session->has_regions() )
                       ? session->map_for( primary, center ) : primary;
        const tripoint_bub_ms local = terrain.get_bub( ex.pos );

        if( local.x() - safe_range < 0 || local.x() + safe_range > MAPSIZE_X ||
            local.y() - safe_range < 0 || local.y() + safe_range > MAPSIZE_Y ) {
            map m;
            m.bind_world( primary.world() ? primary.world() : &rt );
            const tripoint_abs_sm origin = center - point_rel_sm( HALF_MAPSIZE, HALF_MAPSIZE );
            // Create a map centered around the explosion point to allow an explosion with a radius of up to 5 submaps
            // to be created without being cut off by the map's boundary. That also means there is no need for the map
            // to actually overlap the reality bubble, so a large explosion can be detonated without blowing up the PC
            // or have a vehicle run into a crater suddenly appearing just in front of it.
            const bool regional = session != nullptr && session->has_regions();
            std::optional<map_simulation_regions> loaded;
            if( regional ) {
                loaded.emplace( session->simulation_regions( primary ) );
            }
            {
                const restore_on_out_of_scope restore_processing( process_explosions_in_progress );
                process_explosions_in_progress = true;
                m.load( origin, true, false, loaded ? &*loaded : nullptr );
                std::optional<swap_map> context;
                if( rt.active_map_context() != nullptr ) {
                    context.emplace( *rt.active_map_context(), m );
                }
                m.spawn_monsters( true, true );
                ccb::domains::game::load_npcs( rt, &m );
            }
            std::optional<swap_map> context;
            if( rt.active_map_context() != nullptr ) {
                context.emplace( *rt.active_map_context(), m );
            }
            _make_explosion( &m, ex.source.get(), m.get_bub( ex.pos ), ex.data );
            ccb::domains::maps::process_falling( m );
        } else {
            std::optional<swap_map> context;
            if( &cur_map != &terrain && rt.active_map_context() != nullptr ) {
                context.emplace( *rt.active_map_context(), terrain );
            }
            _make_explosion( &terrain, ex.source.get(), local, ex.data );
        }
    }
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
                             Cd * fragment_area * distance ) /
                         ( 2.0f * fragment_mass ) ) );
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

// WAVE2-CROSS-SHARD: external callers still invoke 0-world explosion_handler entry points.
void explosion( const Creature *source, const tripoint_bub_ms &p, float power, float factor,
                bool fire, int casing_mass, float frag_mass )
{
    explosion( source, g != nullptr ? &g->runtime().current_map() : nullptr, p, power, factor,
               fire, casing_mass, frag_mass );
}

// WAVE2-CROSS-SHARD: external callers still invoke 3-arg explosion_handler::explosion().
void explosion( const Creature *source, const tripoint_bub_ms &p, const explosion_data &ex )
{
    if( g != nullptr ) {
        explosion( source, &g->runtime().current_map(), p, ex );
    }
}

// WAVE2-CROSS-SHARD: external callers still invoke 0-world explosion_handler::flashbang().
void flashbang( const tripoint_bub_ms &p, const Creature *immune, const int radius )
{
    if( g != nullptr ) {
        flashbang( g->runtime(), p, immune, radius );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/mp_inventory_activity_test.cpp
void shockwave( const tripoint_bub_ms &p, int radius, int force, int stun, int dam_mult,
                const Creature *immune )
{
    if( g != nullptr ) {
        shockwave( g->runtime(), p, radius, force, stun, dam_mult, immune );
    }
}

// WAVE2-CROSS-SHARD: external callers still invoke 0-world explosion_handler::resonance_cascade().
void resonance_cascade( const tripoint_bub_ms &p )
{
    if( g != nullptr ) {
        resonance_cascade( g->runtime(), p );
    }
}

// STEP3-LEGACY-WRAPPER (LF-ONLY): tests/{vehicle_turrets,staff_sling,explosion_balance}_test.cpp (+ pending peer map_submap_shift.cpp)
void process_explosions()
{
    if( g != nullptr ) {
        process_explosions( g->runtime() );
    }
}

} // namespace explosion_handler
