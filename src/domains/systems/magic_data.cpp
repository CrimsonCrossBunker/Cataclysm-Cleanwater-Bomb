#include "domains/systems/magic.h"
#include "domains/systems/systems_internal.h"


#include "domains/character/body_part_set.h"
#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/enum_bitset.h"
#include "domains/systems/magic_type.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <set>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/systems/catacharset.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/dialogue/condition.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/enum_conversions.h"
#include "domains/systems/enums.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "domains/systems/flexbuffer_json.h"
#include "domains/systems/game_constants.h"
#include "domains/systems/generic_factory.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/systems/json.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_content_registries.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_iterator.h"
#include "domains/systems/math_parser_jmath.h"
#include "domains/systems/messages.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_attack.h"
#include "domains/character/pimpl.h"
#include "domains/map/point.h"
#include "domains/combat/projectile.h"
#include "domains/combat/ranged.h"
#include "domains/crafting/requirements.h"
#include "domains/systems/rng.h"
#include "domains/systems/sounds.h"
#include "domains/systems/spell_impact.h"
#include "domains/systems/string_formatter.h"
#include "domains/dialogue/talker.h"
#include "domains/crafting/temp_crafting_inventory.h"
#include "domains/systems/text.h"
#include "domains/systems/text_snippets.h"
#include "domains/systems/translations.h"
#include "domains/systems/units.h"
#include "domains/character/vitamin.h"
#include "domains/vehicles/vpart_position.h"
#include "sim/world/world_runtime.h"

struct species_type;

static const skill_id skill_spellcraft( "spellcraft" );
static const trait_id trait_NONE( "NONE" );

namespace ccb::internal::magic_split
{
std::string target_to_string( spell_target data )
{
    switch( data ) {
        case spell_target::ally:
            return pgettext( "Valid spell target", "ally" );
        case spell_target::hostile:
            return pgettext( "Valid spell target", "hostile" );
        case spell_target::self:
            return pgettext( "Valid spell target", "self" );
        case spell_target::ground:
            return pgettext( "Valid spell target", "ground" );
        case spell_target::none:
            return pgettext( "Valid spell target", "none" );
        case spell_target::item:
            return pgettext( "Valid spell target", "item" );
        case spell_target::field:
            return pgettext( "Valid spell target", "field" );
        case spell_target::vehicle:
            return pgettext( "Valid spell target", "vehicle" );
        case spell_target::num_spell_targets:
            break;
    }
    debugmsg( "Invalid valid_target" );
    return "THIS IS A BUG";
}

std::string moves_to_string( const int moves )
{
    if( moves < to_moves<int>( 2_seconds ) ) {
        return string_format( n_gettext( "%d move", "%d moves", moves ), moves );
    } else {
        return to_string( nullptr, time_duration::from_moves( moves ) );
    }
}
} // namespace ccb::internal::magic_split

