#include "domains/character/character_internal.h"
#include "activities/activity_tracker.h"
#include "domains/character/body_part_set.h"
#include "domains/character/bodypart.h"
#include "domains/character/character_id.h"
#include "domains/systems/compatibility.h"
#include "domains/crafting/craft_command.h"
#include "domains/creatures/creature.h"
#include "domains/combat/damage.h"
#include "domains/systems/flat_set.h"
#include "domains/systems/global_vars.h"
#include "domains/movement/grab.h"
#include "domains/items/item_source.h"
#include "domains/combat/kill_statistics.h"
#include "domains/systems/memory_fast.h"
#include "domains/character/pimpl.h"
#include "activities/player_activity.h"
#include "domains/items/pocket_type.h"
#include "domains/map/point.h"
#include "domains/combat/ranged.h"
#include "domains/systems/safe_reference.h"
#include "domains/character/sleep.h"
#include "domains/character/subbodypart.h"
#include "activities/tool_activity_target.h"
#include "domains/systems/type_id.h"
#include "domains/items/visitable.h"
#include "domains/systems/weighted_list.h"

#include "domains/character/character_action_guard.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iterator>
#include <memory>
#include <numeric>
#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_actor.h"
#include "activities/activity_actor_definitions.h"
#include "domains/character/addiction.h"
#include "domains/character/anatomy.h"
#include "domains/character/avatar_action.h"
#include "domains/character/bionics.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/cached_options.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_martial_arts.h"
#include "domains/worldgen/city.h"
#include "domains/systems/clone_ptr.h"
#include "domains/systems/color.h"
#include "domains/combat/combat_training.h"
#include "domains/systems/coordinates.h"
#include "domains/crafting/craft_reservation.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/map/current_map.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/npc/faction.h"
#include "domains/items/fault.h"
#include "domains/map/field.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/item_pocket.h"
#include "domains/items/item_reload.h"
#include "domains/items/item_repair.h"
#include "domains/items/item_stack.h"
#include "domains/items/itype.h"
#include "domains/iuse/iuse_actor.h"
#include "domains/map/line.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/map/map_scale_constants.h"
#include "domains/map/map_selector.h"
#include "domains/map/mapdata.h"
#include "domains/character/martialarts.h"
#include "domains/systems/math_defines.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/memorial_logger.h"
#include "domains/systems/messages.h"
#include "domains/creatures/monster.h"
#include "domains/character/morale.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overlay_ordering.h"
#include "domains/worldgen/overmap_types.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/map/pathfinding.h"
#include "domains/systems/profession.h"
#include "domains/character/proficiency.h"
#include "domains/crafting/recipe_dictionary.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/ret_val.h"
#include "domains/creatures/riding_config.h"
#include "domains/systems/rng.h"
#include "domains/creatures/scent_map.h"
#include "sim/world/world_runtime.h"
#include "domains/character/skill.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/map/submap.h"  // IWYU pragma: keep
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/map/trap.h"
#include "domains/systems/units.h"
#include "domains/systems/value_ptr.h"
#include "domains/vehicles/veh_type.h"
#include "domains/vehicles/vehicle_selector.h"
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/game/worldfactory.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/items/item_firearm_ops.h"


