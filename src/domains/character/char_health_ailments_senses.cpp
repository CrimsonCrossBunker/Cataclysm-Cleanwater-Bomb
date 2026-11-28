
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <limits>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "action.h"
#include "activity_tracker.h"
#include "addiction.h"
#include "bionics.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_assert.h"
#include "cata_utility.h"
#include "lua_platform_hooks.h"
#include "character_attire.h"
#include "character_action_guard.h"
#include "color.h"
#include "coordinates.h"
#include "creature.h"
#include "damage.h"
#include "debug.h"
#include "disease.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "field_type.h"
#include "flag.h"
#include "fungal_effects.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "itype.h"
#include "line.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "mapdata.h"
#include "math_parser_diag_value.h"
#include "messages.h"
#include "mission.h"
#include "monster.h"
#include "morale.h"
#include "move_mode.h"
#include "mutation.h"
#include "options.h"
#include "output.h"
#include "pimpl.h"
#include "player_activity.h"
#include "point.h"
#include "ret_val.h"
#include "rng.h"
#include "skill.h"
#include "sleep.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "translation.h"
#include "translations.h"
#include "type_id.h"
#include "uistate.h"
#include "units.h"
#include "value_ptr.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "weather_type.h"
#include "weighted_list.h"
#include "wound.h"


static const efftype_id effect_alarm_clock( "alarm_clock" );
static const efftype_id effect_common_cold( "common_cold" );
static const efftype_id effect_cough_suppress( "cough_suppress" );
static const efftype_id effect_deaf( "deaf" );
static const efftype_id effect_disrupted_sleep( "disrupted_sleep" );
static const efftype_id effect_drunk( "drunk" );
static const efftype_id effect_flu( "flu" );
static const efftype_id effect_foodpoison( "foodpoison" );
static const efftype_id effect_lying_down( "lying_down" );
static const efftype_id effect_melatonin_sleep( "melatonin_sleep" );
static const efftype_id effect_narcosis( "narcosis" );
static const efftype_id effect_nausea( "nausea" );
static const efftype_id effect_pkill1_acetaminophen( "pkill1_acetaminophen" );
static const efftype_id effect_pkill1_generic( "pkill1_generic" );
static const efftype_id effect_pkill1_nsaid( "pkill1_nsaid" );
static const efftype_id effect_pkill2( "pkill2" );
static const efftype_id effect_pkill3( "pkill3" );
static const efftype_id effect_sleep( "sleep" );
static const efftype_id effect_slept_through_alarm( "slept_through_alarm" );
static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );
static const json_character_flag json_flag_ALARMCLOCK( "ALARMCLOCK" );
static const json_character_flag json_flag_BLIND( "BLIND" );
static const json_character_flag json_flag_DEAF( "DEAF" );
static const limb_score_id limb_score_vision( "vision" );
static const morale_type morale_food_good( "morale_food_good" );
static const morale_type morale_food_hot( "morale_food_hot" );
static const morale_type morale_honey( "morale_honey" );
static const morale_type morale_vomited( "morale_vomited" );
static const move_mode_id move_mode_prone( "prone" );
static const move_mode_id move_mode_walk( "walk" );
static const trait_id trait_CHLOROMORPH( "CHLOROMORPH" );
static const trait_id trait_DISRESISTANT( "DISRESISTANT" );
static const trait_id trait_M_SKIN3( "M_SKIN3" );
static const trait_id trait_PROF_FOODP( "PROF_FOODP" );
static const trait_id trait_ROOTS2( "ROOTS2" );
static const trait_id trait_ROOTS3( "ROOTS3" );
static const vitamin_id vitamin_calcium( "calcium" );
static const vitamin_id vitamin_iron( "iron" );

bool Character::is_deaf() const
{
    return get_effect_int( effect_deaf ) > 2 || worn_with_flag( flag_DEAF ) ||
           has_flag( json_flag_DEAF ) || has_effect( effect_narcosis ) ||
           ( has_trait( trait_M_SKIN3 ) &&
             get_map().has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, pos_bub() )
             && in_sleep_state() );
}

bool Character::is_mute() const
{
    return has_flag( flag_MUTE ) || worn_with_flag( flag_MUTE ) ||
           ( has_trait( trait_PROF_FOODP ) && !( is_wearing( itype_foodperson_mask ) ||
                   is_wearing( itype_foodperson_mask_on ) ) );
}