namespace io
{
// *INDENT-OFF*
template<>
std::string enum_to_string<spell_target>( spell_target data )
{
    switch( data ) {
        case spell_target::ally: return "ally";
        case spell_target::hostile: return "hostile";
        case spell_target::self: return "self";
        case spell_target::ground: return "ground";
        case spell_target::none: return "none";
        case spell_target::item: return "item";
        case spell_target::field: return "field";
        case spell_target::vehicle: return "vehicle";
        case spell_target::num_spell_targets: break;
    }
    cata_fatal( "Invalid valid_target" );
}
template<>
std::string enum_to_string<spell_shape>( spell_shape data )
{
    switch( data ) {
        case spell_shape::blast: return "blast";
        case spell_shape::cone: return "cone";
        case spell_shape::line: return "line";
        case spell_shape::num_shapes: break;
    }
    cata_fatal( "Invalid spell_shape" );
}
template<>
std::string enum_to_string<spell_flag>( spell_flag data )
{
    switch( data ) {
        case spell_flag::PERMANENT: return "PERMANENT";
        case spell_flag::PERMANENT_ALL_LEVELS: return "PERMANENT_ALL_LEVELS";
        case spell_flag::PERCENTAGE_DAMAGE: return "PERCENTAGE_DAMAGE";
        case spell_flag::SPLIT_DAMAGE: return "SPLIT_DAMAGE";
        case spell_flag::IGNORE_WALLS: return "IGNORE_WALLS";
        case spell_flag::NO_PROJECTILE: return "NO_PROJECTILE";
        case spell_flag::HOSTILE_SUMMON: return "HOSTILE_SUMMON";
        case spell_flag::HOSTILE_50: return "HOSTILE_50";
        case spell_flag::FRIENDLY_POLY: return "FRIENDLY_POLY";
        case spell_flag::POLYMORPH_GROUP: return "POLYMORPH_GROUP";
        case spell_flag::SILENT: return "SILENT";
        case spell_flag::NO_EXPLOSION_SFX: return "NO_EXPLOSION_SFX";
        case spell_flag::LOUD: return "LOUD";
        case spell_flag::VERBAL: return "VERBAL";
        case spell_flag::SOMATIC: return "SOMATIC";
        case spell_flag::NO_HANDS: return "NO_HANDS";
        case spell_flag::NO_LEGS: return "NO_LEGS";
        case spell_flag::UNSAFE_TELEPORT: return "UNSAFE_TELEPORT";
        case spell_flag::TARGET_TELEPORT: return "TARGET_TELEPORT";
        case spell_flag::SWAP_POS: return "SWAP_POS";
        case spell_flag::CONCENTRATE: return "CONCENTRATE";
        case spell_flag::TOUCH_REQUIRED: return "TOUCH_REQUIRED";
        case spell_flag::RANDOM_AOE: return "RANDOM_AOE";
        case spell_flag::RANDOM_DAMAGE: return "RANDOM_DAMAGE";
        case spell_flag::RANDOM_DURATION: return "RANDOM_DURATION";
        case spell_flag::RANDOM_TARGET: return "RANDOM_TARGET";
        case spell_flag::RANDOM_CRITTER: return "RANDOM_CRITTER";
        case spell_flag::MUTATE_TRAIT: return "MUTATE_TRAIT";
        case spell_flag::PAIN_NORESIST: return "PAIN_NORESIST";
        case spell_flag::SPAWN_GROUP: return "SPAWN_GROUP";
        case spell_flag::IGNITE_FLAMMABLE: return "IGNITE_FLAMMABLE";
        case spell_flag::NO_FAIL: return "NO_FAIL";
        case spell_flag::HIDDEN_SPELL: return "HIDDEN_SPELL";
        case spell_flag::WONDER: return "WONDER";
        case spell_flag::EXTRA_EFFECTS_FIRST: return "EXTRA_EFFECTS_FIRST";
        case spell_flag::MUST_HAVE_CLASS_TO_LEARN: return "MUST_HAVE_CLASS_TO_LEARN";
        case spell_flag::SPAWN_WITH_DEATH_DROPS: return "SPAWN_WITH_DEATH_DROPS";
        case spell_flag::NO_CORPSE_QUIET: return "NO_CORPSE_QUIET";
        case spell_flag::NON_MAGICAL: return "NON_MAGICAL";
        case spell_flag::PSIONIC: return "PSIONIC";
        case spell_flag::RECHARM: return "RECHARM";
        case spell_flag::CHARM_PET: return "CHARM_PET";
        case spell_flag::EVOCATION_SPELL: return "EVOCATION_SPELL";
        case spell_flag::CHANNELING_SPELL: return "CHANNELING_SPELL";
        case spell_flag::CONJURATION_SPELL: return "CONJURATION_SPELL";
        case spell_flag::ENHANCEMENT_SPELL: return "ENHANCEMENT_SPELL";
        case spell_flag::ENERVATION_SPELL: return "ENERVATION_SPELL";
        case spell_flag::CONVEYANCE_SPELL: return "CONVEYANCE_SPELL";
        case spell_flag::RESTORATION_SPELL: return "RESTORATION_SPELL";
        case spell_flag::TRANSFORMATION_SPELL: return "TRANSFORMATION_SPELL";
        case spell_flag::LAST: break;
    }
    cata_fatal( "Invalid spell_flag" );
}
template<>
std::string enum_to_string<magic_energy_type>( magic_energy_type data )
{
    switch( data ) {
    case magic_energy_type::bionic: return "BIONIC";
    case magic_energy_type::hp: return "HP";
    case magic_energy_type::mana: return "MANA";
    case magic_energy_type::none: return "NONE";
    case magic_energy_type::stamina: return "STAMINA";
    case magic_energy_type::vitamin: return "VITAMIN";
    case magic_energy_type::last: break;
    }
    cata_fatal( "Invalid magic_energy_type" );
}
// *INDENT-ON*

} // namespace io

