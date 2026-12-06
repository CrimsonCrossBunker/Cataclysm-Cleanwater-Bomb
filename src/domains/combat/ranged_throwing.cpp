#include "domains/combat/ranged.h"

#include "combat_internal.h"

#include "domains/map/map_viewpoint.h"
#include "domains/combat/ranged_actions.h"
#include "domains/combat/sling.h"
#include "domains/items/fault.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include "domains/systems/coordinates.h"
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "activities/activity_actor_definitions.h"
#include "domains/combat/ballistics.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/cached_options.h" // IWYU pragma: keep
#include "domains/systems/calendar.h"
#include "domains/systems/cata_scope_helpers.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/combat/dispersion.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/combat/explosion.h"
#include "domains/combat/explosion_light.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/gun_mode.h"
#include "domains/systems/input_enums.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_tname.h"
#include "domains/items/itype.h"
#include "domains/map/line.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/magic_type.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/memory_fast.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/character/pimpl.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/systems/value_ptr.h"
#include "domains/combat/vfx_emit.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/combat/weakpoint.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"
#include "domains/items/item_pockets_ops.h"
#include "sim/world/world_runtime.h"

static const ammo_effect_str_id ammo_effect_ACT_ON_RANGED_HIT( "ACT_ON_RANGED_HIT" );
static const ammo_effect_str_id ammo_effect_BURST( "BURST" );
static const ammo_effect_str_id ammo_effect_HEAVY_HIT( "HEAVY_HIT" );
static const ammo_effect_str_id ammo_effect_LIGHTNING( "LIGHTNING" );
static const ammo_effect_str_id ammo_effect_NO_EMBED( "NO_EMBED" );
static const ammo_effect_str_id ammo_effect_NO_ITEM_DAMAGE( "NO_ITEM_DAMAGE" );
static const ammo_effect_str_id ammo_effect_SHATTER_SELF( "SHATTER_SELF" );
static const ammo_effect_str_id ammo_effect_TANGLE( "TANGLE" );
static const ammo_effect_str_id ammo_effect_WIDE( "WIDE" );
static const bionic_id fcl_bio_railgun( "fcl_bio_railgun" );
static const character_modifier_id character_modifier_limb_str_mod( "limb_str_mod" );
static const character_modifier_id
character_modifier_melee_thrown_move_balance_mod( "melee_thrown_move_balance_mod" );
static const character_modifier_id
character_modifier_melee_thrown_move_lift_mod( "melee_thrown_move_lift_mod" );
static const character_modifier_id character_modifier_thrown_dex_mod( "thrown_dex_mod" );
static const damage_type_id damage_bash( "bash" );
static const damage_type_id damage_cut( "cut" );
static const efftype_id effect_downed( "downed" );
static const flag_id json_flag_CANNOT_MOVE( "CANNOT_MOVE" );
static const material_id material_glass( "glass" );
static const proficiency_id proficiency_prof_bow_basic( "prof_bow_basic" );
static const proficiency_id proficiency_prof_bow_expert( "prof_bow_expert" );
static const proficiency_id proficiency_prof_bow_master( "prof_bow_master" );
static const skill_id skill_archery( "archery" );
static const skill_id skill_swimming( "swimming" );
static const skill_id skill_throw( "throw" );

using ccb::internal::combat_split::do_aim;

static float railgun_throw_multiplier( const Character &character, float base,
                                       float throw_correction_data::*multiplier )
{
    float result = base;
    const item_location wielded = character.get_wielded_item();
    if( !wielded ) {
        return result;
    }
    const bool has_railgun_throw_multiplier = flag_RAILGUN_THROW_MULTIPLIER.is_valid();
    if( has_railgun_throw_multiplier &&
        wielded->has_flag( flag_RAILGUN_THROW_MULTIPLIER ) &&
        wielded->type->throw_correction ) {
        result *= wielded->type->throw_correction.value().*multiplier;
    }
    if( wielded->is_gun() ) {
        for( const item *mod : ccb::domains::items::gunmods( *(wielded) ) ) {
            if( has_railgun_throw_multiplier &&
                mod->has_flag( flag_RAILGUN_THROW_MULTIPLIER ) &&
                mod->type->gunmod->throw_correction ) {
                result *= mod->type->gunmod->throw_correction.value().*multiplier;
            }
        }
    }
    return result;
}