static const bionic_id fcl_bio_railgun( "fcl_bio_railgun" );
static const character_modifier_id character_modifier_aim_speed_dex_mod( "aim_speed_dex_mod" );
static const character_modifier_id character_modifier_aim_speed_mod( "aim_speed_mod" );
static const character_modifier_id character_modifier_aim_speed_skill_mod( "aim_speed_skill_mod" );
static const character_modifier_id
character_modifier_ranged_dispersion_vision_mod( "ranged_dispersion_vision_mod" );
static const limb_score_id limb_score_manip( "manip" );
static const limb_score_id limb_score_vision( "vision" );
static const material_id material_budget_steel( "budget_steel" );
static const material_id material_budget_steel_chain( "budget_steel_chain" );
static const material_id material_ch_steel( "ch_steel" );
static const material_id material_ch_steel_chain( "ch_steel_chain" );
static const material_id material_copper_nickel( "copper_nickel" );
static const material_id material_hc_steel( "hc_steel" );
static const material_id material_hc_steel_chain( "hc_steel_chain" );
static const material_id material_iron( "iron" );
static const material_id material_lc_steel( "lc_steel" );
static const material_id material_lc_steel_chain( "lc_steel_chain" );
static const material_id material_mc_steel( "mc_steel" );
static const material_id material_mc_steel_chain( "mc_steel_chain" );
static const material_id material_qt_steel( "qt_steel" );
static const material_id material_qt_steel_chain( "qt_steel_chain" );
static const material_id material_steel( "steel" );
static const mod_id MOD_INFORMATION_catalegacy_future( "catalegacy_future" );
static const skill_id skill_archery( "archery" );
static const skill_id skill_pistol( "pistol" );
static const skill_id skill_throw( "throw" );
static const std::set<material_id> ferric = { material_iron, material_steel, material_budget_steel, material_ch_steel, material_hc_steel, material_lc_steel, material_mc_steel, material_qt_steel, material_budget_steel_chain, material_ch_steel_chain, material_hc_steel_chain, material_lc_steel_chain, material_mc_steel_chain, material_qt_steel_chain, material_copper_nickel };

static bool fcl_mod_is_active( const Character &who )
{
    ccb::sim::WorldRuntime *rt = who.world();
    WORLD *cur = rt != nullptr ? rt->current_world() : nullptr;
    return cur != nullptr &&
           std::find( cur->active_mod_order.begin(),
                      cur->active_mod_order.end(),
                      MOD_INFORMATION_catalegacy_future ) !=
           cur->active_mod_order.end();
}


int ccb::domains::character::effective_dispersion( const Character &char_self,  int dispersion, bool zoom )
{
    return ccb::domains::character::get_character_parallax( char_self,  zoom ) + dispersion;
}

double ccb::domains::character::dispersion_variance( const Character &char_self )
{
    double ability = static_cast<double>( char_self.get_per() ) *
                     ( ( char_self.get_limb_score( limb_score_manip ) +
                         char_self.get_limb_score( limb_score_vision ) ) / 2.0 );
    ability = std::clamp( ability, 0.01, 20.0 );
    double low;
    if( ability <= 10.0 ) {
        low = -20.0 + ability;
    } else {
        low = -10.0 + ( ability - 10.0 ) * 0.5;
    }
    const double high = 5.0 + 5 * std::log( 1.0 + 0.1 * ability );
    const double variance = rng_float( char_self.world(),  low, high );
    add_msg_debug( debugmode::DF_RANGED, "Semi-random variance adds %1f dispersion.", variance );
    return variance;
}

int ccb::domains::character::get_character_parallax( const Character &char_self,  bool zoom )
{
    /** @EFFECT_PER penalizes sight dispersion when low. */
    int character_parallax = zoom ? static_cast<int>( ccb::domains::character::ranged_per_mod( char_self ) * 0.25 ) : ccb::domains::character::ranged_per_mod( char_self );
    character_parallax += ccb::domains::character::get_modifier( char_self,  character_modifier_ranged_dispersion_vision_mod );

    return std::max( static_cast<int>( std::round( character_parallax ) ), 0 );
}

static double modified_sight_speed( double aim_speed_modifier, double effective_sight_dispersion,
                                    double recoil )
{
    if( recoil <= effective_sight_dispersion ) {
        return 0;
    }
    // When recoil tends to effective_sight_dispersion, the aiming speed bonus will tend to 0
    // When recoil > 3 * effective_sight_dispersion + 1, attenuation_factor = 1
    // use 3 * effective_sight_dispersion + 1 instead of 3 * effective_sight_dispersion to avoid min=max
    if( effective_sight_dispersion < 0 ) {
        return 0;
    }
    double attenuation_factor = 1 - logarithmic_range( effective_sight_dispersion,
        3 * effective_sight_dispersion + 1, recoil );

    return ( 10.0 + aim_speed_modifier ) * attenuation_factor;
}

