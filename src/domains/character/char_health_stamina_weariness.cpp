#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "domains/game/action.h"
#include "activities/activity_tracker.h"
#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event_bus.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/systems/game_constants.h"
#include "sim/world/world_runtime.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/math_parser_diag_value.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/character/morale.h"
#include "domains/movement/move_mode.h"
#include "domains/character/mutation.h"
#include "domains/worldgen/north_america_elevation.h"
#include "domains/systems/options.h"
#include "activities/player_activity.h"
#include "domains/systems/rng.h"
#include "domains/character/skill.h"
#include "domains/character/sleep.h"
#include "domains/systems/sounds.h"
#include "domains/character/stomach.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/vehicles/vehicle.h"
#include "domains/game/viewer.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/character/wound.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_crafting_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/character/character.h"
#include "domains/map/map.h"


static const bionic_id bio_gills( "bio_gills" );
static const bionic_id bio_synlungs( "bio_synlungs" );
static const character_modifier_id
character_modifier_move_mode_move_cost_mod( "move_mode_move_cost_mod" );
static const character_modifier_id
character_modifier_stamina_move_cost_mod( "stamina_move_cost_mod" );
static const character_modifier_id
character_modifier_stamina_recovery_breathing_mod( "stamina_recovery_breathing_mod" );
static const efftype_id effect_winded( "winded" );
static const json_character_flag json_flag_CANNOT_GAIN_WEARINESS( "CANNOT_GAIN_WEARINESS" );
static const json_character_flag json_flag_CARDIO_MIN_GUARANTE( "CARDIO_MIN_GUARANTE" );
static const json_character_flag json_flag_WALK_UNDERWATER( "WALK_UNDERWATER" );
static const json_character_flag json_flag_WATERWALKING( "WATERWALKING" );
static const skill_id skill_swimming( "swimming" );
static const trait_id trait_BADBACK( "BADBACK" );
static const trait_id trait_CHEMIMBALANCE( "CHEMIMBALANCE" );
static const trait_id trait_DEBUG_STAMINA( "DEBUG_STAMINA" );
static const trait_id trait_SLIMESPAWNER( "SLIMESPAWNER" );
static const trait_id trait_STRONGBACK( "STRONGBACK" );

int ccb::domains::character::weariness( const Character &char_self )
{
    // if we're magically inexhaustable or something, weariness is 0.
    if( char_self.has_flag( json_flag_CANNOT_GAIN_WEARINESS ) ) {
        return 0;
    } else {
        return char_self.metabolism().activity_history.weariness();
    }
}

int ccb::domains::character::weary_threshold( const Character &char_self )
{
    const int bmr = ccb::domains::character::base_bmr( char_self );
    int threshold = bmr * options_manager::get_option<float>( char_self.world() != nullptr ?
                    char_self.world()->options() : nullptr,
                    "WEARY_BMR_MULT" );
    // reduce by 1% per 14 points of sleepiness after 150 points
    threshold *= 1.0f - ( ( std::max( char_self.metabolism().sleepiness, -20 ) - 150 ) / 1400.0f );
    // Each 2 points of morale increase or decrease by 1%
    threshold *= 1.0f + ( char_self.get_morale_level() / 200.0f );
    // TODO: Hunger effects this

    return std::max( threshold, bmr / 10 );
}

std::pair<int, int> ccb::domains::character::weariness_transition_progress(
    const Character &char_self )
{
    // Mostly a duplicate of the below function. No real way to clean this up
    int amount = ccb::domains::character::weariness( char_self );
    int threshold = ccb::domains::character::weary_threshold( char_self );
    amount -= threshold * options_manager::get_option<float>( char_self.world() != nullptr ?
              char_self.world()->options() : nullptr,
              "WEARY_INITIAL_STEP" );
    // failsafe if threshold is zero; see #72242
    if( threshold == 0 ) {
        return { std::abs( amount ), threshold };
    } else {
        while( amount >= 0 ) {
            amount -= threshold;
            if( threshold > 20 ) {
                threshold *= options_manager::get_option<float>( char_self.world() != nullptr ?
                             char_self.world()->options() : nullptr,
                             "WEARY_THRESH_SCALING" );
            }
        }
    }

    // If we return the absolute value of the amount, it will work better
    // Because as it decreases, we will approach a transition
    return {std::abs( amount ), threshold};
}

