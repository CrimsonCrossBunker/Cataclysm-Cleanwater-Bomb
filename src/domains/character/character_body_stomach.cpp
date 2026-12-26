#include "domains/character/character_body_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "activities/activity_tracker.h"
#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_attire.h"
#include "domains/systems/color.h"
#include "domains/systems/display.h"
#include "domains/character/effect.h"
#include "domains/items/flag.h"
#include "domains/systems/game_constants.h"
#include "protocol/command.h"
#include "sim/world/choice_session.h"
#include "domains/systems/magic.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/mapdata.h"
#include "domains/systems/output_text.h"
#include "domains/systems/overmapbuffer.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/rng.h"
#include "domains/character/stomach.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_gen.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/game/world_ops.h"
#include "domains/character/character.h"

static const efftype_id effect_bandaged( "bandaged" );
static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_disinfected( "disinfected" );
static const efftype_id effect_hunger_blank( "hunger_blank" );
static const efftype_id effect_hunger_engorged( "hunger_engorged" );
static const efftype_id effect_hunger_famished( "hunger_famished" );
static const efftype_id effect_hunger_full( "hunger_full" );
static const efftype_id effect_hunger_hungry( "hunger_hungry" );
static const efftype_id effect_hunger_near_starving( "hunger_near_starving" );
static const efftype_id effect_hunger_satisfied( "hunger_satisfied" );
static const efftype_id effect_hunger_starving( "hunger_starving" );
static const efftype_id effect_hunger_very_hungry( "hunger_very_hungry" );
static const efftype_id effect_infected( "infected" );
static const efftype_id effect_mending( "mending" );
static const json_character_flag json_flag_HUNGER_DISRUPTION( "HUNGER_DISRUPTION" );
static const json_character_flag json_flag_NO_THIRST( "NO_THIRST" );
static const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
static const trait_id trait_DEBUG_LS( "DEBUG_LS" );
static const trait_id trait_M_DEPENDENT( "M_DEPENDENT" );

