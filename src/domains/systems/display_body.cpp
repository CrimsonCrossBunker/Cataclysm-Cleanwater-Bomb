#include "domains/systems/display.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <tuple>
#include <type_traits>
#include <vector>

#include "domains/camp/basecamp.h"
#include "domains/character/bodygraph.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/creatures/creature.h"
#include "domains/systems/debug.h"
#include "domains/game/sim_world.h"
#include "domains/game/world_ops.h"
#include "domains/character/effect.h"
#include "domains/npc/faction.h"
#include "domains/systems/game_constants.h"
#include "domains/game/init.h"
#include "domains/character/mood_face.h"
#include "domains/movement/move_mode.h"
#include "domains/creatures/mtype.h"
#include "domains/systems/display_split_internal.h"
#include "domains/worldgen/omdata.h"
#include "domains/systems/options.h"
#include "domains/systems/output_text.h"
#include "domains/worldgen/overmap.h"
#include "domains/systems/overmapbuffer.h"
#include "domains/systems/safe_reference.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/string_formatter.h"
#include "domains/character/subbodypart.h"
#include "domains/map/tileray.h"
#include "domains/systems/timed_event.h"
#include "domains/systems/translation.h"
#include "domains/systems/translations.h"
#include "domains/systems/type_id.h"
#include "domains/systems/units.h"
#include "domains/systems/units_utility.h"
#include "domains/vehicles/vpart_position.h"
#include "domains/worldgen/weather.h"
#include "domains/worldgen/weather_type.h"
#include "domains/systems/widget.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/char_movement_ops.h"
#include "domains/character/player_session_state.h"
#include "domains/vehicles/vehicle_fuel_solver.h"
#include "domains/vehicles/vehicle_kinematics.h"
#include "sim/prompts/vehicle_map_prompt_port.h"


static const efftype_id effect_bite( "bite" );
static const efftype_id effect_bleed( "bleed" );
static const efftype_id effect_got_checked( "got_checked" );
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

namespace
{
std::array<disp_bodygraph_cache, 5> *world_bodygraph_cache( const Character &u )
{
    ccb::sim::WorldRuntime *const wr = u.world();
    if( wr == nullptr ) {
        return nullptr;
    }
    std::shared_ptr<void> &slot = wr->display_bodygraph_cache_slot();
    if( !slot ) {
        slot = std::make_shared<std::array<disp_bodygraph_cache, 5>>(
        std::array<disp_bodygraph_cache, 5> { {
                disp_bodygraph_cache( bodygraph_var::hp ),
                disp_bodygraph_cache( bodygraph_var::temp ),
                disp_bodygraph_cache( bodygraph_var::encumb ),
                disp_bodygraph_cache( bodygraph_var::status ),
                disp_bodygraph_cache( bodygraph_var::wet )
            }
        } );
    }
    return static_cast<std::array<disp_bodygraph_cache, 5> *>( slot.get() );
}
} // namespace

disp_bodygraph_cache::disp_bodygraph_cache( bodygraph_var var )
{
    _var = var;
    _bp_cur_max.clear();
    _graph_id.clear();
}

bool disp_bodygraph_cache::is_valid_for( const Character &u, const std::string &graph_id ) const
{
    if( graph_id != _graph_id ) {
        return false;
    }
    std::vector<bodypart_id> cur_parts = u.get_all_body_parts( get_body_part_flags::none );
    for( const auto &bp : _bp_cur_max ) {
        if( std::find( cur_parts.begin(), cur_parts.end(), bp.first ) == cur_parts.end() ) {
            // cached bodypart no longer on character
            return false;
        }
    }
    for( const bodypart_id &bp : cur_parts ) {
        auto prev_color = _bp_cur_max.find( bp );
        if( prev_color == _bp_cur_max.end() ) {
            // uncached bodypart
            return false;
        }
        if( prev_color->second != display::get_bodygraph_bp_color( u, bp, _var ).to_int() ) {
            // values differ
            return false;
        }
    }
    return true;
}

