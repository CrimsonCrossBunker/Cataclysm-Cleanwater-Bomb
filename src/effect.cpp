#include "effect.h"
#include "sim/effects/periodic_effect_engine.h"

#include <calendar.h>
#include <translation.h>
#include <type_id.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <unordered_set>

#include "bodypart.h"
#include "cata_assert.h"
#include "character.h"
#include "color.h"
#include "debug.h"
#include "effect_source.h"
#include "enums.h"
#include "event.h"
#include "flag.h"
#include "flexbuffer_json.h"
#include "generic_factory.h"
#include "init.h"
#include "json.h"
#include "lua_platform_content.h"
#include "magic_enchantment.h"
#include "messages.h"
#include "mod_manager.h"
#include "mod_tracker.h"
#include "options.h"
#include "output.h"
#include "rng.h"
#include "string_formatter.h"
#include "text_snippets.h"
#include "translations.h"
#include "units.h"
enum class cata_variant_type : int;

static const efftype_id effect_bandaged( "bandaged" );
static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_crushed( "crushed" );
static const efftype_id effect_disinfected( "disinfected" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_in_pit( "in_pit" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_martial_grapple( "martial_grapple" );
static const efftype_id effect_tied( "tied" );
static const efftype_id effect_webbed( "webbed" );
static const efftype_id effect_weed_high( "weed_high" );
static const efftype_id effect_worked_on( "worked_on" );

static const itype_id itype_holybook_bible( "holybook_bible" );
static const itype_id itype_money_one( "money_one" );

static const trait_id trait_LACTOSE( "LACTOSE" );
static const trait_id trait_VEGETARIAN( "VEGETARIAN" );

std::array<double, static_cast<size_t>( mod_type::MAX )> default_modifier_values = { 0, 0 };

static std::map<efftype_id, effect_migration> effect_migrations;

namespace
{
std::map<efftype_id, effect_type> effect_types;
} // namespace

const effect_type *cata::lua_platform::detail::effect_type_registry_find(
    const std::string &id )
{
    const auto found = effect_types.find( efftype_id( id ) );
    return found == effect_types.end() ? nullptr : &found->second;
}

void cata::lua_platform::detail::effect_type_registry_set( const effect_type &value )
{
    effect_types[value.id] = value;
}

void cata::lua_platform::detail::effect_type_registry_erase( const std::string &id )
{
    effect_types.erase( efftype_id( id ) );
}

void vitamin_rate_effect::load( const JsonObject &jo )
{
    mandatory( jo, false, "vitamin", vitamin );

    optional( jo, false, "rate", rate );
    optional( jo, false, "resist_rate", red_rate, rate );

    optional( jo, false, "absorb_mult", absorb_mult );
    optional( jo, false, "resist_absorb_mult", red_absorb_mult, absorb_mult );

    optional( jo, false, "tick", tick );
    optional( jo, false, "resist_tick", red_tick, tick );
}

void vitamin_rate_effect::deserialize( const JsonObject &jo )
{
    load( jo );
}

void limb_score_effect::load( const JsonObject &jo )
{
    mandatory( jo, false, "limb_score", score_id );

    optional( jo, false, "modifier", mod, 1.0f );
    optional( jo, false, "resist_modifier", red_mod, mod );
    optional( jo, false, "scaling", scaling, 0.0f );
    optional( jo, false, "resist_scaling", red_scaling, scaling );

}

void limb_score_effect::deserialize( const JsonObject &jo )
{
    load( jo );
}

void effect_dur_mod::load( const JsonObject &jo )
{
    mandatory( jo, false, "effect_id", effect_id );
    mandatory( jo, false, "modifier", modifier );
    optional( jo, false, "same_bp", same_bp, false );
}

void effect_dur_mod::deserialize( const JsonObject &jo )
{
    load( jo );
}

/** @relates string_id */
template<>
const effect_type &string_id<effect_type>::obj() const
{
    const auto iter = effect_types.find( *this );
    if( iter == effect_types.end() ) {
        debugmsg( "invalid effect type id %s", c_str() );
        static const effect_type dummy{};
        return dummy;
    }
    return iter->second;
}

/** @relates string_id */
template<>
bool string_id<effect_type>::is_valid() const
{
    return effect_types.count( *this ) > 0;
}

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

static std::array<const char *, static_cast<size_t>( mod_type::MAX )> MOD_TYPE_STRINGS {
    "base_mods",
    "scaling_mods",
};

void effect_type::extract_effect(
    const std::array<std::optional<JsonObject>, 2> &j,
    const std::string &effect_name,
    const std::vector<std::pair<std::string, mod_action>> &action_keys )
{
    std::unordered_map<uint32_t, modifier_value_arr> modifiers;

    for( uint32_t cur_mod_type = 0; cur_mod_type < static_cast<size_t>( mod_type::MAX );
         cur_mod_type++ ) {
        if( !j[cur_mod_type].has_value() ) {
            continue;
        }

        const JsonObject &base = *j[cur_mod_type];

        for( const auto &action_key : action_keys ) {
            if( !base.has_array( action_key.first ) ) {
                continue;
            }

            JsonArray jsarr = base.get_array( action_key.first );
            if( jsarr.empty() ) {
                continue;
            }

            mod_action action = action_key.second;
            cata_assert( jsarr.size() < 0x100 );
            for( size_t i = 0; i < jsarr.size(); i++ ) {
                uint32_t key = get_effect_modifier_key( action, i );

                // Create default entry if doesn't exist
                const auto &it = modifiers.emplace( key, default_modifier_values );

                // Update entry with the fetched value
                it.first->second[cur_mod_type] = jsarr.get_float( i );
            }
        }
    }

    if( modifiers.empty() ) {
        return;
    }

    mod_data[effect_name] = std::move( modifiers );
}

void effect_type::load_mod_data( const JsonObject &j )
{
    std::array<std::optional<JsonObject>, 2> to_extract;
    to_extract[0] = j.has_object( MOD_TYPE_STRINGS[0] ) ?
                    std::optional<JsonObject>( j.get_object( MOD_TYPE_STRINGS[0] ) ) : std::nullopt;
    to_extract[1] = j.has_object( MOD_TYPE_STRINGS[1] ) ?
                    std::optional<JsonObject>( j.get_object( MOD_TYPE_STRINGS[1] ) ) : std::nullopt;

    const auto extract_periodic = [&]( const char *effect_name, const std::string &prefix,
    const bool has_min_val, const bool has_max_val ) {
        std::vector<std::pair<std::string, mod_action>> keys = {
            { prefix + "_amount", mod_action::AMOUNT },
            { prefix + "_min", mod_action::MIN },
            { prefix + "_max", mod_action::MAX },
            { prefix + "_chance", mod_action::CHANCE_TOP },
            { prefix + "_chance_bot", mod_action::CHANCE_BOT },
            { prefix + "_tick", mod_action::TICK },
        };
        if( has_min_val ) {
            keys.emplace_back( prefix + "_min_val", mod_action::MIN_VAL );
        }
        if( has_max_val ) {
            keys.emplace_back( prefix + "_max_val", mod_action::MAX_VAL );
        }
        extract_effect( to_extract, effect_name, keys );
    };

    for( const auto &[name, key] : std::array<std::pair<const char *, const char *>, 10> {{
            { "STR", "str_mod" }, { "DEX", "dex_mod" }, { "PER", "per_mod" },
            { "INT", "int_mod" }, { "SPEED", "speed_mod" }, { "DODGE", "dodge_mod" },
            { "HIT", "hit_mod" }, { "BASH", "bash_mod" }, { "CUT", "cut_mod" },
            { "SIZE", "size_mod" }
        }} ) {
        extract_effect( to_extract, name, { { key, mod_action::MIN } } );
    }

    struct periodic_spec {
        const char *name;
        const char *prefix;
        bool has_min_val;
        bool has_max_val;
    };
    static constexpr std::array<periodic_spec, 19> periodic_specs = {{
        { "PAIN", "pain", false, true },
        { "HURT", "hurt", false, false },
        { "SLEEP", "sleep", false, false },
        { "PKILL", "pkill", false, true },
        { "STIM", "stim", true, true },
        { "FOCUS", "focus", true, true },
        { "HEALTH", "health", true, true },
        { "H_MOD", "h_mod", true, true },
        { "SENSITIVE", "sensitive", true, true },
        { "SEN_MOD", "sen_mod", true, true },
        { "RAD", "rad", false, true },
        { "HUNGER", "hunger", true, true },
        { "THIRST", "thirst", true, true },
        { "PERSPIRATION", "perspiration", true, true },
        { "SLEEPINESS", "sleepiness", true, true },
        { "STAMINA", "stamina", false, true },
        { "BLOOD_PRESSURE", "blood_pressure", true, true },
        { "HEART_RATE", "heart_rate", true, true },
        { "RESPIRATORY_RATE", "respiratory_rate", true, true },
    }};
    for( const periodic_spec &spec : periodic_specs ) {
        extract_periodic( spec.name, spec.prefix, spec.has_min_val, spec.has_max_val );
    }

    for( const auto &[name, prefix] : std::array<std::pair<const char *, std::string>, 2> {{
            { "COUGH", "cough" }, { "VOMIT", "vomit" }
        }} ) {
        extract_effect( to_extract, name, {
            { prefix + "_chance", mod_action::CHANCE_TOP },
            { prefix + "_chance_bot", mod_action::CHANCE_BOT },
            { prefix + "_tick", mod_action::TICK },
        } );
    }

    extract_effect( to_extract, "HEAL_RATE", { { "healing_rate", mod_action::AMOUNT } } );
    extract_effect( to_extract, "HEAL_HEAD", { { "healing_head", mod_action::AMOUNT } } );
    extract_effect( to_extract, "HEAL_TORSO", { { "healing_torso", mod_action::AMOUNT } } );
}

double effect_type::get_mod_value( const std::string &type, mod_action action,
                                   uint8_t reduction_level, int intensity ) const
{
    const auto &it = mod_data.find( type );
    if( it == mod_data.cend() ) {
        return 0;
    }

    const auto &action_map = it->second;
    const auto &modifier = action_map.find( get_effect_modifier_key( action, reduction_level ) );
    if( modifier == action_map.end() ) {
        return 0;
    }

    double ret = 0;
    const auto &data_entry = modifier->second;
    ret += data_entry[static_cast<size_t>( mod_type::BASE_MOD )];
    ret += data_entry[static_cast<size_t>( mod_type::SCALING_MOD )] * ( intensity - 1 );
    return ret;
}

void effect_type::check_consistency()
{
    for( auto const &check : effect_types ) {
        check.second.verify();
    }
}

void effect_type::verify() const
{
    if( death_event.has_value() ) {
        const std::unordered_map<std::string, cata_variant_type> &fields = cata::event::get_fields(
                    *death_event );
        // Only allow events inheriting from event_spec_character at the moment.
        if( fields.size() != 1 || fields.count( "character" ) != 1 ) {
            debugmsg( "Invalid death event type %s in effect_type %s", "lol",
                      io::enum_to_string( *death_event ),
                      id.str() );
        }
    }
}

bool effect_type::has_flag( const flag_id &flag ) const
{
    return flags.count( flag );
}

game_message_type effect_type::get_rating( int intensity ) const
{
    intensity = std::clamp( intensity, 0, static_cast<int>( apply_msgs.size() ) - 1 );
    return apply_msgs[intensity].second;
}

bool effect_type::use_name_ints() const
{
    return name.size() > 1;
}

bool effect_type::use_desc_ints( bool reduced ) const
{
    if( reduced ) {
        return static_cast<size_t>( max_intensity ) <= reduced_desc.size();
    } else {
        return static_cast<size_t>( max_intensity ) <= desc.size();
    }
}

game_message_type effect_type::lose_game_message_type( int intensity ) const
{
    switch( get_rating( intensity ) ) {
        case m_good:
            return m_bad;
        case m_bad:
            return m_good;
        case m_neutral:
            return m_neutral;
        case m_mixed:
            return m_mixed;
        default:
            // Should never happen
            return m_neutral;
    }
}
void effect_type::add_apply_msg( int intensity, const ccb::sim::WorldRuntime *const world ) const
{
    if( intensity == 0 ) {
        return;
    }
    if( intensity - 1 < static_cast<int>( apply_msgs.size() ) ) {
        ccb::sim::messages::push( world, apply_msgs[intensity - 1].second,
                                  apply_msgs[intensity - 1].first.translated() );
    } else if( !apply_msgs.empty() && !apply_msgs[0].first.empty() ) {
        // if the apply message is empty we shouldn't show the message
        ccb::sim::messages::push( world, apply_msgs[0].second,
                                  apply_msgs[0].first.translated() );
    }
}
std::string effect_type::get_apply_memorial_log( const memorial_gender gender ) const
{
    switch( gender ) {
        case memorial_gender::male:
            return pgettext( "memorial_male", apply_memorial_log.c_str() );
        case memorial_gender::female:
            return pgettext( "memorial_female", apply_memorial_log.c_str() );
    }
    return std::string();
}
std::string effect_type::get_remove_message() const
{
    return remove_message.translated();
}
std::string effect_type::get_remove_memorial_log( const memorial_gender gender ) const
{
    switch( gender ) {
        case memorial_gender::male:
            return pgettext( "memorial_male", remove_memorial_log.c_str() );
        case memorial_gender::female:
            return pgettext( "memorial_female", remove_memorial_log.c_str() );
    }
    return std::string();
}
std::string effect_type::get_blood_analysis_description() const
{
    return blood_analysis_description.translated();
}
bool effect_type::get_main_parts() const
{
    return main_parts_only;
}
bool effect_type::is_show_in_info() const
{
    return show_in_info;
}
bool effect_type::load_miss_msgs( const JsonObject &jo, std::string_view member )
{
    return jo.read( member, miss_msgs );
}

static std::optional<game_message_type> process_rating( const std::string &r )
{
    if( r == "good" ) {
        return m_good;
    } else if( r == "neutral" ) {
        return m_neutral;
    } else if( r == "bad" ) {
        return m_bad;
    } else if( r == "mixed" ) {
        return m_mixed;
    } else {
        // handle errors for returning nothing above
        return {};
    }
}

// helps load the internal message arrays for decay and apply into the msgs vector
static void load_msg_help( const JsonArray &ja,
                           std::vector<std::pair<translation, game_message_type>> &apply_msgs )
{
    translation msg;
    ja.read( 0, msg );
    std::string r = ja.get_string( 1 );
    std::optional<game_message_type> rate = process_rating( r );
    if( !rate.has_value() ) {
        ja.throw_error(
            1, string_format( "Unexpected message type \"%s\"; expected \"good\", "
                              "\"neutral\", " "\"bad\", or \"mixed\"", r ) );
        rate = m_neutral;
    }
    apply_msgs.emplace_back( msg, rate.value() );
}

bool effect_type::load_decay_msgs( const JsonObject &jo, std::string_view member )
{
    if( jo.has_array( member ) ) {
        for( JsonArray inner : jo.get_array( member ) ) {
            load_msg_help( inner, decay_msgs );
        }
        return true;
    }
    return false;
}

bool effect_type::load_apply_msgs( const JsonObject &jo, std::string_view member )
{
    if( jo.has_array( member ) ) {
        JsonArray ja = jo.get_array( member );
        for( JsonArray inner : jo.get_array( member ) ) {
            load_msg_help( inner, apply_msgs );
        }
        return true;
    } else {
        translation msg;
        optional( jo, false, member, msg );
        if( jo.has_string( "rating" ) ) {
            std::optional<game_message_type> rate = process_rating( jo.get_string( "rating" ) );
            apply_msgs.emplace_back( msg, rate.value() );
        } else {
            apply_msgs.emplace_back( msg, game_message_type::m_neutral );
        }
    }
    return false;
}

effect effect::null_effect;

bool effect::is_null() const
{
    return !eff_type;
}

std::string effect::disp_name() const
{
    if( eff_type->name.empty() ) {
        debugmsg( "No names for effect type, ID: %s", eff_type->id.c_str() );
        return "";
    }

    // End result should look like "name (l. arm)" or "name [intensity] (l. arm)"
    std::string ret;
    if( eff_type->use_name_ints() ) {
        const translation &d_name = eff_type->name[ std::min<size_t>( intensity,
                                                      eff_type->name.size() ) - 1 ];
        if( d_name.empty() ) {
            return std::string();
        }
        ret += d_name.translated();
    } else {
        if( eff_type->name[0].empty() ) {
            return std::string();
        }
        ret += eff_type->name[0].translated();
        if( intensity > 1 && eff_type->show_intensity ) {
            if( eff_type->id == effect_bandaged || eff_type->id == effect_disinfected ) {
                ret += string_format( " [%s]", texitify_healing_power( intensity ) );
            } else {
                ret += string_format( " [%d]", intensity );
            }
        }
    }
    if( bp != bodypart_str_id::NULL_ID() ) {
        ret += string_format( " (%s)", body_part_name( bp.id() ) );
    }

    return ret;
}

static void append_effect_stat_mods( const effect &eff, const bool reduced, std::string &ret )
{
    struct stat_fmt {
        const char *key;
        const char *pos_fmt;
        const char *neg_fmt;
    };
    static constexpr std::array<stat_fmt, 5> stats = {{
        { "STR", translate_marker( "Strength <color_white>+%d</color>; " ), translate_marker( "Strength <color_white>%d</color>; " ) },
        { "DEX", translate_marker( "Dexterity <color_white>+%d</color>; " ), translate_marker( "Dexterity <color_white>%d</color>; " ) },
        { "PER", translate_marker( "Perception <color_white>+%d</color>; " ), translate_marker( "Perception <color_white>%d</color>; " ) },
        { "INT", translate_marker( "Intelligence <color_white>+%d</color>; " ), translate_marker( "Intelligence <color_white>%d</color>; " ) },
        { "SPEED", translate_marker( "Speed <color_white>+%d</color>; " ), translate_marker( "Speed <color_white>%d</color>; " ) },
    }};
    for( const stat_fmt &s : stats ) {
        const int tmp = eff.get_avg_mod( s.key, reduced );
        if( tmp > 0 ) {
            ret += string_format( _( s.pos_fmt ), tmp );
        } else if( tmp < 0 ) {
            ret += string_format( _( s.neg_fmt ), tmp );
        }
    }
    if( !ret.empty() && ret.back() != '\n' ) {
        ret += "\n";
    }
}

static void append_effect_frequency_summary( const effect &eff, const bool reduced,
        std::string &ret )
{
    struct freq_spec {
        const char *key;
        const char *pos_label;
        const char *neg_label;
    };
    static constexpr std::array<freq_spec, 10> specs = {{
        { "PAIN", translate_marker( "pain" ), translate_marker( "pain" ) },
        { "HURT", translate_marker( "damage" ), translate_marker( "damage" ) },
        { "STAMINA", translate_marker( "stamina recovery" ), translate_marker( "sleepiness" ) },
        { "THIRST", translate_marker( "thirst" ), translate_marker( "quench" ) },
        { "HUNGER", translate_marker( "hunger" ), translate_marker( "sate" ) },
        { "SLEEPINESS", translate_marker( "sleepiness" ), translate_marker( "rest" ) },
        { "FOCUS", translate_marker( "focus" ), translate_marker( "distraction" ) },
        { "COUGH", translate_marker( "coughing" ), translate_marker( "coughing" ) },
        { "VOMIT", translate_marker( "vomiting" ), translate_marker( "vomiting" ) },
        { "SLEEP", translate_marker( "blackouts" ), translate_marker( "blackouts" ) },
    }};

    std::vector<std::string> constant;
    std::vector<std::string> frequent;
    std::vector<std::string> uncommon;
    std::vector<std::string> rare;

    for( const freq_spec &spec : specs ) {
        const int val = eff.get_avg_mod( spec.key, reduced );
        if( val == 0 ) {
            continue;
        }
        const double chance = eff.get_percentage( spec.key, val, reduced );
        const std::string label = val > 0 ? _( spec.pos_label ) : _( spec.neg_label );
        switch( ccb::sim::effects::PeriodicEffectMath::classify_frequency_bucket( chance ) ) {
            case ccb::sim::effects::EffectFreqBucket::constant:
                constant.push_back( label );
                break;
            case ccb::sim::effects::EffectFreqBucket::frequent:
                frequent.push_back( label );
                break;
            case ccb::sim::effects::EffectFreqBucket::uncommon:
                uncommon.push_back( label );
                break;
            case ccb::sim::effects::EffectFreqBucket::rare:
                rare.push_back( label );
                break;
            case ccb::sim::effects::EffectFreqBucket::none:
                break;
        }
    }

    if( !constant.empty() ) {
        ret += _( "Const: " ) + enumerate_as_string( constant ) + " ";
    }
    if( !frequent.empty() ) {
        ret += _( "Freq: " ) + enumerate_as_string( frequent ) + " ";
    }
    if( !uncommon.empty() ) {
        ret += _( "Unfreq: " ) + enumerate_as_string( uncommon ) + " ";
    }
    if( !rare.empty() ) {
        ret += _( "Rare: " ) + enumerate_as_string( rare );
    }
    if( !ret.empty() && ret.back() != '\n' ) {
        ret += "\n";
    }
}

std::string effect::disp_desc( bool reduced, const time_point &now,
                               const ccb::sim::WorldRuntime *const world ) const
{
    std::string ret;
    const time_duration effect_dur_elapsed = now - start_time;
    const std::string timestr = to_turns<int>( effect_dur_elapsed ) == 0 ?
                                _( "just now" ) :
                                string_format( _( "%s ago" ),
                                        debug_mode ? to_string( world, effect_dur_elapsed ) :
                                        to_string_clipped( world, effect_dur_elapsed ) );
    ret += string_format( _( "Effect started: <color_white>%s</color>" ), timestr );
    if( debug_mode ) {
        ret += string_format( _( "Effect ends in: <color_white>%s</color>" ),
                              to_string( world, duration ) );
    }
    if( !ret.empty() && ret.back() != '\n' ) {
        ret += "\n";
    }

    append_effect_stat_mods( *this, reduced, ret );

    if( has_flag( flag_EFFECT_LIMB_SCORE_MOD_LOCAL ) || has_flag( flag_EFFECT_LIMB_SCORE_MOD ) ) {
        const std::string global = has_flag( flag_EFFECT_LIMB_SCORE_MOD ) ? _( "Global" ) : _( "Local" );
        for( limb_score_effect &eff : get_limb_score_data() ) {
            if( bp->has_limb_score( eff.score_id ) || has_flag( flag_EFFECT_LIMB_SCORE_MOD ) ) {
                ret += string_format( _( "%s %s modifier: x%.1f\n" ), global, eff.score_id->name().translated(),
                                      get_limb_score_mod( eff.score_id, reduced ) );
            }
        }
    }

    append_effect_frequency_summary( *this, reduced, ret );

    const int desc_idx = eff_type->use_desc_ints( reduced ) ? ( intensity - 1 ) : 0;
    const std::string tmp_str = ( reduced ? eff_type->reduced_desc[desc_idx] :
                                  eff_type->desc[desc_idx] ).translated();
    if( use_part_descs() ) {
        ret += string_format( tmp_str, body_part_name( bp.id() ) );
    } else if( !tmp_str.empty() ) {
        ret += tmp_str;
    }
    if( debug_mode ) {
        ret += string_format(
                   _( "\nDEBUG: ID: <color_white>%s</color> Intensity: <color_white>%d</color>" ),
                   eff_type->id.c_str(), intensity );
    }
    return ret;
}

std::string effect::disp_short_desc( bool reduced ) const
{
    if( eff_type->use_desc_ints( reduced ) ) {
        if( reduced ) {
            return eff_type->reduced_desc[intensity - 1].translated();
        } else {
            return eff_type->desc[intensity - 1].translated();
        }
    } else {
        if( reduced ) {
            return eff_type->reduced_desc[0].translated();
        } else {
            return eff_type->desc[0].translated();
        }
    }
}
std::string effect::disp_mod_source_info( const mod_manager *const mman ) const
{
    if( !options_manager::get_option<bool>( DynamicDataLoader::get_instance().options(),
                                            "SHOW_OVERMAP_MOD_SOURCE" ) ) {
        return {};
    }

    return get_origin( eff_type->src, mman );
}

static bool effect_is_blocked( const efftype_id &e, const effects_map &eff_map )
{
    for( const auto &eff_grp : eff_map ) {
        for( const auto &eff : eff_grp.second ) {
            for( const efftype_id &block : eff.second.get_blocks_effects() ) {
                if( block == e ) {
                    return true;
                }
            }
        }
    }
    return false;
}

void effect::decay( std::vector<efftype_id> &rem_ids, std::vector<bodypart_id> &rem_bps,
                    const time_point &time, const bool player, const effects_map &eff_map,
                    const ccb::sim::WorldRuntime *const world )
{
    // Decay intensity if supposed to do so, removing effects at zero intensity
    if( intensity > 0 && eff_type->int_decay_tick != 0 &&
        to_turn<int>( time ) % eff_type->int_decay_tick == 0 &&
        get_max_duration() > get_duration() ) {
        if( eff_type->int_decay_step <= 0 || !effect_is_blocked( eff_type->id, eff_map ) ) {
            set_intensity( intensity + eff_type->int_decay_step, player, world );
        }
        if( intensity <= 0 ) {
            rem_ids.push_back( get_id() );
            rem_bps.push_back( bp.id() );
        }
    }

    // Add to removal list if duration is <= 0
    // Decay duration if not permanent
    if( duration <= 0_turns ) {
        rem_ids.push_back( get_id() );
        rem_bps.push_back( bp.id() );
    } else if( !is_permanent() ) {
        mod_duration( -1_turns, player );
    }
}

bool effect::use_part_descs() const
{
    return eff_type->part_descs;
}

time_duration effect::get_duration() const
{
    return duration;
}
time_duration effect::get_max_duration() const
{
    return eff_type->max_duration;
}
void effect::set_duration( const time_duration &dur, bool alert )
{
    duration = dur;

    clamp_duration();

    apply_int_dur_factor( alert );

    add_msg_debug( debugmode::DF_EFFECT, "ID: %s, Duration %s", get_id().c_str(),
                   to_string_writable( duration ) );
}
void effect::mod_duration( const time_duration &dur, bool alert )
{
    set_duration( duration + dur, alert );
}
void effect::mult_duration( double dur, bool alert )
{
    set_duration( duration * dur, alert );
}
void effect::clamp_duration()
{
    duration = std::min( duration, eff_type->max_duration );

}

static int cap_to_size( const int max, int attempt )
{
    // Intensities start at 1, indexes at 0
    attempt -= 1;
    if( attempt >= max ) {
        return max - 1;
    } else {
        return attempt;
    }
}

static vitamin_applied_effect applied_from_rate( const bool reduced, const int intensity,
        const vitamin_rate_effect &vreff )
{
    vitamin_applied_effect added;
    added.vitamin = vreff.vitamin;

    if( reduced ) {
        if( !vreff.red_rate.empty() ) {
            const int idx = cap_to_size( vreff.red_rate.size(), intensity );
            added.rate = vreff.red_rate[idx];
        }
        if( !vreff.red_absorb_mult.empty() ) {
            const int idx = cap_to_size( vreff.red_absorb_mult.size(), intensity );
            added.absorb_mult = vreff.red_absorb_mult[idx];
        }
        if( !vreff.red_tick.empty() ) {
            const int idx = cap_to_size( vreff.red_tick.size(), intensity );
            added.tick = vreff.red_tick[idx];
        }
    } else {
        if( !vreff.rate.empty() ) {
            const int idx = cap_to_size( vreff.rate.size(), intensity );
            added.rate = vreff.rate[idx];
        }
        if( !vreff.absorb_mult.empty() ) {
            const int idx = cap_to_size( vreff.absorb_mult.size(), intensity );
            added.absorb_mult = vreff.absorb_mult[idx];
        }
        if( !vreff.tick.empty() ) {
            const int idx = cap_to_size( vreff.tick.size(), intensity );
            added.tick = vreff.tick[idx];
        }
    }

    return added;
}

std::vector<vitamin_applied_effect> effect::vit_effects( const bool reduced ) const
{
    std::vector<vitamin_applied_effect> ret;
    ret.reserve( eff_type->vitamin_data.size() );
    for( const vitamin_rate_effect &vreff : eff_type->vitamin_data ) {
        ret.push_back( applied_from_rate( reduced, intensity, vreff ) );
    }

    return ret;
}

time_point effect::get_start_time() const
{
    return start_time;
}

bodypart_id effect::get_bp() const
{
    return bp.id();
}
void effect::set_bp( const bodypart_str_id &part )
{
    bp = part;
}

bool effect::is_permanent() const
{
    return permanent;
}
void effect::pause_effect()
{
    permanent = true;
}
void effect::unpause_effect()
{
    permanent = false;
}

int effect::get_intensity() const
{
    return intensity;
}
int effect::get_max_intensity() const
{
    return eff_type->max_intensity;
}
int effect::get_max_effective_intensity() const
{
    return eff_type->max_effective_intensity;
}
int effect::get_effective_intensity() const
{
    if( eff_type->max_effective_intensity > 0 ) {
        return std::min( eff_type->max_effective_intensity, intensity );
    } else {
        return intensity;
    }
}

int effect::set_intensity( int val, bool alert, const ccb::sim::WorldRuntime *const world )
{
    clamp_intensity();

    val = std::clamp( val, 0, eff_type->max_intensity );
    if( val == intensity ) {
        // Nothing to change
        return intensity;
    }

    // Filter out intensity falling to zero (the effect will be removed later)
    if( alert && val < intensity &&  val != 0 &&
        val - 1 < static_cast<int>( eff_type->decay_msgs.size() ) ) {
        ccb::sim::messages::push( world, eff_type->decay_msgs[ val - 1 ].second,
                                  eff_type->decay_msgs[ val - 1 ].first.translated() );
    } else if( alert && val != 0 ) {
        eff_type->add_apply_msg( val, world );
    }

    if( val == 0 && !eff_type->int_decay_remove ) {
        val = 1;
    }

    intensity = val;

    return intensity;
}

int effect::clamp_intensity()
{
    if( intensity < 1 ) {
        add_msg_debug( debugmode::DF_CREATURE, "Bad intensity, ID: %s", eff_type->id.c_str() );
        intensity = 1;
    } else if( intensity > eff_type->max_intensity ) {
        intensity = eff_type->max_intensity;
    }
    return intensity;
}

int effect::mod_intensity( int mod, bool alert, const ccb::sim::WorldRuntime *const world )
{
    return set_intensity( intensity + mod, alert, world );
}

int effect::apply_int_dur_factor( bool alert, const ccb::sim::WorldRuntime *const world )
{
    if( eff_type->int_dur_factor != 0_turns ) {
        const int new_intensity = std::ceil( duration / eff_type->int_dur_factor );
        set_intensity( std::max( 1, new_intensity ), alert, world );
    }
    return intensity;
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

// This contains all the effects checked in move_effects
// It's here and not in json because it is hardcoded anyway
static const std::unordered_set<efftype_id> hardcoded_movement_impairing = {{
        effect_beartrap,
        effect_crushed,
        effect_downed,
        effect_grabbed,
        effect_heavysnare,
        effect_in_pit,
        effect_lightsnare,
        effect_martial_grapple,
        effect_tied,
        effect_webbed,
        effect_worked_on,
    }
};

void effect_type::update_movement_impairment()
{
    impairs_movement = hardcoded_movement_impairing.count( id ) > 0;
}

void load_effect_type( const JsonObject &jo, std::string_view src )
{
    effect_type new_etype;
    new_etype.id = efftype_id( jo.get_string( "id" ) );

    if( jo.has_member( "name" ) ) {
        for( const JsonValue entry : jo.get_array( "name" ) ) {
            translation name;
            if( !entry.read( name ) ) {
                entry.throw_error( "Error reading effect names" );
            }
            new_etype.name.emplace_back( name );
        }
    } else {
        new_etype.name.emplace_back();
    }
    jo.read( "speed_name", new_etype.speed_mod_name );

    if( jo.has_member( "desc" ) ) {
        jo.read( "desc", new_etype.desc );
    } else {
        new_etype.desc.emplace_back();
    }
    if( jo.has_member( "reduced_desc" ) ) {
        jo.read( "reduced_desc", new_etype.reduced_desc );
    } else {
        new_etype.reduced_desc = new_etype.desc;
    }

    new_etype.part_descs = jo.get_bool( "part_descs", false );

    jo.read( "remove_message", new_etype.remove_message );
    optional( jo, false, "apply_memorial_log", new_etype.apply_memorial_log,
              text_style_check_reader() );
    optional( jo, false, "remove_memorial_log", new_etype.remove_memorial_log,
              text_style_check_reader() );

    jo.read( "blood_analysis_description", new_etype.blood_analysis_description );

    for( auto &&f : jo.get_string_array( "resist_traits" ) ) { // *NOPAD*
        new_etype.resist_traits.emplace_back( f );
    }
    for( auto &&f : jo.get_string_array( "resist_effects" ) ) { // *NOPAD*
        new_etype.resist_effects.emplace_back( f );
    }
    optional( jo, false, "immune_flags", new_etype.immune_flags );
    optional( jo, false, "immune_bp_flags", new_etype.immune_bp_flags );
    for( auto &&f : jo.get_string_array( "removes_effects" ) ) { // *NOPAD*
        new_etype.removes_effects.emplace_back( f );
    }
    for( auto &&f : jo.get_string_array( "blocks_effects" ) ) { // *NOPAD*
        new_etype.blocks_effects.emplace_back( f );
    }
    optional( jo, false, "max_duration", new_etype.max_duration, 365_days );

    if( jo.has_string( "int_dur_factor" ) ) {
        new_etype.int_dur_factor = read_from_json_string<time_duration>( jo.get_member( "int_dur_factor" ),
                                   time_duration::units );
    } else {
        new_etype.int_dur_factor = time_duration::from_turns( jo.get_int( "int_dur_factor", 0 ) );
    }

    optional( jo, false, "vitamins", new_etype.vitamin_data );
    optional( jo, false, "limb_score_mods", new_etype.limb_score_data );
    optional( jo, false, "effect_dur_scaling", new_etype.effect_dur_scaling );
    optional( jo, false, "chance_kill", new_etype.kill_chance );
    optional( jo, false, "chance_kill_resist", new_etype.red_kill_chance );
    optional( jo, false, "death_msg", new_etype.death_msg, to_translation( "You died." ) );
    optional( jo, false, "death_event", new_etype.death_event,
              enum_flags_reader<event_type>( "event_type" ), std::nullopt );

    new_etype.max_intensity = jo.get_int( "max_intensity", 1 );
    new_etype.dur_add_perc = jo.get_int( "dur_add_perc", 100 );
    new_etype.int_add_val = jo.get_int( "int_add_val", 0 );
    new_etype.int_decay_step = jo.get_int( "int_decay_step", -1 );
    new_etype.int_decay_tick = jo.get_int( "int_decay_tick", 0 );
    optional( jo, false, "int_decay_remove", new_etype.int_decay_remove, false );

    new_etype.load_miss_msgs( jo, "miss_messages" );
    new_etype.load_decay_msgs( jo, "decay_messages" );
    new_etype.load_apply_msgs( jo, "apply_message" );

    new_etype.main_parts_only = jo.get_bool( "main_parts_only", false );
    new_etype.show_in_info = jo.get_bool( "show_in_info", false );
    new_etype.show_intensity = jo.get_bool( "show_intensity", true );
    new_etype.pkill_addict_reduces = jo.get_bool( "pkill_addict_reduces", false );

    new_etype.pain_sizing = jo.get_bool( "pain_sizing", false );
    new_etype.hurt_sizing = jo.get_bool( "hurt_sizing", false );
    new_etype.harmful_cough = jo.get_bool( "harmful_cough", false );

    new_etype.max_effective_intensity = jo.get_int( "max_effective_intensity", 0 );

    new_etype.load_mod_data( jo );

    new_etype.update_movement_impairment();

    new_etype.flags = jo.get_tags<flag_id>( "flags" );
    int enchant_num = 0;
    for( JsonValue jv : jo.get_array( "enchantments" ) ) {
        std::string enchant_name = "INLINE_ENCH_" + new_etype.id.str() + "_" + std::to_string(
                                       enchant_num++ );
        new_etype.enchantments.push_back( enchantment::load_inline_enchantment( jv, src, enchant_name ) );
    }
    mod_tracker::assign_src( new_etype, src );
    effect_types[new_etype.id] = new_etype;
}

bool effect::has_flag( const flag_id &flag ) const
{
    return eff_type->has_flag( flag );
}

std::vector<limb_score_effect> effect::get_limb_score_data() const
{
    return eff_type->limb_score_data;
}

std::vector<effect_dur_mod> effect::get_effect_dur_scaling() const
{
    return eff_type->effect_dur_scaling;
}

bool effect::kill_roll( bool reduced, bool is_monster,
                        const ccb::sim::WorldRuntime *world ) const
{
    if( eff_type->monster_only_death_roll && !is_monster ) {
        return false;
    }
    const std::vector<std::pair<int, int>> &chances = reduced ? eff_type->red_kill_chance :
                                        eff_type->kill_chance;
    if( chances.empty() ) {
        return false;
    }

    const int idx = cap_to_size( chances.size(), intensity );
    const std::pair<int, int> &chance = chances[idx];
    return ccb::sim::random::ratio( world,  chance.first, chance.second );
}

std::string effect::get_death_message() const
{
    return eff_type->death_msg.translated();
}

std::optional<event_type> effect::death_event() const
{
    return eff_type->death_event;
}

void reset_effect_types()
{
    effect_types.clear();
}

const std::map<efftype_id, effect_type> &get_effect_types()
{
    return effect_types;
}

void effect_type::register_ma_buff_effect( const effect_type &eff )
{
    if( eff.id.is_valid() ) {
        debugmsg( "effect id %s of a martial art buff is already used as id for an effect",
                  eff.id.c_str() );
        return;
    }
    effect_types.insert( std::make_pair( eff.id, eff ) );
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
    efftype_id id;
    jo.read( "eff_type", id );
    eff_type = &id.obj();
    jo.read( "duration", duration );
    jo.read( "bp", bp );
    jo.read( "permanent", permanent );
    jo.read( "intensity", intensity );
    start_time = calendar::turn_zero;
    jo.read( "start_turn", start_time );
    jo.read( "source", source );
}

void effect_migration::load( const JsonObject &jo )
{
    effect_migration migration;
    mandatory( jo, false, "from", migration.id_old );
    optional( jo, false, "to", migration.id_new );
    effect_migrations[ migration.id_old ] = migration;
}

void cata::lua_platform::detail::insert_platform_effect_migration(
    const platform_migration_data &value )
{
    effect_migration migration;
    migration.id_old = efftype_id( value.from_id );
    migration.id_new = value.to_id.empty() ?
                       std::nullopt :
                       std::optional<efftype_id>( efftype_id( value.to_id ) );
    effect_migrations[ migration.id_old ] = migration;
}

void cata::lua_platform::detail::erase_platform_effect_migration(
    const platform_migration_data &value )
{
    effect_migrations.erase( efftype_id( value.from_id ) );
}

std::vector<std::pair<std::string, std::string>>
        cata::lua_platform::detail::effect_migration_snapshot()
{
    std::vector<std::pair<std::string, std::string>> result;
    result.reserve( effect_migrations.size() );
    for( const auto &[from_id, migration] : effect_migrations ) {
        result.emplace_back(
            from_id.str(),
            migration.id_new.has_value() ? migration.id_new.value().str() : std::string()
        );
    }
    return result;
}

void effect_migration::reset()
{
    effect_migrations.clear();
}

void effect_migration::check()
{
    for( const auto &[from_id, pm] : effect_migrations ) {
        if( pm.id_new.has_value() && !pm.id_new.value().is_valid() ) {
            debugmsg( "effect migration specifies invalid id '%s'", pm.id_new.value().str() );
            continue;
        }
    }
}

const effect_migration *effect_migration::find_migration( const efftype_id &original )
{
    const auto migration_it = effect_migrations.find( original );
    if( migration_it == effect_migrations.cend() ) {
        return nullptr;
    }
    return &migration_it->second;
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