int ccb::domains::character::weariness_level( const Character &char_self )
{
    int amount = ccb::domains::character::weariness( char_self );
    int threshold = ccb::domains::character::weary_threshold( char_self );
    int level = 0;
    amount -= threshold * options_manager::get_option<float>( char_self.world() != nullptr ?
              char_self.world()->options() : nullptr,
              "WEARY_INITIAL_STEP" );
    // failsafe if threshold is zero; see #72242
    if( threshold == 0 ) {
        return level;
    } else {
        while( amount >= 0 ) {
            amount -= threshold;
            if( threshold > 20 ) {
                threshold *= options_manager::get_option<float>( char_self.world() != nullptr ?
                             char_self.world()->options() : nullptr,
                             "WEARY_THRESH_SCALING" );
            }
            ++level;
        }
    }

    return level;
}


int ccb::domains::character::weariness_transition_level( const Character &char_self )
{
    int amount = ccb::domains::character::weariness( char_self );
    int threshold = ccb::domains::character::weary_threshold( char_self );
    amount -= threshold * options_manager::get_option<float>( char_self.world() != nullptr ?
              char_self.world()->options() : nullptr,
              "WEARY_INITIAL_STEP" );
    // failsafe if threshold is zero; see #72242
    if( threshold == 0 ) {
        return std::abs( amount );
    } else {
        while( amount >= 0 ) {
            amount -= threshold;
            if( threshold > 20 ) {
                threshold *= options_manager::get_option<float>( char_self.world() != nullptr ?
                             char_self.world()->options() : nullptr,
                             "WEARY_THRESH_SCALING" );
            }
        }
    }

    return std::abs( amount );
}

float ccb::domains::character::maximum_exertion_level( const Character &char_self )
{
    switch( ccb::domains::character::weariness_level( char_self ) ) {
        case 0:
            return EXPLOSIVE_EXERCISE;
        case 1:
            return EXTRA_EXERCISE;
        case 2:
            return ACTIVE_EXERCISE;
        case 3:
            return BRISK_EXERCISE;
        case 4:
            return MODERATE_EXERCISE;
        case 5:
            return LIGHT_EXERCISE;
        default:
            return NO_EXERCISE;
    }
}

float ccb::domains::character::exertion_adjusted_move_multiplier( const Character &char_self,
        float level )
{
    // The default value for level is -1.0
    // And any values we get that are negative or 0
    // will cause incorrect behavior
    if( level <= 0 ) {
        level = char_self.metabolism().activity_history.activity( calendar::now( char_self.world() ),
                char_self.in_sleep_state() );
    }
    // CTLG #2759 (cb55321e, aattss), CC-BY-SA-3.0:
    // Exertion levels are calculated out of 10, not 12. max is 10 for explosive activity.
    const float max = std::min( 10.0f, ccb::domains::character::maximum_exertion_level( char_self ) );
    if( level < max ) {
        return 1.0f;
    }
    return max / std::min( 10.0f, level );
}


int Character::get_stamina() const
{
    if( !simulates_stamina_and_cardio() ) {
        // No point in doing a bunch of checks on NPCs for now since they can't use stamina.
        return get_stamina_max();
    }
    return metabolism_.stamina;
}

int Character::get_stamina_max() const
{
    if( !simulates_stamina_and_cardio() ) {
        // No point in doing a bunch of checks on NPCs for now since they can't use stamina.
        return 10000;
    }
    // Since adding cardio, 'player_max_stamina' is really 'base max stamina' and gets further modified
    // by your CV fitness.  Name has been kept this way to avoid needing to change the code.
    // Default base maximum stamina and cardio scaling are defined in data/core/external_options.data.lua
    static const std::string player_max_stamina( "PLAYER_MAX_STAMINA_BASE" );
    static const std::string player_cardiofit_stamina_scale( "PLAYER_CARDIOFIT_STAMINA_SCALING" );

    // Cardiofit stamina mod defaults to 5, and get_cardiofit() should return a value in the vicinity
    // of 1000-3000, so this should add somewhere between 3000 to 15000 stamina.
    const options_manager *const opts = world() != nullptr ? world()->options() : nullptr;
    int max_stamina = options_manager::get_option<int>( opts, player_max_stamina ) +
                      options_manager::get_option<int>( opts, player_cardiofit_stamina_scale ) *
                      ccb::domains::character::get_cardiofit( *this );
    max_stamina = enchantment_cache->modify_value( enchant_vals::mod::MAX_STAMINA, max_stamina );

    return max_stamina;
}

void Character::set_stamina( int new_stamina )
{
    metabolism_.stamina = new_stamina;
}

