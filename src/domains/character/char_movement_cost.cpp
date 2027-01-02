#include "domains/character/char_movement_ops.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/monster_pet_ops.h"
#include "domains/creatures/riding_config.h"
#include "domains/items/flag.h"
#include "domains/map/map.h"
#include "domains/map/mapdata.h"
#include "domains/movement/move_mode.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/enums.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/worldgen/weather.h"
#include "sim/world/world_runtime.h"

static const character_modifier_id
character_modifier_crawl_speed_movecost_mod( "crawl_speed_movecost_mod" );
static const character_modifier_id character_modifier_limb_run_cost_mod( "limb_run_cost_mod" );
static const character_modifier_id
character_modifier_move_mode_move_cost_mod( "move_mode_move_cost_mod" );
static const character_modifier_id
character_modifier_stamina_move_cost_mod( "stamina_move_cost_mod" );
static const efftype_id effect_downed( "downed" );
static const json_character_flag json_flag_LEVITATION( "LEVITATION" );
static const json_character_flag json_flag_SNOWWALKING( "SNOWWALKING" );
static const json_character_flag json_flag_TOUGH_FEET( "TOUGH_FEET" );
static const json_character_flag json_flag_WATERWALKING( "WATERWALKING" );
static const proficiency_id proficiency_prof_parkour( "prof_parkour" );
static const skill_id skill_swimming( "swimming" );
static const trait_id trait_CHLOROMORPH( "CHLOROMORPH" );
static const trait_id trait_M_IMMUNE( "M_IMMUNE" );
static const trait_id trait_ROOTS3( "ROOTS3" );