int ccb::domains::character::point_shooting_limit( const Character &char_self,  const item &gun )
{
    // This value is not affected by PER, because the accuracy of aim shooting depends more on muscle memory and skill
    skill_id gun_skill = ccb::domains::items::gun_skill( gun );
    if( gun_skill == skill_archery ) {
        return 30 + 220 / ( 1 + std::min( char_self.get_skill_level( gun_skill ), static_cast<float>( MAX_SKILL ) ) );
    } else {
        return 200 - 10 * std::min( char_self.get_skill_level( gun_skill ), static_cast<float>( MAX_SKILL ) );
    }
}

aim_mods_cache ccb::domains::character::gen_aim_mods_cache( const Character &char_self,  const item &gun )
{
    parallax_cache parallaxes{ ccb::domains::character::get_character_parallax( char_self,  true ), ccb::domains::character::get_character_parallax( char_self,  false ) };
    return { ccb::domains::character::get_modifier( char_self,  character_modifier_aim_speed_skill_mod, ccb::domains::items::gun_skill( gun ) ), ccb::domains::character::get_modifier( char_self,  character_modifier_aim_speed_dex_mod ), ccb::domains::character::get_modifier( char_self,  character_modifier_aim_speed_mod ), ccb::domains::character::most_accurate_aiming_method_limit( char_self,  gun ), ccb::domains::character::aim_factor_from_volume( char_self,  gun ), ccb::domains::character::aim_factor_from_length( char_self,  gun ), parallaxes };
}

double ccb::domains::character::fastest_aiming_method_speed( const Character &char_self,  const item &gun, double recoil,
        const Target_attributes &target_attributes,
        const parallax_cache &parallaxes )
{
    // Get fastest aiming method that can be used to improve aim further below @ref recoil.

    skill_id gun_skill = ccb::domains::items::gun_skill( gun );
    // aim with instinct (point shooting)

    // When it is a negative number, the effect of reducing the aiming speed is very significant.
    // When it is a positive number, a large value is needed to significantly increase the aiming speed
    double point_shooting_speed_modifier = 0;
    if( gun_skill == skill_pistol ) {
        point_shooting_speed_modifier = 10 + 4 * char_self.get_skill_level( gun_skill );
    } else {
        point_shooting_speed_modifier = char_self.get_skill_level( gun_skill );
    }

    double aim_speed_modifier = modified_sight_speed( point_shooting_speed_modifier,
        ccb::domains::character::point_shooting_limit( char_self,  gun ), recoil );
    // aim with iron sight
    if( !gun.has_flag( flag_DISABLE_SIGHTS ) ) {
        const int iron_sight_FOV = 480;
        int effective_iron_sight_dispersion = ccb::domains::character::effective_dispersion( char_self,  gun.type->gun->sight_dispersion );
        double iron_sight_speed = modified_sight_speed( 0, effective_iron_sight_dispersion, recoil );
        if( effective_iron_sight_dispersion < recoil && iron_sight_speed > aim_speed_modifier &&
            recoil <= iron_sight_FOV ) {
            aim_speed_modifier = iron_sight_speed;
        }
    }

    // aim with other sights

    // to check whether laser sights are available
    const int base_distance = 10;
    const float light_limit = 120.0f;
    bool laser_light_available = target_attributes.range <= ( base_distance + char_self.get_per() ) * std::max(
                                     1.0f - target_attributes.light / light_limit, 0.0f ) && target_attributes.visible;

    for( const item *e : ccb::domains::items::gunmods( gun ) ) {
        const islot_gunmod &mod = *e->type->gunmod;
        if( mod.sight_dispersion < 0 || mod.field_of_view <= 0 ) {
            continue; // skip gunmods which don't provide a sight
        }
        if( e->has_flag( flag_LASER_SIGHT ) && !laser_light_available ) {
            continue;
        }

        int parallax = e->has_flag( flag_ZOOM ) ? parallaxes.parallax_with_zoom :
                       parallaxes.parallax_without_zoom;

        // Manual expansion of effective_dispersion() for performance.
        double e_effective_dispersion = parallax + mod.sight_dispersion;

        // The character can hardly get the aiming speed bonus from a non-magnifier sight when aiming at a target that is too far or too small
        double effective_aim_speed_modifier = 4 * parallax >
                                              target_attributes.size_in_moa ? std::min( 0.0, mod.aim_speed_modifier ) : mod.aim_speed_modifier;
        if( e_effective_dispersion < recoil && recoil <= mod.field_of_view ) {
            double e_speed = recoil < mod.field_of_view ? modified_sight_speed( effective_aim_speed_modifier,
                e_effective_dispersion, recoil ) : 0;
            if( e_speed > aim_speed_modifier ) {
                aim_speed_modifier = e_speed;
            }
        }

    }
    return aim_speed_modifier;
}