const std::optional<int> fake_spell::max_level_default = std::nullopt;
const int fake_spell::level_default = 0;
const bool fake_spell::self_default = false;
const int fake_spell::trigger_once_in_default = 1;

const skill_id spell_type::skill_default = skill_spellcraft;
// empty string
const requirement_id spell_type::spell_components_default;
const translation spell_type::message_default = to_translation( "You cast %s!" );
const translation spell_type::sound_description_default = to_translation( "an explosion." );
const sounds::sound_t spell_type::sound_type_default = sounds::sound_t::combat;
const bool spell_type::sound_ambient_default = false;
// empty string
const std::string spell_type::sound_id_default;
const std::string spell_type::sound_variant_default = "default";
// empty string
const std::string spell_type::effect_str_default;
const std::optional<field_type_id> spell_type::field_default = std::nullopt;
const int spell_type::field_chance_default = 1;
const int spell_type::min_field_intensity_default = 0;
const int spell_type::max_field_intensity_default = 0;
const float spell_type::field_intensity_increment_default = 0.0f;
const float spell_type::field_intensity_variance_default = 0.0f;
const int spell_type::min_accuracy_default = 20;
const float spell_type::accuracy_increment_default = 0.0f;
const int spell_type::max_accuracy_default = 20;
const int spell_type::min_damage_default = 0;
const float spell_type::damage_increment_default = 0.0f;
const int spell_type::max_damage_default = 0;
const int spell_type::min_range_default = 0;
const float spell_type::range_increment_default = 0.0f;
const int spell_type::max_range_default = 0;
const int spell_type::min_aoe_default = 0;
const float spell_type::aoe_increment_default = 0.0f;
const int spell_type::max_aoe_default = 0;
const int spell_type::min_dot_default = 0;
const float spell_type::dot_increment_default = 0.0f;
const int spell_type::max_dot_default = 0;
const int spell_type::min_duration_default = 0;
const int spell_type::duration_increment_default = 0;
const int spell_type::max_duration_default = 0;
const int spell_type::min_pierce_default = 0;
const float spell_type::pierce_increment_default = 0.0f;
const int spell_type::max_pierce_default = 0;
const float spell_type::min_bash_scaling_default = 0.0f;
const float spell_type::max_bash_scaling_default = 0.0f;
const float spell_type::bash_scaling_increment_default = 0.0f;
const int spell_type::base_energy_cost_default = 0;
const float spell_type::energy_increment_default = 0.0f;
const trait_id spell_type::spell_class_default = trait_NONE;
const magic_energy_type spell_type::energy_source_default = magic_energy_type::none;
const damage_type_id spell_type::dmg_type_default = damage_type_id::NULL_ID();
const int spell_type::multiple_projectiles_default = 0;
const int spell_type::difficulty_default = 0;
const int spell_type::max_level_default = 0;
const int spell_type::base_casting_time_default = 0;
const float spell_type::casting_time_increment_default = 0.0f;

namespace
{
generic_factory<spell_type> spell_factory( "spell" );
} // namespace

generic_factory<spell_type> &ccb::domains::registries::spell_registry()
{
    return spell_factory;
}

template<>
const spell_type &string_id<spell_type>::obj() const
{
    return spell_factory.obj( *this );
}

template<>
bool string_id<spell_type>::is_valid() const
{
    return spell_factory.is_valid( *this );
}

std::pair<int, int> spell_type::damage_at_max_level() const
{
    Character guy;
    const_dialogue d( get_const_talker_for( guy ), nullptr );

    spell cur_spell( id );
    cur_spell.gain_levels( guy, 84 ); // 84 is just max possible spell level

    const int min = std::min( static_cast<float>( cur_spell.min_leveled_damage( guy ) ),
                              static_cast<float>( max_damage.evaluate( d ) ) ) * cur_spell.get_eoc_damage_multiplier();

    const int max = std::max( static_cast<float>( cur_spell.min_leveled_damage( guy ) ),
                              static_cast<float>( max_damage.evaluate( d ) ) ) * cur_spell.get_eoc_damage_multiplier();

    return std::make_pair( min, max );
}