namespace
{

template<typename DescFn>
void add_run_cost_effect_lazy( float &movecost, std::vector<run_cost_effect> *const effects,
                               const float mod, DescFn &&make_desc )
{
    if( mod != 0.0f ) {
        if( effects != nullptr ) {
            effects->push_back( run_cost_effect{ make_desc(), 1.0f, mod } );
        }
        movecost += mod;
    }
}

template<typename DescFn>
void mul_run_cost_effect_lazy( float &movecost, std::vector<run_cost_effect> *const effects,
                               const float mod, DescFn &&make_desc )
{
    if( mod != 1.0f ) {
        if( effects != nullptr ) {
            effects->push_back( run_cost_effect{ make_desc(), mod, 0.0f } );
        }
        movecost *= mod;
    }
}

std::string move_mode_effect_label( const Character &char_self )
{
    if( char_self.is_running() ) {
        return _( "Running" );
    }
    if( char_self.is_crouching() ) {
        return _( "Crouching" );
    }
    if( char_self.is_prone() ) {
        return _( "Prone" );
    }
    return _( "Walking" );
}

template<typename DescFn>
void apply_skate_run_cost( const Character &char_self, const flag_id &flag, const bool on_road,
                           const float run_mod, const float walk_mod, const float offroad_mod,
                           DescFn &&make_label, float &movecost,
                           std::vector<run_cost_effect> *const effects )
{
    if( !char_self.worn_with_flag( flag ) ) {
        return;
    }
    if( on_road ) {
        if( char_self.is_running() ) {
            mul_run_cost_effect_lazy( movecost, effects, run_mod, make_label );
        } else if( ccb::domains::character::is_walking( char_self ) ) {
            mul_run_cost_effect_lazy( movecost, effects, walk_mod, make_label );
        }
    } else {
        mul_run_cost_effect_lazy( movecost, effects, offroad_mod, make_label );
    }
}

void apply_footwear_run_cost( const Character &char_self, map *const here, const bool on_road,
                              float &movecost, std::vector<run_cost_effect> *const effects )
{
    if( char_self.worn_with_flag( flag_FIN ) ) {
        mul_run_cost_effect_lazy( movecost, effects, 1.5f, []() {
            return _( "Swim Fins" );
        } );
    }

    apply_skate_run_cost( char_self, flag_ROLLER_INLINE, on_road, 0.5f, 0.85f, 1.5f,
    []() {
        return _( "Inline Skates" );
    }, movecost, effects );
    apply_skate_run_cost( char_self, flag_ROLLER_QUAD, on_road, 0.7f, 0.85f, 1.3f,
    []() {
        return _( "Roller Skates" );
    }, movecost, effects );
    apply_skate_run_cost( char_self, flag_ROLLER_ONE, on_road, 0.85f, 0.9f, 1.1f,
    []() {
        return _( "Heelys" );
    }, movecost, effects );

    // Check shoes first so shod characters avoid full trait/bionic/bodypart TOUGH_FEET scans.
    if( here == nullptr || !here->has_flag( ter_furn_flag::TFLAG_DEEP_WATER, char_self.pos_bub() ) ) {
        const bool missing_left = !ccb::domains::character::is_wearing_shoes( char_self, side::LEFT );
        const bool missing_right = !ccb::domains::character::is_wearing_shoes( char_self, side::RIGHT );
        if( missing_left || missing_right ) {
            const bool mutfeet = char_self.has_flag( json_flag_TOUGH_FEET ) ||
                                 char_self.worn_with_flag( flag_TOUGH_FEET );
            if( !mutfeet ) {
                if( missing_left && missing_right ) {
                    add_run_cost_effect_lazy( movecost, effects, 16.0f, []() {
                        return _( "No Shoes" );
                    } );
                } else if( missing_left ) {
                    add_run_cost_effect_lazy( movecost, effects, 8.0f, []() {
                        return _( "No Left Shoe" );
                    } );
                } else {
                    add_run_cost_effect_lazy( movecost, effects, 8.0f, []() {
                        return _( "No Right Shoe" );
                    } );
                }
            }
        }
    }

    if( here != nullptr && ( char_self.has_trait( trait_ROOTS3 ) ||
                             char_self.has_trait( trait_CHLOROMORPH ) ) &&
        here->has_flag( ter_furn_flag::TFLAG_DIGGABLE, char_self.pos_bub() ) &&
        ccb::domains::character::is_barefoot( char_self ) ) {
        add_run_cost_effect_lazy( movecost, effects, 10.0f, []() {
            return _( "Roots" );
        } );
    }
}

void compute_mounted_run_cost( const Character &char_self, float &movecost,
                               std::vector<run_cost_effect> *const effects )
{
    if( ccb::domains::character::get_steed_type( char_self ) == steed_type::MECH ) {
        return;
    }
    mul_run_cost_effect_lazy(
        movecost, effects,
        1.0f / ccb::domains::character::get_modifier(
            char_self, character_modifier_move_mode_move_cost_mod ),
    [&char_self]() {
        return move_mode_effect_label( char_self );
    } );
    const riding_config &config = get_riding_config();
    const double riding_multiplier = std::max(
                                         config.minimum_move_cost_multiplier,
                                         ( 1.0 + config.mounted_move_cost_penalty -
                                           char_self.get_skill_level( skill_swimming ) * config.move_cost_skill_reduction ) *
                                         ccb::domains::creatures::pet_equipment_mounted_move_cost_multiplier(
                                                 *char_self.body_state().mounted_creature ) );
    mul_run_cost_effect_lazy( movecost, effects, static_cast<float>( riding_multiplier ), []() {
        return _( "Mounted movement" );
    } );
}

void apply_post_footwear_run_cost( const Character &char_self, map *const here,
                                   const tripoint_bub_ms &cur_pos,
                                   const std::optional<tripoint_bub_ms> &destination,
                                   float &movecost,
                                   std::vector<run_cost_effect> *const effects )
{
    if( here != nullptr && char_self.world() != nullptr &&
        char_self.world()->weather() != nullptr ) {
        const int penalty = snow_move_penalty( char_self.world()->weather()->get_snow_cover(
                *here, destination.value_or( cur_pos ) ) );
        if( penalty > 0 && !char_self.has_flag( json_flag_LEVITATION ) &&
            !char_self.has_flag( json_flag_SNOWWALKING ) ) {
            add_run_cost_effect_lazy( movecost, effects, static_cast<float>( penalty ), []() {
                return _( "Snow" );
            } );
        }
    }

    add_run_cost_effect_lazy(
        movecost, effects,
        static_cast<float>( char_self.enchantment_cache->get_value_add(
                                enchant_vals::mod::MOVE_COST ) ),
    []() {
        return _( "Enchantments" );
    } );
    mul_run_cost_effect_lazy(
        movecost, effects,
        static_cast<float>( std::max( 0.01,
                                      1.0 + char_self.enchantment_cache->get_value_multiply(
                                          enchant_vals::mod::MOVE_COST ) ) ),
    []() {
        return _( "Enchantments" );
    } );
    mul_run_cost_effect_lazy(
        movecost, effects,
        1.0f / ccb::domains::character::get_modifier(
            char_self, character_modifier_stamina_move_cost_mod ),
    []() {
        return _( "Stamina" );
    } );
    mul_run_cost_effect_lazy(
        movecost, effects,
        1.0f / ccb::domains::character::get_modifier(
            char_self, character_modifier_move_mode_move_cost_mod ),
    [&char_self]() {
        return move_mode_effect_label( char_self );
    } );

    if( !char_self.is_prone() && char_self.has_effect( effect_downed ) ) {
        mul_run_cost_effect_lazy(
            movecost, effects,
            ccb::domains::character::get_modifier(
                char_self, character_modifier_crawl_speed_movecost_mod ) * 2.5f,
        []() {
            return _( "Downed" );
        } );
    }
}

void compute_run_cost( const Character &char_self, float &movecost,
                       const std::optional<tripoint_bub_ms> &destination,
                       std::vector<run_cost_effect> *const effects )
{
    if( char_self.is_mounted() ) {
        compute_mounted_run_cost( char_self, movecost, effects );
        return;
    }

    const bool flatground = movecost < 105.0f;
    map *const here = ( char_self.world() != nullptr &&
                        char_self.world()->active_map_context() != nullptr )
                      ? &char_self.active_map()
                      : nullptr;
    const tripoint_bub_ms cur_pos = char_self.pos_bub();
    const bool on_road = flatground && here != nullptr &&
                         here->has_flag( ter_furn_flag::TFLAG_ROAD, cur_pos );

    if( here != nullptr && here->has_flag_ter_or_furn( ter_furn_flag::TFLAG_SWIMMABLE, cur_pos ) &&
        char_self.has_flag( json_flag_WATERWALKING ) ) {
        movecost = 100.0f;
    }

    if( movecost > 105.0f ) {
        const float obstacle_mult = char_self.enchantment_cache->modify_value(
                                        enchant_vals::mod::MOVECOST_OBSTACLE_MOD, 1 );
        mul_run_cost_effect_lazy( movecost, effects, obstacle_mult, []() {
            return _( "Obstacle Muts." );
        } );
        if( char_self.has_proficiency( proficiency_prof_parkour ) && !char_self.is_prone() ) {
            mul_run_cost_effect_lazy( movecost, effects, 0.5f, []() {
                return _( "Parkour" );
            } );
        }
        if( movecost < 100.0f ) {
            if( effects != nullptr ) {
                effects->push_back( run_cost_effect{ _( "Bonuses Capped" ) } );
            }
            movecost = 100.0f;
        }
    }
    if( movecost > 75.0f && here != nullptr && char_self.has_trait( trait_M_IMMUNE ) &&
        here->has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, cur_pos ) ) {
        add_run_cost_effect_lazy( movecost, effects, 75.0f - movecost, []() {
            return _( "Mycus on Fungus" );
        } );
    }

