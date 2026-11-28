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
#include "avatar.h"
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


static const bionic_id bio_synlungs( "bio_synlungs" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_drunk( "drunk" );
static const json_character_flag json_flag_ACIDBLOOD( "ACIDBLOOD" );
static const json_character_flag json_flag_CANNIBAL( "CANNIBAL" );
static const json_character_flag json_flag_GRAB( "GRAB" );
static const json_character_flag json_flag_INSECTBLOOD( "INSECTBLOOD" );
static const json_character_flag json_flag_INVERTEBRATEBLOOD( "INVERTEBRATEBLOOD" );
static const json_character_flag json_flag_PLANTBLOOD( "PLANTBLOOD" );
static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );
static const json_character_flag json_flag_SAPIOVORE( "SAPIOVORE" );
static const proficiency_id proficiency_prof_dissect_humans( "prof_dissect_humans" );
static const species_id species_HUMAN( "HUMAN" );
static const trait_id trait_FACIAL_HAIR_NONE( "FACIAL_HAIR_NONE" );
static const trait_id trait_FAERIECREATURE( "FAERIECREATURE" );
static const trait_id trait_INSENSITIVITY( "INSENSITIVITY" );
static const std::string type_hair_color( "hair_color" );
static const std::string type_hair_style( "hair_style" );
static const std::string type_skin_tone( "skin_tone" );
static const std::string type_facial_hair( "facial_hair" );
static const std::string type_eye_color( "eye_color" );

void Character::randomize_height()
{
    // Height distribution data is taken from CDC distributes statistics for the US population
    // https://github.com/CleverRaven/Cataclysm-DDA/pull/49270#issuecomment-861339732
    const int x = std::round( normal_roll( 168.35, 15.50 ) );
    identity_.init_height = clamp( x, Character::min_height(), Character::max_height() );
}

int Character::count_threshold_substitute_traits() const
{
    int count = 0;
    for( const mutation_branch &mut : mutation_branch::get_all() ) {
        if( !mut.threshold_substitutes.empty() && has_trait( mut.id ) &&
            std::find_if( mut.threshold_substitutes.begin(), mut.threshold_substitutes.end(),
        [this]( const trait_id & t ) {
        return has_trait( t );
        } ) != mut.threshold_substitutes.end() ) {
            ++count;
            break;
        }
    }
    return count;
}

int Character::get_oxygen_max() const
{
    return 30 + ( has_bionic( bio_synlungs ) ? 30 : 2 * get_str() );
}

void Character::randomize_heartrate()
{
    // assume starting character is sedentary so we have some room to go down for cardio hr lowering
    body_state_.avg_nat_bpm = rng_normal( 70, 90 );
}

void Character::randomize_blood()
{
    // Blood type distribution data is taken from this study on blood types of
    // COVID-19 patients presented to five major hospitals in Massachusetts:
    // https://www.ncbi.nlm.nih.gov/pmc/articles/PMC7354354/
    // and is adjusted for racial/ethnic distribution in game, which is defined in
    // data/json/npcs/appearance_trait_groups.json
    static const std::array<std::tuple<double, blood_type, bool>, 8> blood_type_distribution = {{
            std::make_tuple( 0.3821, blood_type::blood_O, true ),
            std::make_tuple( 0.0387, blood_type::blood_O, false ),
            std::make_tuple( 0.3380, blood_type::blood_A, true ),
            std::make_tuple( 0.0414, blood_type::blood_A, false ),
            std::make_tuple( 0.1361, blood_type::blood_B, true ),
            std::make_tuple( 0.0134, blood_type::blood_B, false ),
            std::make_tuple( 0.0437, blood_type::blood_AB, true ),
            std::make_tuple( 0.0066, blood_type::blood_AB, false )
        }
    };
    const double x = rng_float( 0.0, 1.0 );
    double cumulative_prob = 0.0;
    for( const std::tuple<double, blood_type, bool> &type : blood_type_distribution ) {
        cumulative_prob += std::get<0>( type );
        if( x <= cumulative_prob ) {
            body_state_.my_blood_type = std::get<1>( type );
            body_state_.blood_rh_factor = std::get<2>( type );
            return;
        }
    }
    body_state_.my_blood_type = blood_type::blood_AB;
    body_state_.blood_rh_factor = false;
}
void Character::randomize_cosmetics()
{
    randomize_cosmetic_trait( type_hair_color );
    randomize_cosmetic_trait( type_hair_style );
    randomize_cosmetic_trait( type_skin_tone );
    randomize_cosmetic_trait( type_eye_color );
    //arbitrary 50% chance to add beard to male characters
    if( identity_.male && one_in( 2 ) ) {
        randomize_cosmetic_trait( type_facial_hair );
    } else {
        set_mutation( trait_FACIAL_HAIR_NONE );
    }
}

