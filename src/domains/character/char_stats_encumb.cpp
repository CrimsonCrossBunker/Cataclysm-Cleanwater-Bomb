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
#include "domains/game/world_ops.h"
#include "domains/items/item_activation.h"
#include "domains/items/item_consumption.h"
#include "sim/stats/modifier_stack.h"
#include "sim/world/world_runtime.h"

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
#include <string_view>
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
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_progression_social_ops.h"


static const bionic_id bio_shock_absorber( "bio_shock_absorber" );
static const character_modifier_id character_modifier_limb_str_mod( "limb_str_mod" );
static const json_character_flag json_flag_BIONIC_LIMB( "BIONIC_LIMB" );
static const json_character_flag json_flag_STEADY( "STEADY" );
static const limb_score_id limb_score_vision( "vision" );
static const proficiency_id proficiency_prof_spotting( "prof_spotting" );
static const quality_id qual_LIFT( "LIFT" );
static const skill_id skill_dodge( "dodge" );
static const trait_id trait_SUNLIGHT_DEPENDENT( "SUNLIGHT_DEPENDENT" );

void ccb::domains::character::tally_organic_size( Character &char_self )
{
    float ret = 0.0;
    for( const bodypart_id &part : char_self.get_all_body_parts() ) {
        if( !part->has_flag( json_flag_BIONIC_LIMB ) ) {
            ret += part->hit_size;
        }
    }
    char_self.body_state().cached_organic_size = ret / 100.0f;
    //return creature_anatomy->get_organic_size_sum() / 100.0f;
}

float ccb::domains::character::get_cached_organic_size( const Character &char_self )
{
    return char_self.body_state().cached_organic_size;
}

units::volume Character::get_total_volume() const
{
    item_location wep = get_wielded_item();
    units::volume wep_volume = wep ? wep->volume() : 0_ml;
    return ccb::domains::character::get_base_volume( *this ) + volume_carried() + wep_volume;
}

units::volume ccb::domains::character::get_base_volume( const Character &char_self )
{
    // The formula used here to calculate base volume for a human body is
    //     BV = W / BD
    // Where:
    // * BV is the body volume in liters
    // * W  is the weight in kilograms
    // * BD is the body density (kg/L), estimated using the Brozek formula:
    //     BD = 1.097 – 0.00046971 * W + 0.00000056 * W^2 – 0.00012828 * H
    // See
    //   https://en.wikipedia.org/wiki/Body_fat_percentage
    //   https://calculator.academy/body-volume-calculator/
    const int your_height = char_self.height();
    const double your_weight = units::to_kilogram( ccb::domains::character::bodyweight( char_self ) );
    const double your_density = 1.097 - 0.00046971 * your_weight
                                + 0.00000056 * std::pow( your_weight, 2 )
                                - 0.00012828 * your_height;
    units::volume your_base_volume = units::from_liter( your_weight / your_density );
    return your_base_volume;
}

units::mass ccb::domains::character::best_nearby_lifting_assist( const Character &char_self )
{
    return ccb::domains::character::best_nearby_lifting_assist( char_self,  char_self.pos_bub() );
}

units::mass ccb::domains::character::best_nearby_lifting_assist( const Character &char_self,  const tripoint_bub_ms &world_pos )
{
    map &here = char_self.active_map();
    int mech_lift = 0;
    if( char_self.is_mounted() ) {
        auto *mons = char_self.body_state().mounted_creature.get();
        if( mons->has_flag( mon_flag_RIDEABLE_MECH ) ) {
            mech_lift = mons->mech_str_addition() + 10;
        }
    }
    int lift_quality = std::max( { char_self.max_quality( qual_LIFT ), mech_lift,
                                   map_selector( here, char_self.pos_bub(), pickup_range ).max_quality( qual_LIFT ),
                                   vehicle_selector( here, world_pos, 4, true, true ).max_quality( qual_LIFT )
                                 } );
    return lifting_quality_to_mass( lift_quality );
}