void Character::get_sick( bool is_flu )
{
    // Health is in the range [-200,200].
    // Diseases are half as common for every 50 health you gain.
    const float health_factor = std::pow( 2.0f, get_lifestyle() / 50.0f );
    const float env_factor = 2.0f + std::pow( get_env_resist( body_part_mouth ), 0.3f );
    const int disease_rarity = static_cast<int>( health_factor + env_factor );
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "disease_rarity = %d", disease_rarity );

    if( one_in( disease_rarity ) ) {
        // Normal people get sick about 2-4 times/year. If they are disease resistant, it's 1 time per year.
        const int base_diseases_per_year = has_trait( trait_DISRESISTANT ) ? 1 : 3;
        const time_duration immunity_duration = calendar::season_length() * 4 / base_diseases_per_year;

        bool already_has_flu = has_effect( effect_flu ) ||
                               count_queued_effects( "pre_flu" ) ||
                               count_queued_effects( "flu" );
        bool already_has_cold = has_effect( effect_common_cold ) ||
                                count_queued_effects( "pre_common_cold" ) ||
                                count_queued_effects( "common_cold" );

        if( is_flu && !already_has_flu ) {
            // Total duration of symptoms
            time_duration total_duration = rng( 3_days, 10_days );
            // Time before first symptoms
            time_duration incubation_period = rng( 18_hours, 36_hours );
            // Time from first symptoms to full blown disease
            time_duration warning_period = std::min( rng( 18_hours, 36_hours ), total_duration );

            add_msg_debug( debugmode::DF_CHAR_HEALTH, "Queuing flu: incubation %d h, warning %d h, total %d h",
                           to_hours<int>( incubation_period ),
                           to_hours<int>( warning_period ),
                           to_hours<int>( total_duration ) );

            queue_effect( "pre_flu", incubation_period, warning_period );
            queue_effect( "flu", incubation_period + warning_period, total_duration - warning_period );
            queue_effect( "flushot", incubation_period + total_duration, immunity_duration );

        } else if( !already_has_cold ) {
            // Total duration of symptoms
            time_duration total_duration = rng( 1_days, 14_days );
            // Time before first symptoms
            time_duration incubation_period = rng( 18_hours, 36_hours );
            // Time from first symptoms to full blown disease
            time_duration warning_period = std::min( rng( 18_hours, 36_hours ), total_duration );

            add_msg_debug( debugmode::DF_CHAR_HEALTH, "Queuing cold: incubation %d h, warning %d h, total %d h",
                           to_hours<int>( incubation_period ),
                           to_hours<int>( warning_period ),
                           to_hours<int>( total_duration ) );

            queue_effect( "pre_common_cold", incubation_period, warning_period );
            queue_effect( "common_cold", incubation_period + warning_period, total_duration - warning_period );
            queue_effect( "common_cold_immunity", incubation_period + total_duration, immunity_duration );
        }
    }
}

bool Character::is_blind() const
{
    return worn_with_flag( flag_BLIND ) ||
           has_flag( json_flag_BLIND ) || get_limb_score( limb_score_vision ) <= 0;
}

void Character::cough( bool harmful, int loudness )
{
    if( has_effect( effect_cough_suppress ) ) {
        return;
    }

    if( harmful ) {
        const int stam = get_stamina();
        const int malus = get_stamina_max() * 0.05; // 5% max stamina
        mod_stamina( -malus );
        if( stam < malus && x_in_y( malus - stam, malus ) && one_in( 20 ) ) {
            apply_damage( nullptr, body_part_torso, 1 );
        }
    }

    if( !is_npc() ) {
        add_msg( m_bad, _( "You cough heavily." ) );
    }
    sounds::sound( pos_bub(), loudness, sounds::sound_t::speech, _( "a hacking cough." ), false, "misc",
                   "cough" );

    mod_moves( -get_speed() * 0.8 );

    add_effect( effect_disrupted_sleep, 5_minutes );
}

void Character::wake_up()
{
    //Can't wake up if under anesthesia
    if( has_effect( effect_narcosis ) ) {
        return;
    }

    const bool was_sleeping = has_effect( effect_sleep );

    if( was_sleeping ) {
        // alarm was set and player hasn't slept through the alarm.
        if( has_effect( effect_alarm_clock ) && !has_effect( effect_slept_through_alarm ) ) {
            add_msg_if_player( _( "It looks like you woke up before your alarm." ) );
            // effects will be removed below.
        } else if( has_effect( effect_slept_through_alarm ) ) {
            if( has_flag( json_flag_ALARMCLOCK ) ) {
                add_msg_if_player( m_warning, _( "It looks like you've slept through your internal alarm…" ) );
            } else {
                add_msg_if_player( m_warning, _( "It looks like you've slept through the alarm…" ) );
            }
        }
    }

    // Do not remove effect_sleep or effect_alarm_clock now otherwise it invalidates an effect
    // iterator in player::process_effects().
    // We just set it for later removal (also happening in player::process_effects(), so no side
    // effects) with a duration of 0 turns.

    if( has_effect( effect_sleep ) ) {
        get_effect( effect_sleep ).set_duration( 0_turns );
        get_event_bus().send<event_type::character_wakes_up>( getID() );
    }
    if( has_effect( effect_melatonin_sleep ) ) {
        get_effect( effect_melatonin_sleep ).set_duration( 0_turns );
    }
    remove_effect( effect_slept_through_alarm );
    remove_effect( effect_lying_down );
    if( has_effect( effect_alarm_clock ) ) {
        get_effect( effect_alarm_clock ).set_duration( 0_turns );
    }
    recalc_sight_limits();

    if( movement_mode_is( move_mode_prone ) ) {
        set_movement_mode( move_mode_walk );
    }

    if( was_sleeping && is_avatar() ) {
        maybe_gain_insensitivity();
    }
}