namespace
{

void update_stomach_hunger_value( Character &char_self, const units::volume &stomach_capacity )
{
    if( char_self.metabolism().stomach.time_since_ate( calendar::now( char_self.world() ) ) >
        10_minutes ) {
        if( char_self.metabolism().stomach.contains() >= stomach_capacity &&
            char_self.get_hunger() > -61 ) {
            char_self.set_hunger( -61 );
        } else if( char_self.metabolism().stomach.contains() >= stomach_capacity / 2 &&
                   char_self.get_hunger() > -21 ) {
            char_self.set_hunger( -21 );
        } else if( char_self.metabolism().stomach.contains() >= stomach_capacity / 8 &&
                   char_self.get_hunger() > -1 ) {
            char_self.set_hunger( -1 );
        } else if( char_self.metabolism().stomach.contains() == 0_ml ) {
            if( char_self.metabolism().guts.get_calories() == 0 &&
                char_self.get_stored_kcal() < char_self.get_healthy_kcal() && char_self.get_hunger() < 300 ) {
                char_self.set_hunger( 300 );
            } else if( char_self.get_hunger() < 100 &&
                       ( ( char_self.metabolism().guts.get_calories() == 0 &&
                           char_self.get_stored_kcal() >= char_self.get_healthy_kcal() ) ||
                         char_self.get_stored_kcal() < char_self.get_healthy_kcal() ) ) {
                char_self.set_hunger( 100 );
            } else if( char_self.get_hunger() < 0 ) {
                char_self.set_hunger( 0 );
            }
        }
    } else {
        if( char_self.metabolism().stomach.contains() >= stomach_capacity &&
            char_self.get_hunger() > -61 ) {
            char_self.set_hunger( -61 );
        } else if( char_self.metabolism().stomach.contains() >= stomach_capacity * 3 / 4 &&
                   char_self.get_hunger() > -21 ) {
            char_self.set_hunger( -21 );
        } else if( char_self.metabolism().stomach.contains() >= stomach_capacity / 2 &&
                   char_self.get_hunger() > -1 ) {
            char_self.set_hunger( -1 );
        } else if( char_self.metabolism().stomach.contains() > 0_ml &&
                   char_self.get_kcal_percent() > 0.95 ) {
            char_self.set_hunger( 0 );
        }
    }
}

void update_stomach_hunger_effect( Character &char_self )
{
    const bool calorie_deficit = ccb::domains::character::has_calorie_deficit( char_self );
    const units::volume contains = char_self.metabolism().stomach.contains();
    const units::volume cap = char_self.metabolism().stomach.capacity( char_self );

    efftype_id hunger_effect;
    const time_point now = calendar::now( char_self.world() );
    const bool just_ate = char_self.metabolism().stomach.time_since_ate( now ) < 15_minutes;
    const bool recently_ate = char_self.metabolism().stomach.time_since_ate( now ) < 3_hours;
    if( calorie_deficit ) {
        if( char_self.metabolism().stomach.would_be_engorged_with( char_self, 0_ml, calorie_deficit ) ) {
            hunger_effect = effect_hunger_engorged;
        } else if( char_self.metabolism().stomach.would_be_full_with( char_self, 0_ml, calorie_deficit ) ) {
            hunger_effect = effect_hunger_full;
        } else if( just_ate && contains > cap / 2 ) {
            hunger_effect = effect_hunger_satisfied;
        } else if( just_ate ) {
            hunger_effect = effect_hunger_hungry;
        } else if( recently_ate ) {
            hunger_effect = effect_hunger_very_hungry;
        } else if( char_self.get_bmi_fat() < character_weight_category::underweight ) {
            hunger_effect = effect_hunger_near_starving;
        } else if( char_self.get_bmi_fat() < character_weight_category::emaciated ) {
            hunger_effect = effect_hunger_starving;
        } else {
            hunger_effect = effect_hunger_famished;
        }
    } else {
        if( char_self.metabolism().stomach.would_be_engorged_with( char_self, 0_ml, calorie_deficit ) ) {
            hunger_effect = effect_hunger_engorged;
        } else if( char_self.metabolism().stomach.would_be_full_with( char_self, 0_ml, calorie_deficit ) ) {
            hunger_effect = effect_hunger_full;
        } else if( recently_ate && contains >= cap * 3 / 8 ) {
            hunger_effect = effect_hunger_satisfied;
        } else if( recently_ate || contains > 0_ml ) {
            hunger_effect = effect_hunger_blank;
        } else if( char_self.get_bmi_fat() > character_weight_category::overweight ) {
            hunger_effect = effect_hunger_hungry;
        } else {
            hunger_effect = effect_hunger_very_hungry;
        }
    }
    if( char_self.has_effect_with_flag( json_flag_HUNGER_DISRUPTION ) ) {
        hunger_effect = effect_hunger_blank;
    }
    if( !char_self.has_effect( hunger_effect ) ) {
        char_self.remove_effect( effect_hunger_engorged );
        char_self.remove_effect( effect_hunger_full );
        char_self.remove_effect( effect_hunger_satisfied );
        char_self.remove_effect( effect_hunger_hungry );
        char_self.remove_effect( effect_hunger_very_hungry );
        char_self.remove_effect( effect_hunger_near_starving );
        char_self.remove_effect( effect_hunger_starving );
        char_self.remove_effect( effect_hunger_famished );
        char_self.remove_effect( effect_hunger_blank );
        char_self.add_effect( hunger_effect, 24_hours, true );
    }
}

std::string format_body_window_hp( const Character &char_self, const bodypart_id &bp,
                                   const int current_hp, const int maximal_hp,
                                   const float cur_hp_pcnt, const bool limb_is_mending,
                                   const bool limb_is_broken, const bool no_feeling,
                                   const bool precise, std::string &desc )
{
    std::string hp_str;
    if( limb_is_mending ) {
        desc += colorize( _( "It is broken, but has been set, and just needs time to heal." ),
                          c_blue ) + "\n";
        if( no_feeling ) {
            hp_str = colorize( "==%==", c_blue );
        } else {
            const effect &eff = char_self.get_effect( effect_mending, bp );
            const int mend_perc = eff.is_null() ? 0.0 : 100 * eff.get_duration() / eff.get_max_duration();

            const int num = mend_perc / 20;
            hp_str = colorize( std::string( num, '#' ) + std::string( 5 - num, '=' ), c_blue );
            if( precise ) {
                hp_str = string_format( "%s %3d%%", hp_str, mend_perc );
            }
        }
    } else if( limb_is_broken ) {
        desc += colorize( _( "It is broken.  It needs a splint or surgical attention." ), c_red ) + "\n";
        hp_str = "==%==";
    } else if( no_feeling ) {
        if( cur_hp_pcnt < 0.125f ) {
            hp_str = colorize( _( "Very Bad" ), c_red );
        } else if( cur_hp_pcnt < 0.375f ) {
            hp_str = colorize( _( "Bad" ), c_light_red );
        } else if( cur_hp_pcnt < 0.625f ) {
            hp_str = colorize( _( "So-so" ), c_yellow );
        } else if( cur_hp_pcnt < 0.875f ) {
            hp_str = colorize( _( "Okay" ), c_light_green );
        } else {
            hp_str = colorize( _( "Good" ), c_green );
        }
    } else {
        std::pair<std::string, nc_color> h_bar = get_hp_bar( current_hp, maximal_hp, false );
        hp_str = colorize( h_bar.first, h_bar.second ) +
                 colorize( std::string( 5 - utf8_width( h_bar.first ), '.' ), c_white );

        if( precise ) {
            hp_str = string_format( "%s %3d/%d", hp_str, current_hp, maximal_hp );
        }
    }
    return hp_str;
}

void append_body_window_treatments( const Character &char_self, const bodypart_id &bp,
                                    const bool allowed, const float cur_hp_pcnt, const int bleed,
                                    const float bite, const float infect,
                                    const float bandage_power, const float disinfectant_power,
                                    const bool bleeding, const bool bitten, const bool infected,
                                    std::string &desc, int &treatment_rank )
{
    const bool bandaged = char_self.has_effect( effect_bandaged, bp.id() );
    const int b_power = char_self.get_effect_int( effect_bandaged, bp );
    const int d_power = char_self.get_effect_int( effect_disinfected, bp );
    int new_b_power = static_cast<int>( std::floor( bandage_power ) );
    if( bandaged ) {
        const effect &eff = char_self.get_effect( effect_bandaged, bp );
        if( new_b_power > eff.get_max_intensity() ) {
            new_b_power = eff.get_max_intensity();
        }
    }
    const int new_d_power = static_cast<int>( std::floor( disinfectant_power ) );

    if( bleeding ) {
        const int bleeding_intensity = char_self.get_effect_int( effect_bleed, bp );
        desc += string_format( _( "Bleeding: %s" ),
                               colorize( char_self.get_effect( effect_bleed, bp ).get_speed_name(),
                                         colorize_bleeding_intensity( bleeding_intensity ) ) );
        if( bleed > 0 ) {
            int percent = static_cast<int>( bleed * 100 / bleeding_intensity );
            percent = std::min( percent, 100 );
            desc += " -> " + colorize( string_format( _( "%d %% improvement" ), percent ), c_green );
            treatment_rank += 70 + bleeding_intensity;
        }
        desc += "\n";
    }

    if( allowed && ( new_b_power > 0 || b_power > 0 ) ) {
        desc += string_format( _( "Bandaged: %s" ), texitify_healing_power( b_power ) );
        if( new_b_power > 0 ) {
            desc += string_format( " -> %s", texitify_healing_power( new_b_power ) );
            if( new_b_power <= b_power ) {
                desc += _( " (no improvement)" );
            } else {
                treatment_rank += ( 1 - cur_hp_pcnt ) * 10;
                treatment_rank += new_b_power - b_power;
                treatment_rank += b_power == 0 ? 10 : 0;
            }
        }
        desc += "\n";
    }

    if( allowed && ( d_power > 0 || new_d_power > 0 ) ) {
        desc += string_format( _( "Disinfected: %s" ), texitify_healing_power( d_power ) );
        if( new_d_power > 0 ) {
            desc += string_format( " -> %s",  texitify_healing_power( new_d_power ) );
            if( new_d_power <= d_power ) {
                desc += _( " (no improvement)" );
            } else {
                treatment_rank += 30 + ( 1 - cur_hp_pcnt ) * 10;
                treatment_rank += new_d_power - d_power;
                treatment_rank += d_power == 0 ? 10 : 0;
            }
        }
        desc += "\n";
    }

    if( bitten ) {
        desc += string_format( "%s: ", char_self.get_effect( effect_bite, bp ).get_speed_name() );
        if( bite > 0 ) {
            desc += colorize( string_format( _( "Chance to clean and disinfect: %d %%" ),
                                             static_cast<int>( bite * 100 ) ), c_light_green );
            treatment_rank += 60 + bite * 10;
        } else {
            desc += colorize( _( "It has a deep bite wound that needs cleaning." ), c_red );
        }
        desc += "\n";
    }

    if( infected ) {
        desc += string_format( "%s: ", char_self.get_effect( effect_infected, bp ).get_speed_name() );
        if( infect > 0 ) {
            desc += colorize( string_format( _( "Chance to cure infection: %d %%" ),
                                             static_cast<int>( infect * 100 ) ), c_light_green ) + "\n";
            treatment_rank += 60 + infect * 10;
        } else {
            desc += colorize(
                        _( "It has a deep wound that looks to have a septic infection.  Antibiotics might be required." ),
                        c_red );
        }
        desc += "\n";
    }
}

struct healable_bp {
    mutable bool allowed;
    bodypart_id bp;
    std::string name; // Translated name as it appears in the menu.
    int bonus;
};

bodypart_id query_body_window( const Character &char_self, const std::string &menu_header,
                               const std::vector<healable_bp> &parts,
                               std::vector<ccb::protocol::ChoiceOption> choice_opts,
                               const bool is_valid_choice, const int default_selection_idx )
{
    std::string prompt = menu_header;
    if( !is_valid_choice ) {
        choice_opts.clear();
        prompt = _( "No limb would benefit from it." );
        choice_opts.push_back( { "cancel", _( "Cancel" ), true } );
    }

    ccb::protocol::ChoiceSpec spec = ccb::protocol::ChoiceSpec::select_one(
                                         "character_body::body_window", prompt, std::move( choice_opts ), true );
    if( is_valid_choice && default_selection_idx >= 0 ) {
        spec.default_int = default_selection_idx;
    }

    const ccb::protocol::ChoiceAnswer *const ans = ccb::sim::ChoiceSession::query_active(
                char_self.world(), std::move( spec ) );
    if( !is_valid_choice || ans == nullptr || ans->cancelled || !ans->selected_index ||
        *ans->selected_index < 0 || static_cast<size_t>( *ans->selected_index ) >= parts.size() ||
        !parts[*ans->selected_index].allowed ) {
        return bodypart_str_id::NULL_ID();
    }
    return parts[*ans->selected_index].bp;
}

} // namespace

