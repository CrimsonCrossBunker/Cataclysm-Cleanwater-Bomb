#include "domains/character/effect.h"

#include "domains/systems/calendar.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <optional>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/character/character.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
enum class cata_variant_type : int;


static const efftype_id effect_weed_high( "weed_high" );
static const itype_id itype_holybook_bible( "holybook_bible" );
static const itype_id itype_money_one( "money_one" );
static const trait_id trait_LACTOSE( "LACTOSE" );
static const trait_id trait_VEGETARIAN( "VEGETARIAN" );

static void weed_msg_high( Character &p, const int smarts )
{
    switch( ccb::sim::random::range( p.world(),  0, 5 ) ) {
        case 0:
            p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Freakazoid_1",
                                 p.world() ).value_or( translation() ) );
            return;
        case 1:
            p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Simpsons_1",
                                 p.world() ).value_or( translation() ) );
            p.mod_hunger( 2 );
            return;
        case 2:
            if( smarts > 8 ) {
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Timothy_Leary",
                                     p.world() ).value_or( translation() ) );
            } else if( smarts < 3 ) {
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_IASIF",
                                     p.world() ).value_or( translation() ) );
            } else {
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Durr",
                                     p.world() ).value_or( translation() ) );
            }
            return;
        case 3:
            p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Dazed_and_Confused_1",
                                 p.world() ).value_or( translation() ) );
            if( ccb::sim::random::chance( p.world(),  2 ) ) {
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Dazed_and_Confused_2",
                                     p.world() ).value_or( translation() ) );
                if( ccb::sim::random::chance( p.world(),  2 ) ) {
                    p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Dazed_and_Confused_3",
                                         p.world() ).value_or( translation() ) );
                }
            }
            return;
        case 4:
            if( p.has_amount( itype_money_one, 1 ) ) {
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Half_Baked_1",
                                     p.world() ).value_or( translation() ) );
                if( ccb::sim::random::chance( p.world(),  2 ) ) {
                    p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Half_Baked_2",
                                         p.world() ).value_or( translation() ) );
                    if( ccb::sim::random::chance( p.world(),  3 ) ) {
                        p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Half_Baked_3",
                                             p.world() ).value_or( translation() ) );
                    }
                }
            } else if( p.has_amount( itype_holybook_bible, 1 ) ) {
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Bible",
                                     p.world() ).value_or( translation() ) );
            } else {
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Big_Lebowski",
                                     p.world() ).value_or( translation() ) );
            }
            return;
        case 5:
            p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Mitch_Hedberg",
                                 p.world() ).value_or( translation() ) );
            return;
        default:
            return;
    }
}

static void weed_msg_medium( Character &p, const int smarts )
{
    switch( ccb::sim::random::range( p.world(),  0, 5 ) ) {
        case 0:
            p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Bob_Marley",
                                 p.world() ).value_or( translation() ) );
            return;
        case 1:
            p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Freakazoid_2",
                                 p.world() ).value_or( translation() ) );
            return;
        case 2:
            p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Simpsons_2",
                                 p.world() ).value_or( translation() ) );
            if( smarts > 2 && ccb::sim::random::chance( p.world(),  2 ) ) {
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Simpsons_3",
                                     p.world() ).value_or( translation() ) );
            }
            return;
        case 3:
            p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Bill_Hicks",
                                 p.world() ).value_or( translation() ) );
            return;
        case 4:
            p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Steve_Martin_1",
                                 p.world() ).value_or( translation() ) );
            for( const char *cat : {
                     "weed_Steve_Martin_2", "weed_Steve_Martin_3",
                     "weed_Steve_Martin_4", "weed_Steve_Martin_5"
                 } ) {
                if( ccb::sim::random::chance( p.world(),  4 ) ) {
                    p.add_msg_if_player( "%s", SNIPPET.random_from_category( cat,
                                         p.world() ).value_or( translation() ) );
                }
            }
            if( smarts > 2 ) {
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Steve_Martin_6",
                                     p.world() ).value_or( translation() ) );
            }
            return;
        default:
            return;
    }
}