units::mass Character::weight_capacity() const
{
    // Get base capacity from creature,
    // then apply enchantment.
    units::mass ret = Creature::weight_capacity();
    // Not using get_str() so pain and other temporary effects won't decrease carrying capacity;
    // transiently reducing carry weight is unlikely to have any play impact besides being very annoying.
    /** @EFFECT_STR increases carrying capacity */
    ret += ( get_str_base() + get_str_bonus() ) * 4_kilogram;

    ret = enchantment_cache->modify_value( enchant_vals::mod::CARRY_WEIGHT, ret );

    if( ret < 0_gram ) {
        ret = 0_gram;
    }
    if( is_mounted() ) {
        auto *mons = body_state_.mounted_creature.get();
        // the mech has an effective strength for other purposes, like hitting.
        // but for lifting, its effective strength is even higher, due to its sturdy construction, leverage,
        // and being built entirely for that purpose with hydraulics etc.
        ret = mons->mech_str_addition() == 0 ? ret : ( mons->mech_str_addition() + 10 ) * 4_kilogram;
    }
    return ret;
}

units::mass ccb::domains::character::max_pickup_capacity( const Character &char_self )
{
    return char_self.weight_capacity() * 4;
}

units::mass Character::get_weight() const
{
    units::mass ret = 0_gram;
    units::mass wornWeight = inventory_.worn.weight();

    ret += ccb::domains::character::bodyweight( *this );       // The base weight of the player's body
    ret += inventory_.inv->weight();           // Weight of the stored inventory
    ret += wornWeight;             // Weight of worn items
    ret += inventory_.weapon.weight();        // Weight of wielded item
    ret += ccb::domains::character::bionics_weight( *this );       // Weight of installed bionics
    return enchantment_cache->modify_value( enchant_vals::mod::TOTAL_WEIGHT, ret );
}

units::mass ccb::domains::character::bodyweight_with_bionic( const Character &char_self )
{
    units::mass ret = 0_gram;

    ret += ccb::domains::character::bodyweight( char_self );       // The base weight of the player's body
    ret += ccb::domains::character::bionics_weight( char_self );       // Weight of installed bionics
    return char_self.enchantment_cache->modify_value( enchant_vals::mod::TOTAL_WEIGHT, ret );
}

int ccb::domains::character::avg_encumb_of_limb_type( const Character &char_self,  bp_type part_type )
{
    float limb_encumb = 0.0f;
    int num_limbs = 0;
    for( const bodypart_id &part : char_self.get_all_body_parts_of_type( part_type,
            get_body_part_flags::primary_type ) ) {
        limb_encumb += ccb::domains::character::encumb( char_self,  part );
        num_limbs++;
    }
    if( num_limbs == 0 ) {
        return 0;
    }
    limb_encumb /= num_limbs;
    return std::round( limb_encumb );
}

int ccb::domains::character::encumb( const Character &char_self,  const bodypart_id &bp )
{
    if( !char_self.has_part( bp, body_part_filter::equivalent ) ) {
        debugmsg( "INFO: Tried to check encumbrance of a bodypart that does not exist." );
        return 0;
    }
    return char_self.get_part_encumbrance( bp );
}

void ccb::domains::character::apply_mut_encumbrance( const Character &char_self,  std::map<bodypart_id, encumbrance_data> &vals )
{
    const std::vector<trait_id> all_muts = ccb::domains::character::get_functioning_mutations( char_self );
    std::map<bodypart_str_id, float> total_enc;

    // Lower penalty for bps covered only by XL or unrestricted armor
    // Initialized on demand for performance reasons:
    // (calculation is costly, most of players and npcs are don't have encumbering mutations)

    for( const trait_id &mut : all_muts ) {
        for( const std::pair<const bodypart_str_id, int> &enc : mut->encumbrance_always ) {
            total_enc[enc.first] += enc.second;
        }
        for( const std::pair<const bodypart_str_id, int> &enc : mut->encumbrance_covered ) {
            if( ccb::domains::character::wearing_fitting_on( char_self,  enc.first ) ) {
                total_enc[enc.first] += enc.second;
            }
        }
    }

    for( const trait_id &mut : all_muts ) {
        for( const std::pair<const bodypart_str_id, float> &enc : mut->encumbrance_multiplier_always ) {
            if( total_enc[enc.first] > 0 ) {
                total_enc[enc.first] *= enc.second;
            }
        }
    }

    for( const std::pair<const bodypart_str_id, float> &enc : total_enc ) {
        vals[enc.first.id()].encumbrance += enc.second;
    }
}

