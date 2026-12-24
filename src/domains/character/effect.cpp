#include "domains/character/effect.h"

#include "domains/systems/calendar.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <map>
#include <optional>
#include <unordered_set>

#include "domains/character/bodypart.h"
#include "domains/systems/cata_assert.h"
#include "domains/systems/color.h"
#include "domains/systems/debug.h"
#include "domains/character/effect_source.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/items/flag.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/generic_factory.h"
#include "domains/game/init.h"
#include "sim/scripting/domain_content_registries.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/systems/mod_manager.h"
#include "domains/systems/mod_tracker.h"
#include "domains/systems/options.h"
#include "domains/systems/rng.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
enum class cata_variant_type : int;


static const efftype_id effect_beartrap( "beartrap" );
static const efftype_id effect_crushed( "crushed" );
static const efftype_id effect_downed( "downed" );
static const efftype_id effect_grabbed( "grabbed" );
static const efftype_id effect_heavysnare( "heavysnare" );
static const efftype_id effect_in_pit( "in_pit" );
static const efftype_id effect_lightsnare( "lightsnare" );
static const efftype_id effect_martial_grapple( "martial_grapple" );
static const efftype_id effect_tied( "tied" );
static const efftype_id effect_webbed( "webbed" );
static const efftype_id effect_worked_on( "worked_on" );

std::array<double, static_cast<size_t>( mod_type::MAX )> default_modifier_values = { 0, 0 };

struct ccb::domains::registries::effect_migration_catalog_state {
    std::map<efftype_id, effect_migration> migrations;
};

namespace
{
std::map<efftype_id, effect_type> effect_types;

std::map<efftype_id, effect_migration> &effect_migrations()
{
    return DynamicDataLoader::get_instance()
           .domain_state<ccb::domains::registries::effect_migration_catalog_state>().migrations;
}
} // namespace

const effect_type *ccb::domains::registries::effect_type_registry_find(
    const std::string &id )
{
    const auto found = effect_types.find( efftype_id( id ) );
    return found == effect_types.end() ? nullptr : &found->second;
}

void ccb::domains::registries::effect_type_registry_set( const effect_type &value )
{
    effect_types[value.id] = value;
}

void ccb::domains::registries::effect_type_registry_erase( const std::string &id )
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

    const auto extract_periodic = [&]( const char *effect_name, const std::string & prefix,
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
    }
} ) {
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
        }
    };
    for( const periodic_spec &spec : periodic_specs ) {
        extract_periodic( spec.name, spec.prefix, spec.has_min_val, spec.has_max_val );
    }

    for( const auto &[name, prefix] : std::array<std::pair<const char *, std::string>, 2> {{
        { "COUGH", "cough" }, { "VOMIT", "vomit" }
    }
} ) {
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

void effect_migration::load( const JsonObject &jo )
{
    effect_migration migration;
    mandatory( jo, false, "from", migration.id_old );
    optional( jo, false, "to", migration.id_new );
    effect_migrations()[ migration.id_old ] = migration;
}

void ccb::domains::registries::insert_platform_effect_migration(
    const PlatformMigrationData &value )
{
    effect_migration migration;
    migration.id_old = efftype_id( value.from_id );
    migration.id_new = value.to_id.empty() ?
                       std::nullopt :
                       std::optional<efftype_id>( efftype_id( value.to_id ) );
    effect_migrations()[ migration.id_old ] = migration;
}

void ccb::domains::registries::erase_platform_effect_migration(
    const PlatformMigrationData &value )
{
    if( auto *state = DynamicDataLoader::get_instance()
                      .find_domain_state<ccb::domains::registries::effect_migration_catalog_state>() ) {
        state->migrations.erase( efftype_id( value.from_id ) );
    }
}

std::vector<std::pair<std::string, std::string>>
        ccb::domains::registries::effect_migration_snapshot()
{
    std::vector<std::pair<std::string, std::string>> result;
    const auto *state = DynamicDataLoader::get_instance()
                        .find_domain_state<ccb::domains::registries::effect_migration_catalog_state>();
    if( state == nullptr ) {
        return result;
    }
    result.reserve( state->migrations.size() );
    for( const auto &[from_id, migration] : state->migrations ) {
        result.emplace_back(
            from_id.str(),
            migration.id_new.has_value() ? migration.id_new.value().str() : std::string()
        );
    }
    return result;
}

void effect_migration::reset()
{
    if( auto *state = DynamicDataLoader::get_instance()
                      .find_domain_state<ccb::domains::registries::effect_migration_catalog_state>() ) {
        state->migrations.clear();
    }
}

void effect_migration::check()
{
    const auto *state = DynamicDataLoader::get_instance()
                        .find_domain_state<ccb::domains::registries::effect_migration_catalog_state>();
    if( state == nullptr ) {
        return;
    }
    for( const auto &[from_id, pm] : state->migrations ) {
        if( pm.id_new.has_value() && !pm.id_new.value().is_valid() ) {
            debugmsg( "effect migration specifies invalid id '%s'", pm.id_new.value().str() );
            continue;
        }
    }
}

const effect_migration *effect_migration::find_migration( const efftype_id &original )
{
    const auto *state = DynamicDataLoader::get_instance()
                        .find_domain_state<ccb::domains::registries::effect_migration_catalog_state>();
    if( state == nullptr ) {
        return nullptr;
    }
    const auto migration_it = state->migrations.find( original );
    if( migration_it == state->migrations.cend() ) {
        return nullptr;
    }
    return &migration_it->second;
}