int ccb::domains::character::most_accurate_aiming_method_limit( const Character &char_self,  const item &gun )
{
    if( !gun.is_gun() ) {
        return 0;
    }

    int limit = ccb::domains::character::point_shooting_limit( char_self,  gun );

    if( !gun.has_flag( flag_DISABLE_SIGHTS ) ) {
        int iron_sight_limit = ccb::domains::character::effective_dispersion( char_self,  gun.type->gun->sight_dispersion );
        if( limit > iron_sight_limit ) {
            limit = iron_sight_limit;
        }
    }

    for( const item *e : ccb::domains::items::gunmods( gun ) ) {
        const islot_gunmod &mod = *e->type->gunmod;
        if( mod.field_of_view > 0 && mod.sight_dispersion >= 0 ) {
            limit = std::min( limit, ccb::domains::character::effective_dispersion( char_self,  mod.sight_dispersion, e->has_flag( flag_ZOOM ) ) );
        }
    }

    return limit;
}

double ccb::domains::character::aim_factor_from_volume( const Character & /*char_self*/, const item &gun )
{
    skill_id gun_skill = ccb::domains::items::gun_skill( gun );
    double wielded_volume = gun.volume() / 1_ml;
    // this is only here for mod support
    if( gun.has_flag( flag_COLLAPSIBLE_STOCK ) ) {
        // use the unfolded volume
        wielded_volume += ccb::domains::items::collapsed_volume_delta( gun ) / 1_ml;
    }

    double factor = gun_skill == skill_pistol ? 4 : 1;
    double min_volume_without_debuff =  800;
    if( wielded_volume > min_volume_without_debuff ) {
        factor *= std::pow( min_volume_without_debuff / wielded_volume, 0.333333 );
    }

    return std::max( factor, 0.2 ) ;
}

double ccb::domains::character::aim_factor_from_length( const Character &char_self,  const item &gun )
{
    const map &here = char_self.active_map();
    tripoint_bub_ms cur_pos = char_self.pos_bub();
    bool nw_to_se = ccb::internal::character_split::is_obstacle( here, cur_pos + tripoint::south_east ) &&
                    ccb::internal::character_split::is_obstacle( here, cur_pos + tripoint::north_west );
    bool w_to_e = ccb::internal::character_split::is_obstacle( here, cur_pos + tripoint::west ) &&
                  ccb::internal::character_split::is_obstacle( here, cur_pos + tripoint::east );
    bool sw_to_ne = ccb::internal::character_split::is_obstacle( here, cur_pos + tripoint::south_west ) &&
                    ccb::internal::character_split::is_obstacle( here, cur_pos + tripoint::north_east );
    bool n_to_s = ccb::internal::character_split::is_obstacle( here, cur_pos + tripoint::north ) &&
                  ccb::internal::character_split::is_obstacle( here, cur_pos + tripoint::south );
    double wielded_length = gun.length() / 1_mm;
    double factor = 1.0;

    if( nw_to_se || w_to_e || sw_to_ne || n_to_s ) {
        factor = 1.0 - static_cast<float>( ( wielded_length - 300 ) / 1000 );
        factor =  std::min( factor, 1.0 );
    }
    return std::max( factor, 0.2 ) ;
}