void disp_bodygraph_cache::rebuild( const Character &u, const std::string &graph_id,
                                    const std::string &bg_wgt_str )
{
    _bp_cur_max.clear();
    _graph_id = graph_id;
    for( const bodypart_id &bp : u.get_all_body_parts( get_body_part_flags::none ) ) {
        _bp_cur_max.emplace( bp, display::get_bodygraph_bp_color( u, bp, _var ).to_int() );
    }
    _graph_wgt_str = bg_wgt_str;
}

std::pair<std::string, nc_color> display::thirst_text_color( const Character &u )
{
    // some delay from water in stomach is desired, but there needs to be some visceral response
    int thirst = u.get_instant_thirst();
    std::string hydration_string;
    nc_color hydration_color = c_white;
    if( thirst > 520 ) {
        hydration_color = c_light_red;
        hydration_string = translate_marker( "Parched" );
    } else if( thirst > 240 ) {
        hydration_color = c_light_red;
        hydration_string = translate_marker( "Dehydrated" );
    } else if( thirst > 80 ) {
        hydration_color = c_yellow;
        hydration_string = translate_marker( "Very thirsty" );
    } else if( thirst > 40 ) {
        hydration_color = c_yellow;
        hydration_string = translate_marker( "Thirsty" );
    } else if( thirst < -60 ) {
        hydration_color = c_green;
        hydration_string = translate_marker( "Turgid" );
    } else if( thirst < -20 ) {
        hydration_color = c_green;
        hydration_string = translate_marker( "Hydrated" );
    } else if( thirst < 0 ) {
        hydration_color = c_green;
        hydration_string = translate_marker( "Slaked" );
    }
    return std::make_pair( _( hydration_string ), hydration_color );
}

std::pair<std::string, nc_color> display::hunger_text_color( const Character &u )
{
    // NPCs who do not need food have no hunger
    if( !ccb::domains::character::needs_food( u ) ) {
        return std::make_pair( _( "Without Hunger" ), c_white );
    }
    // clang 3.8 has some sort of issue where if the initializer list contains const arguments,
    // like all of the effect_* string_id variables which are const string_id, then it fails to
    // initialize the array with tuples successfully complaining that
    // "chosen constructor is explicit in copy-initialization". Using std::forward_as_tuple
    // returns a tuple consisting of correctly implcitly copyable types.
    static const std::array<std::tuple<const efftype_id &, const char *, nc_color>, 9> hunger_states{ {
            std::forward_as_tuple( effect_hunger_engorged, translate_marker( "Engorged" ), c_red ),
            std::forward_as_tuple( effect_hunger_full, translate_marker( "Full" ), c_yellow ),
            std::forward_as_tuple( effect_hunger_satisfied, translate_marker( "Satisfied" ), c_green ),
            std::forward_as_tuple( effect_hunger_blank, "", c_white ),
            std::forward_as_tuple( effect_hunger_hungry, translate_marker( "Peckish" ), c_light_gray ),
            std::forward_as_tuple( effect_hunger_very_hungry, translate_marker( "Hungry" ), c_yellow ),
            std::forward_as_tuple( effect_hunger_near_starving, translate_marker( "Near starving" ), c_red ),
            std::forward_as_tuple( effect_hunger_starving, translate_marker( "Starving!" ), c_red ),
            std::forward_as_tuple( effect_hunger_famished, translate_marker( "Famished" ), c_light_red )
        }
    };
    for( const auto &hunger_state : hunger_states ) {
        if( u.has_effect( std::get<0>( hunger_state ) ) ) {
            return std::make_pair( _( std::get<1>( hunger_state ) ), std::get<2>( hunger_state ) );
        }
    }
    return std::make_pair( _( "ERROR!" ), c_light_red );
}