int throw_cost( const Character &c, const item &to_throw )
{
    // Very similar to player::attack_speed
    // TODO: Extract into a function?
    // Differences:
    // Dex is more (2x) important for throwing speed
    // At 10 skill, the cost is down to 0.75%, not 0.66%
    const int base_move_cost = ccb::domains::items::attack_time( to_throw,  c ) / 2;
    // Throw leverage multiplier: scale the weight-based portion of attack_time
    const bool do_railgun = ccb::domains::character::is_fcl_railgun_throw( c,  to_throw );
    const float weight_mult = do_railgun ? 1.0f : ccb::domains::character::throw_weight_multiplier( c,  to_throw );
    const int weight_adjust = static_cast<int>( to_throw.weight() * ( weight_mult - 1.0f ) /
        60_gram / to_throw.count() / 2 );
    const int effective_base_cost = base_move_cost + weight_adjust;
    const float throw_skill = std::min( static_cast<float>( MAX_SKILL ),
                                        c.get_skill_level( skill_throw ) );
    ///\EFFECT_THROW increases throwing speed
    const int skill_cost = static_cast<int>( ( effective_base_cost * ( 20 - throw_skill ) / 20 ) );
    const float stamina_ratio = static_cast<float>( c.get_stamina() ) / c.get_stamina_max();
    const float stamina_penalty = 1.0 + std::max( ( 0.25f - stamina_ratio ) * 4.0f, 0.0f );

    int move_cost = effective_base_cost;
    move_cost *= ccb::domains::character::get_modifier( c,  character_modifier_melee_thrown_move_lift_mod );
    move_cost *= ccb::domains::character::get_modifier( c,  character_modifier_melee_thrown_move_balance_mod );
    // Stamina penalty only affects base/2 and encumbrance parts of the cost
    move_cost *= stamina_penalty;
    move_cost += skill_cost;
    move_cost -= c.get_dex();
    move_cost = c.enchantment_cache->modify_value( enchant_vals::mod::ATTACK_SPEED, move_cost );
    move_cost = static_cast<int>( std::round( move_cost *
        ( do_railgun ? 1.0f : ccb::domains::character::throw_speed_multiplier( c,  to_throw ) ) ) );

    return std::max( 25, move_cost );
}

static double calculate_aim_cap_without_target( const Character &you,
        const tripoint_bub_ms &target )
{
    const int range = rl_dist( you.pos_bub(), target );
    // Get angle of triangle that spans the target square.
    const double angle = 2 * atan2( 0.5, range );
    // Convert from radians to arcmin.
    return 60 * 180 * angle / M_PI;
}

// Handle capping aim level when the player cannot see the target tile or there is nothing to aim at.
double calculate_aim_cap( const Character &you, const tripoint_bub_ms &target )
{
    const map &here = you.active_map();

    const Creature *victim = ( you.world() != nullptr && you.world()->creatures() != nullptr ) ?
                             you.world()->creatures()->creature_at( target, true ) : nullptr;
    // nothing here, nothing to aim
    if( victim == nullptr ) {
        return calculate_aim_cap_without_target( you, target );
    }

    const_dialogue d( get_const_talker_for( you ), get_const_talker_for( *victim ) );
    enchant_cache::special_vision sees_with_special = you.enchantment_cache->get_vision( d );

    // you do not see it, but your sense it in other ways
    if( !you.sees( here,  *victim ) && !sees_with_special.is_empty() ) {
        if( sees_with_special.precise ) {
            // your senses are precise enough to aim it with no issues
            return 0.0;
        } else {
            // not as good as seeing it clearly, but still enough to pre-aim
            return calculate_aim_cap_without_target( you, target ) / 3;
        }
    }
    // it is utterly difficult to test this code while 78091 exists; if resolved, check this code once again
    return 0.0;
}

