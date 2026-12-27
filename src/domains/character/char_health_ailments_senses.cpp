
#include <algorithm>
#include <cmath>
#include <list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "domains/game/action.h"
#include "activities/activity_tracker.h"
#include "domains/character/addiction.h"
#include "domains/character/bionics.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character.h"
#include "domains/character/character_attire.h"
#include "domains/character/character_action_guard.h"
#include "domains/systems/color.h"
#include "domains/systems/coordinates.h"
#include "domains/systems/debug.h"
#include "domains/character/effect.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field_type.h"
#include "domains/items/flag.h"
#include "domains/creatures/fungal_effects.h"
#include "domains/character/player_control.h"
#include "domains/items/inventory.h"
#include "domains/items/item_location.h"
#include "domains/items/itype.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map.h"
#include "sim/world/world_runtime.h"
#include "domains/map/mapdata.h"
#include "domains/systems/messages.h"
#include "domains/missions/mission.h"
#include "domains/character/morale.h"
#include "domains/character/mutation.h"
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
#include "domains/game/viewer.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/weighted_list.h"
#include "domains/character/wound.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/character/char_inventory_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"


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
    if( get_effect_int( effect_deaf ) > 2 || worn_with_flag( flag_DEAF ) ||
        has_flag( json_flag_DEAF ) || has_effect( effect_narcosis ) ) {
        return true;
    }
    if( !has_trait( trait_M_SKIN3 ) ) {
        return false;
    }
    const map &here = active_map();
    return here.has_flag_ter_or_furn( ter_furn_flag::TFLAG_FUNGUS, pos_bub() ) && in_sleep_state();
}

bool ccb::domains::character::is_mute( const Character &char_self )
{
    return char_self.has_flag( flag_MUTE ) || char_self.worn_with_flag( flag_MUTE ) ||
           ( char_self.has_trait( trait_PROF_FOODP ) && !( char_self.is_wearing( itype_foodperson_mask ) ||
                   char_self.is_wearing( itype_foodperson_mask_on ) ) );
}

void ccb::domains::character::get_sick( Character &char_self,  bool is_flu )
{
    // Health is in the range [-200,200].
    // Diseases are half as common for every 50 health you gain.
    const float health_factor = std::pow( 2.0f, char_self.get_lifestyle() / 50.0f );
    const float env_factor = 2.0f + std::pow( char_self.get_env_resist( body_part_mouth ), 0.3f );
    const int disease_rarity = static_cast<int>( health_factor + env_factor );
    add_msg_debug( debugmode::DF_CHAR_HEALTH, "disease_rarity = %d", disease_rarity );

    if( ccb::sim::random::chance( char_self.world(),  disease_rarity ) ) {
        // Normal people get sick about 2-4 times/year. If they are disease resistant, it's 1 time per year.
        const int base_diseases_per_year = char_self.has_trait( trait_DISRESISTANT ) ? 1 : 3;
        const time_duration immunity_duration =
            calendar::season_length( char_self.world() ) * 4 / base_diseases_per_year;

        bool already_has_flu = char_self.has_effect( effect_flu ) ||
                               ccb::domains::character::count_queued_effects( char_self, "pre_flu" ) ||
                               ccb::domains::character::count_queued_effects( char_self, "flu" );
        bool already_has_cold = char_self.has_effect( effect_common_cold ) ||
                                ccb::domains::character::count_queued_effects( char_self, "pre_common_cold" ) ||
                                ccb::domains::character::count_queued_effects( char_self, "common_cold" );

        if( is_flu && !already_has_flu ) {
            // Total duration of symptoms
            time_duration total_duration = ccb::sim::random::range( char_self.world(),  3_days, 10_days );
            // Time before first symptoms
            time_duration incubation_period = ccb::sim::random::range( char_self.world(),  18_hours, 36_hours );
            // Time from first symptoms to full blown disease
            time_duration warning_period = std::min( ccb::sim::random::range( char_self.world(),  18_hours,
                                           36_hours ), total_duration );

            add_msg_debug( debugmode::DF_CHAR_HEALTH, "Queuing flu: incubation %d h, warning %d h, total %d h",
                           to_hours<int>( incubation_period ),
                           to_hours<int>( warning_period ),
                           to_hours<int>( total_duration ) );

            ccb::domains::character::queue_effect( char_self,  "pre_flu", incubation_period, warning_period );
            ccb::domains::character::queue_effect( char_self,  "flu", incubation_period + warning_period,
                                                   total_duration - warning_period );
            ccb::domains::character::queue_effect( char_self,  "flushot", incubation_period + total_duration,
                                                   immunity_duration );

        } else if( !already_has_cold ) {
            // Total duration of symptoms
            time_duration total_duration = ccb::sim::random::range( char_self.world(),  1_days, 14_days );
            // Time before first symptoms
            time_duration incubation_period = ccb::sim::random::range( char_self.world(),  18_hours, 36_hours );
            // Time from first symptoms to full blown disease
            time_duration warning_period = std::min( ccb::sim::random::range( char_self.world(),  18_hours,
                                           36_hours ), total_duration );

            add_msg_debug( debugmode::DF_CHAR_HEALTH, "Queuing cold: incubation %d h, warning %d h, total %d h",
                           to_hours<int>( incubation_period ),
                           to_hours<int>( warning_period ),
                           to_hours<int>( total_duration ) );

            ccb::domains::character::queue_effect( char_self,  "pre_common_cold", incubation_period,
                                                   warning_period );
            ccb::domains::character::queue_effect( char_self,  "common_cold",
                                                   incubation_period + warning_period, total_duration - warning_period );
            ccb::domains::character::queue_effect( char_self,  "common_cold_immunity",
                                                   incubation_period + total_duration, immunity_duration );
        }
    }
}