void Character::starting_inv_damage_worn( int days )
{
    //damage equipment depending on days passed
    int chances_to_damage = std::max( days / 14 + rng( -3, 3 ), 0 );
    do {
        std::vector<item *> worn_items;
        inventory_.worn.inv_dump( worn_items );
        if( !worn_items.empty() ) {
            item *to_damage = random_entry( worn_items );
            int damage_count = rng( 1, 3 );
            bool destroy = false;
            do {
                destroy = to_damage->inc_damage();
                if( destroy ) {
                    //if the clothing was destroyed in a simulated "dangerous situation", all contained items are lost
                    i_rem( to_damage );
                }
            } while( damage_count-- > 0 && !destroy );
        }
    } while( chances_to_damage-- > 0 );
}

field_type_id Character::bloodType() const
{
    if( has_flag( json_flag_ACIDBLOOD ) ) {
        return fd_acid;
    }
    if( has_flag( json_flag_PLANTBLOOD ) ) {
        return fd_blood_veggy;
    }
    if( has_flag( json_flag_INSECTBLOOD ) ) {
        return fd_blood_insect;
    }
    if( has_flag( json_flag_INVERTEBRATEBLOOD ) ) {
        return fd_blood_invertebrate;
    }
    return fd_blood;
}
field_type_id Character::gibType() const
{
    return fd_gibs_flesh;
}

bool Character::in_species( const species_id &spec ) const
{
    return spec == species_HUMAN;
}

const std::string &Character::symbol() const
{
    static const std::string character_symbol( "@" );
    return character_symbol;
}



creature_size Character::get_size() const
{
    return body_state_.size_class;
}

std::string Character::disp_name( bool possessive, bool capitalize_first ) const
{
    return is_avatar() ? as_avatar()->display_name( possessive,
            capitalize_first ) : as_npc()->display_name( possessive );
}

std::string Character::disp_profession() const
{
    if( !identity_.custom_profession.empty() ) {
        return identity_.custom_profession;
    }
    if( is_npc() && as_npc()->myclass != npc_class_id::NULL_ID() ) {
        if( identity_.play_name_suffix ) {
            return identity_.play_name_suffix.value();
        }
    }
    if( identity_.prof != nullptr && identity_.prof != profession::generic() ) {
        return identity_.prof->gender_appropriate_name( identity_.male );
    }
    return "";
}

std::string Character::name_and_maybe_activity() const
{
    return disp_name( false, true );
}

std::string Character::skin_name() const
{
    // TODO: Return actual deflecting layer name
    return _( "armor" );
}

//message related stuff
void Character::add_msg_if_player( const std::string &msg ) const
{
    Messages::add_msg( msg );
}

void Character::add_msg_player_or_npc( const std::string &player_msg,
                                       const std::string &/*npc_msg*/ ) const
{
    Messages::add_msg( player_msg );
}

void Character::add_msg_if_player( const game_message_params &params, const std::string &msg ) const
{
    Messages::add_msg( params, msg );
}

void Character::add_msg_player_or_npc( const game_message_params &params,
                                       const std::string &player_msg,
                                       const std::string &/*npc_msg*/ ) const
{
    Messages::add_msg( params, player_msg );
}

void Character::add_msg_player_or_say( const std::string &player_msg,
                                       const std::string &/*npc_speech*/ ) const
{
    Messages::add_msg( player_msg );
}

void Character::add_msg_player_or_say( const game_message_params &params,
                                       const std::string &player_msg,
                                       const std::string &/*npc_speech*/ ) const
{
    Messages::add_msg( params, player_msg );
}



std::string Character::get_name() const
{
    return identity_.play_name.value_or( identity_.name );
}

std::vector<std::string> Character::get_grammatical_genders() const
{
    if( identity_.male ) {
        return { "m" };
    } else {
        return { "f" };
    }
}