void weed_msg( Character &p )
{
    const time_duration howhigh = p.get_effect_dur( effect_weed_high );
    const int smarts = p.get_int();
    if( howhigh > 12_minutes && ccb::sim::random::chance( p.world(),  7 ) ) {
        weed_msg_high( p, smarts );
    } else if( howhigh > 10_minutes && ccb::sim::random::chance( p.world(),  5 ) ) {
        weed_msg_medium( p, smarts );
    } else if( howhigh > 5_minutes && ccb::sim::random::chance( p.world(),  3 ) ) {
        switch( ccb::sim::random::range( p.world(),  0, 5 ) ) {
            case 0:
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Cheech_and_Chong",
                                     p.world() ).value_or( translation() ) );
                return;
            case 1:
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Real_Life_1",
                                     p.world() ).value_or( translation() ) );
                p.mod_hunger( 4 );
                if( p.has_trait( trait_VEGETARIAN ) ) {
                    p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Real_Life_2",
                                         p.world() ).value_or( translation() ) );
                } else if( p.has_trait( trait_LACTOSE ) ) {
                    p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Real_Life_3",
                                         p.world() ).value_or( translation() ) );
                }
                return;
            case 2:
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Dazed_and_Confused_4",
                                     p.world() ).value_or( translation() ) );
                return;
            case 3:
                p.add_msg_if_player( "%s", SNIPPET.random_from_category( "weed_Half_Baked_4",
                                     p.world() ).value_or( translation() ) );
                return;
            case 4:
                weed_msg( p );
                return;
            default:
                return;
        }
    }
}

const std::vector<trait_id> &effect::get_resist_traits() const
{
    return eff_type->resist_traits;
}
const std::vector<efftype_id> &effect::get_resist_effects() const
{
    return eff_type->resist_effects;
}
const std::vector<efftype_id> &effect::get_removes_effects() const
{
    return eff_type->removes_effects;
}
std::vector<efftype_id> effect::get_blocks_effects() const
{
    std::vector<efftype_id> ret = eff_type->removes_effects;
    ret.insert( ret.end(), eff_type->blocks_effects.begin(), eff_type->blocks_effects.end() );
    return ret;
}

int effect::get_mod( const std::string &arg, bool reduced,
                     const ccb::sim::WorldRuntime *world ) const
{
    double min = eff_type->get_mod_value( arg, mod_action::MIN, reduced, get_effective_intensity() );
    double max = eff_type->get_mod_value( arg, mod_action::MAX, reduced, get_effective_intensity() );

    if( static_cast<int>( max ) != 0 ) {
        // Return a random value between [min, max]
        return static_cast<int>( ccb::sim::random::range( world,  min, max ) );
    } else {
        // Else return the minimum value
        return min;
    }
}

int effect::get_avg_mod( const std::string &arg, bool reduced ) const
{
    double min = eff_type->get_mod_value( arg, mod_action::MIN, reduced, get_effective_intensity() );
    double max = eff_type->get_mod_value( arg, mod_action::MAX, reduced, get_effective_intensity() );

    if( static_cast<int>( max ) != 0 ) {
        // Return an average of min and max
        return static_cast<int>( ( min + max ) / 2 );
    } else {
        // Else return the minimum value
        return min;
    }
}

int effect::get_amount( const std::string &arg, bool reduced ) const
{
    return static_cast<int>( eff_type->get_mod_value( arg, mod_action::AMOUNT, reduced,
                             get_effective_intensity() ) );
}

int effect::get_min_val( const std::string &arg, bool reduced ) const
{
    return static_cast<int>( eff_type->get_mod_value( arg, mod_action::MIN_VAL, reduced, intensity ) );
}

int effect::get_max_val( const std::string &arg, bool reduced ) const
{
    return static_cast<int>( eff_type->get_mod_value( arg, mod_action::MAX_VAL, reduced, intensity ) );
}

bool effect::get_sizing( const std::string &arg ) const
{
    if( arg == "PAIN" ) {
        return eff_type->pain_sizing;
    } else if( arg == "HURT" ) {
        return eff_type->hurt_sizing;
    }
    return false;
}

double effect::get_percentage( const std::string &arg, int val, bool reduced ) const
{
    int top = eff_type->get_mod_value( arg, mod_action::CHANCE_TOP, reduced, intensity );

    // Check chances if value is 0 (so we can check valueless effects like vomiting)
    // Else a nonzero value overrides a 0 chance for default purposes
    if( val == 0 && top <= 0 ) {
        return 0;
    }

    int bot = eff_type->get_mod_value( arg, mod_action::CHANCE_BOT, reduced, intensity );
    int tick = eff_type->get_mod_value( arg, mod_action::TICK, reduced, intensity );

    // Tick is the exception where tick = 0 means tick = 1
    if( tick == 0 ) {
        tick = 1;
    }

    // Start with 100%
    double ret = 100;

    // If bot is zero the formula is one_in(top), else the formula is x_in_y(top, bot)
    if( bot ) {
        // Cast to double here to allow for partial percentages
        ret *= static_cast<double>( top ) / static_cast<double>( bot );
    } else {
        // Cast to double here to allow for partial percentages
        ret /= static_cast<double>( top );
    }
    // Divide by ticks between rolls
    if( tick > 1 ) {
        ret /= tick;
    }
    return ret;
}