std::pair<std::string, nc_color> display::weight_text_color( const Character &u )
{
    // Remove after 0.J.
    // NPCs with the default mod should always be spawned at healthy weight. But some older saves had NPCs generated without normal weight.
    // Just in case, debug mode always shows the real value.
    if( !ccb::domains::character::needs_food( u ) && !debug_mode ) {
        return { _( translate_marker( "Normal" ) ), c_light_gray };
    }
    const float bmi = u.get_bmi_fat();
    std::string weight_string;
    nc_color weight_color = c_light_gray;
    if( options_manager::get_option<bool>( u.world() != nullptr ? u.world()->options() :
                                           DynamicDataLoader::get_instance().options(), "CRAZY" ) ) {
        if( bmi > character_weight_category::morbidly_obese + 10.0f ) {
            weight_string = translate_marker( "AW HELL NAH" );
            weight_color = c_red;
        } else if( bmi > character_weight_category::morbidly_obese + 5.0f ) {
            weight_string = translate_marker( "DAYUM" );
            weight_color = c_red;
        } else if( bmi > character_weight_category::morbidly_obese ) {
            weight_string = translate_marker( "Fluffy" );
            weight_color = c_red;
        } else if( bmi > character_weight_category::very_obese ) {
            weight_string = translate_marker( "Husky" );
            weight_color = c_red;
        } else if( bmi > character_weight_category::obese ) {
            weight_string = translate_marker( "Healthy" );
            weight_color = c_light_red;
        } else if( bmi > character_weight_category::overweight ) {
            weight_string = translate_marker( "Big" );
            weight_color = c_yellow;
        } else if( bmi > character_weight_category::normal ) {
            weight_string = translate_marker( "Normal" );
            weight_color = c_light_gray;
        } else if( bmi > character_weight_category::underweight ) {
            weight_string = translate_marker( "Bean Pole" );
            weight_color = c_yellow;
        } else if( bmi > character_weight_category::emaciated ) {
            weight_string = translate_marker( "Emaciated" );
            weight_color = c_light_red;
        } else {
            weight_string = translate_marker( "Spooky Scary Skeleton" );
            weight_color = c_red;
        }
    } else {
        if( bmi > character_weight_category::morbidly_obese ) {
            weight_string = translate_marker( "Morbidly Obese" );
            weight_color = c_red;
        } else if( bmi > character_weight_category::very_obese ) {
            weight_string = translate_marker( "Very Obese" );
            weight_color = c_red;
        } else if( bmi > character_weight_category::obese ) {
            weight_string = translate_marker( "Obese" );
            weight_color = c_light_red;
        } else if( bmi > character_weight_category::overweight ) {
            weight_string = translate_marker( "Overweight" );
            weight_color = c_light_gray;
        } else if( bmi > character_weight_category::normal ) {
            weight_string = translate_marker( "Normal" );
            weight_color = c_light_gray;
        } else if( bmi > character_weight_category::underweight ) {
            weight_string = translate_marker( "Underweight" );
            weight_color = c_yellow;
        } else if( bmi > character_weight_category::emaciated ) {
            weight_string = translate_marker( "Emaciated" );
            weight_color = c_light_red;
        } else {
            weight_string = translate_marker( "Skeletal" );
            weight_color = c_red;
        }
    }
    return std::make_pair( _( weight_string ), weight_color );
}

std::pair<std::string, nc_color> display::health_text_color( const Character &u )
{
    const int health = u.get_lifestyle();
    std::string health_string;
    nc_color health_color = c_light_gray;

    if( health > character_health_category::great ) {
        health_string = translate_marker( "Feel Great" );
        health_color = c_green;
    } else if( health > character_health_category::very_good ) {
        health_string = translate_marker( "Feel Very Good" );
        health_color = c_green;
    } else if( health > character_health_category::good ) {
        health_string = translate_marker( "Feel Good" );
        health_color = c_green;
    } else if( health > character_health_category::fine ) {
        health_string = translate_marker( "Feel Fine" );
        health_color = c_light_gray;
    } else if( health > character_health_category::bad ) {
        health_string = translate_marker( "Feel Bad" );
        health_color = c_red;
    } else if( health > character_health_category::very_bad ) {
        health_string = translate_marker( "Feel Very Bad" );
        health_color = c_red;
    } else {
        health_string = translate_marker( "Feel Awful" );
        health_color = c_red;
    }
    return std::make_pair( _( health_string ), health_color );
}