nc_color Character::symbol_color() const
{
    nc_color basic = basic_symbol_color();

    if( has_effect( effect_downed ) ) {
        return hilite( basic );
    } else if( has_flag( json_flag_GRAB ) ) {
        return cyan_background( basic );
    }

    const field &fields = get_map().field_at( pos_bub() );

    // Priority: electricity, fire, acid, gases
    bool has_elec = false;
    bool has_fire = false;
    bool has_acid = false;
    bool has_fume = false;
    for( const auto &field : fields ) {
        has_elec = field.first.obj().has_elec;
        if( has_elec ) {
            return hilite( basic );
        }
        has_fire = field.first.obj().has_fire;
        has_acid = field.first.obj().has_acid;
        has_fume = field.first.obj().has_fume;
    }
    if( has_fire ) {
        return red_background( basic );
    }
    if( has_acid ) {
        return green_background( basic );
    }
    if( has_fume ) {
        return white_background( basic );
    }
    if( in_sleep_state() ) {
        return hilite( basic );
    }
    return basic;
}



void Character::reset_chargen_attributes()
{
    identity_.init_age = 25;
    identity_.init_height = 175;
}

int Character::base_age() const
{
    return identity_.init_age;
}

void Character::set_base_age( int age )
{
    identity_.init_age = age;
}

void Character::mod_base_age( int mod )
{
    identity_.init_age += mod;
}

int Character::age( time_point when ) const
{
    int years_since_cataclysm = to_turns<int>( when - calendar::turn_zero ) /
                                to_turns<int>( calendar::year_length() );
    return identity_.init_age + years_since_cataclysm;
}

std::string Character::age_string( time_point when ) const
{
    //~ how old the character is in years. try to limit number of characters to fit on the screen
    std::string unformatted = _( "%d years" );
    return string_format( unformatted, age( when ) );
}

namespace
{
struct HeightLimits {
    int min_height = 0;
    int base_height = 0;
    int max_height = 0;
};
} // namespace

/** Min and max heights in cm for each size category */
static const std::map < creature_size, HeightLimits > size_category_height_limits {
    { creature_size::tiny, { 58, 70, 87 } },
    { creature_size::small, { 88, 122, 144 } },
    { creature_size::medium, { 145, 175, 200 } }, // minimum is 2 std. deviations below average female height
    { creature_size::large, { 201, 227, 250 } },
    { creature_size::huge, { 251, 280, 320 } },
};

int Character::min_height( creature_size size_category )
{
    return size_category_height_limits.at( size_category ).min_height;
}

int Character::default_height( creature_size size_category )
{
    return size_category_height_limits.at( size_category ).base_height;
}

int Character::max_height( creature_size size_category )
{
    return size_category_height_limits.at( size_category ).max_height;
}

int Character::base_height() const
{
    return identity_.init_height;
}

void Character::set_base_height( int height )
{
    identity_.init_height = height;
}

void Character::mod_base_height( int mod )
{
    identity_.init_height += mod;
}

std::string Character::height_string() const
{
    const bool metric = get_option < std::string > ( "DISTANCE_UNITS" ) == "metric";

    if( metric ) {
        std::string metric_string = _( "%d cm" );
        return string_format( metric_string, height() );
    }

    int total_inches = std::round( height() / 2.54 );
    int feet = std::floor( total_inches / 12 );
    int remainder_inches = total_inches % 12;
    return string_format( "%d\'%d\"", feet, remainder_inches );
}

int Character::height() const
{
    const double base_height_deviation = base_height() / static_cast < double >
                                         ( Character::default_height() );
    const HeightLimits &limits = size_category_height_limits.at( get_size() );
    return clamp < int > ( std::round( base_height_deviation * limits.base_height ),
                           limits.min_height, limits.max_height );
}

int Character::base_bmr() const
{
    /**
    Values are for males, and average!
    */
    const int equation_constant = 5;
    const int weight_factor = units::to_gram < int > ( bodyweight() / 100.0 );
    const int height_factor = 6.25 * height();
    const int age_factor = 5 * age();
    return metabolic_rate_base() * ( weight_factor + height_factor - age_factor + equation_constant );
}