void Character::vomit()
{
    const units::volume stomach_contents_before_vomit = metabolism_.stomach.contains();
    if( stomach_contents_before_vomit != 0_ml ) {
        // Remove all joy from previously eaten food and apply the penalty
        rem_morale( morale_food_good );
        rem_morale( morale_food_hot );
        // bears must suffer too
        rem_morale( morale_honey );
        // 1.5 times longer
        add_morale( morale_vomited, -2 * units::to_milliliter( stomach_contents_before_vomit / 50 ), -40,
                    90_minutes, 45_minutes, false );
    } else {
        add_msg_if_player( m_warning, _( "You retched, but your stomach is empty." ) );
    }
    get_event_bus().send<event_type::throws_up>( getID() );

    if( stomach_contents_before_vomit != 0_ml ) {
        get_map().add_field( adjacent_tile(), fd_bile, 1 );
        add_msg_player_or_npc( m_bad, _( "You throw up heavily!" ), _( "<npcname> throws up heavily!" ) );
    }
    // needed to ensure digesting vitamin_type::DRUGs are also emptied, even on an empty stomach.
    metabolism_.stomach.empty();


    if( !has_effect( effect_nausea ) ) {  // Prevents never-ending nausea
        const effect dummy_nausea( effect_source( this ), &effect_nausea.obj(), 0_turns,
                                   bodypart_str_id::NULL_ID(), false, 1, calendar::turn );
        add_effect( effect_nausea, std::max( dummy_nausea.get_max_duration() * units::to_milliliter(
                metabolism_.stomach.contains() ) / 21, dummy_nausea.get_int_dur_factor() ) );
    }

    mod_moves( -100 );
    for( auto &elem : *effects ) {
        for( auto &_effect_it : elem.second ) {
            effect &it = _effect_it.second;
            if( it.get_id() == effect_foodpoison ) {
                it.mod_duration( -30_minutes );
            } else if( it.get_id() == effect_drunk ) {
                it.mod_duration( rng( -10_minutes, -50_minutes ) );
            }
        }
    }
    remove_effect( effect_pkill1_generic );
    remove_effect( effect_pkill1_acetaminophen );
    remove_effect( effect_pkill1_nsaid );
    remove_effect( effect_pkill2 );
    remove_effect( effect_pkill3 );
    // Don't wake up when just retching
    if( stomach_contents_before_vomit > 0_ml ) {
        wake_up();
    }
}

void Character::clear_nutrition()
{
    metabolism_.consumption_history.clear();
}

/// Returns a weighted list of all mutation categories with current blood vitamin levels
weighted_int_list<mutation_category_id> Character::get_vitamin_weighted_categories() const
{
    weighted_int_list<mutation_category_id> weighted_output;
    for( const auto &elem : mutation_category_trait::get_all() ) {
        add_msg_debug( debugmode::DF_MUTATION, "get_vitamin_weighted_categories: category %s weight %d",
                       elem.second.id.c_str(), vitamin_get( elem.second.vitamin ) );
        weighted_output.add( elem.first, vitamin_get( elem.second.vitamin ) );
    }
    return weighted_output;
}

int Character::vitamin_RDA( const vitamin_id &vitamin, int amount ) const
{
    const double multiplier = vitamin_rate( vitamin ) * 100 / 1_days;
    return std::lround( amount * multiplier );
}

void Character::spores()
{
    map &here = get_map();
    fungal_effects fe;
    //~spore-release sound
    sounds::sound( pos_bub(), 10, sounds::sound_t::combat, _( "Pouf!" ), false, "misc", "puff" );
    for( const tripoint_bub_ms &sporep : here.points_in_radius( pos_bub(), 1 ) ) {
        if( sporep == pos_bub() ) {
            continue;
        }
        fe.fungalize( sporep, this, 0.25 );
    }
}

void Character::blossoms()
{
    // Player blossoms are shorter-ranged, but you can fire much more frequently if you like.
    sounds::sound( pos_bub(), 10, sounds::sound_t::combat, _( "Pouf!" ), false, "misc", "puff" );
    map &here = get_map();
    for( const tripoint_bub_ms &tmp : here.points_in_radius( pos_bub(), 2 ) ) {
        here.add_field( tmp, fd_fungal_haze, rng( 1, 2 ) );
    }
}