void ccb::domains::character::update_stomach( Character &char_self,  const time_point &from,
        const time_point &to )
{
    const needs_rates rates = ccb::domains::character::calc_needs_rates( char_self );
    // No food/thirst/sleepiness clock at all
    const bool debug_ls = char_self.has_trait( trait_DEBUG_LS );
    const bool foodless = debug_ls || !ccb::domains::character::needs_food( char_self );
    const bool no_thirst = char_self.has_flag( json_flag_NO_THIRST );
    const bool mycus = char_self.has_trait( trait_M_DEPENDENT );
    const float kcal_per_time = ccb::domains::character::get_bmr( char_self ) / ( 12.0f * 24.0f );
    const int five_mins = character_body_detail::ticks_between( from, to, 5_minutes );
    const int half_hours = character_body_detail::ticks_between( from, to, 30_minutes );
    const units::volume stomach_capacity = char_self.metabolism().stomach.capacity( char_self );

    if( five_mins > 0 ) {
        food_summary digested_to_guts = char_self.metabolism().stomach.digest( char_self, rates, five_mins,
                                        half_hours );
        food_summary digested_to_body = char_self.metabolism().guts.digest( char_self, rates, five_mins,
                                        half_hours );
        char_self.mod_thirst( -units::to_milliliter<int>( digested_to_guts.water ) / 5 );
        for( const auto &vitamin : digested_to_guts.nutr.vitamins() ) {
            std::map<vitamin_id, int> drug_vitamins;
            const vitamin_type &vitamin_type = vitamin.first->type();
            if( vitamin_type == vitamin_type::DRUG ) {
                drug_vitamins[vitamin.first] = vitamin.second;
            }
            ccb::domains::character::vitamins_mod( char_self,
                                                   ccb::domains::character::effect_vitamin_mod( char_self,  drug_vitamins ) );
        }

        const time_point now = calendar::now( char_self.world() );
        char_self.metabolism().guts.ingest( digested_to_guts, now );

        char_self.mod_stored_kcal( digested_to_body.nutr.kcal() );
        ccb::domains::character::vitamins_mod( char_self,
                                               ccb::domains::character::effect_vitamin_mod( char_self,  digested_to_body.nutr.vitamins() ) );
        char_self.log_activity_level( char_self.metabolism().activity_history.average_activity( now ) );

        if( !foodless && rates.hunger > 0.0f ) {
            char_self.mod_hunger( roll_remainder( char_self.world(),  rates.hunger * five_mins ) );
            ccb::domains::character::mod_stored_calories( char_self,
                    -std::floor( five_mins * kcal_per_time * 1000 ) );
        }
    }
    if( foodless ) {
        return;
    }
    update_stomach_hunger_value( char_self, stomach_capacity );

    if( !foodless && rates.thirst > 0.0f ) {
        char_self.mod_thirst( roll_remainder( char_self.world(),  rates.thirst * five_mins ) );
    }
    if( mycus || no_thirst ) {
        char_self.set_thirst( 0 );
    }

    update_stomach_hunger_effect( char_self );
}