double ccb::domains::character::aim_per_move( const Character &char_self,  const item &gun, double recoil,
                                const Target_attributes &target_attributes,
                                const aim_mods_cache &aim_cache )
{
    if( !gun.is_gun() ) {
        return 0.0;
    }
    const double sight_speed_modifier = ccb::domains::character::fastest_aiming_method_speed( char_self,  gun, recoil, target_attributes,
        aim_cache.parallaxes );
    const int limit = aim_cache.limit;
    if( sight_speed_modifier == INT_MIN ) {
        // No suitable sights (already at maximum aim).
        return 0;
    }

    // Overall strategy for determining aim speed is to sum the factors that contribute to it,
    // then scale that speed by current recoil level.
    // Player capabilities make aiming faster, and aim speed slows down as it approaches 0.
    // Base speed is non-zero to prevent extreme rate changes as aim speed approaches 0.
    double aim_speed = 10.0;

    const skill_id gun_skill = ccb::domains::items::gun_skill( gun );

    aim_speed += sight_speed_modifier;

    // Ranges [-1.5 - 3.5] for archery Ranges [0 - 2.5] for others
    aim_speed += aim_cache.aim_speed_skill_mod;

    /** @EFFECT_DEX increases aiming speed */
    // every DEX increases 0.5 aim_speed
    aim_speed += aim_cache.aim_speed_dex_mod;

    aim_speed *= aim_cache.aim_speed_mod;

    // finally multiply everything by a harsh function that is eliminated by 7.5 gunskill
    aim_speed /= std::max( 1.0, 2.5 - 0.2 * char_self.get_skill_level( gun_skill ) );
    // Use a milder attenuation function to replace the previous logarithmic attenuation function when recoil is closed to 0.
    aim_speed *= std::max( recoil / MAX_RECOIL, 1 - logarithmic_range( 0, MAX_RECOIL, recoil ) );

    // add 4 max aim speed per skill up to 5 skill, then 1 per skill for skill 5-10
    const double base_aim_speed_cap = 5.0
                                      + 1.0 * char_self.get_skill_level( gun_skill )
                                      + std::max( 10.0, 3.0 * char_self.get_skill_level( gun_skill ) );

    // This upper limit usually only affects the first half of the aiming process
    // Pistols have a much higher aiming speed limit
    aim_speed = std::min( aim_speed, base_aim_speed_cap * aim_cache.aim_factor_from_volume );

    // When the character is in an open area, it will not be affected by the length of the weapon.
    // This upper limit usually only affects the first half of the aiming process
    // Weapons shorter than carbine are usually not affected by it
    aim_speed = std::min( aim_speed, base_aim_speed_cap * aim_cache.aim_factor_from_length );

    // Just a raw scaling factor.
    aim_speed *= 2.75;

    // Minimum improvement is 0.01MoA.  This is just to prevent data anomalies
    aim_speed = std::max( aim_speed, MIN_RECOIL_IMPROVEMENT );

    // Never improve by more than the currently used sights permit.
    aim_speed = std::min( aim_speed, recoil - limit );

    return char_self.calculate_by_enchantment( aim_speed, enchant_vals::mod::AIMING_SPEED );
}



