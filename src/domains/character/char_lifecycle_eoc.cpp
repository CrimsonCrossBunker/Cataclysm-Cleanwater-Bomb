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
#include "sim/scripting/domain_script_port.h"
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
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_combat_ops.h"
#include "domains/vehicles/vehicle_kinematics.h"


#include "sim/world/world_runtime.h"
#include "game.h"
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

void ccb::domains::character::queue_effect( Character &char_self,  const std::string &name, const time_duration &delay,
                              const time_duration &effect_duration )
{
    char_self.metabolism().queued_effects.push_back( delayed_effect{
        name, calendar::now( char_self.world() ) + delay, effect_duration
    } );
}

int ccb::domains::character::count_queued_effects( const Character &char_self,  const std::string &effect )
{
    return std::count_if( char_self.metabolism().queued_effects.begin(), char_self.metabolism().queued_effects.end(),
    [&effect]( const delayed_effect & entry ) {
        return entry.effect == effect;
    } );
}

void ccb::domains::character::init_new_character( Character &char_self )
{
    const scenario *scen = ( char_self.world() != nullptr ? *char_self.world() :
                             g->runtime() ).scenario();
    if( scen && scen->has_platform_start_handler() ) {
        ccb::sim::scripting::domain_script_port( char_self.world() != nullptr ? char_self.world() :
                ( g != nullptr ? &g->runtime() : nullptr ) ).invoke_character_start_handler(
                    "scenario", scen->ident().str(), scen->platform_start_mod(),
                    scen->platform_start_handler(), char_self );
    }

    const profession *prof = char_self.get_profession();
    if( prof && prof->has_platform_start_handler() ) {
        ccb::sim::scripting::domain_script_port( char_self.world() != nullptr ? char_self.world() :
                ( g != nullptr ? &g->runtime() : nullptr ) ).invoke_character_start_handler(
                    "profession", prof->ident().str(), prof->platform_start_mod(),
                    prof->platform_start_handler(), char_self );
    }

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const character_action_guard lifetime( char_self );
    ccb::sim::scripting::domain_script_port( char_self.world() != nullptr ? char_self.world() :
            ( g != nullptr ? &g->runtime() : nullptr ) ).notify_character_ready( char_self, true );
    if( !lifetime ) {
        return;
    }
#endif
    ccb::domains::character::process_turn_tasks( char_self );
}

void ccb::domains::character::init_existing_character( Character &char_self )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    ccb::sim::scripting::domain_script_port( char_self.world() != nullptr ? char_self.world() :
            ( g != nullptr ? &g->runtime() : nullptr ) ).notify_character_ready( char_self, false );
#endif
}

void ccb::domains::character::notify_conditions_changed( Character &char_self )
{
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    ccb::sim::scripting::domain_script_port( char_self.world() != nullptr ? char_self.world() :
            ( g != nullptr ? &g->runtime() : nullptr ) ).notify_character_conditions_changed( char_self );
#endif
}

void ccb::domains::character::process_turn_tasks( Character &char_self )
{
    const time_point now = calendar::now( char_self.world() );
    std::vector<delayed_effect> due_effects;
    std::vector<delayed_effect> pending_effects;
    pending_effects.reserve( char_self.metabolism().queued_effects.size() );
    for( delayed_effect &entry : char_self.metabolism().queued_effects ) {
        if( entry.due <= now ) {
            due_effects.push_back( std::move( entry ) );
        } else {
            pending_effects.push_back( std::move( entry ) );
        }
    }
    char_self.metabolism().queued_effects = std::move( pending_effects );
    std::stable_sort( due_effects.begin(), due_effects.end(),
    []( const delayed_effect & lhs, const delayed_effect & rhs ) {
        return lhs.due < rhs.due;
    } );
    for( const delayed_effect &entry : due_effects ) {
        const character_action_guard lifetime( char_self );
        char_self.add_effect( efftype_id( entry.effect ), entry.duration );
        if( !lifetime ) {
            return;
        }
    }
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    ccb::sim::scripting::domain_script_port( char_self.world() != nullptr ? char_self.world() :
            ( g != nullptr ? &g->runtime() : nullptr ) ).process_character_turn_tasks( char_self );
#endif
}