bool effect::activated( const time_point &when, const std::string &arg, int val, bool reduced,
                        double mod, const ccb::sim::WorldRuntime *world ) const
{
    int top = eff_type->get_mod_value( arg, mod_action::CHANCE_TOP, reduced, intensity );

    // Check chances if value is 0 (so we can check valueless effects like vomiting)
    // Else a nonzero value overrides a 0 chance for default purposes
    if( val == 0 && top <= 0 ) {
        return false;
    }

    int tick = eff_type->get_mod_value( arg, mod_action::TICK, reduced, intensity );

    // Tick is the exception where tick = 0 means tick = 1
    if( tick == 0 ) {
        tick = 1;
    } else if( tick < 0 ) {
        return false;
    }

    int bot = eff_type->get_mod_value( arg, mod_action::CHANCE_BOT, reduced, intensity );

    // Check if tick allows for triggering.
    if( ( when - calendar::turn_zero ) % time_duration::from_turns( tick ) != 0_turns ) {
        return false;
    }

    // If bot value is zero the formula is x_in_y(1, top) i.e. one_in(top),
    // else the formula is x_in_y(top, bot).
    // mod multiplies the overall percentage chances
    if( !bot ) {
        return ccb::sim::random::ratio( world,  mod, top );
    } else {
        return ccb::sim::random::ratio( world,  top * mod, bot );
    }
}

double effect::get_addict_mod( const std::string &arg, int addict_level ) const
{
    // TODO: convert this to JSON id's and values once we have JSON'ed addictions
    if( arg == "PKILL" ) {
        if( eff_type->pkill_addict_reduces ) {
            return 1.0 / std::max( static_cast<double>( addict_level ) * 2.0, 1.0 );
        } else {
            return 1.0;
        }
    } else {
        return 1.0;
    }
}

bool effect::get_harmful_cough() const
{
    return eff_type->harmful_cough;
}
int effect::get_dur_add_perc() const
{
    return eff_type->dur_add_perc;
}
time_duration effect::get_int_dur_factor() const
{
    return eff_type->int_dur_factor;
}
int effect::get_int_add_val() const
{
    return eff_type->int_add_val;
}

int effect::get_int_decay_step() const
{
    return eff_type->int_decay_step;
}

int effect::get_int_decay_tick() const
{
    return eff_type->int_decay_tick;
}

bool effect::get_int_decay_remove() const
{
    return eff_type->int_decay_remove;
}

const std::vector<std::pair<translation, int>> &effect::get_miss_msgs() const
{
    return eff_type->miss_msgs;
}
std::string effect::get_speed_name() const
{
    // USes the speed_mod_name if one exists, else defaults to the first entry in "name".
    // But make sure the name for this intensity actually exists!
    if( !eff_type->speed_mod_name.empty() ) {
        return eff_type->speed_mod_name.translated();
    } else if( eff_type->use_name_ints() ) {
        return eff_type->name[ std::min<size_t>( intensity, eff_type->name.size() ) - 1 ].translated();
    } else if( !eff_type->name.empty() ) {
        return eff_type->name[0].translated();
    } else {
        return "";
    }
}

bool effect::impairs_movement() const
{
    return eff_type->impairs_movement;
}

float effect::get_limb_score_mod( const limb_score_id &score, bool reduced ) const
{
    float ret = 1.0f;
    for( const limb_score_effect &effect : eff_type->limb_score_data ) {
        float temp = 1.0f;
        if( score == effect.score_id ) {
            if( !reduced ) {
                temp = effect.mod + effect.scaling * ( intensity - 1 );
            } else {
                temp = effect.red_mod + effect.red_scaling * ( intensity - 1 );
            }
            ret *= std::max( 0.0f, temp );
        }
    }
    if( ret != 1.0f ) {
        add_msg_debug( debugmode::DF_CHARACTER,
                       "Limb score modifier %s for limb score %s found\nIntensity %d\nResistance %s\nFinal effect multiplier %.1f",
                       disp_name(),
                       score.c_str(), intensity, reduced ? "true" : "false", ret );
    }
    return ret;
}