double calc_steadiness( const Character &you, const item &weapon, const tripoint_bub_ms &pos,
                        double predicted_recoil )
{
    const double min_recoil = calculate_aim_cap( you, pos );
    const double effective_recoil = ccb::domains::character::most_accurate_aiming_method_limit( you,  weapon );
    const double min_dispersion = std::max( min_recoil, effective_recoil );
    const double steadiness_range = MAX_RECOIL - min_dispersion;
    // This is a relative measure of how steady the player's aim is,
    // 0 is the best the player can do.
    const double steady_score = std::max( 0.0, predicted_recoil - min_dispersion );
    // Fairly arbitrary cap on steadiness...
    return 1.0 - ( steady_score / steadiness_range );
}

int ccb::domains::character::throw_dispersion_per_dodge( const Character &char_self,  bool /* add_encumbrance */ )
{
    // +200 per dodge point at 0 dexterity
    // +100 at 8, +80 at 12, +66.6 at 16, +57 at 20, +50 at 24
    // Each 10 encumbrance on either hand is like -1 dex (can bring penalty to +400 per dodge)
    ///\EFFECT_DEX increases throwing accuracy against targets with good dodge stat
    float effective_dex = 2 + char_self.get_dex() / 4.0f;
    effective_dex *= ccb::domains::character::get_modifier( char_self,  character_modifier_thrown_dex_mod );
    return static_cast<int>( 100.0f / std::max( 1.0f, effective_dex ) );
}

// Perfect situation gives us 1000 dispersion at lvl 0
// This goes down linearly to 250  dispersion at lvl 10
int ccb::domains::character::throwing_dispersion( const Character &char_self,  const item &to_throw, Creature *critter,
                                    bool is_blind_throw )
{
    const bool do_railgun = ccb::domains::character::is_fcl_railgun_throw( char_self,  to_throw );
    units::mass weight = to_throw.weight() *
                         ( do_railgun ? 1.0f : ccb::domains::character::throw_weight_multiplier( char_self,  to_throw ) );
    units::volume volume = to_throw.volume();
    if( to_throw.count_by_charges() && to_throw.charges > 1 ) {
        weight /= to_throw.charges;
        volume /= to_throw.charges;
    }

    int throw_difficulty = 1000;
    // 1000 penalty for every liter after the first
    // TODO: Except javelin type items
    throw_difficulty += std::max<int>( 0, units::to_milliliter( volume - 1_liter ) );
    // 1 penalty for gram above str*100 grams (at 0 skill)
    ///\ARM_STR decreases throwing dispersion when throwing heavy objects
    const int weight_in_gram = units::to_gram( weight );
    throw_difficulty += std::max( 0, weight_in_gram - ccb::domains::character::get_arm_str( char_self ) * 100 );

    // Dispersion from difficult throws goes from 100% at lvl 0 to 25% at lvl 10
    ///\EFFECT_THROW increases throwing accuracy
    const float throw_skill = std::min( static_cast<float>( MAX_SKILL ),
                                        char_self.get_skill_level( skill_throw ) );
    int dispersion = 10 * throw_difficulty / ( 8 * throw_skill + 4 );
    // If the target is a creature, it moves around and ruins aim
    // TODO: Inform projectile functions if the attacker actually aims for the critter or just the tile
    if( critter != nullptr ) {
        // It's easier to dodge at close range (thrower needs to adjust more)
        // Dodge x10 at point blank, x5 at 1 dist, then flat
        float effective_dodge = critter->get_dodge() * std::max( 1, 10 - 5 * rl_dist( char_self.pos_bub(),
            critter->pos_bub() ) );
        dispersion += ccb::domains::character::throw_dispersion_per_dodge( char_self,  true ) * effective_dodge;
    }
    // 1 perception per 1 eye encumbrance
    ///\EFFECT_PER decreases throwing accuracy penalty from eye encumbrance
    dispersion += std::max( 0, ( ccb::domains::character::encumb( char_self,  bodypart_id( "eyes" ) ) - char_self.get_per() ) * 10 );

    // If throwing blind, we're assuming they mechanically can't achieve the
    // accuracy of a normal throw.
    if( is_blind_throw ) {
        dispersion *= 4;
    }

    const float dispersion_multiplier = do_railgun ?
                                        railgun_throw_multiplier( char_self, 0.5f,
                                            &throw_correction_data::dispersion_multiplier ) :
                                        ccb::domains::character::throw_dispersion_multiplier( char_self,  to_throw );
    dispersion = static_cast<int>( std::round( dispersion * dispersion_multiplier ) );

    return std::max( 0, dispersion );
}