void ccb::domains::character::clear_turn_tasks( Character &char_self )
{
    char_self.metabolism().queued_effects.clear();
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    ccb::sim::scripting::domain_script_port( char_self.world() != nullptr ? char_self.world() :
            ( g != nullptr ? &g->runtime() : nullptr ) ).clear_character_turn_tasks( char_self );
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
        ccb::domains::character::mod_str_bonus( *this,  modifier );
    } else if( stat == "dex" ) {
        ccb::domains::character::mod_dex_bonus( *this,  modifier );
    } else if( stat == "per" ) {
        ccb::domains::character::mod_per_bonus( *this,  modifier );
    } else if( stat == "int" ) {
        ccb::domains::character::mod_int_bonus( *this,  modifier );
    } else if( stat == "healthy" ) {
        mod_livestyle( modifier );
    } else if( stat == "sensitive" ) {
        ccb::domains::character::mod_sensitive( *this,  static_cast<int>( modifier ) );
    } else if( stat == "sensitive_mod" ) {
        ccb::domains::character::mod_sensitive_mod( *this,  static_cast<int>( modifier ) );
    } else if( stat == "hunger" ) {
        mod_hunger( modifier );
    } else {
        Creature::mod_stat( stat, modifier );
    }
}


int ccb::domains::character::swim_speed( const Character &char_self )
{
    int ret;
    if( char_self.is_mounted() ) {
        monster *mon = char_self.body_state().mounted_creature.get();
        // no difference in swim speed by monster type yet.
        // TODO: difference in swim speed by monster type.
        // No monsters are currently mountable and can swim, though mods may allow this.
        if( mon->swims() ) {
            ret = 25;
            ret += char_self.get_weight() / 120_gram - 50 * ( mon->get_size() - 1 );
            return ret;
        }
    }
    const body_part_set usable = ccb::domains::character::exclusive_flag_coverage( char_self,  flag_ALLOWS_NATURAL_ATTACKS );
    float hand_bonus_mult = ( usable.test( body_part_hand_l ) ? 0.5f : 0.0f ) +
                            ( usable.test( body_part_hand_r ) ? 0.5f : 0.0f );

    // base swim speed.
    int current_str = char_self.get_str();
    float swim_speed_mult = char_self.enchantment_cache->modify_value( enchant_vals::mod::MOVECOST_SWIM_MOD, 1 );
    ret = ( 440 * swim_speed_mult ) + char_self.weight_carried() /
          ( 60_gram / swim_speed_mult ) - 50 * char_self.get_skill_level( skill_swimming );
    /** @EFFECT_STR increases swim speed bonus from PAWS */
    if( char_self.has_trait( trait_PAWS ) ) {
        ret -= hand_bonus_mult * ( 20 + current_str * 3 );
    }
    /** @EFFECT_STR increases swim speed bonus from PAWS_LARGE */
    if( char_self.has_trait( trait_PAWS_LARGE ) ) {
        ret -= hand_bonus_mult * ( 20 + current_str * 4 );
    }
    /** @EFFECT_STR increases swim speed bonus from swim_fins */
    if( char_self.worn_with_flag( flag_FIN, body_part_foot_l ) ||
        char_self.worn_with_flag( flag_FIN, body_part_foot_r ) ) {
        if( char_self.worn_with_flag( flag_FIN, body_part_foot_l ) &&
            char_self.worn_with_flag( flag_FIN, body_part_foot_r ) ) {
            ret -= ( 15 * current_str );
        } else {
            ret -= ( 15 * current_str ) / 2;
        }
    }
    /** @EFFECT_STR increases swim speed bonus from WEBBED and WEBBED_FEET */
    float webbing_factor = 60 + current_str * 5;
    if( char_self.has_flag( json_flag_WEBBED_HANDS ) ) {
        ret -= hand_bonus_mult * webbing_factor * 0.5f;
    }
    if( char_self.has_flag( json_flag_WEBBED_FEET ) && ccb::domains::character::is_barefoot( char_self ) ) {
        ret -= webbing_factor * 0.5f;
    }
    /** @EFFECT_SWIMMING increases swim speed */
    ret *= ccb::domains::character::get_modifier( char_self,  character_modifier_swim_mod );
    ret += char_self.inventory_state().worn.swim_modifier( round( char_self.get_skill_level( skill_swimming ) ) );
    /** @EFFECT_STR increases swim speed */

    /** @EFFECT_DEX increases swim speed */
    ret -= current_str * 6 + char_self.get_dex() * 4;
    if( char_self.worn_with_flag( flag_FLOTATION ) ) {
        ret = std::min( ret, 400 );
        ret = std::max( ret, 200 );
    }
    // If (ret > 500), we can not swim; so do not apply the underwater bonus.
    if( char_self.underwater && ret < 500 ) {
        ret -= 50;
    }

    ret += char_self.body_state().move_mode->swim_speed_mod();

    if( ret < 30 ) {
        ret = 30;
    }
    return ret;
}