int Character::intimidation() const
{
    /** @EFFECT_STR increases intimidation factor */
    int ret = get_str() * 2;
    if( inventory_.weapon.is_gun() ) {
        ret += 10;
    }
    for( const damage_type &dt : damage_type::get_all() ) {
        if( dt.melee_only && inventory_.weapon.damage_melee( dt.id ) >= 12 ) {
            ret += 5;
            break;
        }
    }

    if( get_stim() > 20 ) {
        ret += 2;
    }
    if( has_effect( effect_drunk ) ) {
        ret -= 4;
    }
    ret = enchantment_cache->modify_value( enchant_vals::mod::SOCIAL_INTIMIDATE, ret );
    return ret;
}



bool Character::empathizes_with_species( const species_id &species ) const
{
    if( has_flag( json_flag_CANNIBAL ) || has_flag( json_flag_PSYCHOPATH ) ||
        has_flag( json_flag_SAPIOVORE ) ) {
        return false;
    }
    // Negative empathy list.  Takes precedence over positive traits or human
    for( const trait_id &mut : get_functioning_mutations() ) {
        const mutation_branch &mut_data = mut.obj();
        if( std::find( mut_data.no_empathize_with.begin(), mut_data.no_empathize_with.end(),
                       species ) != mut_data.no_empathize_with.end() ) {
            return false;
        }
    }

    // Human empathy by default.
    if( species == species_HUMAN ) {
        return true;
    }

    // positive empathy list
    for( const trait_id &mut : get_functioning_mutations() ) {
        const mutation_branch &mut_data = mut.obj();
        if( std::find( mut_data.empathize_with.begin(), mut_data.empathize_with.end(),
                       species ) != mut_data.empathize_with.end() ) {
            return true;
        }
    }

    // Don't empathize with any species other than HUMAN by default.
    return false;
}

bool Character::empathizes_with_monster( const mtype_id &monster ) const
{
    if( has_flag( json_flag_CANNIBAL ) || has_flag( json_flag_PSYCHOPATH ) ||
        has_flag( json_flag_SAPIOVORE ) ) {
        return false;
    }
    for( species_id species : monster->species ) {
        if( empathizes_with_species( species ) ) {
            return true;
        }
    }
    // used since this method is called on corpse ids, which are null for npc corpses.
    if( monster == mtype_id::NULL_ID() && empathizes_with_species( species_HUMAN ) ) {
        return true;
    }
    return false;
}

void Character::record_mental_metric_guilt_kill()
{
    mind_.mental_metric_guilt_kills++;
    maybe_gain_insensitivity();
}

void Character::record_mental_metric_human_dissection()
{
    mind_.mental_metric_human_dissections++;
}

void Character::record_mental_metric_cannibalism()
{
    mind_.mental_metric_cannibalism++;
}

int Character::insensitivity_score() const
{
    const int days_survived = std::max( to_days < int > ( calendar::turn -
        calendar::start_of_cataclysm ),
                                        0 );
    return mind_.mental_metric_guilt_kills * 5 +
           std::max( std::min( mind_.mental_metric_human_dissections, 100 ) * 10,
                     has_proficiency( proficiency_prof_dissect_humans ) ? 125 : 0 ) +
           std::min( get_kill_statistics().monster_kill_count(), 5000 ) / 10 +
           days_survived * 2 +
           std::min( mind_.mental_metric_cannibalism, 100 );
}

void Character::maybe_gain_insensitivity()
{
    if( has_trait( trait_INSENSITIVITY ) ) {
        return;
    }

    const int days_survived = std::max( to_days < int > ( calendar::turn -
        calendar::start_of_cataclysm ),
                                        0 );
    if( days_survived < 30 || get_kill_statistics().monster_kill_count() < 100 ||
        mind_.mental_metric_guilt_kills < 50 ||
        ( mind_.mental_metric_human_dissections < 1 &&
          !has_proficiency( proficiency_prof_dissect_humans ) ) ) {
        return;
    }

    if( insensitivity_score() < 1000 ) {
        return;
    }

    set_mutation( trait_INSENSITIVITY );
    add_msg_if_player( m_neutral, _( "The horror has become routine." ) );
}



bool Character::is_hallucination() const
{
    return false;
}

bool Character::is_electrical() const
{
    // for now this is false. In the future should have rules
    return false;
}

bool Character::is_fae() const
{
    if( has_trait( trait_FAERIECREATURE ) ) {
        return true;
    }
    return false;
}

bool Character::is_nether() const
{
    // for now this is false. In the future should have rules
    return false;
}

bool Character::has_mind() const
{
    // Characters are all humans and thus have minds
    return true;
}