bodypart_id ccb::domains::character::body_window( const Character &char_self,
        const std::string &menu_header,
        bool show_all, bool precise,
        int normal_bonus, int /* head_bonus */, int /* torso_bonus */,
        int bleed, float bite, float infect, float bandage_power, float disinfectant_power )
{
    std::vector<healable_bp> parts;
    for( const bodypart_id &part : char_self.get_all_body_parts( get_body_part_flags::only_main ) ) {
        parts.push_back( { false, part, part->name.translated(), normal_bonus } );
    }

    int max_bp_name_len = 0;
    for( const healable_bp &e : parts ) {
        max_bp_name_len = std::max( max_bp_name_len, utf8_width( e.name ) );
    }

    std::vector<ccb::protocol::ChoiceOption> choice_opts;
    choice_opts.reserve( parts.size() );
    bool is_valid_choice = false;
    int default_selection_idx = -1;
    int default_selection_treatment_rank = 0;

    const ccb::sim::WorldRuntime *const wr = char_self.world();
    const bool no_feeling = wr != nullptr && wr->primary_avatar() != nullptr &&
                            &char_self == &wr->u() && char_self.has_flag( json_flag_PAIN_IMMUNE );

    for( size_t i = 0; i < parts.size(); i++ ) {
        const healable_bp &e = parts[i];
        const bodypart_id &bp = e.bp;
        const int maximal_hp = char_self.get_part_hp_max( bp );
        const int current_hp = char_self.get_part_hp_cur( bp );
        const float cur_hp_pcnt = current_hp / static_cast<float>( maximal_hp );
        const nc_color state_col = display::limb_color( char_self, bp, bleed > 0, bite > 0.0f,
                                   infect > 0.0f );
        const bool has_curable_effect = state_col != c_light_gray;
        const nc_color all_state_col = display::limb_color( char_self, bp, true, true, true );
        const bool limb_is_broken = char_self.is_limb_broken( bp );
        const bool limb_is_mending = char_self.worn_with_flag( flag_SPLINT, bp );
        int treatment_rank = 0;

        if( show_all || has_curable_effect ) { // NOLINT(bugprone-branch-clone)
            e.allowed = true;
        } else if( limb_is_broken ) { // NOLINT(bugprone-branch-clone)
            e.allowed = false;
        } else if( current_hp < maximal_hp && ( e.bonus != 0 || bandage_power > 0.0f  ||
                                                disinfectant_power > 0.0f ) ) {
            e.allowed = true;
        } else {
            e.allowed = false;
        }

        std::string msg;
        std::string desc;
        const bool bleeding = char_self.has_effect( effect_bleed, bp.id() );
        const bool bitten = char_self.has_effect( effect_bite, bp.id() );
        const bool infected = char_self.has_effect( effect_infected, bp.id() );

        const auto &aligned_name = std::string( max_bp_name_len - utf8_width( e.name ), ' ' ) + e.name;
        const std::string hp_str = format_body_window_hp( char_self, bp, current_hp, maximal_hp,
                                   cur_hp_pcnt, limb_is_mending, limb_is_broken, no_feeling, precise, desc );
        msg += colorize( aligned_name, all_state_col ) + " " + hp_str;

        append_body_window_treatments( char_self, bp, e.allowed, cur_hp_pcnt, bleed, bite, infect,
                                       bandage_power, disinfectant_power, bleeding, bitten, infected,
                                       desc, treatment_rank );

        if( ( !e.allowed && !limb_is_broken ) || ( show_all && current_hp == maximal_hp &&
                !limb_is_broken && !bitten && !infected && !bleeding ) ) {
            desc += colorize( _( "Healthy." ), c_green ) + "\n";
        }
        if( !e.allowed ) {
            desc += colorize( _( "You don't expect any effect from using this." ), c_yellow );
        } else {
            is_valid_choice = true;
            if( default_selection_idx < 0 || treatment_rank > default_selection_treatment_rank ) {
                default_selection_treatment_rank = treatment_rank;
                default_selection_idx = static_cast<int>( i );
            }
        }
        choice_opts.push_back( { bp.id().str(), msg, e.allowed, desc } );
    }

    return query_body_window( char_self, menu_header, parts, std::move( choice_opts ),
                              is_valid_choice, default_selection_idx );
}