const effect_type *effect::get_effect_type() const
{
    return eff_type;
}

const effect_source &effect::get_source() const
{
    return this->source;
}

void effect::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "eff_type", eff_type != nullptr ? eff_type->id.str() : "" );
    json.member( "duration", duration );
    json.member( "bp", bp.c_str() );
    json.member( "permanent", permanent );
    json.member( "intensity", intensity );
    json.member( "start_turn", start_time );
    json.member( "source", source );
    json.end_object();
}

void effect::deserialize( const JsonObject &jo )
{
    identity.value = 0;
    efftype_id id;
    const bool has_type = jo.read( "eff_type", id );
    const auto &all_types = get_effect_types();
    if( const auto found = all_types.find( id ); found != all_types.end() ) {
        eff_type = &found->second;
    } else if( const effect_migration *migration = effect_migration::find_migration( id );
               ( has_type && id.str().empty() ) || ( migration && !migration->id_new ) ) {
        // Effect collections discard null and retired records before exposing them.
        jo.allow_omitted_members();
        *this = effect();
        return;
    } else {
        eff_type = &id.obj();
    }
    jo.read( "duration", duration );
    jo.read( "bp", bp );
    jo.read( "permanent", permanent );
    jo.read( "intensity", intensity );
    start_time = calendar::turn_zero;
    jo.read( "start_turn", start_time );
    jo.read( "source", source );
}

std::string texitify_base_healing_power( const float power )
{
    if( power >= 5 ) {
        return colorize( _( "great" ), c_green );
    } else if( power >= 4 ) {
        return colorize( _( "good" ), c_light_green );
    } else if( power >= 3 ) {
        return colorize( _( "average" ), c_yellow );
    } else if( power >= 2 ) {
        return colorize( _( "poor" ), c_light_red );
    } else if( power >= 1 ) {
        return colorize( _( "very poor" ), c_red );
    } else if( power > 0 ) {
        return colorize( _( "awful" ), c_red );
    }

    if( power <= 0 ) {
        debugmsg( "Tried to convert zero or negative value." );
    }
    return "";
}

std::string texitify_healing_power( const int power )
{
    if( power == 0 ) {
        return colorize( _( "none" ), c_dark_gray );
    } else if( power >= 1 && power <= 2 ) {
        return colorize( _( "very poor" ), c_red );
    } else if( power >= 3 && power <= 4 ) {
        return colorize( _( "poor" ), c_light_red );
    } else if( power >= 5 && power <= 6 ) {
        return colorize( _( "average" ), c_yellow );
    } else if( power >= 7 && power <= 8 ) {
        return colorize( _( "good" ), c_yellow );
    } else if( power >= 9 && power <= 10 ) {
        return colorize( _( "very good" ), c_light_green );
    } else if( power >= 11 && power <= 12 ) {
        return colorize( _( "great" ), c_light_green );
    } else if( power >= 13 && power <= 14 ) {
        return colorize( _( "outstanding" ), c_green );
    } else if( power >= 15 ) {
        return colorize( _( "perfect" ), c_green );
    }
    if( power < 0 ) {
        debugmsg( "Converted value out of bounds." );
    }
    return "";
}
std::string texitify_bandage_power( const int power )
{
    if( power < 5 ) {
        return colorize( _( "minuscule" ), c_red );
    } else if( power < 10 ) {
        return colorize( _( "small" ), c_light_red );
    } else if( power < 15 ) {
        return colorize( _( "moderate" ), c_yellow );
    } else if( power < 20 ) {
        return colorize( _( "good" ), c_light_green );
    } else if( power < 30 ) {
        return colorize( _( "excellent" ), c_light_green );
    } else if( power < 51 ) {
        return colorize( _( "outstanding" ), c_green );
    } else {
        debugmsg( "Converted value out of bounds." );
    }
    return "";
}
nc_color colorize_bleeding_intensity( const int intensity )
{
    if( intensity == 0 ) {
        return c_unset;
    } else if( intensity < 11 ) {
        return c_light_red;
    } else if( intensity < 21 ) {
        return c_red;
    } else {
        return c_red_red;
    }
}