    if( char_self.is_prone() ) {
        mul_run_cost_effect_lazy(
            movecost, effects,
            ccb::domains::character::get_modifier(
                char_self, character_modifier_crawl_speed_movecost_mod ),
        []() {
            return _( "Crawling" );
        } );
    } else {
        mul_run_cost_effect_lazy(
            movecost, effects,
            ccb::domains::character::get_modifier(
                char_self, character_modifier_limb_run_cost_mod ),
        []() {
            return _( "Encum./Wounds" );
        } );
    }

    if( flatground ) {
        const float flatground_mult = char_self.enchantment_cache->modify_value(
                                          enchant_vals::mod::MOVECOST_FLATGROUND_MOD, 1 );
        mul_run_cost_effect_lazy( movecost, effects, flatground_mult, []() {
            return _( "Flat Ground Mut." );
        } );
    }

    apply_footwear_run_cost( char_self, here, on_road, movecost, effects );
    apply_post_footwear_run_cost( char_self, here, cur_pos, destination, movecost, effects );

    movecost = std::max( 1.0f, movecost );
}

} // namespace

int ccb::domains::character::run_cost( const Character &char_self, int base_cost, bool diag,
                                       const std::optional<tripoint_bub_ms> &destination )
{
    float movecost = static_cast<float>( base_cost );
    if( diag ) {
        movecost /= M_SQRT2;
    }
    compute_run_cost( char_self, movecost, destination, nullptr );
    if( diag ) {
        movecost *= M_SQRT2;
    }
    return static_cast<int>( movecost );
}

std::vector<run_cost_effect> ccb::domains::character::run_cost_effects(
    const Character &char_self, float &movecost,
    const std::optional<tripoint_bub_ms> &destination )
{
    std::vector<run_cost_effect> effects;
    compute_run_cost( char_self, movecost, destination, &effects );
    return effects;
}