static std::optional<int> character_throw_assist( const Character &guy )
{
    std::optional<int> throw_assist = std::nullopt;
    if( guy.is_mounted() ) {
        auto *mons = guy.body_state().mounted_creature.get();
        if( mons->mech_str_addition() != 0 ) {
            throw_assist = mons->mech_str_addition();
            mons->use_mech_power( 3_kJ );
        }
    }
    return throw_assist;
}

static float throwing_skill_adjusted( const Character &guy )
{
    float skill_level = std::min( static_cast<float>( MAX_SKILL ), guy.get_skill_level( skill_throw ) );
    // if you are lying on the floor, you can't really throw that well
    if( guy.has_effect( effect_downed ) ) {
        skill_level = std::max( 0.0f, skill_level - 5 );
    }
    return skill_level;
}

// Weight-based thrown bash damage, scaled by throwing skill and dexterity so that
// light items can approach the strength-based cap when the thrower is skilled.
static double thrown_item_weight_damage( const Character &thrower, const item &thrown )
{
    const bool do_railgun = ccb::domains::character::is_fcl_railgun_throw( thrower,  thrown );
    const float weight_mult = do_railgun ? railgun_throw_multiplier( thrower, 1.8f,
        &throw_correction_data::weight_multiplier ) :
                              ccb::domains::character::throw_weight_multiplier( thrower,  thrown, true );
    const float weight_dmg = thrown.weight() * weight_mult / 100.0_gram;
    const float skill = throwing_skill_adjusted( thrower );
    const int dex = thrower.get_dex();

    // Base 1.0; high skill and dexterity let the thrower get more damage out of
    // light items without changing the low-stat balance.
    float velocity_factor = 1.0f
                            + 0.5f * ( skill / static_cast<float>( MAX_SKILL ) )
                            + 0.03f * std::max( 0, dex - 8 );

    // When using bionic railgun, it is not considered a normal throw; a special algorithm is employed.
    if( do_railgun ) {
        velocity_factor += std::max( ( thrower.get_int() / 10.0 ), 1.0 );
    }

    const double scaled_weight_dmg = weight_dmg * velocity_factor;
    // Half of the effective-weight bonus raises the strength-based damage cap.
    const double cap = ccb::domains::character::thrown_item_adjusted_damage( thrower,  thrown ) *
                       ( 1.0f + 0.5f * std::max( 0.0f, weight_mult - 1.0f ) );
    double thrown_dmg = std::min( scaled_weight_dmg, cap );

    // RANGED_DAMAGE enchantment can used at railgun throwing
    if( do_railgun ) {
        int ench_range_dmg = thrower.enchantment_cache->get_value_add( enchant_vals::mod::RANGED_DAMAGE );
        double ench_range_dmg_mult = 1.0 + thrower.enchantment_cache->get_value_multiply(
                                         enchant_vals::mod::RANGED_DAMAGE );
        thrown_dmg += ench_range_dmg;
        thrown_dmg *= ench_range_dmg_mult;
        thrown_dmg += 12;
    }

    return thrown_dmg;
}