bool Character::is_on_ground() const
{
    return ( !ccb::domains::character::enough_working_legs( *this ) && !inventory_.weapon.has_flag( flag_CRUTCHES ) ) ||
           has_effect( effect_downed ) || is_prone();
}



void Character::normalize()
{
    Creature::normalize();

    metabolism_.activity_history.weary_clear();
    progression_.martial_arts_data->reset_style();
    inventory_.weapon = item( itype_id::NULL_ID(), calendar::turn_zero );

    set_body();
    ccb::domains::character::recalc_hp( *this );
    set_all_parts_temp_conv( BODYTEMP_NORM );
    set_stamina( get_stamina_max() );
    metabolism_.oxygen = get_oxygen_max();
}



namespace
{

void set_fake_effect_dur( Character &who, const efftype_id &type, const time_duration &dur )
{
    effect &eff = who.get_effect( type );
    if( eff.get_duration() == dur ) {
        return;
    }
    if( eff.is_null() && dur > 0_turns ) {
        who.add_effect( type, dur, true );
    } else if( dur > 0_turns ) {
        eff.set_duration( dur );
    } else {
        who.remove_effect( type );
    }
}

void apply_reset_stats_traits_and_conditions( Character &who )
{
    const int current_stim = who.get_stim();

    if( who.has_trait( trait_THICK_SCALES ) ) {
        ccb::domains::character::add_miss_reason( who, _( "Your thick scales get in the way." ), 2 );
    }
    if( who.has_trait( trait_CHITIN2 ) || who.has_trait( trait_CHITIN3 ) ||
        who.has_trait( trait_CHITIN_FUR3 ) ) {
        ccb::domains::character::add_miss_reason( who, _( "Your chitin gets in the way." ), 1 );
    }
    if( who.has_trait( trait_INSECT_ARMS ) ) {
        ccb::domains::character::add_miss_reason( who, _( "Your insect limbs get in the way." ), 2 );
    }
    if( who.has_trait( trait_INSECT_ARMS_OK ) ) {
        if( !ccb::domains::character::wearing_fitting_on( who, bodypart_id( "torso" ) ) ) {
            ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::dex,
                    "reset_stats:trait:insect_arms_ok", "Insect Arms", 1 );
        } else {
            ccb::domains::character::add_miss_reason( who, _( "Your clothing restricts your insect arms." ), 1 );
        }
    }
    if( who.has_flag( json_flag_WEBBED_HANDS ) ) {
        ccb::domains::character::add_miss_reason( who, _( "Your webbed hands get in the way." ), 1 );
    }
    if( who.has_trait( trait_ARACHNID_ARMS ) ) {
        ccb::domains::character::add_miss_reason( who, _( "Your arachnid limbs get in the way." ), 4 );
    }
    if( who.has_trait( trait_ARACHNID_ARMS_OK ) ) {
        if( !ccb::domains::character::wearing_fitting_on( who, bodypart_id( "torso" ) ) ) {
            ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::dex,
                    "reset_stats:trait:arachnid_arms_ok", "Arachnid Arms", 2 );
        } else {
            ccb::domains::character::add_miss_reason( who, _( "Your clothing constricts your arachnid limbs." ), 2 );
        }
    }

    set_fake_effect_dur( who, effect_pkill, 1_turns * who.get_painkiller() );

    auto &body = who.body_state();
    if( who.get_perceived_pain() > 0 ) {
        const stat_mod ppen = ccb::domains::character::get_pain_penalty( who );
        body.ppen_str = ppen.strength;
        body.ppen_dex = ppen.dexterity;
        body.ppen_int = ppen.intelligence;
        body.ppen_per = ppen.perception;
        body.ppen_spd = ppen.speed;
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::str, "reset_stats:pain", "Pain", -body.ppen_str );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::dex, "reset_stats:pain", "Pain", -body.ppen_dex );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::intel, "reset_stats:pain", "Pain", -body.ppen_int );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::per, "reset_stats:pain", "Pain", -body.ppen_per );
        if( ppen.dexterity > 0 ) {
            ccb::domains::character::add_miss_reason( who, _( "Your pain distracts you!" ),
                    static_cast<unsigned>( ppen.dexterity ) );
        }
    } else {
        body.ppen_str = 0;
        body.ppen_dex = 0;
        body.ppen_int = 0;
        body.ppen_per = 0;
        body.ppen_spd = 0;
    }

    set_fake_effect_dur( who, effect_irradiated, 1_turns * who.get_rad() );
    const int morale_lvl = who.get_morale_level();
    set_fake_effect_dur( who, effect_happy, 1_turns * morale_lvl );
    set_fake_effect_dur( who, effect_sad, 1_turns * -morale_lvl );

    set_fake_effect_dur( who, effect_stim, 1_turns * current_stim );
    set_fake_effect_dur( who, effect_depressants, 1_turns * -current_stim );
    set_fake_effect_dur( who, effect_stim_overdose,
                         1_turns * ( current_stim - ( who.has_trait( trait_STIMBOOST ) ? 60 : 30 ) ) );

    const float bmi = who.get_bmi_fat();
    if( bmi < character_weight_category::normal ) {
        const stat_mod wpen = ccb::domains::character::get_weight_penalty( who );
        ccb::domains::character::add_miss_reason( who, _( "You're weak from hunger." ),
                static_cast<unsigned>( ( who.get_starvation() + 300 ) / 1000 ) );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::str, "reset_stats:starvation", "Hunger", -wpen.strength );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::dex, "reset_stats:starvation", "Hunger", -wpen.dexterity );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::intel, "reset_stats:starvation", "Hunger", -wpen.intelligence );
    }
    if( who.get_thirst() >= 200 ) {
        const int dex_mod = -who.get_thirst() / 200;
        ccb::domains::character::add_miss_reason( who, _( "You're weak from thirst." ),
                static_cast<unsigned>( -dex_mod ) );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::str, "reset_stats:thirst", "Thirst", -who.get_thirst() / 200 );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::dex, "reset_stats:thirst", "Thirst", dex_mod );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::intel, "reset_stats:thirst", "Thirst", -who.get_thirst() / 200 );
        ccb::domains::character::add_stat_modifier( who, ccb::sim::StatId::per, "reset_stats:thirst", "Thirst", -who.get_thirst() / 200 );
    }
    if( who.get_sleep_deprivation() >= SLEEP_DEPRIVATION_HARMLESS ) {
        set_fake_effect_dur( who, effect_sleep_deprived, 1_turns * who.get_sleep_deprivation() );
    } else if( who.has_effect( effect_sleep_deprived ) ) {
        who.remove_effect( effect_sleep_deprived );
    }
}