void ccb::domains::character::mut_cbm_encumb( const Character &char_self,  std::map<bodypart_id, encumbrance_data> &vals )
{
    for( const bionic_id &bid : ccb::domains::character::get_bionics( char_self ) ) {
        for( const std::pair<const bodypart_str_id, int> &element : bid->encumbrance ) {
            vals[element.first.id()].encumbrance += element.second;
        }
    }

    if( ccb::domains::character::has_active_bionic( char_self,  bio_shock_absorber ) ) {
        for( std::pair<const bodypart_id, encumbrance_data> &val : vals ) {
            val.second.encumbrance += 3; // Slight encumbrance to all parts except eyes
        }
        vals[body_part_eyes].encumbrance -= 3;
    }

    ccb::domains::character::apply_mut_encumbrance( char_self,  vals );
}

void Character::calc_bmi_encumb( std::map<bodypart_id, encumbrance_data> &vals ) const
{
    for( const std::pair<const bodypart_str_id, bodypart> &elem : get_body() ) {
        int penalty = std::floor( elem.second.get_bmi_encumbrance_scalar() * std::max( 0.0f,
            get_bmi_fat() - static_cast<float>( elem.second.get_bmi_encumbrance_threshold() ) ) );
        if( !ccb::domains::character::needs_food( *this ) ) {
            penalty = 0;
        }
        vals[elem.first.id()].encumbrance += penalty;
    }
}


/*
 * Innate stats getters
 */

// get_stat() always gets total (current) value, NEVER just the base
// get_stat_bonus() is always just the bonus amount
int Character::get_str() const
{
    return std::min( character_max_str, std::max( 0, get_str_base() + get_str_bonus() ) );
}
int Character::get_dex() const
{
    return std::min( character_max_dex, std::max( 0, get_dex_base() + get_dex_bonus() ) );
}
int Character::get_per() const
{
    return std::min( character_max_per, std::max( 0, get_per_base() + get_per_bonus() ) );
}
int Character::get_int() const
{
    return std::min( character_max_int, std::max( 0, get_int_base() + get_int_bonus() ) );
}

int Character::get_str_base() const
{
    return std::min( character_max_str, body_state_.str_max );
}
int Character::get_dex_base() const
{
    return std::min( character_max_dex, body_state_.dex_max );
}
int Character::get_per_base() const
{
    return std::min( character_max_per, body_state_.per_max );
}
int Character::get_int_base() const
{
    return std::min( character_max_int, body_state_.int_max );
}

int Character::get_str_bonus() const
{
    return static_cast<int>( body_state_.stat_modifiers.evaluate( ccb::sim::StatId::str ) );
}
int Character::get_dex_bonus() const
{
    return static_cast<int>( body_state_.stat_modifiers.evaluate( ccb::sim::StatId::dex ) );
}
int Character::get_per_bonus() const
{
    return static_cast<int>( body_state_.stat_modifiers.evaluate( ccb::sim::StatId::per ) );
}
int Character::get_int_bonus() const
{
    return static_cast<int>( body_state_.stat_modifiers.evaluate( ccb::sim::StatId::intel ) );
}

int ccb::domains::character::get_primary_stat_value( const Character &char_self,  const scaling_stat stat )
{
    switch( stat ) {
        case STAT_STR:
            return char_self.get_str();
        case STAT_DEX:
            return char_self.get_dex();
        case STAT_INT:
            return char_self.get_int();
        case STAT_PER:
            return char_self.get_per();
        default:
            cata_fatal( "Invalid primary character stat" );
    }
}

int ccb::domains::character::get_enchantment_speed_bonus( const Character &char_self )
{
    return char_self.body_state().enchantment_speed_bonus;
}

int Character::get_speed() const
{
    if( has_flag( json_flag_STEADY ) ) {
        return get_speed_base() + std::max( 0, get_speed_bonus() );
    }
    return Creature::get_speed();
}

int ccb::domains::character::get_arm_str( const Character &char_self )
{
    return char_self.get_str() * ccb::domains::character::get_modifier( char_self,  character_modifier_limb_str_mod );
}

int Character::get_eff_per() const
{
    return ( Character::get_per() + int( Character::has_proficiency(
            proficiency_prof_spotting ) ) *
             Character::get_per_base() ) * get_limb_score( limb_score_vision ) ;
}

int ccb::domains::character::ranged_dex_mod( const Character &char_self )
{
    ///\EFFECT_DEX <20 increases ranged penalty
    return std::max( ( 20.0 - char_self.get_dex() ) * 0.35, 0.0 );
}

