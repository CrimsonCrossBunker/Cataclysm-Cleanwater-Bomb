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
#include "domains/character/char_health_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "domains/items/item_crafting_ops.h"
#include "domains/items/item_firearm_ops.h"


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

void ccb::domains::character::randomize_height( Character &char_self )
{
    // Height distribution data is taken from CDC distributes statistics for the US population
    // https://github.com/CleverRaven/Cataclysm-DDA/pull/49270#issuecomment-861339732
    const int x = std::round( normal_roll( char_self.world(),  168.35, 15.50 ) );
    char_self.identity().init_height = clamp( x, Character::min_height(), Character::max_height() );
}

int ccb::domains::character::count_threshold_substitute_traits( const Character &char_self )
{
    int count = 0;
    for( const mutation_branch &mut : mutation_branch::get_all() ) {
        if( !mut.threshold_substitutes.empty() && char_self.has_trait( mut.id ) &&
            std::find_if( mut.threshold_substitutes.begin(), mut.threshold_substitutes.end(),
        [&char_self]( const trait_id & t ) {
        return char_self.has_trait( t );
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

void ccb::domains::character::randomize_heartrate( Character &char_self )
{
    // assume starting character is sedentary so we have some room to go down for cardio hr lowering
    char_self.body_state().avg_nat_bpm = rng_normal( char_self.world(),  70, 90 );
}

void ccb::domains::character::randomize_blood( Character &char_self )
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
    const double x = rng_float( char_self.world(),  0.0, 1.0 );
    double cumulative_prob = 0.0;
    for( const std::tuple<double, blood_type, bool> &type : blood_type_distribution ) {
        cumulative_prob += std::get<0>( type );
        if( x <= cumulative_prob ) {
            char_self.body_state().my_blood_type = std::get<1>( type );
            char_self.body_state().blood_rh_factor = std::get<2>( type );
            return;
        }
    }
    char_self.body_state().my_blood_type = blood_type::blood_AB;
    char_self.body_state().blood_rh_factor = false;
}
void ccb::domains::character::randomize_cosmetics( Character &char_self )
{
    ccb::domains::character::randomize_cosmetic_trait( char_self,  type_hair_color );
    ccb::domains::character::randomize_cosmetic_trait( char_self,  type_hair_style );
    ccb::domains::character::randomize_cosmetic_trait( char_self,  type_skin_tone );
    ccb::domains::character::randomize_cosmetic_trait( char_self,  type_eye_color );
    //arbitrary 50% chance to add beard to male characters
    if( char_self.identity().male && ccb::sim::random::chance( char_self.world(),  2 ) ) {
        ccb::domains::character::randomize_cosmetic_trait( char_self,  type_facial_hair );
    } else {
        char_self.set_mutation( trait_FACIAL_HAIR_NONE );
    }
}

void ccb::domains::character::starting_inv_damage_worn( Character &char_self,  int days )
{
    //damage equipment depending on days passed
    int chances_to_damage = std::max( days / 14 + ccb::sim::random::range( char_self.world(),  -3, 3 ),
                                      0 );
    do {
        std::vector<item *> worn_items;
        char_self.inventory_state().worn.inv_dump( worn_items );
        if( !worn_items.empty() ) {
            item *to_damage = random_entry( char_self.world(),  worn_items );
            int damage_count = ccb::sim::random::range( char_self.world(),  1, 3 );
            bool destroy = false;
            do {
                destroy = ccb::domains::items::inc_damage( *(to_damage) );
                if( destroy ) {
                    //if the clothing was destroyed in a simulated "dangerous situation", all contained items are lost
                    char_self.i_rem( to_damage );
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

std::string Character::display_name( bool possessive, bool capitalize_first ) const
{
    if( mind_.player_session != nullptr ) {
        if( !possessive ) {
            return capitalize_first ? _( "You" ) : _( "you" );
        }
        return capitalize_first ? _( "Your" ) : _( "your" );
    }
    return possessive ? string_format( _( "%1$s's" ), get_name() ) : get_name();
}

std::string Character::disp_name( bool possessive, bool capitalize_first ) const
{
    return display_name( possessive, capitalize_first );
}

bool npc::has_npc_class_title() const
{
    return myclass != npc_class_id::NULL_ID();
}

std::string ccb::domains::character::disp_profession( const Character &char_self )
{
    if( !char_self.identity().custom_profession.empty() ) {
        return char_self.identity().custom_profession;
    }
    if( char_self.has_npc_class_title() ) {
        if( char_self.identity().play_name_suffix ) {
            return char_self.identity().play_name_suffix.value();
        }
    }
    if( char_self.identity().prof != nullptr && char_self.identity().prof != profession::generic() ) {
        return char_self.identity().prof->gender_appropriate_name( char_self.identity().male );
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
    ccb::sim::messages::push( world(), msg );
}

void Character::add_msg_player_or_npc( const std::string &player_msg,
                                       const std::string &/*npc_msg*/ ) const
{
    ccb::sim::messages::push( world(), player_msg );
}

void Character::add_msg_if_player( const game_message_params &params, const std::string &msg ) const
{
    ccb::sim::messages::push( world(), params, msg );
}

void Character::add_msg_player_or_npc( const game_message_params &params,
                                       const std::string &player_msg,
                                       const std::string &/*npc_msg*/ ) const
{
    ccb::sim::messages::push( world(), params, player_msg );
}

void Character::add_msg_player_or_say( const std::string &player_msg,
                                       const std::string &/*npc_speech*/ ) const
{
    ccb::sim::messages::push( world(), player_msg );
}

void Character::add_msg_player_or_say( const game_message_params &params,
                                       const std::string &player_msg,
                                       const std::string &/*npc_speech*/ ) const
{
    ccb::sim::messages::push( world(), params, player_msg );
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

    const map &here = active_map();
    const field &fields = here.field_at( pos_bub() );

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



void ccb::domains::character::reset_chargen_attributes( Character &char_self )
{
    char_self.identity().init_age = 25;
    char_self.identity().init_height = 175;
}

int Character::base_age() const
{
    return identity_.init_age;
}

void ccb::domains::character::set_base_age( Character &char_self,  int age )
{
    char_self.identity().init_age = age;
}

void Character::mod_base_age( int mod )
{
    identity_.init_age += mod;
}

int Character::age() const
{
    return age( calendar::now( world() ) );
}

int Character::age( time_point when ) const
{
    int years_since_cataclysm = to_turns<int>( when - calendar::turn_zero ) /
                                to_turns<int>( calendar::year_length( world() ) );
    return identity_.init_age + years_since_cataclysm;
}

std::string ccb::domains::character::age_string( const Character &char_self )
{
    return age_string( char_self, calendar::now( char_self.world() ) );
}

std::string ccb::domains::character::age_string( const Character &char_self,  time_point when )
{
    //~ how old the character is in years. try to limit number of characters to fit on the screen
    std::string unformatted = _( "%d years" );
    return string_format( unformatted, char_self.age( when ) );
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

void ccb::domains::character::mod_base_height( Character &char_self,  int mod )
{
    char_self.identity().init_height += mod;
}

std::string ccb::domains::character::height_string( const Character &char_self )
{
    const bool metric = options_manager::get_option<std::string>( char_self.world() != nullptr ?
        char_self.world()->options() : nullptr,
        "DISTANCE_UNITS" ) == "metric";

    if( metric ) {
        std::string metric_string = _( "%d cm" );
        return string_format( metric_string, char_self.height() );
    }

    int total_inches = std::round( char_self.height() / 2.54 );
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

int ccb::domains::character::base_bmr( const Character &char_self )
{
    /**
    Values are for males, and average!
    */
    const int equation_constant = 5;
    const int weight_factor = units::to_gram < int > ( ccb::domains::character::bodyweight( char_self ) / 100.0 );
    const int height_factor = 6.25 * char_self.height();
    const int age_factor = 5 * char_self.age();
    return ccb::domains::character::metabolic_rate_base( char_self ) * ( weight_factor + height_factor - age_factor + equation_constant );
}



int Character::intimidation() const
{
    /** @EFFECT_STR increases intimidation factor */
    int ret = get_str() * 2;
    if( inventory_.weapon.is_gun() ) {
        ret += 10;
    }
    for( const damage_type &dt : damage_type::get_all() ) {
        if( dt.melee_only && ccb::domains::items::damage_melee( inventory_.weapon,  dt.id ) >= 12 ) {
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



bool ccb::domains::character::empathizes_with_species( const Character &char_self,  const species_id &species )
{
    if( char_self.has_flag( json_flag_CANNIBAL ) || char_self.has_flag( json_flag_PSYCHOPATH ) ||
        char_self.has_flag( json_flag_SAPIOVORE ) ) {
        return false;
    }
    // Negative empathy list.  Takes precedence over positive traits or human
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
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
    for( const trait_id &mut : ccb::domains::character::get_functioning_mutations( char_self ) ) {
        const mutation_branch &mut_data = mut.obj();
        if( std::find( mut_data.empathize_with.begin(), mut_data.empathize_with.end(),
                       species ) != mut_data.empathize_with.end() ) {
            return true;
        }
    }

    // Don't empathize with any species other than HUMAN by default.
    return false;
}

bool ccb::domains::character::empathizes_with_monster( const Character &char_self,  const mtype_id &monster )
{
    if( char_self.has_flag( json_flag_CANNIBAL ) || char_self.has_flag( json_flag_PSYCHOPATH ) ||
        char_self.has_flag( json_flag_SAPIOVORE ) ) {
        return false;
    }
    for( species_id species : monster->species ) {
        if( ccb::domains::character::empathizes_with_species( char_self,  species ) ) {
            return true;
        }
    }
    // used since this method is called on corpse ids, which are null for npc corpses.
    if( monster == mtype_id::NULL_ID() && ccb::domains::character::empathizes_with_species( char_self,  species_HUMAN ) ) {
        return true;
    }
    return false;
}

void ccb::domains::character::record_mental_metric_guilt_kill( Character &char_self )
{
    char_self.mind().mental_metric_guilt_kills++;
    ccb::domains::character::maybe_gain_insensitivity( char_self );
}

void ccb::domains::character::record_mental_metric_human_dissection( Character &char_self )
{
    char_self.mind().mental_metric_human_dissections++;
}

void ccb::domains::character::record_mental_metric_cannibalism( Character &char_self )
{
    char_self.mind().mental_metric_cannibalism++;
}

int ccb::domains::character::insensitivity_score( const Character &char_self )
{
    const int days_survived = std::max( to_days < int > ( calendar::now( char_self.world() ) -
        calendar::start_of_cataclysm_for( char_self.world() ) ),
                                        0 );
    return char_self.mind().mental_metric_guilt_kills * 5 +
           std::max( std::min( char_self.mind().mental_metric_human_dissections, 100 ) * 10,
                     char_self.has_proficiency( proficiency_prof_dissect_humans ) ? 125 : 0 ) +
           std::min( ccb::domains::character::get_kill_statistics( char_self ).monster_kill_count(), 5000 ) / 10 +
           days_survived * 2 +
           std::min( char_self.mind().mental_metric_cannibalism, 100 );
}

void ccb::domains::character::maybe_gain_insensitivity( Character &char_self )
{
    if( char_self.has_trait( trait_INSENSITIVITY ) ) {
        return;
    }

    const int days_survived = std::max( to_days < int > ( calendar::now( char_self.world() ) -
        calendar::start_of_cataclysm_for( char_self.world() ) ),
                                        0 );
    if( days_survived < 30 || ccb::domains::character::get_kill_statistics( char_self ).monster_kill_count() < 100 ||
        char_self.mind().mental_metric_guilt_kills < 50 ||
        ( char_self.mind().mental_metric_human_dissections < 1 &&
          !char_self.has_proficiency( proficiency_prof_dissect_humans ) ) ) {
        return;
    }

    if( ccb::domains::character::insensitivity_score( char_self ) < 1000 ) {
        return;
    }

    char_self.set_mutation( trait_INSENSITIVITY );
    char_self.add_msg_if_player( m_neutral, _( "The horror has become routine." ) );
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
