#include <activity_tracker.h>
#include <body_part_set.h>
#include <bodypart.h>
#include <character_id.h>
#include <compatibility.h>
#include <craft_command.h>
#include <creature.h>
#include <damage.h>
#include <flat_set.h>
#include <global_vars.h>
#include <grab.h>
#include <item_source.h>
#include <kill_statistics.h>
#include <lua_platform_state.h>
#include <memory_fast.h>
#include <pimpl.h>
#include <player_activity.h>
#include <pocket_type.h>
#include <point.h>
#include <ranged.h>
#include <safe_reference.h>
#include <sleep.h>
#include <subbodypart.h>
#include <tool_activity_target.h>
#include <type_id.h>
#include <visitable.h>
#include <weighted_list.h>

#include "character_action_guard.h"
#include "item_activation.h"
#include "item_consumption.h"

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

#include "action.h"
#include "activity_actor.h"
#include "activity_actor_definitions.h"
#include "addiction.h"
#include "anatomy.h"
#include "avatar_action.h"
#include "bionics.h"
#include "bonuses.h"
#include "cached_options.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_attire.h"
#include "character_martial_arts.h"
#include "city.h"
#include "clone_ptr.h"
#include "color.h"
#include "combat_training.h"
#include "coordinates.h"
#include "craft_reservation.h"
#include "creature_tracker.h"
#include "current_map.h"
#include "debug.h"
#include "dialogue.h"
#include "display.h"
#include "effect.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "faction.h"
#include "fault.h"
#include "field.h"
#include "field_type.h"
#include "flag.h"
#include "game_constants.h"
#include "inventory.h"
#include "item_location.h"
#include "item_pocket.h"
#include "item_reload.h"
#include "item_repair.h"
#include "item_stack.h"
#include "itype.h"
#include "iuse_actor.h"
#include "line.h"
#include "lua_platform_hooks.h"
#include "lua_platform_runtime.h"
#include "magic.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "map_scale_constants.h"
#include "map_selector.h"
#include "mapdata.h"
#include "martialarts.h"
#include "math_defines.h"
#include "math_parser_diag_value.h"
#include "memorial_logger.h"
#include "messages.h"
#include "monster.h"
#include "morale.h"
#include "move_mode.h"
#include "mtype.h"
#include "mutation.h"
#include "omdata.h"
#include "options.h"
#include "output.h"
#include "overlay_ordering.h"
#include "overmap_types.h"
#include "overmapbuffer.h"
#include "pathfinding.h"
#include "profession.h"
#include "proficiency.h"
#include "recipe_dictionary.h"
#include "requirements.h"
#include "ret_val.h"
#include "riding_config.h"
#include "rng.h"
#include "scenario.h"
#include "scent_map.h"
#include "skill.h"
#include "sounds.h"
#include "stomach.h"
#include "string_formatter.h"
#include "submap.h"  // IWYU pragma: keep
#include "temp_crafting_inventory.h"
#include "translation.h"
#include "translations.h"
#include "trap.h"
#include "units.h"
#include "value_ptr.h"
#include "veh_type.h"
#include "vehicle_selector.h"
#include "viewer.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "weather.h"
#include "worldfactory.h"