int ccb::domains::character::ranged_per_mod( const Character &char_self )
{
    ///\EFFECT_PER <20 increases ranged aiming penalty.
    return std::max( ( 20.0 - char_self.get_per() ) * 0.8, 0.0 );
}

/*
 * Innate stats setters
 */

void Character::set_str_bonus( int nstr )
{
    body_state_.stat_modifiers.clear_stat( ccb::sim::StatId::str );
    ccb::domains::character::set_stat_modifier( *this,  ccb::sim::StatId::str, "manual", "Manual", static_cast<double>( nstr ) );
}
void Character::set_dex_bonus( int ndex )
{
    body_state_.stat_modifiers.clear_stat( ccb::sim::StatId::dex );
    ccb::domains::character::set_stat_modifier( *this,  ccb::sim::StatId::dex, "manual", "Manual", static_cast<double>( ndex ) );
}
void Character::set_per_bonus( int nper )
{
    body_state_.stat_modifiers.clear_stat( ccb::sim::StatId::per );
    ccb::domains::character::set_stat_modifier( *this,  ccb::sim::StatId::per, "manual", "Manual", static_cast<double>( nper ) );
}
void Character::set_int_bonus( int nint )
{
    body_state_.stat_modifiers.clear_stat( ccb::sim::StatId::intel );
    ccb::domains::character::set_stat_modifier( *this,  ccb::sim::StatId::intel, "manual", "Manual", static_cast<double>( nint ) );
}
void ccb::domains::character::mod_str_bonus( Character &char_self,  int nstr )
{
    ccb::domains::character::add_stat_modifier( char_self,  ccb::sim::StatId::str, "manual", "Manual", static_cast<double>( nstr ) );
}
void ccb::domains::character::mod_dex_bonus( Character &char_self,  int ndex )
{
    ccb::domains::character::add_stat_modifier( char_self,  ccb::sim::StatId::dex, "manual", "Manual", static_cast<double>( ndex ) );
}
void ccb::domains::character::mod_per_bonus( Character &char_self,  int nper )
{
    ccb::domains::character::add_stat_modifier( char_self,  ccb::sim::StatId::per, "manual", "Manual", static_cast<double>( nper ) );
}
void ccb::domains::character::mod_int_bonus( Character &char_self,  int nint )
{
    ccb::domains::character::add_stat_modifier( char_self,  ccb::sim::StatId::intel, "manual", "Manual", static_cast<double>( nint ) );
}

void ccb::domains::character::set_stat_modifier( Character &char_self,  ccb::sim::StatId stat, std::string_view source_id,
                                   std::string_view label, double value, int priority )
{
    if( value == 0.0 ) {
        char_self.body_state().stat_modifiers.remove_source( stat, std::string( source_id ) );
        return;
    }
    char_self.body_state().stat_modifiers.set_source( ccb::sim::ModifierEntry{
        std::string( source_id ), std::string( label ), stat,
        ccb::sim::ModifierOp::flat_add, value, priority
    } );
}

void ccb::domains::character::add_stat_modifier( Character &char_self,  ccb::sim::StatId stat, std::string_view source_id,
                                   std::string_view label, double delta, int priority )
{
    char_self.body_state().stat_modifiers.add_or_accumulate_flat( stat, source_id, label, delta, priority );
}

void ccb::domains::character::clear_hardcoded_effect_stat_modifiers( Character &char_self )
{
    for( const ccb::sim::StatId stat : {
             ccb::sim::StatId::str, ccb::sim::StatId::dex,
             ccb::sim::StatId::per, ccb::sim::StatId::intel
         } ) {
        char_self.body_state().stat_modifiers.remove_sources_by_prefix( stat, "hardcoded_effect:" );
    }
}

void Character::set_str_base( int nstr )
{
    body_state_.str_max = std::min( std::max( 0, nstr ), character_max_str );
}

void Character::set_dex_base( int ndex )
{
    body_state_.dex_max = std::min( std::max( 0, ndex ), character_max_dex );
}

void Character::set_per_base( int nper )
{
    body_state_.per_max = std::min( std::max( 0, nper ), character_max_per );
}

void Character::set_int_base( int nint )
{
    body_state_.int_max = std::min( std::max( 0, nint ), character_max_int );
}