int ccb::domains::character::thrown_item_adjusted_damage( const Character &char_self,  const item &thrown )
{
    const std::optional<int> throw_assist = character_throw_assist( char_self );
    const bool do_railgun = ccb::domains::character::is_fcl_railgun_throw( char_self,  thrown );

    // The damage dealt due to item's weight, player's strength, and skill level
    // Up to str/2 or weight/100g (lower), so 10 str is 5 damage before multipliers
    // Railgun uses intelligence and base kinetic energy boosts as a form of power
    // to simulate a character's ability to operate and calculate with high-tech equipment.
    ///\ARM_STR increases throwing damage
    double modifier = std::max( 0.85f, ccb::domains::character::get_modifier( char_self,  character_modifier_limb_str_mod ) );
    double stats_mod = do_railgun ? ( 10 + ( char_self.get_int() * modifier ) / 2.0 ) : ( ccb::domains::character::get_arm_str( char_self ) / 2.0 );
    stats_mod = throw_assist ? *throw_assist / 2.0 : stats_mod;
    // modify strength impact based on skill level, clamped to [0.15 - 1]
    // mod = mod * [ ( ( skill / max_skill ) * 0.85 ) + 0.15 ]
    stats_mod *= ( std::min( static_cast<float>( MAX_SKILL ),
                             char_self.get_skill_level( skill_throw ) ) /
                   static_cast<double>( MAX_SKILL ) ) * 0.85 + 0.15;
    return stats_mod;
}

projectile ccb::domains::character::thrown_item_projectile( const Character &char_self,  const item &thrown )
{
    // We'll be constructing a projectile
    projectile proj;
    proj.impact = ccb::domains::items::base_damage_thrown( thrown );
    proj.speed = 10 + round( throwing_skill_adjusted( char_self ) );
    return proj;
}

int ccb::domains::character::thrown_item_total_damage_raw( const Character &char_self,  const item &thrown )
{
    projectile proj = ccb::domains::character::thrown_item_projectile( char_self,  thrown );
    proj.impact.add_damage( damage_bash, thrown_item_weight_damage( char_self, thrown ) );
    const int glass_portion = thrown.made_of( material_glass );
    const float glass_fraction = glass_portion / static_cast<float>( thrown.type->mat_portion_total );
    const units::volume volume = thrown.volume() * glass_fraction;
    // Item will shatter upon landing, destroying the item, dealing damage, and making noise
    if( !thrown.active && glass_portion &&
        ccb::sim::random::range( char_self.world(),  0,
                                 units::to_milliliter( 2_liter - volume ) ) < ccb::domains::character::get_arm_str(
            char_self ) * 100 ) {
        proj.impact.add_damage( damage_cut, units::to_milliliter( volume ) / 500.0f );
    }
    // Some minor (skill/2) armor piercing for skillful throws
    // Not as much as in melee, though
    const float skill_level = throwing_skill_adjusted( char_self );
    for( damage_unit &du : proj.impact.damage_units ) {
        du.res_pen += skill_level / 2.0f;
    }

    float total_damage = 0.0f;
    for( damage_unit &du : proj.impact.damage_units ) {
        total_damage += du.amount * du.damage_multiplier;
    }
    const float throw_damage_mult = ccb::domains::character::is_fcl_railgun_throw( char_self,  thrown ) ?
                                    railgun_throw_multiplier( char_self, 3.5f,
                                        &throw_correction_data::damage_multiplier ) :
                                    ccb::domains::character::throw_damage_multiplier( char_self,  thrown );
    return std::round( total_damage * throw_damage_mult );
}