static const character_modifier_id character_modifier_swim_mod( "swim_mod" );
static const efftype_id effect_depressants( "depressants" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_happy( "happy" );
static const efftype_id effect_irradiated( "irradiated" );
static const efftype_id effect_pkill( "pkill" );
static const efftype_id effect_sad( "sad" );
static const efftype_id effect_sleep_deprived( "sleep_deprived" );
static const efftype_id effect_stim( "stim" );
static const efftype_id effect_stim_overdose( "stim_overdose" );
static const json_character_flag json_flag_WEBBED_FEET( "WEBBED_FEET" );
static const json_character_flag json_flag_WEBBED_HANDS( "WEBBED_HANDS" );
static const skill_id skill_swimming( "swimming" );
static const trait_id trait_ARACHNID_ARMS( "ARACHNID_ARMS" );
static const trait_id trait_ARACHNID_ARMS_OK( "ARACHNID_ARMS_OK" );
static const trait_id trait_CHITIN2( "CHITIN2" );
static const trait_id trait_CHITIN3( "CHITIN3" );
static const trait_id trait_CHITIN_FUR3( "CHITIN_FUR3" );
static const trait_id trait_INSECT_ARMS( "INSECT_ARMS" );
static const trait_id trait_INSECT_ARMS_OK( "INSECT_ARMS_OK" );
static const trait_id trait_PAWS( "PAWS" );
static const trait_id trait_PAWS_LARGE( "PAWS_LARGE" );
static const trait_id trait_STIMBOOST( "STIMBOOST" );
static const trait_id trait_THICK_SCALES( "THICK_SCALES" );
static const trait_id trait_WHISKERS( "WHISKERS" );
static const trait_id trait_WHISKERS_RAT( "WHISKERS_RAT" );

void Character::queue_effect( const std::string &name, const time_duration &delay,
                              const time_duration &effect_duration )
{
    metabolism_.queued_effects.push_back( delayed_effect{
        name, calendar::turn + delay, effect_duration
    } );
}

int Character::count_queued_effects( const std::string &effect ) const
{
    return std::count_if( metabolism_.queued_effects.begin(), metabolism_.queued_effects.end(),
    [&effect]( const delayed_effect & entry ) {
        return entry.effect == effect;
    } );
}

void Character::init_new_character()
{
    const scenario *scen = get_scenario();
    if( scen && scen->has_platform_start_handler() ) {
        cata::lua_platform::invoke_character_start_handler(
            "scenario", scen->ident().str(), scen->platform_start_mod(),
            scen->platform_start_handler(), *this );
    }

    const profession *prof = get_profession();
    if( prof && prof->has_platform_start_handler() ) {
        cata::lua_platform::invoke_character_start_handler(
            "profession", prof->ident().str(), prof->platform_start_mod(),
            prof->platform_start_handler(), *this );
    }

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const character_action_guard lifetime( *this );
    cata::lua_platform::notify_character_ready( *this, true );
    if( !lifetime ) {
        return;
    }
#endif
    process_turn_tasks();
}

void Character::init_existing_character()
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::notify_character_ready( *this, false );
#endif
}

void Character::notify_conditions_changed()
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::notify_character_conditions_changed( *this );
#endif
}

void Character::process_turn_tasks()
{
    const time_point now = calendar::turn;
    std::vector<delayed_effect> due_effects;
    std::vector<delayed_effect> pending_effects;
    pending_effects.reserve( metabolism_.queued_effects.size() );
    for( delayed_effect &entry : metabolism_.queued_effects ) {
        if( entry.due <= now ) {
            due_effects.push_back( std::move( entry ) );
        } else {
            pending_effects.push_back( std::move( entry ) );
        }
    }
    metabolism_.queued_effects = std::move( pending_effects );
    std::stable_sort( due_effects.begin(), due_effects.end(),
    []( const delayed_effect & lhs, const delayed_effect & rhs ) {
        return lhs.due < rhs.due;
    } );
    for( const delayed_effect &entry : due_effects ) {
        const character_action_guard lifetime( *this );
        add_effect( efftype_id( entry.effect ), entry.duration );
        if( !lifetime ) {
            return;
        }
    }
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::process_character_turn_tasks( *this );
#endif
}

void Character::clear_turn_tasks()
{
    metabolism_.queued_effects.clear();
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    cata::lua_platform::clear_character_turn_tasks( *this );
#endif
}