std::string display::weight_long_description( const Character &u )
{
    const float bmi = u.get_bmi_fat();
    if( bmi > character_weight_category::morbidly_obese ) {
        return _( "You have far more fat than is healthy or useful.  It is causing you major problems." );
    } else if( bmi > character_weight_category::very_obese ) {
        return _( "You have too much fat.  It impacts your day-to-day health and wellness." );
    } else if( bmi > character_weight_category::obese ) {
        return _( "You've definitely put on a lot of extra weight.  Although helpful in times of famine, this is too much and is impacting your health." );
    } else if( bmi > character_weight_category::overweight ) {
        return _( "You've put on some extra pounds.  Nothing too excessive, but it's starting to impact your health and waistline a bit." );
    } else if( bmi > character_weight_category::normal ) {
        return _( "You look to be a pretty healthy weight, with some fat to last you through the winter, but nothing excessive." );
    } else if( bmi > character_weight_category::underweight ) {
        return _( "You are thin, thinner than is healthy.  You are less resilient to going without food." );
    } else if( bmi > character_weight_category::emaciated ) {
        return _( "You are very unhealthily underweight, nearing starvation." );
    } else {
        return _( "You have very little meat left on your bones.  You appear to be starving." );
    }
}

std::string display::weight_string( const Character &u )
{
    std::pair<std::string, nc_color> weight_pair = display::weight_text_color( u );
    return colorize( weight_pair.first, weight_pair.second );
}

std::string display::health_string( const Character &u )
{
    std::pair<std::string, nc_color> health_pair = display::health_text_color( u );
    return colorize( health_pair.first, health_pair.second );
}

std::pair<std::string, nc_color> display::sleepiness_text_color( const Character &u )
{
    int sleepiness = u.get_sleepiness();
    std::string sleepiness_string;
    nc_color sleepiness_color = c_white;
    if( sleepiness >= sleepiness_levels::EXHAUSTED ) {
        sleepiness_color = c_red;
        sleepiness_string = translate_marker( "Exhausted" );
    } else if( sleepiness >= sleepiness_levels::DEAD_TIRED ) {
        sleepiness_color = c_light_red;
        sleepiness_string = translate_marker( "Dead Tired" );
    } else if( sleepiness >= sleepiness_levels::TIRED ) {
        sleepiness_color = c_yellow;
        sleepiness_string = translate_marker( "Tired" );
    }
    return std::make_pair( _( sleepiness_string ), sleepiness_color );
}

std::pair<std::string, nc_color> display::pain_text_color( const Creature &c )
{
    float scale = c.get_perceived_pain() / 10.f;
    std::string pain_string;
    nc_color pain_color = c_yellow;
    if( scale > 7 ) {
        pain_string = _( "Severe pain" );
    } else if( scale > 6 ) {
        pain_string = _( "Intense pain" );
    } else if( scale > 5 ) {
        pain_string = _( "Unmanageable pain" );
    } else if( scale > 4 ) {
        pain_string = _( "Distressing pain" );
    } else if( scale > 3 ) {
        pain_string = _( "Distracting pain" );
    } else if( scale > 2 ) {
        pain_string = _( "Moderate pain" );
    } else if( scale > 1 ) {
        pain_string = _( "Mild pain" );
    } else if( scale > 0 ) {
        pain_string = _( "Minimal pain" );
    } else {
        pain_string = _( "No pain" );
        pain_color = c_white;
    }
    return std::make_pair( pain_string, pain_color );
}

std::pair<std::string, nc_color> display::pain_text_color( const Character &u )
{
    // Get base Creature pain text to start with
    const std::pair<std::string, nc_color> pain = display::pain_text_color(
                static_cast<const Creature &>( u ) );
    nc_color pain_color = pain.second;
    std::string pain_string;
    // get pain color
    int perceived_pain = u.get_perceived_pain();
    if( perceived_pain >= 60 ) {
        pain_color = c_red;
    } else if( perceived_pain >= 40 ) {
        pain_color = c_light_red;
    }
    // get pain string
    if( u.has_effect( effect_got_checked ) && perceived_pain > 0 ) {
        pain_string = string_format( "%s %d", _( "Pain " ), perceived_pain );
    } else if( perceived_pain > 0 ) {
        pain_string = pain.first;
    }
    return std::make_pair( pain_string, pain_color );
}