namespace io
{
template<>
std::string enum_to_string<character_stat>( character_stat data )
{
    switch( data ) {
        // *INDENT-OFF*
    case character_stat::STRENGTH:     return "STR";
    case character_stat::DEXTERITY:    return "DEX";
    case character_stat::INTELLIGENCE: return "INT";
    case character_stat::PERCEPTION:   return "PER";

        // *INDENT-ON*
        case character_stat::DUMMY_STAT:
            break;
    }
    cata_fatal( "Invalid character_stat" );
}
std::string enum_to_full_string( character_stat data )
{
    switch( data ) {
        // *INDENT-OFF*
    case character_stat::STRENGTH:     return "strength";
    case character_stat::DEXTERITY:    return "dexterity";
    case character_stat::INTELLIGENCE: return "intelligence";
    case character_stat::PERCEPTION:   return "perception";

        // *INDENT-ON*
        case character_stat::DUMMY_STAT:
            break;
    }
    cata_fatal( "Invalid character_stat" );
}
} // namespace io

std::string ccb::domains::character::activity_level_str( const Character & /*char_self*/, float level )
{
    for( const std::pair<const float, std::string> &member : activity_levels_str_map ) {
        if( level <= member.first ) {
            return member.second;
        }
    }
    return ( --activity_levels_str_map.end() )->second;
}

void Character::reset_bonuses()
{
    for( const ccb::sim::StatId stat : {
             ccb::sim::StatId::str, ccb::sim::StatId::dex,
             ccb::sim::StatId::per, ccb::sim::StatId::intel
         } ) {
        body_state_.stat_modifiers.clear_stat( stat );
    }
    Creature::reset_bonuses();
}

void ccb::domains::character::reset_bonuses_preserving_hardcoded( Character &char_self )
{
    for( const ccb::sim::StatId stat : {
             ccb::sim::StatId::str, ccb::sim::StatId::dex,
             ccb::sim::StatId::per, ccb::sim::StatId::intel
         } ) {
        char_self.body_state().stat_modifiers.keep_only_sources_by_prefix( stat, "hardcoded_effect:" );
    }
    char_self.Creature::reset_bonuses();
}

float ccb::domains::character::instantaneous_activity_level( const Character &char_self )
{
    return char_self.metabolism().activity_history.instantaneous_activity_level( calendar::now(
                char_self.world() ) );
}

int Character::activity_level_index() const
{
    // Activity levels are 1, 2, 4, 6, 8, 10
    // So we can easily cut them in half and round down for an index
    return std::floor( ccb::domains::character::instantaneous_activity_level( *this ) / 2 );
}

float ccb::domains::character::activity_level( const Character &char_self )
{
    float max = ccb::domains::character::maximum_exertion_level( char_self );
    float attempted_level = char_self.metabolism().activity_history.activity( calendar::now(
                                char_self.world() ), char_self.in_sleep_state() );
    return std::min( max, attempted_level );
}

float Character::get_dodge_base() const
{
    /** @EFFECT_DEX increases dodge base */
    /** @EFFECT_DODGE increases dodge_base */
    return get_dex() / 2.0f + get_skill_level( skill_dodge );
}
float Character::get_hit_base() const
{
    /** @EFFECT_DEX increases hit base, slightly */
    return get_dex() / 4.0f;
}

void ccb::domains::character::set_activity_level( Character &char_self,  float new_level )
{
    if( new_level <= NO_EXERCISE && char_self.in_sleep_state() ) {
        new_level = std::min( new_level, SLEEP_EXERCISE );
    }

    char_self.metabolism().activity_history.log_activity( calendar::now( char_self.world() ),
            new_level );
}

void ccb::domains::character::reset_activity_level( Character &char_self )
{
    char_self.metabolism().activity_history.reset_activity_level();
}

std::string ccb::domains::character::activity_level_str( const Character &char_self )
{
    return char_self.metabolism().activity_history.activity_level_str();
}

std::string get_stat_name( character_stat Stat )
{
    switch( Stat ) {
        // *INDENT-OFF*
    case character_stat::STRENGTH:     return pgettext( "strength stat", "STR" );
    case character_stat::DEXTERITY:    return pgettext( "dexterity stat", "DEX" );
    case character_stat::INTELLIGENCE: return pgettext( "intelligence stat", "INT" );
    case character_stat::PERCEPTION:   return pgettext( "perception stat", "PER" );
        // *INDENT-ON*
        default:
            break;
    }
    return pgettext( "fake stat there's an error", "ERR" );
}


std::vector < speed_bonus_effect > ccb::domains::character::get_speed_bonus_effects( const Character &char_self )
{
    return char_self.body_state().speed_bonus_effects;
}