void Character::mod_stamina( int mod )
{
    // TODO: Make NPCs smart enough to use stamina
    if( !simulates_stamina_and_cardio() || has_trait( trait_DEBUG_STAMINA ) ) {
        return;
    }

    float quarter_thresh = 0.25 * get_stamina_max();
    float half_thresh = 0.5 * get_stamina_max();

    int quarter_stam_counter = get_value( "quarter_stam_counter" ).dbl();

    if( metabolism_.stamina > half_thresh && metabolism_.stamina + mod < half_thresh ) {
        set_value( "got_to_half_stam", "true" );
    }

    if( metabolism_.stamina > quarter_thresh && metabolism_.stamina + mod < quarter_thresh &&
        quarter_stam_counter < 5 ) {
        quarter_stam_counter++;
        set_value( "quarter_stam_counter", quarter_stam_counter );
        mod_daily_health( 1, 5 );
    }

    metabolism_.stamina += mod;
    if( metabolism_.stamina < 0 ) {
        for( const bodypart_id &bp : get_all_body_parts() ) {
            if( !bp->windage_effect.is_null() ) {
                add_effect( bp->windage_effect, 10_turns, bp );
            }
        }
    }
    metabolism_.stamina = clamp( metabolism_.stamina, 0, get_stamina_max() );
}

void ccb::domains::character::burn_move_stamina( Character &char_self,  int moves )
{
    map &here = char_self.active_map();
    int overburden_percentage = 0;
    //add half the difference between current stored kcal weight and healthy stored kcal weight to weight of carried gear
    units::mass fat_penalty = units::from_kilogram( 0.5f * std::max( 0.0f,
                              ( char_self.get_healthy_kcal() - char_self.get_stored_kcal() ) / KCAL_PER_KG ) );
    units::mass current_weight = char_self.weight_carried() + fat_penalty;
    // Make it at least 1 gram to avoid divide-by-zero warning
    units::mass max_weight = std::max( char_self.weight_capacity(), 1_gram );
    if( current_weight > max_weight ) {
        overburden_percentage = ( current_weight - max_weight ) * 100 / max_weight;
    }

    int burn_ratio = options_manager::get_option<int>( char_self.world() != nullptr ?
                     char_self.world()->options() : nullptr,
                     "PLAYER_BASE_STAMINA_BURN_RATE" );
    for( const bionic_id &bid : ccb::domains::character::get_bionic_fueled_with_muscle( char_self ) ) {
        if( ccb::domains::character::has_active_bionic( char_self,  bid ) ) {
            burn_ratio = burn_ratio * 2 - 3;
        }
    }
    burn_ratio += overburden_percentage;

    ///\EFFECT_SWIMMING decreases stamina burn when swimming
    //Appropriate traits let you walk along the bottom without getting as tired
    if( here.has_flag( ter_furn_flag::TFLAG_DEEP_WATER, char_self.pos_bub( here ) ) &&
        !char_self.has_flag( json_flag_WATERWALKING ) &&
        ( !char_self.has_flag( json_flag_WALK_UNDERWATER ) ||
          here.has_flag( ter_furn_flag::TFLAG_GOES_DOWN, char_self.pos_bub( here ) ) ) &&
        !here.has_flag_furn( "BRIDGE", char_self.pos_bub( here ) ) &&
        !( char_self.body_state().in_vehicle &&
           here.veh_at( char_self.pos_bub( here ) )->vehicle().can_float( here ) ) ) {
        burn_ratio += 100 / std::pow( 1.1, char_self.get_skill_level( skill_swimming ) );
    }

    burn_ratio *= char_self.body_state().move_mode->stamina_mult();
    ccb::domains::character::burn_energy_legs( char_self,
            -( ( moves * burn_ratio ) / 100.0 ) * ccb::domains::character::get_modifier( char_self,
                    character_modifier_stamina_move_cost_mod ) * ccb::domains::character::get_modifier( char_self,
                            character_modifier_move_mode_move_cost_mod ) );
    add_msg_debug( debugmode::DF_CHARACTER, "Stamina burn: %d", -( ( moves * burn_ratio ) / 100 ) );
    // Chance to suffer pain if overburden and stamina runs out or has trait BADBACK
    // Starts at 1 in 25, goes down by 5 for every 50% more carried
    if( ( current_weight > max_weight ) && ( char_self.has_trait( trait_BADBACK ) ||
            char_self.get_stamina() == 0 ) &&
        ccb::sim::random::chance( char_self.world(),  35 - 5 * current_weight / ( max_weight / 2 ) ) ) {
        char_self.add_msg_if_player( m_bad, _( "Your body strains under the weight!" ) );
        // 1 more pain for every 800 grams more (5 per extra STR needed)
        if( ( ( current_weight - max_weight ) / 800_gram > char_self.get_pain() &&
              char_self.get_pain() < 100 ) ) {
            char_self.mod_pain( 1 );
        }
    }
}