std::pair<float, float> spell_type::calculate_damage_increment() const
{
    Character min_guy;
    const_dialogue min_d( get_const_talker_for( min_guy ), nullptr );

    Character max_guy;
    const_dialogue max_d( get_const_talker_for( max_guy ), nullptr );

    spell spell_0( id );
    spell spell_1( id );
    spell_1.gain_level( max_guy );

    const float spell_0_leveled = min_damage.evaluate( min_d ) +
                                  spell_0.get_effective_level( nullptr ) *
                                  damage_increment.evaluate( min_d );
    const float spell_1_leveled = min_damage.evaluate( max_d ) +
                                  spell_1.get_effective_level( nullptr ) *
                                  damage_increment.evaluate( max_d );

    const float min_0 = std::min( static_cast<float>( spell_0_leveled ),
                                  static_cast<float>( max_damage.evaluate( min_d ) ) ) * spell_0.get_eoc_damage_multiplier();
    const float min_1 = std::min( static_cast<float>( spell_1_leveled ),
                                  static_cast<float>( max_damage.evaluate( max_d ) ) ) * spell_1.get_eoc_damage_multiplier();

    const float max_0 = std::max( static_cast<float>( spell_0_leveled ),
                                  static_cast<float>( max_damage.evaluate( min_d ) ) ) * spell_0.get_eoc_damage_multiplier();
    const float max_1 = std::max( static_cast<float>( spell_1_leveled ),
                                  static_cast<float>( max_damage.evaluate( max_d ) ) ) * spell_1.get_eoc_damage_multiplier();

    return std::make_pair( min_1 - min_0, max_1 - max_0 );
}

static std::map<spell_id, std::string> pending_spell_fields;

void spell_type::load_spell( const JsonObject &jo, const std::string &src )
{
    spell_factory.load( jo, src );
}

void spell_type::finalize_all()
{
    for( const auto &[sid, field_input] : pending_spell_fields ) {
        if( sid.is_valid() && !sid.obj().field.has_value() ) {
            const_cast<spell_type &>( sid.obj() ).field = field_type_id( field_input );
        }
    }
    pending_spell_fields.clear();
    spell_factory.finalize();
}


namespace
{

void load_spell_effect_and_conditions( spell_type &sp, const JsonObject &jo, std::string_view src
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
                                       , const JsonObject &callbacks
#endif
                                     )
{
    sp.src_mod = mod_id( src );
    bool load_native_effect = !sp.was_loaded || jo.has_member( "effect" );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    if( const auto marker = jo.get_member_opt( "//ccb_lua_spell" ); marker &&
        marker->has_source_file() ) {
        marker->throw_error( "spell callbacks are reserved for ordered Lua definitions" );
    }
    if( callbacks.has_string( "impact" ) ) {
        load_native_effect = false;
        sp.effect_name = "lua";
        sp.effect = [owner = std::string( src ), handler = callbacks.get_string( "impact" )](
        const spell & cast_spell, Creature & caster, const tripoint_bub_ms & target ) {
            ccb::sim::scripting::domain_script_port( caster.world() ).invoke_spell_impact_handler(
                owner, handler, cast_spell, caster, ccb::sim::scripting::to_domain_point3( target ) );
        };
    }
#endif
    if( load_native_effect ) {
        mandatory( jo, sp.was_loaded, "effect", sp.effect_name );
        const auto found_effect = spell_effect::effect_map.find( sp.effect_name );
        if( found_effect == spell_effect::effect_map.cend() ) {
            sp.effect = spell_effect::none;
            debugmsg( "ERROR: spell %s has invalid effect %s", sp.id.c_str(), sp.effect_name );
        } else {
            sp.effect = found_effect->second;
        }
    }
    mandatory( jo, sp.was_loaded, "shape", sp.spell_area );
    sp.spell_area_function = spell_effect::shape_map.at( sp.spell_area );

    const auto targeted_monster_ids_reader = string_id_reader<::mtype> {};
    optional( jo, sp.was_loaded, "targeted_monster_ids", sp.targeted_monster_ids,
              targeted_monster_ids_reader );

    const auto targeted_monster_species_reader = string_id_reader<::species_type> {};
    optional( jo, sp.was_loaded, "targeted_monster_species", sp.targeted_species_ids,
              targeted_monster_species_reader );

    const auto ignored_monster_species_reader = string_id_reader<::species_type> {};
    optional( jo, sp.was_loaded, "ignored_monster_species", sp.ignored_species_ids,
              ignored_monster_species_reader );

    const auto trigger_reader = enum_flags_reader<spell_target> { "valid_targets" };
    mandatory( jo, sp.was_loaded, "valid_targets", sp.valid_targets, trigger_reader );

    if( jo.has_member( "caster_condition" ) ) {
        read_condition( jo, "caster_condition", sp.caster_condition, false );
        sp.has_caster_condition = true;
    }
    optional( jo, sp.was_loaded, "caster_condition_fail_message", sp.caster_condition_fail_message_ );

    if( jo.has_member( "target_condition" ) ) {
        read_condition( jo, "target_condition", sp.target_condition, false );
        sp.has_target_condition = true;
    }
    optional( jo, sp.was_loaded, "target_condition_fail_message", sp.target_condition_fail_message_ );

#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const auto bind_condition = [&]( const char *phase, auto & condition, bool & present ) {
        if( callbacks.has_string( phase ) ) {
            condition = [owner = std::string( src ), spell_name = sp.id.str(), phase,
                         handler = callbacks.get_string( phase )]( const const_dialogue & d ) {
                return ccb::sim::scripting::domain_script_port( d.world() ).invoke_spell_condition_handler(
                           owner, spell_name, phase, handler, d ).value_or( false );
            };
            present = true;
        }
    };
    bind_condition( "caster", sp.caster_condition, sp.has_caster_condition );
    bind_condition( "target", sp.target_condition, sp.has_target_condition );
#endif
}