void Character::update_vitamins( const vitamin_id &vit )
{
    if( !needs_food() ) {
        return; // NPCs can only develop vitamin diseases if their needs are enabled
    }

    efftype_id def = vit.obj().deficiency();
    efftype_id exc = vit.obj().excess();

    int lvl = vit.obj().severity( vitamin_get( vit ) );
    if( lvl <= 0 ) {
        remove_effect( def );
    }
    if( lvl >= 0 ) {
        remove_effect( exc );
    }
    if( lvl > 0 ) {
        if( has_effect( def ) ) {
            get_effect( def ).set_intensity( lvl, is_avatar() );
        } else {
            add_effect( def, 1_turns, true, lvl );
        }
    }
    if( lvl < 0 ) {
        if( has_effect( exc ) ) {
            get_effect( exc ).set_intensity( -lvl, is_avatar() );
        } else {
            add_effect( exc, 1_turns, true, -lvl );
        }
    }
}

void Character::rooted_message() const
{
    if( ( has_trait( trait_ROOTS2 ) || has_trait( trait_ROOTS3 ) || has_trait( trait_CHLOROMORPH ) ) &&
        get_map().has_flag( ter_furn_flag::TFLAG_PLOWABLE, pos_bub() ) &&
        is_barefoot() ) {
        add_msg( m_info, _( "You sink your roots into the soil." ) );
    }
}

void Character::rooted()
// This assumes that daily Iron, Calcium, and Thirst needs should be filled at the same rate.
// Baseline humans need 96 Iron and Calcium, and 288 Thirst per day.
// Thirst level -40 puts it right in the middle of the 'Hydrated' zone.
// TODO: The rates for iron, calcium, and thirst should probably be pulled from the nutritional data rather than being hardcoded here, so that future balance changes don't break this.
{
    if( ( has_trait( trait_ROOTS2 ) || has_trait( trait_ROOTS3 ) || has_trait( trait_CHLOROMORPH ) ) &&
        get_map().has_flag( ter_furn_flag::TFLAG_PLOWABLE, pos_bub() ) && is_barefoot() ) {
        int time_to_full = 43200; // 12 hours
        if( has_trait( trait_ROOTS3 ) || has_trait( trait_CHLOROMORPH ) ) {
            time_to_full += -14400;    // -4 hours
        }
        if( x_in_y( 96, time_to_full ) ) {
            vitamin_mod( vitamin_iron, 1 );
            vitamin_mod( vitamin_calcium, 1 );
            mod_daily_health( 5, 50 );
        }
        if( get_thirst() > -40 && x_in_y( 288, time_to_full ) ) {
            mod_thirst( -1 );
        }
    }
}

bool Character::can_hear( const tripoint_bub_ms &source, const int volume ) const
{
    if( is_deaf() ) {
        return false;
    }

    // source is in-ear and at our square, we can hear it
    if( source == pos_bub() && volume == 0 ) {
        return true;
    }
    const int dist = rl_dist( source, pos_bub() );
    const float volume_multiplier = hearing_ability();
    return ( volume - get_weather().weather_id->sound_attn ) * volume_multiplier >= dist;
}

float Character::hearing_ability() const
{
    float volume_multiplier = 1.0f;

    volume_multiplier = enchantment_cache->modify_value( enchant_vals::mod::HEARING_MULT,
        volume_multiplier );

    if( has_effect( effect_deaf ) ) {
        // Scale linearly up to 30 minutes
        volume_multiplier *= ( 30_minutes - get_effect_dur( effect_deaf ) ) / 30_minutes;
    }

    return volume_multiplier;
}

double Character::vomit_mod()
{
    double mod = 1;

    mod = enchantment_cache->modify_value( enchant_vals::mod::VOMIT_MUL, mod );

    // If you're already nauseous, any food in your stomach greatly
    // increases chance of vomiting. Liquids don't provoke vomiting, though.
    if( metabolism_.stomach.contains() != 0_ml && has_effect( effect_nausea ) ) {
        mod *= get_effect_int( effect_nausea );
    }
    return mod;
}

void Character::environmental_revert_effect()
{
    metabolism_.addictions.clear();
    mind_.morale->clear();

    set_all_parts_hp_to_max();
    set_hunger( 0 );
    set_thirst( 0 );
    set_sleepiness( 0 );
    set_lifestyle( 0 );
    set_daily_health( 0 );
    set_stim( 0 );
    set_pain( 0 );
    set_painkiller( 0 );
    set_rad( 0 );

    recalc_sight_limits();
    calc_encumbrance();
}