void ccb::domains::character::update_stamina( Character &char_self,  int turns )
{
    static const std::string player_base_stamina_regen_rate( "PLAYER_BASE_STAMINA_REGEN_RATE" );
    const float base_regen_rate = options_manager::get_option<float>( char_self.world() != nullptr ?
                                  char_self.world()->options() : nullptr,
                                  player_base_stamina_regen_rate );
    // Your stamina regen rate works as a function of how fit you are compared to your body size.
    // This allows it to scale more quickly than your stamina, so that at higher fitness levels you
    // recover stamina faster.
    const float effective_regen_rate = base_regen_rate * ccb::domains::character::get_cardiofit(
                                           char_self ) / ccb::domains::character::get_cardio_acc_base( char_self );
    const int current_stim = char_self.get_stim();
    // Values above or below normal will increase or decrease stamina regen
    const float mod_regen = char_self.enchantment_cache->modify_value(
                                enchant_vals::mod::STAMINA_REGEN_MOD, 0 );
    // Mutated stamina works even when winded
    const float base_multiplier = mod_regen + ( char_self.has_effect( effect_winded ) ? 0.1f : 1.0f );
    // Ensure multiplier is at least 0.1
    const float stamina_multiplier = std::max<float>( 0.1f, base_multiplier );

    // Recover some stamina every turn. Start with zero, then increase recovery factor based on
    // mutations, stimulants, and bionics before rolling random recovery based on this factor.
    float stamina_recovery = 0.0f;
    // But mouth encumbrance interferes, even with mutated stamina.
    stamina_recovery += stamina_multiplier * std::max( 1.0f,
                        effective_regen_rate * ccb::domains::character::get_modifier( char_self,
                                character_modifier_stamina_recovery_breathing_mod ) );
    // only apply stim-related and mutant stamina boosts if you don't have bionic lungs
    if( !char_self.has_bionic( bio_synlungs ) ) {
        const ccb::sim::WorldRuntime *const wr = char_self.world();
        if( wr != nullptr && north_america::elevation_active( wr ) &&
            wr->active_map_context() != nullptr && wr->current_map().inbounds( char_self.pos_bub() ) ) {
            const double height = north_america::occupant_altitude( wr->current_map(), char_self.pos_bub() );
            stamina_recovery *= std::min( 1.0, north_america::pressure_ratio_at_height( height ) );
        }
        stamina_recovery = char_self.enchantment_cache->modify_value( enchant_vals::mod::REGEN_STAMINA,
                           stamina_recovery );
        // TODO: recovering stamina causes hunger/thirst/sleepiness.
        // TODO: Tiredness slowing recovery

        // stim recovers stamina (or impairs recovery)
        if( current_stim > 0 ) {
            // TODO: Make stamina recovery with stims cost health
            stamina_recovery += std::min( 5.0f, current_stim / 15.0f );
        } else if( current_stim < 0 ) {
            // Affect it less near 0 and more near full
            // Negative stim kill at -200
            // At -100 stim it inflicts -20 malus to regen at 100%  stamina,
            // effectivly countering stamina gain of default 20,
            // at 50% stamina its -10 (50%), cuts by 25% at 25% stamina
            stamina_recovery += current_stim / 5.0f * char_self.get_stamina() / char_self.get_stamina_max();
        }
    }
    const int max_stam = char_self.get_stamina_max();
    if( char_self.get_power_level() >= 3_kJ &&
        ccb::domains::character::has_active_bionic( char_self,  bio_gills ) ) {
        int bonus = std::min<int>( units::to_kilojoule( char_self.get_power_level() ) / 3,
                                   max_stam - char_self.get_stamina() - stamina_recovery * turns );
        // so the effective recovery is up to 5x default
        bonus = std::min( bonus, 4 * static_cast<int>( effective_regen_rate ) );
        if( bonus > 0 ) {
            stamina_recovery += bonus;
            bonus /= 10;
            bonus = std::max( bonus, 1 );
            ccb::domains::character::mod_power_level( char_self,
                    units::from_kilojoule( static_cast<std::int64_t>( -bonus ) ) );
        }
    }

    // Roll to determine actual stamina recovery over this period
    int recover_amount = std::ceil( stamina_recovery * turns );
    char_self.mod_stamina( recover_amount );
    add_msg_debug( debugmode::DF_CHARACTER, "Stamina recovery: %d", recover_amount );

    // Cap at max
    char_self.set_stamina( std::min( std::max( char_self.get_stamina(), 0 ), max_stam ) );
}