void load_spell_flags_and_field( spell_type &sp, const JsonObject &jo )
{
    optional( jo, sp.was_loaded, "extra_effects", sp.additional_spells );
    optional( jo, sp.was_loaded, "affected_body_parts", sp.affected_bps );

    if( jo.has_array( "flags" ) ) {
        for( auto &flag : jo.get_string_array( "flags" ) ) {
            // Save all provided flags as strings in spell_type.flags
            // If the flag is listed as a possible enum of type spell_flag, we also save it to spell_type.spell_tags
            sp.flags.insert( flag );
            std::optional<spell_flag> f = io::string_to_enum_optional<spell_flag>( flag );
            if( f.has_value() ) {
                sp.spell_tags.set( f.value() );
            }
        }
    } else if( jo.has_string( "flags" ) ) {
        const std::string flag = jo.get_string( "flags" );
        sp.flags.insert( flag );
        std::optional<spell_flag> f = io::string_to_enum_optional<spell_flag>( flag );
        if( f.has_value() ) {
            sp.spell_tags.set( f.value() );
        }
    }

    optional( jo, sp.was_loaded, "explosion_light", sp.explosion_light, explosion_light_str_id() );

    std::string field_input;
    // Because the field this is loading into is not part of this type,
    // the default value will not be supplied when using copy-from if we pass was_loaded
    // So just pass false instead
    optional( jo, false, "field_id", field_input, "none" );
    if( field_input != "none" ) {
        if( field_type_str_id( field_input ).is_valid() ) {
            sp.field = field_type_id( field_input );
            pending_spell_fields.erase( sp.id );
        } else {
            pending_spell_fields[sp.id] = field_input;
        }
    } else if( jo.has_member( "field_id" ) ) {
        sp.field.reset();
        pending_spell_fields.erase( sp.id );
    } else if( sp.was_loaded && jo.has_string( "copy-from" ) ) {
        const auto parent_it = pending_spell_fields.find( spell_id( jo.get_string( "copy-from" ) ) );
        if( parent_it != pending_spell_fields.end() ) {
            pending_spell_fields[sp.id] = parent_it->second;
        }
    }
}