void Character::mod_stat( const std::string &stat, float modifier )
{
    if( stat == "thirst" ) {
        mod_thirst( modifier );
    } else if( stat == "sleepiness" ) {
        mod_sleepiness( modifier );
    } else if( stat == "oxygen" ) {
        metabolism_.oxygen += modifier;
    } else if( stat == "stamina" ) {
        mod_stamina( modifier );
    } else if( stat == "str" ) {
        mod_str_bonus( modifier );
    } else if( stat == "dex" ) {
        mod_dex_bonus( modifier );
    } else if( stat == "per" ) {
        mod_per_bonus( modifier );
    } else if( stat == "int" ) {
        mod_int_bonus( modifier );
    } else if( stat == "healthy" ) {
        mod_livestyle( modifier );
    } else if( stat == "sensitive" ) {
        mod_sensitive( static_cast<int>( modifier ) );
    } else if( stat == "sensitive_mod" ) {
        mod_sensitive_mod( static_cast<int>( modifier ) );
    } else if( stat == "hunger" ) {
        mod_hunger( modifier );
    } else {
        Creature::mod_stat( stat, modifier );
    }
}


int Character::swim_speed() const
{
    int ret;
    if( is_mounted() ) {
        monster *mon = body_state_.mounted_creature.get();
        // no difference in swim speed by monster type yet.
        // TODO: difference in swim speed by monster type.
        // No monsters are currently mountable and can swim, though mods may allow this.
        if( mon->swims() ) {
            ret = 25;
            ret += get_weight() / 120_gram - 50 * ( mon->get_size() - 1 );
            return ret;
        }
    }
    const body_part_set usable = exclusive_flag_coverage( flag_ALLOWS_NATURAL_ATTACKS );
    float hand_bonus_mult = ( usable.test( body_part_hand_l ) ? 0.5f : 0.0f ) +
                            ( usable.test( body_part_hand_r ) ? 0.5f : 0.0f );

    // base swim speed.
    int current_str = get_str();
    float swim_speed_mult = enchantment_cache->modify_value( enchant_vals::mod::MOVECOST_SWIM_MOD, 1 );
    ret = ( 440 * swim_speed_mult ) + weight_carried() /
          ( 60_gram / swim_speed_mult ) - 50 * get_skill_level( skill_swimming );
    /** @EFFECT_STR increases swim speed bonus from PAWS */
    if( has_trait( trait_PAWS ) ) {
        ret -= hand_bonus_mult * ( 20 + current_str * 3 );
    }
    /** @EFFECT_STR increases swim speed bonus from PAWS_LARGE */
    if( has_trait( trait_PAWS_LARGE ) ) {
        ret -= hand_bonus_mult * ( 20 + current_str * 4 );
    }
    /** @EFFECT_STR increases swim speed bonus from swim_fins */
    if( worn_with_flag( flag_FIN, body_part_foot_l ) ||
        worn_with_flag( flag_FIN, body_part_foot_r ) ) {
        if( worn_with_flag( flag_FIN, body_part_foot_l ) &&
            worn_with_flag( flag_FIN, body_part_foot_r ) ) {
            ret -= ( 15 * current_str );
        } else {
            ret -= ( 15 * current_str ) / 2;
        }
    }
    /** @EFFECT_STR increases swim speed bonus from WEBBED and WEBBED_FEET */
    float webbing_factor = 60 + current_str * 5;
    if( has_flag( json_flag_WEBBED_HANDS ) ) {
        ret -= hand_bonus_mult * webbing_factor * 0.5f;
    }
    if( has_flag( json_flag_WEBBED_FEET ) && is_barefoot() ) {
        ret -= webbing_factor * 0.5f;
    }
    /** @EFFECT_SWIMMING increases swim speed */
    ret *= get_modifier( character_modifier_swim_mod );
    ret += inventory_.worn.swim_modifier( round( get_skill_level( skill_swimming ) ) );
    /** @EFFECT_STR increases swim speed */

    /** @EFFECT_DEX increases swim speed */
    ret -= current_str * 6 + get_dex() * 4;
    if( worn_with_flag( flag_FLOTATION ) ) {
        ret = std::min( ret, 400 );
        ret = std::max( ret, 200 );
    }
    // If (ret > 500), we can not swim; so do not apply the underwater bonus.
    if( underwater && ret < 500 ) {
        ret -= 50;
    }

    ret += body_state_.move_mode->swim_speed_mod();

    if( ret < 30 ) {
        ret = 30;
    }
    return ret;
}