int ccb::domains::character::throw_range( const Character &char_self,  const item &it )
{
    if( it.is_null() ) {
        return -1;
    }

    item tmp = it;

    if( tmp.count_by_charges() && tmp.charges > 1 ) {
        tmp.charges = 1;
    }

    int ench_bonus = char_self.enchantment_cache->get_value_add( enchant_vals::mod::THROW_STR );
    int str = ccb::domains::character::get_arm_str( char_self ) + ench_bonus;
    int attr_int = char_self.get_int();

    const bool do_railgun = ccb::domains::character::is_fcl_railgun_throw( char_self,  tmp );

    /** @ARM_STR determines maximum weight that can be thrown */
    const float weight_mult = do_railgun ? 1.0f : ccb::domains::character::throw_weight_multiplier( char_self,  tmp );
    const units::mass effective_weight = tmp.weight() * weight_mult;
    if( ( effective_weight / 113_gram ) > str * 15 )  {
        return 0;
    }
    // Increases as weight decreases until 150 g, then decreases again
    /** @ARM_STR increases throwing range, vs item weight (high or low) */
    std::optional<int> throw_assist = std::nullopt;
    if( char_self.is_mounted() ) {
        auto *mons = char_self.body_state().mounted_creature.get();
        if( mons->mech_str_addition() != 0 ) {
            throw_assist = mons->mech_str_addition();
        }
        str = throw_assist ? *throw_assist : str;
    }
    // Skill and high dexterity reduce the range penalty for very light items.
    float light_item_coeff = 1.0f + 0.1f * char_self.get_skill_level( skill_throw );
    const int dex = char_self.get_dex();
    if( dex > 8 ) {
        light_item_coeff += 0.08f * dex;
    }

    int ret;
    if( effective_weight >= 150_gram ) {
        ret = ( str * 10 ) / ( effective_weight / 113_gram );
    } else {
        int light_penalty = 10 - static_cast<int>( effective_weight / 15_gram );
        light_penalty = std::max( 1, static_cast<int>( light_penalty / light_item_coeff ) );
        ret = ( str * 10 ) / light_penalty;
    }
    ret -= tmp.volume() / 1_liter;

    if( ret < 1 ) {
        ret = 1;
    }

    // Cap at triple of our strength + skill.
    const int range_cap = round( str * 3 + char_self.get_skill_level( skill_throw ) + ench_bonus );
    if( ret > range_cap ) {
        ret = range_cap;
    }

    // When using bionic railgun, it is not considered a normal throw; a special algorithm is employed.
    if( do_railgun ) {
        int ench_range = char_self.enchantment_cache->get_value_add( enchant_vals::mod::RANGE );
        double ench_range_mult = 1.0 + char_self.enchantment_cache->get_value_multiply( enchant_vals::mod::RANGE );
        const int railgun_range_cap_max = round( ( attr_int * 3 + char_self.get_skill_level(
                skill_throw ) + ench_range ) * ench_range_mult + 10 );
        if( effective_weight >= 150_gram ) {
            ret = ( static_cast<double>( attr_int * 20 ) /
                    static_cast<double>( effective_weight / 113_gram ) + ench_range ) * ench_range_mult + 5;
        } else if( effective_weight >= 20_gram ) {
            int light_penalty = 10 - static_cast<int>( effective_weight / 15_gram );
            light_penalty = std::max( 1, static_cast<int>( light_penalty / light_item_coeff ) );
            ret = ( static_cast<double>( attr_int * 20 ) /
                    static_cast<double>( light_penalty ) + ench_range ) * ench_range_mult + 10;
        } else {
            ret = railgun_range_cap_max;
        }
        ret -= tmp.volume() / 1_liter;
        if( ret > railgun_range_cap_max ) {
            ret = railgun_range_cap_max;
        }
    }

    float range_multiplier = 3.0f;
    if( do_railgun ) {
        const item_location wielded = char_self.get_wielded_item();
        const bool has_railgun_throw_multiplier = fcl_mod_is_active( char_self ) &&
            flag_RAILGUN_THROW_MULTIPLIER.is_valid();
        if( has_railgun_throw_multiplier && wielded &&
            wielded->has_flag( flag_RAILGUN_THROW_MULTIPLIER ) &&
            wielded->type->throw_correction ) {
            range_multiplier *= wielded->type->throw_correction->range_multiplier;
        }
        if( wielded && wielded->is_gun() ) {
            for( const item *mod : ccb::domains::items::gunmods( *(wielded) ) ) {
                if( has_railgun_throw_multiplier &&
                    mod->has_flag( flag_RAILGUN_THROW_MULTIPLIER ) &&
                    mod->type->gunmod->throw_correction ) {
                    range_multiplier *= mod->type->gunmod->throw_correction->range_multiplier;
                }
            }
        }
    } else {
        range_multiplier = ccb::domains::character::throw_range_multiplier( char_self,  tmp );
    }
    ret = static_cast<int>( std::round( ret * range_multiplier ) );

    if( ret < 1 ) {
        return 1;
    }

    return ret;
}