void load_spell_channel_and_learn( spell_type &sp, const JsonObject &jo )
{
    if( jo.has_object( "channel_data" ) ) {
        const JsonObject jo_channel_data = jo.get_object( "channel_data" );
        mandatory( jo_channel_data, sp.was_loaded, "max_channel_turns", sp.channelling_turns );
        optional( jo_channel_data, sp.was_loaded, "channel_uses_energy", sp.channel_uses_energy, false );
        mandatory( jo_channel_data, sp.was_loaded, "channel_spell", sp.channel_spell );
        mandatory( jo_channel_data, sp.was_loaded, "channel_end_spell", sp.channel_end_spell );
        optional( jo_channel_data, sp.was_loaded, "channel_interrupt_spell", sp.channel_interrupt_spell,
                  "" );
    }

    for( const JsonMember member : jo.get_object( "learn_spells" ) ) {
        sp.learn_spells.insert( std::pair<std::string, int>( member.name(), member.get_int() ) );
    }
}

} // namespace

void spell_type::load( const JsonObject &jo, std::string_view src )
{
    mandatory( jo, was_loaded, "name", name );
    mandatory( jo, was_loaded, "description", description );
    optional( jo, was_loaded, "skill", skill, skill_default );
    optional( jo, was_loaded, "teachable", teachable, true );
    optional( jo, was_loaded, "components", spell_components, spell_components_default );
    optional( jo, was_loaded, "message", message, message_default );
    optional( jo, was_loaded, "sound_description", sound_description, sound_description_default );
    optional( jo, was_loaded, "sound_type", sound_type, sound_type_default );
    optional( jo, was_loaded, "sound_ambient", sound_ambient, sound_ambient_default );
    optional( jo, was_loaded, "sound_id", sound_id, sound_id_default );
    optional( jo, was_loaded, "sound_variant", sound_variant, sound_variant_default );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
    const JsonObject callbacks = jo.get_object( "//ccb_lua_spell" );
    load_spell_effect_and_conditions( *this, jo, src, callbacks );
    const JsonObject stat_handlers = callbacks.get_object( "stats" );
#else
    load_spell_effect_and_conditions( *this, jo, src );
#endif
    const auto load_stat = [&]( const char *stat_name, dbl_or_var & stat, const auto & default_value ) {
        optional( jo, was_loaded, stat_name, stat, default_value );
#if defined(CATA_ENABLE_LUA_PLATFORM) && CATA_ENABLE_LUA_PLATFORM
        if( stat_handlers.has_string( stat_name ) ) {
            const double fallback = jo.get_float( stat_name );
            stat.min.val = runtime_dbl_provider{
                [owner = std::string( src ), spell_name = id.str(), stat_name,
                 handler = stat_handlers.get_string( stat_name ), fallback]( const const_dialogue & d )
                {
                    return ccb::sim::scripting::domain_script_port( d.world() ).invoke_spell_stat_handler(
                               owner, spell_name, stat_name, handler, d ).value_or( fallback );
                }
            };
        }
#endif
    };

    optional( jo, was_loaded, "effect_str", effect_str, effect_str_default );
    load_spell_flags_and_field( *this, jo );

    load_stat( "field_chance", field_chance, field_chance_default );
    load_stat( "min_field_intensity", min_field_intensity, min_field_intensity_default );
    load_stat( "max_field_intensity", max_field_intensity, max_field_intensity_default );
    load_stat( "field_intensity_increment", field_intensity_increment,
               field_intensity_increment_default );
    load_stat( "field_intensity_variance", field_intensity_variance, field_intensity_variance_default );
    load_stat( "min_accuracy", min_accuracy, min_accuracy_default );
    load_stat( "accuracy_increment", accuracy_increment, accuracy_increment_default );
    load_stat( "max_accuracy", max_accuracy, max_accuracy_default );
    load_stat( "min_damage", min_damage, min_damage_default );
    load_stat( "damage_increment", damage_increment, damage_increment_default );
    load_stat( "max_damage", max_damage, max_damage_default );
    load_stat( "min_range", min_range, min_range_default );
    load_stat( "range_increment", range_increment, range_increment_default );
    load_stat( "max_range", max_range, max_range_default );
    load_stat( "min_aoe", min_aoe, min_aoe_default );
    load_stat( "aoe_increment", aoe_increment, aoe_increment_default );
    load_stat( "max_aoe", max_aoe, max_aoe_default );
    load_stat( "min_dot", min_dot, min_dot_default );
    load_stat( "dot_increment", dot_increment, dot_increment_default );
    load_stat( "max_dot", max_dot, max_dot_default );
    load_stat( "min_duration", min_duration, min_duration_default );
    load_stat( "duration_increment", duration_increment, duration_increment_default );
    load_stat( "max_duration", max_duration, max_duration_default );
    load_stat( "min_pierce", min_pierce, min_pierce_default );
    load_stat( "pierce_increment", pierce_increment, pierce_increment_default );
    load_stat( "max_pierce", max_pierce, max_pierce_default );
    load_stat( "min_bash_scaling", min_bash_scaling, min_bash_scaling_default );
    load_stat( "bash_scaling_increment", bash_scaling_increment, bash_scaling_increment_default );
    load_stat( "max_bash_scaling", max_bash_scaling, max_bash_scaling_default );
    load_stat( "base_energy_cost", base_energy_cost, base_energy_cost_default );
    load_stat( "final_energy_cost", final_energy_cost, base_energy_cost );
    load_stat( "energy_increment", energy_increment, energy_increment_default );

    optional( jo, was_loaded, "spell_class", spell_class, spell_class_default );
    if( jo.has_string( "energy_source" ) ) {
        mandatory( jo, was_loaded, "energy_source", energy_source );
    } else if( jo.has_object( "energy_source" ) ) {
        const JsonObject jo_energy = jo.get_object( "energy_source" );
        mandatory( jo_energy, was_loaded, "type", energy_source );
        optional( jo_energy, was_loaded, "vitamin", vitamin_energy_source_ );
        optional( jo_energy, was_loaded, "color", energy_color_, nc_color_reader{}, c_cyan );
    }

    optional( jo, was_loaded, "damage_type", dmg_type, dmg_type_default );
    optional( jo, was_loaded, "get_level_formula_id", get_level_formula_id );
    optional( jo, was_loaded, "exp_for_level_formula_id", exp_for_level_formula_id );
    optional( jo, was_loaded, "magic_type", magic_type );
    optional( jo, was_loaded, "max_book_level", max_book_level );
    if( ( get_level_formula_id.has_value() && !exp_for_level_formula_id.has_value() ) ||
        ( !get_level_formula_id.has_value() && exp_for_level_formula_id.has_value() ) ) {
        debugmsg( "spell id:%s has a get_level_formula_id or exp_for_level_formula_id but not the other!  This breaks the calculations for xp/level!",
                  id.c_str() );
    }
    load_stat( "difficulty", difficulty, difficulty_default );
    load_stat( "multiple_projectiles", multiple_projectiles, multiple_projectiles_default );
    load_stat( "max_level", max_level, max_level_default );
    load_stat( "base_casting_time", base_casting_time, base_casting_time_default );
    load_stat( "final_casting_time", final_casting_time, base_casting_time );
    load_stat( "max_damage", max_damage, max_damage_default );
    load_stat( "casting_time_increment", casting_time_increment, casting_time_increment_default );

    load_spell_channel_and_learn( *this, jo );
}

