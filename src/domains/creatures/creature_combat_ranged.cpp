#include "domains/creatures/creature.h"
#include "domains/creatures/creature_internal.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>

#include "domains/items/ammo_effect.h"
#include "domains/character/anatomy.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/systems/coordinates.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/game_constants.h"
#include "domains/map/line.h"
#include "domains/systems/magic_enchantment.h"
#include "core/map_fwd.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/rng.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/value_ptr.h"
#include "domains/game/viewer.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_combat_ops.h"
#include "sim/world/world_runtime.h"

namespace
{
map &target_map( const Creature &who )
{
    cata_assert( who.world() != nullptr && who.world()->active_map_context() != nullptr );
    return who.world()->current_map();
}
} // namespace

static const ammo_effect_str_id ammo_effect_APPLY_SAP( "APPLY_SAP" );
static const ammo_effect_str_id ammo_effect_BEANBAG( "BEANBAG" );
static const ammo_effect_str_id ammo_effect_BLINDS_EYES( "BLINDS_EYES" );
static const ammo_effect_str_id ammo_effect_FOAMCRETE( "FOAMCRETE" );
static const ammo_effect_str_id ammo_effect_IGNITE( "IGNITE" );
static const ammo_effect_str_id ammo_effect_INCENDIARY( "INCENDIARY" );
static const ammo_effect_str_id ammo_effect_LARGE_BEANBAG( "LARGE_BEANBAG" );
static const ammo_effect_str_id ammo_effect_LIQUID( "LIQUID" );
static const ammo_effect_str_id ammo_effect_MAGIC( "MAGIC" );
static const ammo_effect_str_id ammo_effect_NOGIB( "NOGIB" );
static const ammo_effect_str_id ammo_effect_NO_DAMAGE_SCALING( "NO_DAMAGE_SCALING" );
static const ammo_effect_str_id ammo_effect_PARALYZEPOISON( "PARALYZEPOISON" );
static const ammo_effect_str_id ammo_effect_ROBOT_DAZZLE( "ROBOT_DAZZLE" );
static const ammo_effect_str_id ammo_effect_TANGLE( "TANGLE" );
static const efftype_id effect_blind( "blind" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_foamcrete_slow( "foamcrete_slow" );
static const efftype_id effect_onfire( "onfire" );
static const efftype_id effect_paralyzepoison( "paralyzepoison" );
static const efftype_id effect_sap( "sap" );
static const efftype_id effect_sensor_stun( "sensor_stun" );
static const efftype_id effect_stunned( "stunned" );
static const efftype_id effect_tied( "tied" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_DISTRIBUTED_DAMAGE( "DISTRIBUTED_DAMAGE" );
static const material_id material_veggy( "veggy" );
static const species_id species_ROBOT( "ROBOT" );

double Creature::accuracy_projectile_attack( const int &speed, const double &missed_by ) const
{

    const int avoid_roll = dodge_roll();
    // Do dice(10, speed) instead of dice(speed, 10) because speed could potentially be > 10000
    const int diff_roll = dice( world(),  10, speed );
    // Partial dodge, capped at [0.0, 1.0], added to missed_by
    const double dodge_rescaled = avoid_roll / static_cast<double>( diff_roll );

    return missed_by + std::max( 0.0, std::min( 1.0, dodge_rescaled ) );
}

void projectile::apply_effects_nodamage( Creature &target, const bodypart_id &bp_hit,
        bool soaked_through ) const
{
    bool is_liquid = proj_effects.count( ammo_effect_LIQUID );
    for( const ammo_effect_str_id &proj_effect : proj_effects ) {
        for( const on_hit_effect &on_hit_eff : proj_effect->on_hit_effects ) {
            if( on_hit_eff.need_touch_skin && is_liquid && !soaked_through ) {
                continue;
            }
            target.add_effect( on_hit_eff.effect, on_hit_eff.duration, bp_hit, false,
                               on_hit_eff.intensity );
        }
    }
}

void projectile::apply_effects_damage( Creature &target, Creature *source,
                                       const dealt_damage_instance &dealt_dam, bool critical ) const
{
    const map &here = target_map( target );

    int dam = dealt_dam.total_damage();
    // Apply ammo effects to target.
    if( proj_effects.count( ammo_effect_TANGLE ) ) {
        // if its a tameable animal, its a good way to catch them if they are running away, like them ranchers do!
        // we assume immediate success, then certain monster types immediately break free in monster.cpp move_effects()
        target.on_tangle_projectile_hit( source, get_drop() );
    }

    int amount = dam > 2 ? dam / 2 : ccb::sim::random::chance( target.world(),  2 );
    if( proj_effects.count( ammo_effect_INCENDIARY ) ) {
        if( ccb::sim::random::ratio( target.world(),  amount, 50 ) ) { // 1% chance for 1 damamge
            if( target.made_of( material_veggy ) || target.made_of_any( Creature::cmat_flammable ) ) {
                target.add_effect( effect_source( source ), effect_onfire, ccb::sim::random::range( target.world(),
                                   2_turns, 6_turns ) * amount,
                                   dealt_dam.bp_hit );
            } else if( target.made_of_any( Creature::cmat_flesh ) &&
                       ccb::sim::random::chance( target.world(),  4 ) ) {
                target.add_effect( effect_source( source ), effect_onfire, ccb::sim::random::range( target.world(),
                                   1_turns, 2_turns ) * amount,
                                   dealt_dam.bp_hit );
            }
            ccb::internal::creature_split::notify_pyromania_fire_seen( here, target );
        }
    } else if( proj_effects.count( ammo_effect_IGNITE ) ) {
        if( ccb::sim::random::ratio( target.world(),  1, 2 ) ) { // 50% chance
            if( target.made_of( material_veggy ) || target.made_of_any( Creature::cmat_flammable ) ) {
                target.add_effect( effect_source( source ), effect_onfire, 10_turns * amount, dealt_dam.bp_hit );
            } else if( target.made_of_any( Creature::cmat_flesh ) ) {
                target.add_effect( effect_source( source ), effect_onfire, 6_turns * amount, dealt_dam.bp_hit );
            }
            ccb::internal::creature_split::notify_pyromania_fire_seen( here, target );
        }
    }

    if( proj_effects.count( ammo_effect_ROBOT_DAZZLE ) ) {
        if( critical && target.in_species( species_ROBOT ) ) {
            time_duration duration = ccb::sim::random::range( target.world(),  6_turns, 8_turns );
            target.add_effect( effect_source( source ), effect_stunned, duration );
            target.add_effect( effect_source( source ), effect_sensor_stun, duration );
            ccb::sim::messages::push( target.world(), ( source != nullptr && source->world() != nullptr &&
                                      source == source->world()->primary_character() ) ?
                                      _( "You land a clean shot on the %1$s sensors, stunning it." ) :
                                      _( "The %1$s is stunned!" ),
                                      target.disp_name( true ) );
        }
    }

    if( dealt_dam.bp_hit->has_type( bp_type::head ) &&
        proj_effects.count( ammo_effect_BLINDS_EYES ) ) {
        // TODO: Change this to require bp_eyes
        target.add_env_effect( effect_blind,
                               target.get_random_body_part_of_type( bp_type::sensor ), 5, ccb::sim::random::range( target.world(),
                                       3_turns, 10_turns ) );
    }

    if( proj_effects.count( ammo_effect_APPLY_SAP ) ) {
        target.add_effect( effect_source( source ), effect_sap, 1_turns * dam );
    }
    if( proj_effects.count( ammo_effect_PARALYZEPOISON ) && dam > 0 &&
        !dealt_dam.bp_hit->has_flag( json_flag_BIONIC_LIMB ) ) {
        target.add_msg_if_player( m_bad, _( "You feel poison coursing through your body!" ) );
        target.add_effect( effect_source( source ), effect_paralyzepoison, 5_minutes );
    }

    if( proj_effects.count( ammo_effect_FOAMCRETE ) && effect_foamcrete_slow.is_valid() ) {
        target.add_msg_if_player( m_bad, _( "The foamcrete stiffens around you!" ) );
        target.add_effect( effect_source( source ), effect_foamcrete_slow, 5_minutes );
    }

    int stun_strength = 0;
    if( proj_effects.count( ammo_effect_BEANBAG ) ) {
        stun_strength = 4;
    }
    if( proj_effects.count( ammo_effect_LARGE_BEANBAG ) ) {
        stun_strength = 16;
    }
    if( stun_strength > 0 ) {
        switch( target.get_size() ) {
            case creature_size::tiny:
                stun_strength *= 4;
                break;
            case creature_size::small:
                stun_strength *= 2;
                break;
            case creature_size::medium:
            default:
                break;
            case creature_size::large:
                stun_strength /= 2;
                break;
            case creature_size::huge:
                stun_strength /= 4;
                break;
        }
        target.add_effect( effect_source( source ), effect_stunned,
                           1_turns * ccb::sim::random::range( target.world(),  stun_strength / 2, stun_strength ) );
    }
}

struct projectile_attack_results {
    int max_damage;
    std::string message;
    game_message_type gmtSCTcolor = m_neutral;
    double damage_mult = 1.0;
    bodypart_id bp_hit;
    std::string wp_hit;
    bool is_crit = false;
    bool is_headshot = false;
    // TODO: select_body_part_projectile_attack only sets wp for monster targets; the
    // non-monster path leaves it null, so deal_projectile_attack must guard the deref.
    // Long-term: change deal_damage to take const weakpoint* (or std::optional) so the
    // missing weakpoint is explicit at the API boundary.
    const weakpoint *wp = nullptr;

    explicit projectile_attack_results( const projectile &proj ) {
        max_damage = proj.impact.total_damage();
    }
};

projectile_attack_results Creature::select_body_part_projectile_attack(
    const projectile &proj, const double goodhit, const bool magic,
    const double missed_by, const weakpoint_attack &attack ) const
{
    projectile_attack_results ret( proj );
    const float crit_multiplier = proj.critical_multiplier;
    const float std_hit_mult = std::sqrt( 2.0 * crit_multiplier );
    float crit_mod = 1.0f;
    bool fatal_hit = false;
    double hit_roll = rng_float( world(),  goodhit, 1.0 );
    // 40% true when goodhit = 0, 20% true when goodhit = 0.2
    bool crit_roll = hit_roll * 0.5 < accuracy_critical;
    select_projectile_hit_target( attack, magic, missed_by, crit_multiplier, ret, crit_roll, crit_mod, fatal_hit );

    if( magic ) {
        // do nothing special, no damage mults, nothing
    } else if( goodhit < accuracy_headshot && ( ret.is_headshot || fatal_hit ) ) {
        ret.message = _( "Critical!!" );
        ret.gmtSCTcolor = m_headshot;
        // ( 0.95, 1.05 ) when goodhit = 0, ( 0.95, 1.04 ) when nears 0.1
        ret.damage_mult *= 0.6 + 0.45 * crit_mod - 0.1 * hit_roll;
        ret.damage_mult *= std_hit_mult + ( crit_multiplier - std_hit_mult ) * crit_mod;
        ret.is_crit = true;
    } else if( goodhit < accuracy_critical && ( crit_roll || fatal_hit ) ) {
        ret.message = _( "Critical!" );
        ret.gmtSCTcolor = m_critical;
        // ( 0.75, 1.0 ) when goodhit = 0, ( 0.75, 0.95 ) when nears 0.2
        ret.damage_mult *= 0.75 + 0.25 * crit_mod - 0.25 * hit_roll;
        ret.damage_mult *= std_hit_mult + ( crit_multiplier - std_hit_mult ) * crit_mod;
        ret.is_crit = true;
    } else if( goodhit < accuracy_goodhit ) {
        ret.message = _( "Good hit!" );
        ret.gmtSCTcolor = m_good;
        // ( 0.5, 1.0 ) when goodhit = 0, ( 0.5, 0.75 ) when nears 0.5
        ret.damage_mult *= 1.0 - 0.5 * hit_roll;
        ret.damage_mult *= std_hit_mult;
    } else if( goodhit < accuracy_standard ) {
        // ( 0.5, 1.0 ) when goodhit = 0.5, ( 0.5, 0.7 ) when nears 0.8
        ret.damage_mult *= 1.5 - hit_roll;
    } else if( goodhit < accuracy_grazing ) {
        ret.message = _( "Grazing hit." );
        ret.gmtSCTcolor = m_grazing;
        // ( 0.05, 0.25 ) when goodhit = 0.8, 0.05 when nears 1.0
        ret.damage_mult *= 1.05 - hit_roll;
    }
    add_msg_debug( debugmode::DF_CREATURE, "crit_damage_mult: %f", ret.damage_mult );
    return ret;
}

void Creature::messaging_projectile_attack( const Creature *source,
        const projectile_attack_results &hit_selection, const int total_damage ) const
{
    const map &here = target_map( *this );

    const tripoint_bub_ms pos = pos_bub( here );
    const tripoint_bub_ms source_pos = source->pos_bub( here );
    const ccb::sim::WorldRuntime *const rt = world();
    const viewer *const player_view = rt != nullptr ? rt->player_view() : nullptr;
    const bool u_see_this = player_view != nullptr && player_view->sees( here, *this );

    if( u_see_this ) {
        if( hit_selection.damage_mult == 0 ) {
            if( source != nullptr ) {
                ccb::sim::messages::push( source->world(), m_bad,
                                          ( source->world() != nullptr &&
                                            source == source->world()->primary_character() ) ?
                                          _( "You miss!" ) : _( "The shot misses!" ) );
            }
        } else if( total_damage == 0 ) {
            if( hit_selection.wp_hit.empty() ) {
                //~ 1$ - monster name, 2$ - character's bodypart or monster's skin/armor
                ccb::sim::messages::push( source != nullptr ? source->world() : nullptr, m_bad,
                                          _( "The shot reflects off %1$s %2$s!" ), disp_name( true ),
                                          reflected_hit_surface_name( hit_selection.bp_hit ) );
            } else {
                //~ %1$s: creature name, %2$s: weakpoint hit
                ccb::sim::messages::push( source != nullptr ? source->world() : nullptr, m_bad,
                                          _( "The shot hits %1$s in %2$s but deals no damage." ),
                                          disp_name(), hit_selection.wp_hit );
            }
        } else if( rt != nullptr && this == rt->primary_character() ) {
            //monster hits player ranged
            if( has_flag( json_flag_DISTRIBUTED_DAMAGE ) ) {
                //~ Hit message. 2$d is damage value.
                add_msg_if_player( m_bad, _( "You were hit for %2$d total damage." ) );
            } else {
                //~ Hit message. 1$s is bodypart name in accusative. 2$d is damage value.
                add_msg_if_player( m_bad, _( "You were hit in the %1$s for %2$d damage." ),
                                   body_part_name_accusative( hit_selection.bp_hit ),
                                   total_damage );
            }
        } else if( source != nullptr ) {
            if( source->world() != nullptr && source == source->world()->primary_character() ) {
                //player hits monster ranged
                SCT.add( pos.xy().raw(),
                         direction_from( point::zero, point( pos.x() - source_pos.x(), pos.y() - source_pos.y() ) ),
                         get_hp_bar( total_damage, get_hp_max(), true ).first,
                         m_good, hit_selection.message, hit_selection.gmtSCTcolor );

                if( get_hp() > 0 ) {
                    SCT.add( pos.xy().raw(),
                             direction_from( point::zero, point( pos.x() - source_pos.x(), pos.y() - source_pos.y() ) ),
                             get_hp_bar( get_hp(), get_hp_max(), true ).first, m_good,
                             //~ "hit points", used in scrolling combat text
                             _( "HP" ), m_neutral, "hp" );
                } else {
                    SCT.removeCreatureHP();
                }
                // Move it here to show crit msg only when you actually hurt the target
                ccb::sim::messages::push( ( source != nullptr ? source->world() : nullptr ),  m_good,
                                          hit_selection.message );
                if( hit_selection.wp_hit.empty() ) {
                    //~ %1$s: creature name, %2$d: damage value
                    ccb::sim::messages::push( ( source != nullptr ? source->world() : nullptr ),  m_good,
                                              _( "You hit %1$s for %2$d damage." ),
                                              disp_name(), total_damage );
                } else {
                    //~ %1$s: creature name, %2$s: weakpoint hit, %3$d: damage value
                    ccb::sim::messages::push( ( source != nullptr ? source->world() : nullptr ),  m_good,
                                              _( "You hit %1$s in %2$s for %3$d damage." ),
                                              disp_name(), hit_selection.wp_hit, total_damage );
                }
            } else if( source != this ) {
                if( hit_selection.wp_hit.empty() ) {
                    //~ 1$ - shooter, 2$ - target
                    ccb::sim::messages::push( ( source != nullptr ? source->world() : nullptr ),
                                              _( "%1$s shoots %2$s." ),
                                              source->disp_name(), disp_name() );
                } else {
                    //~ 1$ - shooter, 2$ - target, 3$ - weakpoint
                    ccb::sim::messages::push( ( source != nullptr ? source->world() : nullptr ),
                                              _( "%1$s shoots %2$s in %3$s." ),
                                              source->disp_name(), disp_name(), hit_selection.wp_hit );
                }
            }
        }
    }
}

void Creature::print_proj_avoid_msg( Creature *source, viewer &player_view ) const
{
    const map &here = target_map( *this );

    // "Avoid" rather than "dodge", because it includes removing self from the line of fire
    //  rather than just Matrix-style bullet dodging
    if( source != nullptr && player_view.sees( here, *source ) ) {
        add_msg_player_or_npc(
            m_warning,
            _( "You avoid %s projectile!" ),
            options_manager::get_option<bool>( ( world() != nullptr ? world()->options() : nullptr ),
                                               "LOG_MONSTER_ATTACK_MONSTER" ) ? _( "<npcname> avoids %s projectile." ) : "",
            source->disp_name( true ) );
    } else {
        add_msg_player_or_npc(
            m_warning,
            _( "You avoid an incoming projectile!" ),
            options_manager::get_option<bool>( ( world() != nullptr ? world()->options() : nullptr ),
                                               "LOG_MONSTER_ATTACK_MONSTER" ) ? _( "<npcname> avoids an incoming projectile." ) :
            "" );
    }
}

/**
 * Attempts to harm a creature with a projectile.
 *
 * @param source Pointer to the creature who shot the projectile.
 * @param attack A structure describing the attack and its results.
 * @param print_messages enables message printing by default.
 */
void Creature::deal_projectile_attack( map *here, Creature *source, dealt_projectile_attack &attack,
                                       const double &missed_by, bool print_messages,
                                       const weakpoint_attack &wp_attack )
{
    const bool magic = attack.proj.proj_effects.count( ammo_effect_MAGIC ) > 0;
    if( missed_by >= 1.0 && !magic ) {
        // Total miss
        return;
    }
    // If carrying a rider, there is a chance the hits may hit rider instead.
    if( Character *rider = ccb::internal::creature_split::mounted_rider_hit_redirect( *this ) ) {
        rider->deal_projectile_attack( here, source, attack, missed_by, print_messages, wp_attack );
        return;
    }
    const projectile &proj = attack.proj;
    dealt_damage_instance &dealt_dam = attack.dealt_dam;
    const auto &proj_effects = proj.proj_effects;

    const ccb::sim::WorldRuntime *const rt = world();
    viewer *const player_view = rt != nullptr ? rt->player_view() : nullptr;
    if( !magic ) {
        double range_dodge_chance = enchantment_cache->modify_value( enchant_vals::mod::RANGE_DODGE,
                                    1.0f ) - 1.0f;
        if( ccb::sim::random::ratio( ( source != nullptr ? source->world() : nullptr ), range_dodge_chance,
                                     1.0f ) ) {
            on_try_dodge();
            if( player_view != nullptr ) {
                print_proj_avoid_msg( source, *player_view );
            }
            return;
        }
    }

    const bool can_dodge = !magic && attack.proj.speed < 20 && can_dodge_slow_projectile();
    double goodhit = can_dodge ?
                     accuracy_projectile_attack( attack.proj.speed, missed_by ) :
                     missed_by;
    // We only trigger a dodge attempt if it's a relatively slow projectile.
    if( can_dodge ) {
        on_try_dodge(); // There's a dodge roll in accuracy_projectile_attack()
    }

    if( goodhit >= 1.0 ) {
        if( !print_messages ) {
            return;
        }
        if( player_view != nullptr ) {
            print_proj_avoid_msg( source, *player_view );
        }
        return;
    }

    // Create a copy that records whether the attack is a crit.
    weakpoint_attack wp_attack_copy = wp_attack;
    wp_attack_copy.type = weakpoint_attack::attack_type::PROJECTILE;
    wp_attack_copy.source = attack.shrapnel ? nullptr : source;
    wp_attack_copy.target = this;
    wp_attack_copy.accuracy = goodhit;
    wp_attack_copy.compute_wp_skill();

    projectile_attack_results hit_selection = select_body_part_projectile_attack( proj, goodhit,
        magic, missed_by, wp_attack_copy );
    wp_attack_copy.is_crit = hit_selection.is_crit;

    // copy it, since we're mutating.
    // use shot_impact after point-blank
    damage_instance impact = proj.multishot ? proj.shot_impact : proj.impact;
    if( hit_selection.damage_mult > 0.0f && proj_effects.count( ammo_effect_NO_DAMAGE_SCALING ) ) {
        hit_selection.damage_mult = 1.0f;
    }

    impact.mult_damage( hit_selection.damage_mult );

    if( proj_effects.count( ammo_effect_NOGIB ) > 0 ) {
        float dmg_ratio = static_cast<float>( impact.total_damage() ) / get_hp_max( hit_selection.bp_hit );
        if( dmg_ratio > 1.25f ) {
            impact.mult_damage( 1.0f / dmg_ratio );
        }
    }

    bool soaked_through = false;
    if( attack.proj.proj_effects.count( ammo_effect_LIQUID ) > 0 ) {
        if( Character *guy = as_character() ) {
            // clothing_wetness_mult returns the effective permeability of the armor on bp_hit
            // as a float between 0 and 1
            // 0 permeability means no liquid touches the skin and the damage is negated
            // 1 permeability means all liquid touches the skin and no damage is negated
            float permeability = guy->inventory_state().worn.clothing_wetness_mult( hit_selection.bp_hit, true );
            permeability = std::clamp( permeability, 0.0f, 1.0f );
            soaked_through = permeability > 0;
            impact.mult_damage( permeability );
        }
    }

    const safe_reference<Creature> target_reference = get_safe_reference();
    const bool source_was_present = source != nullptr;
    safe_reference<Creature> source_reference;
    if( source_was_present ) {
        source_reference = source->get_safe_reference();
    }
    impact.onhit_effects( source, this );
    if( target_reference.get() == nullptr ) {
        return;
    }
    if( source_was_present && source_reference.get() == nullptr ) {
        source = nullptr;
        wp_attack_copy.source = nullptr;
    }

    // TODO: see note on projectile_attack_results::wp; this fallback hides the API gap.
    static const weakpoint default_weakpoint;
    dealt_dam = deal_damage( source, hit_selection.bp_hit, impact, wp_attack_copy,
                             hit_selection.wp ? *hit_selection.wp : default_weakpoint );
    // Force damage instance to match the selected body point
    dealt_dam.bp_hit = hit_selection.bp_hit;
    // Retrieve the selected weakpoint from the damage instance.
    hit_selection.wp_hit = dealt_dam.wp_hit;

    proj.apply_effects_damage( *this, source, dealt_dam, goodhit < accuracy_critical );

    proj.apply_effects_nodamage( *this, dealt_dam.bp_hit, soaked_through );

    int total_dam = dealt_dam.total_damage();

    if( print_messages ) {
        messaging_projectile_attack( source, hit_selection, total_dam );
    }

    check_dead_state( here );
    attack.last_hit_critter = this;
    attack.missed_by = goodhit;
    attack.headshot = hit_selection.is_headshot;
    attack.targets_hit[this].first++;
    if( total_dam > 0 ) {
        attack.targets_hit[this].second += total_dam;
    }
}

void monster::on_tangle_projectile_hit( Creature *source, const item &drop_item )
{
    if( !drop_item.is_null() ) {
        add_effect( effect_source( source ), effect_tied, 1_turns, true );
        tied_item = cata::make_value<item>( drop_item );
    } else {
        add_msg_debug( debugmode::DF_CREATURE,
                       "projectile with TANGLE effect, but no drop item specified" );
    }
}

void Character::on_tangle_projectile_hit( Creature *source, const item & )
{
    if( !is_immune_effect( effect_downed ) ) {
        // no tied up effect for people yet, just down them and stun them, its close enough to the desired effect.
        // we can assume a person knows how to untangle their legs eventually and not panic like an animal.
        add_effect( effect_source( source ), effect_downed, 1_turns );
        // stunned to simulate staggering around and stumbling trying to get the entangled thing off of them.
        add_effect( effect_source( source ), effect_stunned,
                    ccb::sim::random::range( ( source != nullptr ? source->world() : nullptr ),  3_turns, 8_turns ) );
    }
}

void Creature::select_projectile_hit_target( const weakpoint_attack &, const bool magic,
        const double missed_by, const float crit_multiplier, projectile_attack_results &ret,
        bool &, float &crit_mod, bool &fatal_hit ) const
{
    double hit_value = missed_by + rng_float( world(),  -0.5, 0.5 );
    if( magic ) {
        // We want spells to hit all bodyparts randomly, not only torso
        // It still gonna be torso mainly
        hit_value = rng_float( world(),  -0.5, 1.5 );
    }
    // Range is -0.5 to 1.5 -> missed_by will be [1, 0], so the rng addition to it
    // will push it to at most 1.5 and at least -0.5
    ret.bp_hit = get_anatomy()->select_body_part_projectile_attack( -0.5, 1.5, hit_value, world() );
    crit_mod = get_crit_factor( ret.bp_hit );
    fatal_hit = ret.max_damage * crit_multiplier > get_hp_max( ret.bp_hit );
    ret.is_headshot = ret.bp_hit.id() == body_part_head;
}

void monster::select_projectile_hit_target( const weakpoint_attack &attack, bool, double,
        const float crit_multiplier, projectile_attack_results &ret, bool &crit_roll,
        float &, bool &fatal_hit ) const
{
    fatal_hit = ret.max_damage * crit_multiplier > get_hp_max();
    ret.wp = type->weakpoints.select_weakpoint( attack );
    crit_roll &= ret.wp->is_good && !ret.wp->id.empty();
    ret.is_headshot = !has_flag( mon_flag_NOHEAD ) && ret.wp->is_head;
}

std::string Creature::reflected_hit_surface_name( const bodypart_id &bp ) const
{
    return body_part_name_accusative( bp );
}

std::string monster::reflected_hit_surface_name( const bodypart_id & ) const
{
    return skin_name();
}

bool Character::can_dodge_slow_projectile() const
{
    return ccb::domains::character::can_try_dodge( *this ).success();
}