bool Character::is_blind() const
{
    return worn_with_flag( flag_BLIND ) ||
           has_flag( json_flag_BLIND ) || get_limb_score( limb_score_vision ) <= 0;
}

void ccb::domains::character::cough( Character &char_self,  bool harmful, int loudness )
{
    if( char_self.has_effect( effect_cough_suppress ) ) {
        return;
    }

    if( harmful ) {
        const int stam = char_self.get_stamina();
        const int malus = char_self.get_stamina_max() * 0.05; // 5% max stamina
        char_self.mod_stamina( -malus );
        if( stam < malus && ccb::sim::random::ratio( char_self.world(),  malus - stam, malus ) &&
            ccb::sim::random::chance( char_self.world(),  20 ) ) {
            char_self.apply_damage( nullptr, body_part_torso, 1 );
        }
    }

    char_self.add_msg_if_player( m_bad, _( "You cough heavily." ) );
    const char *const cough_variant = char_self.get_gender() ? "cough_m" : "cough_f";
    sounds::sound( char_self.world(), char_self.pos_bub(), loudness, sounds::sound_t::speech,
                   _( "a hacking cough." ), false, "misc", cough_variant );

    char_self.mod_moves( -char_self.get_speed() * 0.8 );

    char_self.add_effect( effect_disrupted_sleep, 5_minutes );
}

void Character::wake_up()
{
    //Can't wake up if under anesthesia
    if( has_effect( effect_narcosis ) ) {
        return;
    }

    const bool was_sleeping = get_effect_dur( effect_sleep ) > 0_turns;
    const character_action_guard self( *this, true );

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

    if( was_sleeping ) {
        get_effect( effect_sleep ).set_duration( 0_turns );
        if( world() != nullptr && world()->events() != nullptr ) {
            world()->events()->send<event_type::character_wakes_up>( getID() );
        }
        if( !self ) {
            return;
        }
    }
    if( has_effect( effect_melatonin_sleep ) ) {
        get_effect( effect_melatonin_sleep ).set_duration( 0_turns );
    }
    remove_effect( effect_slept_through_alarm );
    if( !self ) {
        return;
    }
    remove_effect( effect_lying_down );
    if( !self ) {
        return;
    }
    if( has_effect( effect_alarm_clock ) ) {
        get_effect( effect_alarm_clock ).set_duration( 0_turns );
    }
    ccb::domains::character::recalc_sight_limits( *this );

    if( ccb::domains::character::movement_mode_is( *this,  move_mode_prone ) ) {
        set_movement_mode( move_mode_walk );
    }

    if( was_sleeping &&
        ( world() != nullptr && world()->controls() != nullptr ?
          world()->controls()->controlled( *this ) : has_native_player_control() ) ) {
        ccb::domains::character::maybe_gain_insensitivity( *this );
    }
}