std::pair<std::string, nc_color> display::faction_text( const Character &u )
{
    std::string display_name = _( "None" );
    nc_color display_color = c_white;
    ccb::sim::WorldRuntime *const wr = u.world();
    if( wr == nullptr || wr->overmaps() == nullptr ) {
        return std::pair( display_name, display_color );
    }
    std::optional<basecamp *> bcp = wr->overmaps()->find_camp( u.pos_abs_omt().xy() );
    if( !bcp ) {
        return std::pair( display_name, display_color );
    }
    basecamp *actual_camp = *bcp;
    const faction_id &owner = actual_camp->get_owner();
    faction *const owner_fac = wr->factions() != nullptr ? wr->factions()->get( owner ) : nullptr;
    if( owner_fac == nullptr ||
        ( owner_fac->limited_area_claim && u.pos_abs_omt() != actual_camp->camp_omt_pos() ) ) {
        return std::pair( display_name, display_color );
    }
    display_name = owner_fac->get_name();
    // TODO: Make this magic number into a constant
    if( owner_fac->likes_u < -10 ) {
        display_color = c_red;
    } else if( u.get_faction() != nullptr && u.get_faction()->id == owner ) {
        display_color = c_blue;
    } else if( owner_fac->likes_u > 10 ) {
        display_color = c_green;
    }
    return std::pair( display_name, display_color );
}

nc_color display::bodytemp_color( const Character &u, const bodypart_id &bp )
{
    nc_color color = c_light_gray; // default
    const units::temperature temp_conv = u.get_part_temp_conv( bp );
    if( bp == body_part_eyes ) {
        color = c_light_gray;    // Eyes don't count towards warmth
    } else if( temp_conv  > BODYTEMP_SCORCHING ) {
        color = c_red;
    } else if( temp_conv  > BODYTEMP_VERY_HOT ) {
        color = c_light_red;
    } else if( temp_conv  > BODYTEMP_HOT ) {
        color = c_yellow;
    } else if( temp_conv  > BODYTEMP_COLD ) {
        color = c_green;
    } else if( temp_conv  > BODYTEMP_VERY_COLD ) {
        color = c_light_blue;
    } else if( temp_conv  > BODYTEMP_FREEZING ) {
        color = c_cyan;
    } else {
        color = c_blue;
    }
    return color;
}

nc_color display::encumb_color( const int level )
{
    if( level < 0 ) {
        return c_green;
    }
    if( level < 10 ) {
        return c_light_gray;
    }
    if( level < 40 ) {
        return c_yellow;
    }
    if( level < 70 ) {
        return c_light_red;
    }
    return c_red;
}

nc_color display::limb_color( const Character &u, const bodypart_id &bp, bool bleed, bool bite,
                              bool infect )
{
    if( bp == bodypart_str_id::NULL_ID() ) {
        return c_light_gray;
    }
    nc_color i_color = c_light_gray;
    const int intense = u.get_effect_int( effect_bleed, bp );
    const bool bleeding = bleed && intense > 0;
    const bool bitten = bite && u.has_effect( effect_bite, bp.id() );
    const bool infected = infect && u.has_effect( effect_infected, bp.id() );

    // Handle worst cases first
    if( bleeding && infected ) {
        // Red and green make yellow
        if( intense < 21 ) {
            i_color = c_yellow;
        } else {
            i_color = c_yellow_red;
        }
    } else if( bleeding && bitten ) {
        // Red and blue make magenta
        if( intense < 21 ) {
            i_color = c_magenta;
        } else {
            i_color = c_magenta_red;
        }
    } else if( infected ) {
        i_color = c_green; // Green is very bad
    } else if( bitten ) {
        i_color = c_blue; // Blue is also bad
    } else if( bleeding ) {
        // Blood is some shade of red, naturally
        i_color = colorize_bleeding_intensity( intense );
    }

    return i_color;
}