static bool spell_infinite_loop_check( std::set<spell_id> spell_effects, const spell_id &sp )
{
    if( spell_effects.count( sp ) ) {
        return true;
    }
    spell_effects.emplace( sp );

    std::set<spell_id> unique_spell_list;
    for( const fake_spell &fake_sp : sp->additional_spells ) {
        unique_spell_list.emplace( fake_sp.id );
    }

    for( const spell_id &other_sp : unique_spell_list ) {
        if( spell_infinite_loop_check( spell_effects, other_sp ) ) {
            return true;
        }
    }
    return false;
}

void spell_type::check_consistency()
{
    for( const spell_type &sp_t : get_all() ) {
        if( sp_t.effect_name == "summon_vehicle" ) {
            if( !sp_t.effect_str.empty() && !vproto_id( sp_t.effect_str ).is_valid() ) {
                debugmsg( "ERROR %s specifies a vehicle to summon, but vehicle %s is not valid", sp_t.id.c_str(),
                          sp_t.effect_str );
            }
        }
        std::set<spell_id> spell_effect_list;
        if( spell_infinite_loop_check( spell_effect_list, sp_t.id ) ) {
            debugmsg( "ERROR: %s has infinite loop in extra_effects", sp_t.id.c_str() );
        }
        if( sp_t.spell_tags[spell_flag::WONDER] && sp_t.additional_spells.empty() ) {
            debugmsg( "ERROR: %s has WONDER flag but no spells to choose from!", sp_t.id.c_str() );
        }
        if( sp_t.get_energy_source() == magic_energy_type::vitamin &&
            sp_t.vitamin_energy_source() == vitamin_id::NULL_ID() ) {
            debugmsg( R"(spell %s uses energy_source "VITAMIN", but doesn't specify the "vitamin" id)",
                      sp_t.id.c_str() );
        }
        if( sp_t.get_energy_source() != magic_energy_type::vitamin &&
            sp_t.vitamin_energy_source() != vitamin_id::NULL_ID() ) {
            debugmsg( R"(spell %s specifies "vitamin" field, but doesn't use the vitamin energy source)",
                      sp_t.id.c_str() );
        }

        if( !sp_t.spell_class.is_valid() && sp_t.spell_class.str() != "NONE" ) {
            debugmsg( R"(ERROR: %s has invalid spell class "%s"!)", sp_t.id.c_str(), sp_t.spell_class.c_str() );
        }

        if( !sp_t.targeted_monster_ids.empty() ) {
            for( const auto &targeted_monster : sp_t.targeted_monster_ids ) {
                if( !targeted_monster.is_valid() ) {
                    debugmsg( R"(ERROR: %s target monster with invalid id "%s"!)", sp_t.id.c_str(),
                              targeted_monster.str() );
                }
            }
        }

        if( sp_t.spell_tags[spell_flag::TOUCH_REQUIRED] && sp_t.spell_tags[spell_flag::NO_HANDS] ) {
            debugmsg( "ERROR: %s has both TOUCH_REQUIRED and NO_HANDS flags!", sp_t.id.c_str() );
        }

        if( !sp_t.targeted_species_ids.empty() ) {
            for( const auto &targeted_species : sp_t.targeted_species_ids ) {
                if( !targeted_species.is_valid() ) {
                    debugmsg( R"(ERROR: %s target species with invalid id "%s"!)", sp_t.id.c_str(),
                              targeted_species.str() );
                }
            }
        }

        if( ( sp_t.effect_name == "summon" || sp_t.effect_name == "spawn_item" ||
              sp_t.effect_name == "summon_monster" ) &&
            !sp_t.spell_tags[spell_flag::PERMANENT] &&
            !sp_t.spell_tags[spell_flag::PERMANENT_ALL_LEVELS] &&
            sp_t.max_duration.is_constant() && sp_t.max_duration.constant() == 0 &&
            sp_t.min_duration.is_constant() && sp_t.min_duration.constant() == 0 ) {
            debugmsg( "spell %s uses effect \"%s\" but has zero duration without PERMANENT flag",
                      sp_t.id.c_str(), sp_t.effect_name );
        }

        if( sp_t.exp_for_level_formula_id.has_value() &&
            sp_t.exp_for_level_formula_id.value()->num_params != 1 ) {
            debugmsg( "ERROR: %s exp_for_level_formula_id has params that != 1!", sp_t.id.c_str() );
        }
        if( sp_t.get_level_formula_id.has_value() && sp_t.get_level_formula_id.value()->num_params != 1 ) {
            debugmsg( "ERROR: %s get_level_formula_id has params that != 1!", sp_t.id.c_str() );
        }
    }
}

const std::vector<spell_type> &spell_type::get_all()
{
    return spell_factory.get_all();
}

void spell_type::reset_all()
{
    pending_spell_fields.clear();
    spell_factory.reset();
}

bool spell_type::is_valid() const
{
    return spell_factory.is_valid( this->id );
}

void spell_type::set_platform_energy_source(
    const std::optional<magic_energy_type> source, const std::optional<vitamin_id> vitamin,
    const std::optional<nc_color> color )
{
    energy_source = source;
    vitamin_energy_source_ = vitamin;
    energy_color_ = color;
}

void spell_type::set_platform_progression(
    const std::optional<jmath_func_id> get_level,
    const std::optional<jmath_func_id> exp_for_level,
    const std::optional<int> maximum_book_level )
{
    get_level_formula_id = get_level;
    exp_for_level_formula_id = exp_for_level;
    max_book_level = maximum_book_level;
}