static void configure_thrown_projectile( Character &thrower, const enchant_cache &ench_cache,
        item &thrown, const units::volume volume, const units::mass weight,
        const float skill_level, const bool do_railgun, projectile &proj )
{
    damage_instance &impact = proj.impact;
    std::set<ammo_effect_str_id> &proj_effects = proj.proj_effects;

    // Throwing skill and high dexterity/perception improve the critical hit multiplier.
    proj.critical_multiplier += 0.15f * thrower.get_skill_level( skill_throw );
    const int dex = thrower.get_dex();
    const int per = thrower.get_per();
    if( dex > 8 && per > 8 ) {
        proj.critical_multiplier += 0.06f * ( std::min( dex, per ) - 8 );
    }
    if( do_railgun && thrower.get_int() > 8 ) {
        proj.critical_multiplier += 0.06f * std::max( 0, std::min( thrower.get_int() / 2,
                                    thrower.get_int() - 8 ) );
    }

    impact.add_damage( damage_bash, thrown_item_weight_damage( thrower, thrown ) );
    impact.add_damage( damage_bash, ench_cache.get_value_add( enchant_vals::mod::THROW_DAMAGE ) );
    impact.mult_damage( 1 + ench_cache.get_value_multiply( enchant_vals::mod::THROW_DAMAGE ) );
    if( thrown.has_flag( flag_ACT_ON_RANGED_HIT ) ) {
        proj_effects.insert( ammo_effect_ACT_ON_RANGED_HIT );
        thrown.active = true;
    }

    const int glass_portion = thrown.made_of( material_glass );
    const float glass_fraction = glass_portion / static_cast<float>( thrown.type->mat_portion_total );
    const units::volume glass_vol = volume * glass_fraction;
    const bool shatter = !thrown.active && glass_portion &&
                         ccb::sim::random::range( thrower.world(),  0, units::to_milliliter( 2_liter - glass_vol ) ) <
                         ccb::domains::character::get_arm_str( thrower ) * 100;

    const bool burst = ccb::domains::items::has_property( thrown, "burst_when_filled" ) &&
                       thrown.is_container() &&
                       ccb::domains::items::get_property_int64_t( thrown, "burst_when_filled" ) <=
                       static_cast<double>( ccb::domains::items::get_contents_volume( thrown,
                                            item_pocket::ok_all_containers ).value() ) /
                       ccb::domains::items::get_volume_capacity( thrown,
                               item_pocket::ok_all_containers ).value() * 100;

    if( weight > 500_gram ) {
        proj_effects.insert( ammo_effect_HEAVY_HIT );
    }
    proj_effects.insert( ammo_effect_NO_ITEM_DAMAGE );
    if( thrown.active ) {
        proj_effects.insert( ammo_effect_NO_EMBED );
    }
    if( do_railgun ) {
        proj_effects.insert( ammo_effect_LIGHTNING );
        ccb::domains::character::mod_power_level( thrower, -fcl_bio_railgun->power_trigger );
    }
    if( volume > 500_ml ) {
        proj_effects.insert( ammo_effect_WIDE );
    }
    if( shatter ) {
        impact.add_damage( damage_cut, units::to_milliliter( volume ) / 500.0f );
        proj_effects.insert( ammo_effect_SHATTER_SELF );
    }
    if( burst ) {
        proj_effects.insert( ammo_effect_BURST );
    }
    for( damage_unit &du : impact.damage_units ) {
        du.res_pen += skill_level / 2.0f;
    }
    if( thrown.has_flag( flag_TANGLE ) ) {
        proj_effects.insert( ammo_effect_TANGLE );
    }

    impact.mult_damage( do_railgun ? railgun_throw_multiplier( thrower, 3.5f,
                        &throw_correction_data::damage_multiplier ) :
                        ccb::domains::character::throw_damage_multiplier( thrower, thrown ) );
}

static void award_throw_practice( Character &thrower, Creature *critter,
                                  const dealt_projectile_attack &dealt_attack,
                                  const float final_xp_mult )
{
    const double missed_by = dealt_attack.missed_by;
    const bool valid_target = critter && dealt_attack.last_hit_critter != nullptr &&
                              !critter->has_flag( mon_flag_IMMOBILE ) &&
                              !critter->has_flag( json_flag_CANNOT_MOVE );
    if( valid_target && dealt_attack.headshot ) {
        thrower.practice( skill_throw, final_xp_mult, MAX_SKILL );
    if( thrower.world() != nullptr && thrower.world()->events() != nullptr ) {
        thrower.world()->events()->send<event_type::character_gets_headshot>( thrower.getID() );
    }
    } else if( valid_target && missed_by > 0.0f ) {
        thrower.practice( skill_throw, final_xp_mult / ( 1.0f + missed_by ), MAX_SKILL );
    } else {
        // Pure grindy practice - cap gain at lvl 2
        thrower.practice( skill_throw, 5, 2 );
    }
}