static std::pair<std::string, nc_color> get_bodygraph_bp_sym_color( const Character &u,
        const bodygraph_part &bgp, const bodygraph_var var )
{
    const bodypart_id &bid = bgp.sub_bodyparts.empty() ?
                             bgp.bodyparts.front() : bgp.sub_bodyparts.front()->parent.id();
    return { bgp.sym, display::get_bodygraph_bp_color( u, bid, var ) };
}

nc_color display::get_bodygraph_bp_color( const Character &u, const bodypart_id &bid,
        const bodygraph_var var )
{
    if( !u.has_part( bid, body_part_filter::equivalent ) ) {
        return c_black; // character is missing this part
    }

    switch( var ) {
        case bodygraph_var::hp: {
            const int cur_hp = u.get_part_hp_cur( bid );
            const int max_hp = u.get_part_hp_max( bid );
            const float cur_hp_pcnt = cur_hp / static_cast<float>( max_hp );
            if( cur_hp_pcnt < 0.125f ) {
                return c_red;
            } else if( cur_hp_pcnt < 0.375f ) {
                return c_light_red;
            } else if( cur_hp_pcnt < 0.625f ) {
                return c_yellow;
            } else if( cur_hp_pcnt < 0.875f ) {
                return c_light_green;
            }
            return c_green;
        }
        case bodygraph_var::temp: {
            return display::bodytemp_color( u, bid );
        }
        case bodygraph_var::encumb: {
            int level = u.get_part_encumbrance( bid );
            return display::encumb_color( level );
        }
        case bodygraph_var::status: {
            return display::limb_color( u, bid, true, true, true );
        }
        case bodygraph_var::wet: {
            const int cur_wet = u.get_part_wetness( bid );
            if( cur_wet == 0 ) {
                return c_light_gray; // dry
            } else {
                const float cur_wet = u.get_part_wetness_percentage( bid );
                if( cur_wet < BODYWET_PERCENT_WET ) {
                    return c_light_cyan;
                } else if( cur_wet < BODYWET_PERCENT_SOAKED ) {
                    return c_light_blue;
                } else {
                    return c_blue; // maximum wetness
                }
            }
        }
        // Fall-through - invalid
        case bodygraph_var::last:
            break;
    }
    cata_fatal( "Invalid widget_var" );
}

static const std::vector<std::string> bodygraph_var_labels = { "Health", "Temperature", "Encumbrance", "Status", "Wet" };

std::string display::colorized_bodygraph_text( const Character &u, const std::string &graph_id,
        const bodygraph_var var, int width, int max_height, int &height )
{
    int var_idx = int( var );

    std::array<disp_bodygraph_cache, 5> *const disp_bg_cache = world_bodygraph_cache( u );
    if( disp_bg_cache != nullptr && ( *disp_bg_cache )[var_idx].is_valid_for( u, graph_id ) ) {
        // Nothing changed, just retrieve from cache
        return ( *disp_bg_cache )[var_idx].get_val();
    }

    bodygraph_id graph( graph_id );
    if( graph.is_null() || !graph.is_valid() || graph->rows.empty() ) {
        height = 1;
        return "";
    }

    auto process_sym = [&u, var]( const bodygraph_part * bgp, const std::string & sym ) {
        if( !bgp ) {
            return sym;
        }
        std::pair<std::string, nc_color> sym_col = get_bodygraph_bp_sym_color( u, *bgp, var );
        return colorize( sym, sym_col.second );
    };

    std::vector<std::string> rows = get_bodygraph_lines( u, process_sym, graph, width, max_height,
                                    bodygraph_var_labels[ int( var ) ] );
    height = rows.size();

    std::string ret;
    std::string sep;
    for( const std::string &row : rows ) {
        ret.append( sep );
        ret.append( row );
        sep = "\n";
    }

    // Rebuild bodygraph text cache
    if( disp_bg_cache != nullptr ) {
        ( *disp_bg_cache )[var_idx].rebuild( u, graph_id, ret );
    }

    return ret;
}