bool Character::is_on_ground() const
{
    return ( !enough_working_legs() && !inventory_.weapon.has_flag( flag_CRUTCHES ) ) ||
           has_effect( effect_downed ) || is_prone();
}



void Character::normalize()
{
    Creature::normalize();

    metabolism_.activity_history.weary_clear();
    progression_.martial_arts_data->reset_style();
    inventory_.weapon = item( itype_id::NULL_ID(), calendar::turn_zero );

    set_body();
    recalc_hp();
    set_all_parts_temp_conv( BODYTEMP_NORM );
    set_stamina( get_stamina_max() );
    metabolism_.oxygen = get_oxygen_max();
}



void Character::reset_stats()
{
    for( const ccb::sim::StatId stat : {
             ccb::sim::StatId::str, ccb::sim::StatId::dex,
             ccb::sim::StatId::per, ccb::sim::StatId::intel
         } ) {
        body_state_.stat_modifiers.remove_sources_by_prefix( stat, "reset_stats:" );
    }

    const int current_stim = get_stim();

    // Trait / mutation buffs
    if( has_trait( trait_THICK_SCALES ) ) {
        add_miss_reason( _( "Your thick scales get in the way." ), 2 );
    }
    if( has_trait( trait_CHITIN2 ) || has_trait( trait_CHITIN3 ) || has_trait( trait_CHITIN_FUR3 ) ) {
        add_miss_reason( _( "Your chitin gets in the way." ), 1 );
    }
    if( has_trait( trait_INSECT_ARMS ) ) {
        add_miss_reason( _( "Your insect limbs get in the way." ), 2 );
    }
    if( has_trait( trait_INSECT_ARMS_OK ) ) {
        if( !wearing_fitting_on( bodypart_id( "torso" ) ) ) {
            add_stat_modifier( ccb::sim::StatId::dex, "reset_stats:trait:insect_arms_ok",
                               "Insect Arms", 1 );
        } else {
            add_miss_reason( _( "Your clothing restricts your insect arms." ), 1 );
        }
    }
    if( has_flag( json_flag_WEBBED_HANDS ) ) {
        add_miss_reason( _( "Your webbed hands get in the way." ), 1 );
    }
    if( has_trait( trait_ARACHNID_ARMS ) ) {
        add_miss_reason( _( "Your arachnid limbs get in the way." ), 4 );
    }
    if( has_trait( trait_ARACHNID_ARMS_OK ) ) {
        if( !wearing_fitting_on( bodypart_id( "torso" ) ) ) {
            add_stat_modifier( ccb::sim::StatId::dex, "reset_stats:trait:arachnid_arms_ok",
                               "Arachnid Arms", 2 );
        } else {
            add_miss_reason( _( "Your clothing constricts your arachnid limbs." ), 2 );
        }
    }
    const auto set_fake_effect_dur = [this]( const efftype_id & type, const time_duration & dur ) {
        effect &eff = get_effect( type );
        if( eff.get_duration() == dur ) {
            return;
        }

        if( eff.is_null() && dur > 0_turns ) {
            add_effect( type, dur, true );
        } else if( dur > 0_turns ) {
            eff.set_duration( dur );
        } else {
            remove_effect( type );
        }
    };
    // Painkiller
    set_fake_effect_dur( effect_pkill, 1_turns * get_painkiller() );

    // Pain
    if( get_perceived_pain() > 0 ) {
        const stat_mod ppen = get_pain_penalty();
        body_state_.ppen_str = ppen.strength;
        body_state_.ppen_dex = ppen.dexterity;
        body_state_.ppen_int = ppen.intelligence;
        body_state_.ppen_per = ppen.perception;
        body_state_.ppen_spd = ppen.speed;
        add_stat_modifier( ccb::sim::StatId::str, "reset_stats:pain", "Pain", -body_state_.ppen_str );
        add_stat_modifier( ccb::sim::StatId::dex, "reset_stats:pain", "Pain", -body_state_.ppen_dex );
        add_stat_modifier( ccb::sim::StatId::intel, "reset_stats:pain", "Pain", -body_state_.ppen_int );
        add_stat_modifier( ccb::sim::StatId::per, "reset_stats:pain", "Pain", -body_state_.ppen_per );
        if( ppen.dexterity > 0 ) {
            add_miss_reason( _( "Your pain distracts you!" ), static_cast<unsigned>( ppen.dexterity ) );
        }
    } else {
        body_state_.ppen_str = 0;
        body_state_.ppen_dex = 0;
        body_state_.ppen_int = 0;
        body_state_.ppen_per = 0;
        body_state_.ppen_spd = 0;
    }

    // Radiation
    set_fake_effect_dur( effect_irradiated, 1_turns * get_rad() );
    // Morale
    const int morale_lvl = get_morale_level();
    set_fake_effect_dur( effect_happy, 1_turns * morale_lvl );
    set_fake_effect_dur( effect_sad, 1_turns * -morale_lvl );

    // Stimulants
    set_fake_effect_dur( effect_stim, 1_turns * current_stim );
    set_fake_effect_dur( effect_depressants, 1_turns * -current_stim );
    if( has_trait( trait_STIMBOOST ) ) {
        set_fake_effect_dur( effect_stim_overdose, 1_turns * ( current_stim - 60 ) );
    } else {
        set_fake_effect_dur( effect_stim_overdose, 1_turns * ( current_stim - 30 ) );
    }
    // Starvation
    const float bmi = get_bmi_fat();
    if( bmi < character_weight_category::normal ) {
        const stat_mod wpen = get_weight_penalty();
        add_miss_reason( _( "You're weak from hunger." ),
                         static_cast<unsigned>( ( get_starvation() + 300 ) / 1000 ) );
        add_stat_modifier( ccb::sim::StatId::str, "reset_stats:starvation", "Hunger",
                           -wpen.strength );
        add_stat_modifier( ccb::sim::StatId::dex, "reset_stats:starvation", "Hunger",
                           -wpen.dexterity );
        add_stat_modifier( ccb::sim::StatId::intel, "reset_stats:starvation", "Hunger",
                           -wpen.intelligence );
    }
    // Thirst
    if( get_thirst() >= 200 ) {
        // We die at 1200
        const int dex_mod = -get_thirst() / 200;
        add_miss_reason( _( "You're weak from thirst." ), static_cast<unsigned>( -dex_mod ) );
        add_stat_modifier( ccb::sim::StatId::str, "reset_stats:thirst", "Thirst",
                           -get_thirst() / 200 );
        add_stat_modifier( ccb::sim::StatId::dex, "reset_stats:thirst", "Thirst", dex_mod );
        add_stat_modifier( ccb::sim::StatId::intel, "reset_stats:thirst", "Thirst",
                           -get_thirst() / 200 );
        add_stat_modifier( ccb::sim::StatId::per, "reset_stats:thirst", "Thirst",
                           -get_thirst() / 200 );
    }
    if( get_sleep_deprivation() >= SLEEP_DEPRIVATION_HARMLESS ) {
        set_fake_effect_dur( effect_sleep_deprived, 1_turns * get_sleep_deprivation() );
    } else if( has_effect( effect_sleep_deprived ) ) {
        remove_effect( effect_sleep_deprived );
    }

    // Dodge-related effects
    mod_dodge_bonus( mabuff_dodge_bonus() );
    // Whiskers don't work so well if they're covered
    if( has_trait( trait_WHISKERS ) && !natural_attack_restricted_on( bodypart_id( "mouth" ) ) ) {
        mod_dodge_bonus( 1 );
    }
    if( has_trait( trait_WHISKERS_RAT ) && !natural_attack_restricted_on( bodypart_id( "mouth" ) ) ) {
        mod_dodge_bonus( 2 );
    }
    // depending on mounts size, attacks will hit the mount and use their dodge rating.
    // if they hit the player, the player cannot dodge as effectively.
    if( is_mounted() ) {
        mod_dodge_bonus( -4 );
    }
    // Spider hair is basically a full-body set of whiskers, once you get the brain for it
    if( has_trait( trait_CHITIN_FUR3 ) ) {
        static const std::array<bodypart_str_id, 5> parts {
            body_part_head, body_part_arm_r, body_part_arm_l,
            body_part_leg_r, body_part_leg_l
        };
        for( const bodypart_str_id &bp : parts ) {
            if( !wearing_something_on( bp ) ) {
                mod_dodge_bonus( +1 );
            }
        }
        // Torso handled separately, bigger bonus
        if( !wearing_something_on( bodypart_id( "torso" ) ) ) {
            mod_dodge_bonus( 4 );
        }
    }

    // Apply static martial arts buffs
    progression_.martial_arts_data->ma_static_effects( *this );

    // Effects
    for( const auto &maps : *effects ) {
        for( const auto &i : maps.second ) {
            const effect &it = i.second;
            const bool reduced = resists_effect( it );
            const std::string source_id = "reset_stats:effect:" + maps.first.str() + ":" + i.first.id().str();
            const std::string label = it.disp_name();
            add_stat_modifier( ccb::sim::StatId::str, source_id, label,
                               it.get_mod( "STR", reduced ) );
            add_stat_modifier( ccb::sim::StatId::dex, source_id, label,
                               it.get_mod( "DEX", reduced ) );
            add_stat_modifier( ccb::sim::StatId::per, source_id, label,
                               it.get_mod( "PER", reduced ) );
            add_stat_modifier( ccb::sim::StatId::intel, source_id, label,
                               it.get_mod( "INT", reduced ) );
        }
    }

    if( calendar::once_every( 1_minutes ) ) {
        update_mental_focus();
    }
    update_sensitive_per_effects();

    mod_dodge_bonus( enchantment_cache->modify_value( enchant_vals::mod::DODGE_CHANCE, 0 ) );

    /** @EFFECT_STR_MAX above 15 decreases Dodge bonus by 1 (NEGATIVE) */
    if( get_str_base() >= 16 ) {
        mod_dodge_bonus( -1 );   // Penalty if we're huge
    }
    /** @EFFECT_STR_MAX below 6 increases Dodge bonus by 1 */
    else if( get_str_base() <= 5 ) {
        mod_dodge_bonus( 1 );   // Bonus if we're small
    }

    if( cata::lua_platform::has_native_hook(
            "on_character_reset_stats" ) ) {
        cata::lua_platform::dispatch_native_hook(
        "on_character_reset_stats", {
            {
                "character",
                static_cast<const Character *>( this )
            }
        } );
    }

    recalc_sight_limits();
}

void Character::reset()
{
    reset_bonuses_preserving_hardcoded();
    reset_stats();
    recalc_speed_bonus();
}



bool Character::can_lift( item &obj ) const
{
    // avoid comparing by weight as different objects use differing scales (grams vs kilograms etc)
    int str = get_lift_str();
    if( body_state_.mounted_creature ) {
        auto *const mons = body_state_.mounted_creature.get();
        str = mons->mech_str_addition() == 0 ? str : mons->mech_str_addition();
    }
    const int npc_str = get_lift_assist();
    return str + npc_str >= obj.lift_strength();
}

bool Character::can_lift( vehicle &veh, map &here ) const
{
    // avoid comparing by weight as different objects use differing scales (grams vs kilograms etc)
    int str = get_lift_str();
    if( body_state_.mounted_creature ) {
        auto *const mons = body_state_.mounted_creature.get();
        str = mons->mech_str_addition() == 0 ? str : mons->mech_str_addition();
    }
    const int npc_str = get_lift_assist();
    return str + npc_str >= veh.lift_strength( here );
}