dealt_projectile_attack Character::throw_item( const tripoint_bub_ms &target, const item &to_throw,
        const std::optional<tripoint_bub_ms> &blind_throw_from_pos )
{
    // Copy the item, we may alter it before throwing
    item thrown = to_throw;
    thrown.set_var( "last_act_by_char_id", getID().get_value() );

    const int move_cost = throw_cost( *this, to_throw );
    mod_moves( -move_cost );

    const int throwing_skill = round( get_skill_level( skill_throw ) );
    const units::volume volume = to_throw.volume();
    const units::mass weight = to_throw.weight();
    const std::optional<int> throw_assist = character_throw_assist( *this );
    const bool fcl_railgun_throw = ccb::domains::character::is_fcl_railgun_throw( *this, thrown );

    if( !throw_assist ) {
        const int stamina_cost = ccb::domains::character::get_standard_stamina_cost( *this, &thrown );
        mod_stamina( static_cast<int>( std::round(
                                           ( stamina_cost + throwing_skill ) *
                                           ( fcl_railgun_throw ? 1.0f :
                                             ccb::domains::character::throw_stamina_multiplier( *this, thrown ) ) ) ) );
    }

    const float skill_level = throwing_skill_adjusted( *this );
    add_msg_debug( debugmode::DF_RANGED, "Adjusted throw skill %g", skill_level );
    projectile proj = ccb::domains::character::thrown_item_projectile( *this, thrown );
    configure_thrown_projectile( *this, *enchantment_cache, thrown, volume, weight, skill_level,
                                 fcl_railgun_throw, proj );

    Creature *critter = ( world() != nullptr && world()->creatures() != nullptr ) ?
                        world()->creatures()->creature_at( target, true ) : nullptr;
    const dispersion_sources dispersion( ccb::domains::character::throwing_dispersion( *this, thrown,
            critter,
            blind_throw_from_pos.has_value() ) );
    const itype *thrown_type = thrown.type;

    proj.set_drop( std::move( thrown ) );
    if( thrown_type->has_flag( flag_CUSTOM_EXPLOSION ) ) {
        proj.set_custom_explosion( thrown_type->explosion );
    }

    const tripoint_bub_ms throw_from = blind_throw_from_pos ? *blind_throw_from_pos : pos_bub();
    const float range = rl_dist( throw_from, target );
    proj.range = range;
    const float skill_lvl = get_skill_level( skill_throw );
    const float range_factor = std::min<float>( range, skill_lvl + 3 );
    const float damage_factor = 5.0f * std::sqrt( proj.impact.total_damage() / 5.0f );
    const float final_xp_mult = range_factor * damage_factor;

    const itype_id to_throw_id = to_throw.type->get_id();
    weakpoint_attack wp_attack;
    wp_attack.weapon = &to_throw;
    wp_attack.is_thrown = true;
    dealt_projectile_attack dealt_attack;
    map *const here = world() != nullptr && world()->active_map_context() != nullptr ?
                      &world()->current_map() : nullptr;
    projectile_attack( dealt_attack, proj, here, throw_from, target, dispersion,
                       this, nullptr, wp_attack );
    for( std::pair<Creature *const, std::pair<int, int>> &hit_entry : dealt_attack.targets_hit ) {
        if( hit_entry.second.first == 0 ) {
            continue;
        }
        send_ranged_attack_event( *this, *hit_entry.first, itype_id::NULL_ID(),
                                  to_throw_id, true );
    }
    award_throw_practice( *this, critter, dealt_attack, final_xp_mult );

    mind_.last_target_pos = std::nullopt;
    body_state_.recoil = MAX_RECOIL;

    ccb::sim::scripting::domain_script_port( world() ).dispatch_native_hook(
    "on_throw", {
        { "character", static_cast<const Character *>( this ) },
        { "item", static_cast<const item *>( &to_throw ) },
        {
            "target", ccb::sim::scripting::DomainCallbackPoint {
                "bub_ms", tripoint_rel_ms( target.x(), target.y(), target.z() )
            }
        },
        {
            "origin", ccb::sim::scripting::DomainCallbackPoint {
                "bub_ms", tripoint_rel_ms( throw_from.x(), throw_from.y(), throw_from.z() )
            }
        }
    } );

    return dealt_attack;
}