int ccb::domains::character::get_cardiofit( const Character &char_self )
{
    if( !char_self.simulates_stamina_and_cardio() ) {
        // No point in doing a bunch of checks on NPCs for now since they can't use cardio.
        return 2 * ccb::domains::character::get_cardio_acc_base( char_self );
    }

    const int cardio_base = ccb::domains::character::get_cardio_acc( char_self );

    // Ench mod contains the base 1.0f for all modifiers
    const float ench_mod = char_self.enchantment_cache->modify_value(
                               enchant_vals::mod::CARDIO_MULTIPLIER, 1 );
    // 1 point of athletics skill = 1% more cardio, up to 10% cardio
    const float athletics_mod = char_self.get_skill_level( skill_swimming ) / 100.0f;
    // At some point we might have proficiencies that affect this.
    const float prof_mod = 0.0f;
    // 10 points of health = 1% cardio, up to 20% cardio
    float health_mod = char_self.get_lifestyle() / 1000.0f;

    // Negative effects of health are doubled, up to 40% cardio
    if( health_mod < 0.0f ) {
        health_mod *= 2.0f;
    }

    // Add up all of our cardio mods.
    float cardio_modifier = ench_mod + athletics_mod + prof_mod + health_mod;
    if( char_self.has_bionic( bio_synlungs ) ) {
        // If you have synthetic lung bionics, your cardioaccuracy multiplier will be calculated using a special algorithm.
        cardio_modifier = ( 2.5f + cardio_modifier + ench_mod ) / 3.0f;
    }

    // Modify cardio accumulator by our cardio mods.
    const int cardio_fitness = static_cast<int>( cardio_base * cardio_modifier );

    if( char_self.has_flag( json_flag_CARDIO_MIN_GUARANTE ) ) {
        // If you have synthetic lung bionics, your cardioaccuracy will have a minimum guaranteed value.
        if( cardio_fitness < 3 * ccb::domains::character::get_cardio_acc_base( char_self ) ) {
            return 3 * ccb::domains::character::get_cardio_acc_base( char_self );
        }
    }

    return cardio_fitness;
}

int ccb::domains::character::get_cardio_acc( const Character &char_self )
{
    return char_self.metabolism().cardio_acc;
}

void ccb::domains::character::set_cardio_acc( Character &char_self,  int ncardio_acc )
{
    char_self.metabolism().cardio_acc = ncardio_acc;
}

void ccb::domains::character::reset_cardio_acc( Character &char_self )
{
    ccb::domains::character::set_cardio_acc( char_self,
            ccb::domains::character::get_cardio_acc_base( char_self ) );
}

int ccb::domains::character::get_cardio_acc_base( const Character &char_self )
{
    return char_self.metabolism().base_cardio_acc;
}



int ccb::domains::character::heartrate_bpm( const Character &char_self )
{
    //Dead have no heartbeat usually and no heartbeat in omnicell
    if( char_self.is_dead_state() || char_self.has_trait( trait_SLIMESPAWNER ) ) {
        return 0;
    }

    int average_heartbeat = char_self.body_state().avg_nat_bpm *
                            ccb::domains::character::get_heartrate_index( char_self );

    // minor moment-to-moment variation
    average_heartbeat += ccb::sim::random::range( char_self.world(),  -5, 5 );

    //Chemical imbalance makes this less predictable. It's possible this range needs tweaking
    if( char_self.has_trait( trait_CHEMIMBALANCE ) ) {
        average_heartbeat += ccb::sim::random::range( char_self.world(),  -15, 15 );
    }

    return average_heartbeat;
}


stat_mod ccb::domains::character::get_weight_penalty( const Character &char_self )
{
    stat_mod ret;
    const float bmi = char_self.get_bmi_fat();
    ret.strength = std::floor( ( 1.0f - ( bmi / character_weight_category::normal ) ) *
                               char_self.get_str_base() );
    ret.dexterity = std::floor( ( character_weight_category::normal - bmi ) * 3.0f );
    ret.intelligence = ret.dexterity;
    return ret;
}




int ccb::domains::character::get_lift_str( const Character &char_self )
{
    int str = ccb::domains::character::get_arm_str( char_self );
    if( char_self.has_trait( trait_STRONGBACK ) ) {
        str *= 1.35;
    } else if( char_self.has_trait( trait_BADBACK ) ) {
        str /= 1.35;
    }
    return str;
}

int ccb::domains::character::get_lift_assist( const Character &char_self )
{
    int result = 0;
    for( const Character *guy : ccb::domains::character::get_crafting_helpers( char_self ) ) {
        result += ccb::domains::character::get_lift_str( *( guy ) );
    }
    return result;
}