void Character::vomit()
{
    const units::volume stomach_contents_before_vomit = metabolism_.stomach.contains();
    if( stomach_contents_before_vomit != 0_ml ) {
        // Remove all joy from previously eaten food and apply the penalty
        ccb::domains::character::rem_morale( *this,  morale_food_good );
        ccb::domains::character::rem_morale( *this,  morale_food_hot );
        // bears must suffer too
        ccb::domains::character::rem_morale( *this,  morale_honey );
        // 1.5 times longer
        add_morale( morale_vomited, -2 * units::to_milliliter( stomach_contents_before_vomit / 50 ), -40,
                    90_minutes, 45_minutes, false );
    } else {
        add_msg_if_player( m_warning, _( "You retched, but your stomach is empty." ) );
    }
    if( world() != nullptr && world()->events() != nullptr ) {
        world()->events()->send<event_type::throws_up>( getID() );
    }

    if( stomach_contents_before_vomit != 0_ml ) {
        map &here = active_map();
        here.add_field( ccb::domains::character::adjacent_tile( *this ), fd_bile, 1 );
        add_msg_player_or_npc( m_bad, _( "You throw up heavily!" ), _( "<npcname> throws up heavily!" ) );
    }
    // needed to ensure digesting vitamin_type::DRUGs are also emptied, even on an empty stomach.
    metabolism_.stomach.empty();


    if( !has_effect( effect_nausea ) ) {  // Prevents never-ending nausea
        const effect dummy_nausea( effect_source( this ), &effect_nausea.obj(), 0_turns,
                                   bodypart_str_id::NULL_ID(), false, 1, calendar::now( world() ) );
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
                it.mod_duration( ccb::sim::random::range( world(),  -10_minutes, -50_minutes ) );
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
    if( auto *const ps = mind_.player_session_ptr() ) {
        ps->calorie_diary.clear();
        ps->calorie_diary.emplace_front();
    }
    metabolism_.consumption_history.clear();
}

/// Returns a weighted list of all mutation categories with current blood vitamin levels
weighted_int_list<mutation_category_id> ccb::domains::character::get_vitamin_weighted_categories(
    const Character &char_self )
{
    weighted_int_list<mutation_category_id> weighted_output;
    for( const auto &elem : mutation_category_trait::get_all() ) {
        add_msg_debug( debugmode::DF_MUTATION, "get_vitamin_weighted_categories: category %s weight %d",
                       elem.second.id.c_str(), char_self.vitamin_get( elem.second.vitamin ) );
        weighted_output.add( elem.first, char_self.vitamin_get( elem.second.vitamin ) );
    }
    return weighted_output;
}

int ccb::domains::character::vitamin_RDA( const Character &char_self,  const vitamin_id &vitamin,
        int amount )
{
    const double multiplier = ccb::domains::character::vitamin_rate( char_self,
                              vitamin ) * 100 / 1_days;
    return std::lround( amount * multiplier );
}

void ccb::domains::character::spores( Character &char_self )
{
    map &here = char_self.active_map();
    fungal_effects fe;
    //~spore-release sound
    sounds::sound( here.world(), char_self.pos_bub(), 10, sounds::sound_t::combat, _( "Pouf!" ), false,
                   "misc", "puff" );
    for( const tripoint_bub_ms &sporep : here.points_in_radius( char_self.pos_bub(), 1 ) ) {
        if( sporep == char_self.pos_bub() ) {
            continue;
        }
        fe.fungalize( here, sporep, &char_self, 0.25 );
    }
}

void ccb::domains::character::blossoms( Character &char_self )
{
    // Player blossoms are shorter-ranged, but you can fire much more frequently if you like.
    sounds::sound( char_self.world(), char_self.pos_bub(), 10, sounds::sound_t::combat, _( "Pouf!" ),
                   false, "misc", "puff" );
    map &here = char_self.active_map();
    for( const tripoint_bub_ms &tmp : here.points_in_radius( char_self.pos_bub(), 2 ) ) {
        here.add_field( tmp, fd_fungal_haze, ccb::sim::random::range( char_self.world(),  1, 2 ) );
    }
}

void ccb::domains::character::update_vitamins( Character &char_self,  const vitamin_id &vit )
{
    if( !ccb::domains::character::needs_food( char_self ) ) {
        return; // NPCs can only develop vitamin diseases if their needs are enabled
    }

    efftype_id def = vit.obj().deficiency();
    efftype_id exc = vit.obj().excess();

    int lvl = vit.obj().severity( char_self.vitamin_get( vit ) );
    if( lvl <= 0 ) {
        char_self.remove_effect( def );
    }
    if( lvl >= 0 ) {
        char_self.remove_effect( exc );
    }
    const bool alert = char_self.world() != nullptr &&
                       char_self.world()->primary_character() == &char_self;
    if( lvl > 0 ) {
        if( char_self.has_effect( def ) ) {
            char_self.get_effect( def ).set_intensity( lvl, alert, char_self.world() );
        } else {
            char_self.add_effect( def, 1_turns, true, lvl );
        }
    }
    if( lvl < 0 ) {
        if( char_self.has_effect( exc ) ) {
            char_self.get_effect( exc ).set_intensity( -lvl, alert, char_self.world() );
        } else {
            char_self.add_effect( exc, 1_turns, true, -lvl );
        }
    }
}

void ccb::domains::character::rooted_message( const Character &char_self )
{
    if( char_self.has_trait( trait_ROOTS2 ) || char_self.has_trait( trait_ROOTS3 ) ||
        char_self.has_trait( trait_CHLOROMORPH ) ) {
        const map &here = char_self.active_map();
        if( here.has_flag( ter_furn_flag::TFLAG_PLOWABLE, char_self.pos_bub() ) &&
            ccb::domains::character::is_barefoot( char_self ) ) {
            ccb::sim::messages::push( char_self.world(),  m_info, _( "You sink your roots into the soil." ) );
        }
    }
}

void ccb::domains::character::rooted( Character &char_self )
// This assumes that daily Iron, Calcium, and Thirst needs should be filled at the same rate.
// Baseline humans need 96 Iron and Calcium, and 288 Thirst per day.
// Thirst level -40 puts it right in the middle of the 'Hydrated' zone.
// TODO: The rates for iron, calcium, and thirst should probably be pulled from the nutritional data rather than being hardcoded here, so that future balance changes don't break this.
{
    if( char_self.has_trait( trait_ROOTS2 ) || char_self.has_trait( trait_ROOTS3 ) ||
        char_self.has_trait( trait_CHLOROMORPH ) ) {
        const map &here = char_self.active_map();
        if( here.has_flag( ter_furn_flag::TFLAG_PLOWABLE, char_self.pos_bub() ) &&
            ccb::domains::character::is_barefoot( char_self ) ) {
            int time_to_full = 43200; // 12 hours
            if( char_self.has_trait( trait_ROOTS3 ) || char_self.has_trait( trait_CHLOROMORPH ) ) {
                time_to_full += -14400;    // -4 hours
            }
            if( ccb::sim::random::ratio( char_self.world(),  96, time_to_full ) ) {
                char_self.vitamin_mod( vitamin_iron, 1 );
                char_self.vitamin_mod( vitamin_calcium, 1 );
                char_self.mod_daily_health( 5, 50 );
            }
            if( char_self.get_thirst() > -40 &&
                ccb::sim::random::ratio( char_self.world(),  288, time_to_full ) ) {
                char_self.mod_thirst( -1 );
            }
        }
    }
}

bool ccb::domains::character::can_hear( const Character &char_self,  const tripoint_bub_ms &source,
                                        const int volume )
{
    if( char_self.is_deaf() ) {
        return false;
    }

    // source is in-ear and at our square, we can hear it
    if( source == char_self.pos_bub() && volume == 0 ) {
        return true;
    }
    const int dist = rl_dist( source, char_self.pos_bub() );
    const float volume_multiplier = ccb::domains::character::hearing_ability( char_self );
    const int sound_attn = ( char_self.world() != nullptr && char_self.world()->weather() != nullptr ) ?
                           char_self.world()->weather()->weather_id->sound_attn : 0;
    return ( volume - sound_attn ) * volume_multiplier >= dist;
}

float ccb::domains::character::hearing_ability( const Character &char_self )
{
    float volume_multiplier = 1.0f;

    volume_multiplier = char_self.enchantment_cache->modify_value( enchant_vals::mod::HEARING_MULT,
                        volume_multiplier );

    if( char_self.has_effect( effect_deaf ) ) {
        // Scale linearly up to 30 minutes
        volume_multiplier *= ( 30_minutes - char_self.get_effect_dur( effect_deaf ) ) / 30_minutes;
    }

    return volume_multiplier;
}

double ccb::domains::character::vomit_mod( Character &char_self )
{
    double mod = 1;

    mod = char_self.enchantment_cache->modify_value( enchant_vals::mod::VOMIT_MUL, mod );

    // If you're already nauseous, any food in your stomach greatly
    // increases chance of vomiting. Liquids don't provoke vomiting, though.
    if( char_self.metabolism().stomach.contains() != 0_ml && char_self.has_effect( effect_nausea ) ) {
        mod *= char_self.get_effect_int( effect_nausea );
    }
    return mod;
}

void ccb::domains::character::environmental_revert_effect( Character &char_self )
{
    char_self.metabolism().addictions.clear();
    char_self.mind().morale->clear();

    char_self.set_all_parts_hp_to_max();
    char_self.set_hunger( 0 );
    char_self.set_thirst( 0 );
    char_self.set_sleepiness( 0 );
    ccb::domains::character::set_lifestyle( char_self,  0 );
    ccb::domains::character::set_daily_health( char_self,  0 );
    char_self.set_stim( 0 );
    char_self.set_pain( 0 );
    char_self.set_painkiller( 0 );
    char_self.set_rad( 0 );

    ccb::domains::character::recalc_sight_limits( char_self );
    char_self.calc_encumbrance();
}