void practice_archery_proficiency( Character &p, const item &relevant )
{
    // Do nothing, we are not doing archery
    if( ccb::domains::items::gun_skill( relevant ) != skill_archery ) {
        return;
    }

    // We are already a master, practice has no effect
    if( p.has_proficiency( proficiency_prof_bow_master ) ) {
        return;
    }

    // Only train archery in multiples of 100 moves (or 1 turn) for performance, focus, and simplifying calculations
    p.archery_aim_counter++;
    if( p.archery_aim_counter > 100 ) {
        // Reset our counter
        p.archery_aim_counter = 0;

        // Intended to train prof_bow_basic from 0 to 100% in ~200 arrows in 5 hours from max aim, or 90s/arrow.
        // Additionally, a shortbow is used as the basis for number of moves per max aim shot at ~250 moves.
        // 90s/arrow / 2.5turns/arrow = 36s/turn. It is important to note, this is 200 arrows pre-focus.
        time_duration prof_exp = 36_seconds;

        // We don't know how to handle a bow yet
        if( !p.has_proficiency( proficiency_prof_bow_basic ) ) {
            p.practice_proficiency( proficiency_prof_bow_basic, prof_exp );
            return;
        }
        // We know how to handle a bow, but we are not an expert yet
        else if( !p.has_proficiency( proficiency_prof_bow_expert ) ) {
            p.practice_proficiency( proficiency_prof_bow_expert, prof_exp );
            return;
        }
        // We are an expert, lets practice to become a master
        else {
            p.practice_proficiency( proficiency_prof_bow_master, prof_exp );
            return;
        }
    }
}

// Apply stamina cost to archery which decreases due to proficiency
static void mod_stamina_archery( Character &you, const item &relevant )
{
    // Set activity level to 10 * str_ratio, with 10 being max (EXTRA_EXERCISE)
    // This ratio should never be below 0 and above 1
    const float str_ratio = static_cast<float>( ccb::domains::items::get_min_str( relevant, you ) ) / you.get_str();
    ccb::domains::character::set_activity_level( you,  10 * str_ratio );

    // Calculate stamina drain based on archery, athletics skill, and effective bow strength ratio
    const float archery_skill = you.get_skill_level( skill_archery );
    const float athletics_skill = you.get_skill_level( skill_swimming );
    const float skill_modifier = ( 2.0f * archery_skill + athletics_skill ) / 3.0f;
    const int stamina_cost = pow( 10.0f * str_ratio + 10 - skill_modifier, 2 );

    you.mod_stamina( -stamina_cost );
    add_msg_debug( debugmode::DF_RANGED,
                   "-%i stamina: %.1f str ratio, %.1f skill mod",
                   stamina_cost, str_ratio, skill_modifier );
}


namespace ccb::internal::combat_split
{
void do_aim( Character &you, const item &relevant, const Target_attributes &target,
             const double min_recoil )
{
    const aim_mods_cache aim_cache = ccb::domains::character::gen_aim_mods_cache( you,  relevant );
    const double aim_amount = ccb::domains::character::aim_per_move( you,  relevant, you.body_state().recoil, target, aim_cache );
    if( aim_amount > 0 && you.body_state().recoil > min_recoil ) {
        // Increase aim at the cost of moves
        you.mod_moves( -1 );
        you.body_state().recoil = std::max( min_recoil, you.body_state().recoil - aim_amount );

        // Train archery proficiencies if we are doing archery
        if( ccb::domains::items::gun_skill( relevant ) == skill_archery ) {
            practice_archery_proficiency( you, relevant );

            // Only drain stamina on initial draw
            if( you.get_moves() == 1 ) {
                mod_stamina_archery( you, relevant );
            }
        }
    } else {
        // If aim is already maxed, we're just waiting, so pass the turn.
        you.set_moves( 0 );
    }
}
} // namespace ccb::internal::combat_split

void aim_gun_for_moves( Character &you, const item &weapon,
                        const tripoint_bub_ms &target_pos, int moves )
{
    const Target_attributes target( you.world(), you.pos_bub(), target_pos );
    const double minimum = calculate_aim_cap( you, target_pos );
    for( int i = 0; i < moves; ++i ) {
        do_aim( you, weapon, target, minimum );
    }
}