void apply_reset_stats_dodge_modifiers( Character &who )
{
    who.mod_dodge_bonus( who.mabuff_dodge_bonus() );
    if( who.has_trait( trait_WHISKERS ) &&
        !ccb::domains::character::natural_attack_restricted_on( who, bodypart_id( "mouth" ) ) ) {
        who.mod_dodge_bonus( 1 );
    }
    if( who.has_trait( trait_WHISKERS_RAT ) &&
        !ccb::domains::character::natural_attack_restricted_on( who, bodypart_id( "mouth" ) ) ) {
        who.mod_dodge_bonus( 2 );
    }
    if( who.is_mounted() ) {
        who.mod_dodge_bonus( -4 );
    }
    if( who.has_trait( trait_CHITIN_FUR3 ) ) {
        static const std::array<bodypart_str_id, 5> parts {
            body_part_head, body_part_arm_r, body_part_arm_l,
            body_part_leg_r, body_part_leg_l
        };
        for( const bodypart_str_id &bp : parts ) {
            if( !ccb::domains::character::wearing_something_on( who, bp ) ) {
                who.mod_dodge_bonus( +1 );
            }
        }
        if( !ccb::domains::character::wearing_something_on( who, bodypart_id( "torso" ) ) ) {
            who.mod_dodge_bonus( 4 );
        }
    }
}

} // namespace