void Character::mod_speed_bonus( int nspeed, const std::string &desc )
{
    if( nspeed != 0 ) {
        speed_bonus_effect effect { desc, nspeed };
        body_state_.speed_bonus_effects.push_back( effect );
        speed_bonus += nspeed;
    }
}

void Character::recalc_speed_bonus()
{
    body_state_.speed_bonus_effects.clear();
    body_state_.stat_modifiers.clear_stat( ccb::sim::StatId::speed );
    const int base_speed = get_speed_base();
    body_state_.stat_modifiers.set_base( ccb::sim::StatId::speed,
                             static_cast<double>( base_speed + get_speed_bonus() ) );
    auto add_speed_mod = [&]( const std::string & id, const std::string & desc, const int delta ) {
        if( delta != 0 ) {
            body_state_.speed_bonus_effects.push_back( speed_bonus_effect{ desc, delta } );
            body_state_.stat_modifiers.add_source( ccb::sim::ModifierEntry{
                id, desc, ccb::sim::StatId::speed, ccb::sim::ModifierOp::flat_add,
                static_cast<double>( delta ), 0
            } );
        }
    };

    units::mass weight_cap = weight_capacity();
    if( weight_cap < 1_milligram ) {
        weight_cap = 1_milligram; //Prevent Clang warning about divide by zero
    }
    const int carry_penalty = weight_carried() > weight_cap
                              ? 25 * ( weight_carried() - weight_cap ) / weight_cap
                              : 0;
    add_speed_mod( "carry_weight", _( "Weight Carried" ), -carry_penalty );
    add_speed_mod( "pain", _( "Pain" ), -ccb::domains::character::get_pain_penalty( *this ).speed );
    if( get_thirst() > 40 ) {
        add_speed_mod( "thirst", _( "Thirst" ), thirst_speed_penalty( get_thirst() ) );
    }
    add_speed_mod( "underweight", _( "Underweight" ), kcal_speed_penalty() );

    for( const auto &maps : *effects ) {
        for( const auto &i : maps.second ) {
            const bool reduced = resists_effect( i.second );
            add_speed_mod( "effect:" + maps.first.str() + ":" + i.first.id().str(),
                           i.second.disp_name(), i.second.get_mod( "SPEED", reduced ) );
        }
    }
    add_speed_mod( "martial_art", _( "Martial Art" ), mabuff_speed_bonus() );
    if( world() != nullptr && has_trait( trait_SUNLIGHT_DEPENDENT ) &&
        !ccb::domains::game::is_in_sunlight( *world(), pos_bub() ) ) {
        add_speed_mod( "sunlight_dependent", _( "Sunlight Dependent" ),
                       -( ccb::domains::game::light_level( *world(), posz() ) >= 12 ? 5 : 10 ) );
    }
    const int pre_enchant_speed = static_cast<int>( body_state_.stat_modifiers.evaluate(
                                      ccb::sim::StatId::speed ) );
    const int prev_speed_bonus = pre_enchant_speed - base_speed;
    const int speed_bonus_with_enchant = std::round( enchantment_cache->modify_value(
            enchant_vals::mod::SPEED, pre_enchant_speed ) - base_speed );
    body_state_.enchantment_speed_bonus = speed_bonus_with_enchant - prev_speed_bonus;
    add_speed_mod( "enchantments", _( "Bio/Mut/Etc Effects" ), body_state_.enchantment_speed_bonus );
    const int post_enchant_speed = static_cast<int>( body_state_.stat_modifiers.evaluate(
                                       ccb::sim::StatId::speed ) );
    const int min_speed_bonus = static_cast<int>( -0.75 * base_speed );
    body_state_.stat_modifiers.add_source( ccb::sim::ModifierEntry{
        "penalty_cap", _( "Penalty Cap" ), ccb::sim::StatId::speed,
        ccb::sim::ModifierOp::min_clamp, static_cast<double>( base_speed + min_speed_bonus ), 100
    } );
    const int final_speed = static_cast<int>( body_state_.stat_modifiers.evaluate( ccb::sim::StatId::speed ) );
    if( final_speed > post_enchant_speed ) {
        body_state_.speed_bonus_effects.push_back( speed_bonus_effect{
            _( "Penalty Cap" ), final_speed - post_enchant_speed
        } );
    }
    set_speed_bonus( final_speed - base_speed );
}