// Combines a wielded item's own throwing correction with the multiplicative and
// additive bonuses of compatible installed gunmods:
// final = base * product( mod multipliers ) + sum( mod adds ).
static float throw_bonus_with_mods( const Character &thrower, const item &thrown,
                                    float throw_correction_data::*mult,
                                    float islot_gunmod::*add, bool lower_is_better )
{
    const item_location wielded = thrower.get_wielded_item();
    const float skill = thrower.get_skill_level( skill_throw );
    const bool has_railgun_throw_multiplier = fcl_mod_is_active( thrower ) &&
        flag_RAILGUN_THROW_MULTIPLIER.is_valid();
    float base = 1.0f;
    if( wielded &&
        !( has_railgun_throw_multiplier &&
           wielded->has_flag( flag_RAILGUN_THROW_MULTIPLIER ) ) &&
        wielded->type->throw_correction &&
        wielded->type->throw_correction->applies_to( thrown ) ) {
        const throw_correction_data &correction = *wielded->type->throw_correction;
        base = correction.skill_adjusted_bonus( correction.*mult, skill, lower_is_better );
    }
    float mult_total = 1.0f;
    float add_total = 0.0f;
    if( wielded && wielded->is_gun() ) {
        for( const item *mod : ccb::domains::items::gunmods( *(wielded) ) ) {
            if( has_railgun_throw_multiplier &&
                mod->has_flag( flag_RAILGUN_THROW_MULTIPLIER ) ) {
                continue;
            }
            const islot_gunmod &slot = *mod->type->gunmod;
            if( slot.throw_correction && slot.throw_correction->applies_to( thrown ) ) {
                const throw_correction_data &correction = *slot.throw_correction;
                mult_total *= correction.skill_adjusted_bonus( correction.*mult, skill, lower_is_better );
                add_total += correction.skill_adjusted_bonus( slot.*add, skill, lower_is_better, 0.0f );
            }
        }
    }
    return base * mult_total + add_total;
}

bool ccb::domains::character::is_fcl_railgun_throw( const Character &char_self,  const item &thrown )
{
    if( !fcl_mod_is_active( char_self ) || !ccb::domains::character::has_active_bionic( char_self,  fcl_bio_railgun ) ||
        !ccb::domains::items::made_of_any( thrown,  ferric ) ) {
        return false;
    }
    return !char_self.is_mounted() || char_self.body_state().mounted_creature->mech_str_addition() == 0;
}

float ccb::domains::character::throw_damage_multiplier( const Character &char_self,  const item &thrown )
{
    return throw_bonus_with_mods( char_self, thrown,
                                  &throw_correction_data::damage_multiplier,
                                  &islot_gunmod::throw_damage_add, false );
}

float ccb::domains::character::throw_range_multiplier( const Character &char_self,  const item &thrown )
{
    return throw_bonus_with_mods( char_self, thrown,
                                  &throw_correction_data::range_multiplier,
                                  &islot_gunmod::throw_range_add, false );
}

float ccb::domains::character::throw_stamina_multiplier( const Character &char_self,  const item &thrown )
{
    return throw_bonus_with_mods( char_self, thrown,
                                  &throw_correction_data::stamina_multiplier,
                                  &islot_gunmod::throw_stamina_add, true );
}

float ccb::domains::character::throw_dispersion_multiplier( const Character &char_self,  const item &thrown )
{
    return throw_bonus_with_mods( char_self, thrown,
                                  &throw_correction_data::dispersion_multiplier,
                                  &islot_gunmod::throw_dispersion_add, true );
}

float ccb::domains::character::throw_speed_multiplier( const Character &char_self,  const item &thrown )
{
    return throw_bonus_with_mods( char_self, thrown,
                                  &throw_correction_data::speed_multiplier,
                                  &islot_gunmod::throw_speed_add, true );
}

float ccb::domains::character::throw_weight_multiplier( const Character &char_self,  const item &thrown, bool for_damage )
{
    return throw_bonus_with_mods( char_self, thrown,
                                  &throw_correction_data::weight_multiplier,
                                  &islot_gunmod::throw_weight_add, !for_damage );
}



double ccb::domains::character::recoil_vehicle( const Character &char_self )
{
    // TODO: vary penalty dependent upon vehicle part on which player is boarded

    if( char_self.body_state().in_vehicle ) {
        const map &here = char_self.active_map();
        if( const optional_vpart_position vp = here.veh_at( char_self.pos_bub() ) ) {
            return static_cast < double >( std::abs( vp->vehicle().velocity ) ) * 3 / 100;
        }
    }
    return 0;
}

double ccb::domains::character::recoil_total( const Character &char_self )
{
    return char_self.body_state().recoil + ccb::domains::character::recoil_vehicle( char_self );
}