void Character::reset_stats()
{
    for( const ccb::sim::StatId stat : {
             ccb::sim::StatId::str, ccb::sim::StatId::dex,
             ccb::sim::StatId::per, ccb::sim::StatId::intel
         } ) {
        body_state_.stat_modifiers.remove_sources_by_prefix( stat, "reset_stats:" );
    }

    apply_reset_stats_traits_and_conditions( *this );
    apply_reset_stats_dodge_modifiers( *this );

    // Apply static martial arts buffs
    progression_.martial_arts_data->ma_static_effects( *this );

    // Effects
    for( const auto &maps : *effects ) {
        for( const auto &i : maps.second ) {
            const effect &it = i.second;
            const bool reduced = resists_effect( it );
            const std::string source_id = "reset_stats:effect:" + maps.first.str() + ":" + i.first.id().str();
            const std::string label = it.disp_name();
            ccb::domains::character::add_stat_modifier( *this, ccb::sim::StatId::str, source_id, label,
                    it.get_mod( "STR", reduced ) );
            ccb::domains::character::add_stat_modifier( *this, ccb::sim::StatId::dex, source_id, label,
                    it.get_mod( "DEX", reduced ) );
            ccb::domains::character::add_stat_modifier( *this, ccb::sim::StatId::per, source_id, label,
                    it.get_mod( "PER", reduced ) );
            ccb::domains::character::add_stat_modifier( *this, ccb::sim::StatId::intel, source_id, label,
                    it.get_mod( "INT", reduced ) );
        }
    }

    if( calendar::once_every( world(), 1_minutes ) ) {
        ccb::domains::character::update_mental_focus( *this );
    }
    ccb::domains::character::update_sensitive_per_effects( *this );

    mod_dodge_bonus( enchantment_cache->modify_value( enchant_vals::mod::DODGE_CHANCE, 0 ) );

    if( get_str_base() >= 16 ) {
        mod_dodge_bonus( -1 );
    } else if( get_str_base() <= 5 ) {
        mod_dodge_bonus( 1 );
    }

    const ccb::sim::WorldRuntime *const rt = world() != nullptr ? world() :
        ( g != nullptr ? &g->runtime() : nullptr );
    if( ccb::sim::scripting::domain_script_port( rt ).has_native_hook( "on_character_reset_stats" ) ) {
        ccb::sim::scripting::domain_script_port( rt ).dispatch_native_hook(
        "on_character_reset_stats", {
            { "character", static_cast<const Character *>( this ) }
        } );
    }

    ccb::domains::character::recalc_sight_limits( *this );
}

void Character::reset()
{
    ccb::domains::character::reset_bonuses_preserving_hardcoded( *this );
    reset_stats();
    recalc_speed_bonus();
}



bool ccb::domains::character::can_lift( const Character &char_self,  item &obj )
{
    // avoid comparing by weight as different objects use differing scales (grams vs kilograms etc)
    int str = ccb::domains::character::get_lift_str( char_self );
    if( char_self.body_state().mounted_creature ) {
        auto *const mons = char_self.body_state().mounted_creature.get();
        str = mons->mech_str_addition() == 0 ? str : mons->mech_str_addition();
    }
    const int npc_str = ccb::domains::character::get_lift_assist( char_self );
    return str + npc_str >= ccb::domains::items::lift_strength( obj );
}

bool ccb::domains::character::can_lift( const Character &char_self,  vehicle &veh, map &here )
{
    // avoid comparing by weight as different objects use differing scales (grams vs kilograms etc)
    int str = ccb::domains::character::get_lift_str( char_self );
    if( char_self.body_state().mounted_creature ) {
        auto *const mons = char_self.body_state().mounted_creature.get();
        str = mons->mech_str_addition() == 0 ? str : mons->mech_str_addition();
    }
    const int npc_str = ccb::domains::character::get_lift_assist( char_self );
    return str + npc_str >= ccb::domains::vehicles::kinematics::lift_strength( veh,  here );
}
