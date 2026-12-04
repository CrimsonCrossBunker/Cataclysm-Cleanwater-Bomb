#include "magic.h"
#include "domains/systems/systems_internal.h"


#include <body_part_set.h>
#include <coordinates.h>
#include <dialogue_helpers.h>
#include <enum_bitset.h>
#include <magic_type.h>
#include <translation.h>
#include <type_id.h>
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

#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character_id.h"
#include "color.h"
#include "condition.h"
#include "creature.h"
#include "creature_tracker.h"
#include "damage.h"
#include "debug.h"
#include "dialogue.h"
#include "enum_conversions.h"
#include "enums.h"
#include "event.h"
#include "event_bus.h"
#include "field.h"
#include "flexbuffer_json.h"
#include "game.h"
#include "game_constants.h"
#include "generic_factory.h"
#include "sim/world/world_runtime.h"
#include "player_control.h"
#include "input_enums.h"
#include "inventory.h"
#include "json.h"
#include "localized_comparator.h"
#include "sim/scripting/domain_script_port.h"
#include "magic_enchantment.h"
#include "map_iterator.h"
#include "math_parser_jmath.h"
#include "messages.h"
#include "output.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "npc_attack.h"
#include "pimpl.h"
#include "point.h"
#include "projectile.h"
#include "ranged.h"
#include "requirements.h"
#include "rng.h"
#include "sounds.h"
#include "spell_impact.h"
#include "string_formatter.h"
#include "talker.h"
#include "temp_crafting_inventory.h"
#include "text.h"
#include "text_snippets.h"
#include "translations.h"
#include "units.h"
#include "vehicle.h"
#include "vitamin.h"
#include "vpart_position.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/char_progression_social_ops.h"

static const json_character_flag json_flag_SILENT_SPELL( "SILENT_SPELL" );
static const json_character_flag json_flag_SUBTLE_SPELL( "SUBTLE_SPELL" );
static const proficiency_id proficiency_prof_concentration_basic( "prof_concentration_basic" );
static const proficiency_id
proficiency_prof_concentration_intermediate( "prof_concentration_intermediate" );
static const proficiency_id proficiency_prof_concentration_master( "prof_concentration_master" );

const requirement_data &spell::components() const
{
    return type->spell_components.obj();
}

bool spell::has_components() const
{
    return !type->spell_components.is_empty();
}

bool spell::has_required_components( const Character &guy ) const
{
    return !has_components() ||
           type->spell_components->can_make_with_inventory(
               &guy, guy.crafting_inventory( guy.pos_bub(), 0, false ), return_true<item> );
}

std::string spell::name() const
{
    return type->name.translated();
}

std::string spell::message() const
{
    if( has_flag( "HIDDEN_SPELL" ) ) {
        return {};
    }
    if( !alt_message.empty() ) {
        return SNIPPET.expand( alt_message.translated() );
    }
    if( !type->message.empty() ) {
        return SNIPPET.expand( type->message.translated() );
    }
    return {};
}

float spell::spell_fail( const Character &guy ) const
{
    if( has_flag( spell_flag::NO_FAIL ) ) {
        return 0.0f;
    }

    const bool is_psi = has_flag( spell_flag::PSIONIC );

    // formula is based on the following:
    // exponential curve
    // effective skill of 0 or less is 100% failure
    // effective skill of 8 (8 int, 0 spellcraft, 0 spell level, spell difficulty 0) is ~50% failure
    // effective skill of 30 is 0% failure
    const float effective_skill = 2 * ( get_effective_level() - get_difficulty(
                                            guy ) ) + guy.get_int() +
                                  guy.get_skill_level( skill() );

    // skill for psi powers downplays power level and is much more based on level and intelligence
    // and goes up to 40 max--effective skill of 10 is 50% failure, effective skill of 40 is 0%
    // Int 8, Metaphysics 2, level 1, difficulty 1 is effective level 26.5
    // Int 10, Metaphysics 5, level 4, difficulty 5 is effective level 27
    // Int 12, Metaphysics 8, level 7, difficulty 10 is effective level 33.5
    const float two_thirds_power_level = static_cast<float>( get_effective_level() ) /
                                         static_cast<float>
                                         ( 1.5 );
    float psi_effective_skill = 0;
    if( is_psi ) {
        const float psi_effective_skill_initial = 2 * ( ( guy.get_skill_level(
                skill() ) * 2 ) - get_difficulty(
                guy ) ) + ( guy.get_int() * 1.5 ) + two_thirds_power_level;

        if( !guy.has_proficiency( proficiency_prof_concentration_basic ) ) {
            psi_effective_skill = clamp( psi_effective_skill_initial, static_cast<float>( 0 ),
                                         static_cast<float>( 24 ) );
        } else if( guy.has_proficiency( proficiency_prof_concentration_basic ) &&
                   !guy.has_proficiency( proficiency_prof_concentration_intermediate ) ) {
            psi_effective_skill = clamp( psi_effective_skill_initial, static_cast<float>( 0 ),
                                         static_cast<float>( 31 ) );
        } else if( guy.has_proficiency( proficiency_prof_concentration_intermediate ) &&
                   !guy.has_proficiency( proficiency_prof_concentration_master ) ) {
            psi_effective_skill = clamp( psi_effective_skill_initial, static_cast<float>( 0 ),
                                         static_cast<float>( 37 ) );
        } else {
            psi_effective_skill = clamp( psi_effective_skill_initial, static_cast<float>( 0 ),
                                         static_cast<float>( 45 ) );
        }
    }
    const std::optional<double> platform_fail_chance = type->magic_type ?
        ccb::sim::scripting::domain_script_port( guy.world() ).invoke_magic_type_number_handler(
            type->magic_type->str(), "failure_chance", id().str(), &guy ) :
        std::nullopt;
    bool has_type_fail_chance = platform_fail_chance.has_value() ||
                                ( type->magic_type.has_value() &&
                                  type->magic_type.value()->failure_chance_formula_id.has_value() );
    // add an if statement in here because sufficiently large numbers will definitely overflow because of exponents
    if( !has_type_fail_chance ) {
        if( ( effective_skill > 30.0f && !is_psi ) || ( psi_effective_skill > 40.0f && is_psi ) ) {
            return 0.0f;
        } else if( ( effective_skill < 0.0f && !is_psi ) || ( psi_effective_skill < 0.0f && is_psi ) ) {
            return 1.0f;
        }
    }

    float fail_chance = 0;
    if( platform_fail_chance ) {
        fail_chance = static_cast<float>( *platform_fail_chance );
    } else if( has_type_fail_chance ) {
        const_dialogue d( get_const_talker_for( guy ), nullptr );
        d.set_value( "spell_id", id().str() );
        fail_chance = type->magic_type.value()->failure_chance_formula_id.value()->eval( d );
    } else if( is_psi ) {
        fail_chance = std::pow( ( psi_effective_skill - 40.0f ) / 40.0f, 2 );
    } else {
        fail_chance = std::pow( ( effective_skill - 30.0f ) / 30.0f, 2 );
    }

    if( !is_psi ) {
        if( has_flag( spell_flag::SOMATIC ) &&
            !guy.has_flag( json_flag_SUBTLE_SPELL ) && temp_somatic_difficulty_multiplyer > 0 ) {
            // the first 20 points of encumbrance combined is ignored
            const int arms_encumb = std::max( 0,
                                              ccb::domains::character::avg_encumb_of_limb_type( guy,  bp_type::arm ) - 10 );
            // each encumbrance point beyond the "gray" color counts as half an additional fail %
            fail_chance += ( arms_encumb / 200.0f ) * temp_somatic_difficulty_multiplyer;
        }
        if( has_flag( spell_flag::VERBAL ) &&
            !guy.has_flag( json_flag_SILENT_SPELL ) && temp_sound_multiplyer > 0 ) {
            // a little bit of mouth encumbrance is allowed, but not much
            const int mouth_encumb = std::max( 0,
                                               ccb::domains::character::avg_encumb_of_limb_type( guy,  bp_type::mouth ) - 5 );
            fail_chance += ( mouth_encumb / 100.0f ) * temp_sound_multiplyer;
        }
    }

    // concentration spells work better than you'd expect with a higher focus pool
    if( has_flag( spell_flag::CONCENTRATE ) && temp_concentration_difficulty_multiplyer > 0 ) {
        if( guy.get_focus() <= 0 ) {
            return 0.0f;
        }
        float concentration_loss = ( 1.0f - ( guy.get_focus() / 100.0f ) ) *
                                   temp_concentration_difficulty_multiplyer;
        if( concentration_loss >= 1.0f ) {
            return 1.0f;
        }
        fail_chance /= 1.0f - concentration_loss;
    }

    return clamp( fail_chance, 0.0f, 1.0f );
}

std::string spell::colorized_fail_percent( const Character &guy ) const
{
    const float fail_fl = spell_fail( guy ) * 100.0f;
    std::string fail_str;
    fail_fl == 100.0f ? fail_str = _( "Too Difficult!" ) : fail_str = string_format( "%.1f %% %s",
        fail_fl, _( "Failure Chance" ) );
    nc_color color;
    if( fail_fl > 90.0f ) {
        color = c_magenta;
    } else if( fail_fl > 75.0f ) {
        color = c_red;
    } else if( fail_fl > 60.0f ) {
        color = c_light_red;
    } else if( fail_fl > 35.0f ) {
        color = c_yellow;
    } else if( fail_fl > 15.0f ) {
        color = c_green;
    } else {
        color = c_light_green;
    }
    return colorize( fail_str, color );
}

spell_shape spell::shape() const
{
    return type->spell_area;
}

int spell::xp() const
{
    return experience;
}

void spell::gain_exp( const Character &guy, int nxp )
{
    int oldLevel = get_level();
    experience += nxp;
    const bool controlled = guy.world() != nullptr && guy.world()->controls() != nullptr ?
                            guy.world()->controls()->controlled( guy ) :
                            guy.has_native_player_control();
    if( controlled && oldLevel != get_level() &&
        guy.world() != nullptr && guy.world()->events() != nullptr ) {
        guy.world()->events()->send<event_type::player_levels_spell>( guy.getID(), id(), get_level(),
                spell_class() );
    }
}

void spell::store_casting_state( JsonOut &out ) const
{
    out.start_object();
    out.member( "id", type );
    out.member( "xp", experience );
    out.member( "temp_level_adjustment", temp_level_adjustment );
    out.member( "temp_damage_multiplyer", temp_damage_multiplyer );
    out.member( "temp_cast_time_multiplyer", temp_cast_time_multiplyer );
    out.member( "temp_spell_cost_multiplyer", temp_spell_cost_multiplyer );
    out.member( "temp_aoe_multiplyer", temp_aoe_multiplyer );
    out.member( "temp_range_multiplyer", temp_range_multiplyer );
    out.member( "temp_duration_multiplyer", temp_duration_multiplyer );
    out.member( "temp_difficulty_adjustment", temp_difficulty_adjustment );
    out.member( "temp_somatic_difficulty_multiplyer", temp_somatic_difficulty_multiplyer );
    out.member( "temp_sound_multiplyer", temp_sound_multiplyer );
    out.member( "temp_concentration_difficulty_multiplyer", temp_concentration_difficulty_multiplyer );
    // Casting state stores presentation text, not a translatable content definition.
    out.member( "alt_message", alt_message.translated() );
    out.end_object();
}

spell spell::from_casting_state( const JsonObject &data )
{
    const spell_id id( data.get_string( "id" ) );
    if( !id.is_valid() ) {
        data.throw_error_at( "id", "Unknown spell in casting state" );
    }
    spell result( id, data.get_int( "xp" ) );
    data.read( "temp_level_adjustment", result.temp_level_adjustment );
    data.read( "temp_damage_multiplyer", result.temp_damage_multiplyer );
    data.read( "temp_cast_time_multiplyer", result.temp_cast_time_multiplyer );
    data.read( "temp_spell_cost_multiplyer", result.temp_spell_cost_multiplyer );
    data.read( "temp_aoe_multiplyer", result.temp_aoe_multiplyer );
    data.read( "temp_range_multiplyer", result.temp_range_multiplyer );
    data.read( "temp_duration_multiplyer", result.temp_duration_multiplyer );
    data.read( "temp_difficulty_adjustment", result.temp_difficulty_adjustment );
    data.read( "temp_somatic_difficulty_multiplyer", result.temp_somatic_difficulty_multiplyer );
    data.read( "temp_sound_multiplyer", result.temp_sound_multiplyer );
    data.read( "temp_concentration_difficulty_multiplyer",
               result.temp_concentration_difficulty_multiplyer );
    result.alt_message = no_translation( data.get_string( "alt_message", "" ) );
    return result;
}

void spell::set_exp( int nxp )
{
    experience = nxp;
}

std::string spell::energy_string() const
{
    return type->energy_string();
}

std::string spell::energy_cost_string( const Character &guy ) const
{
    if( energy_source() == magic_energy_type::none ) {
        return _( "none" );
    }
    if( energy_source() == magic_energy_type::bionic || energy_source() == magic_energy_type::mana ) {
        return colorize( std::to_string( energy_cost( guy ) ), c_light_blue );
    }
    if( energy_source() == magic_energy_type::hp ) {
        auto pair = get_hp_bar( energy_cost( guy ), guy.get_hp_max() / 6 );
        return colorize( pair.first, pair.second );
    }
    if( energy_source() == magic_energy_type::stamina ) {
        auto pair = get_hp_bar( energy_cost( guy ), guy.get_stamina_max() );
        return colorize( pair.first, pair.second );
    }
    if( energy_source() == magic_energy_type::vitamin ) {
        return colorize( std::to_string( energy_cost( guy ) ), energy_color() );
    }
    debugmsg( "ERROR: Spell %s has invalid energy source.", id().c_str() );
    return _( "error: energy_type" );
}

std::string spell::energy_cur_string( const Character &guy ) const
{
    if( energy_source() == magic_energy_type::none ) {
        return _( "infinite" );
    }
    if( energy_source() == magic_energy_type::bionic ) {
        return colorize( std::to_string( units::to_kilojoule( guy.get_power_level() ) ), c_light_blue );
    }
    if( energy_source() == magic_energy_type::mana ) {
        return colorize( std::to_string( guy.progression().magic->available_mana() ), c_light_blue );
    }
    if( energy_source() == magic_energy_type::stamina ) {
        auto pair = get_hp_bar( guy.get_stamina(), guy.get_stamina_max() );
        return colorize( pair.first, pair.second );
    }
    if( energy_source() == magic_energy_type::vitamin ) {
        return colorize( std::to_string( guy.vitamin_get( vitamin_energy_source().value() ) ),
                         energy_color() );
    }
    if( energy_source() == magic_energy_type::hp ) {
        return "";
    }
    debugmsg( "ERROR: Spell %s has invalid energy source.", id().c_str() );
    return _( "error: energy_type" );
}

bool spell::is_valid() const
{
    return type.is_valid();
}

int spell::bps_affected( ) const
{
    return type->affected_bps.count();
}

bool spell::bp_is_affected( const bodypart_id &bp ) const
{
    return type->affected_bps.test( bp.id() );
}

void spell::create_field( const tripoint_bub_ms &at, Creature &caster ) const
{
    if( !type->field ) {
        return;
    }
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    const int intensity = field_intensity( caster ) + ccb::sim::random::range( caster.world(),
                          -type->field_intensity_variance.evaluate(
                              d ) * field_intensity( caster ),
                          type->field_intensity_variance.evaluate( d ) * field_intensity( caster ) );
    if( intensity <= 0 ) {
        return;
    }
    if( ccb::sim::random::chance( caster.world(),  type->field_chance.evaluate( d ) ) &&
        caster.world() != nullptr && caster.world()->active_map_context() != nullptr ) {
        map &here = caster.world()->current_map();
        field_entry *field = here.get_field( at, *type->field );
        if( field ) {
            field->set_field_intensity( field->get_field_intensity() + intensity );
        } else {
            here.add_field( at, *type->field, intensity, -duration_turns( caster ) );
        }
    }
}

int spell::sound_volume( const Creature &caster ) const
{
    int loudness = 0;
    if( !has_flag( spell_flag::SILENT ) ) {
        loudness = std::abs( damage( caster ) ) / 3;
        if( has_flag( spell_flag::LOUD ) ) {
            loudness += 1 + damage( caster ) / 3;
        }
    }
    return std::max( loudness * temp_sound_multiplyer, 0.0f );
}

void spell::make_sound( const tripoint_bub_ms &target, Creature &caster ) const
{
    const int loudness = sound_volume( caster );
    if( loudness > 0 ) {
        make_sound( target, loudness );
    }
}

void spell::make_sound( const tripoint_bub_ms &target, int loudness ) const
{
    sounds::sound( target, loudness, type->sound_type, type->sound_description.translated(),
                   type->sound_ambient, type->sound_id, type->sound_variant );
}

std::string spell::effect() const
{
    return type->effect_name;
}

magic_energy_type spell::energy_source() const
{
    return type->get_energy_source();
}

std::optional<vitamin_id> spell::vitamin_energy_source() const
{
    return type->vitamin_energy_source();
}

nc_color spell::energy_color() const
{
    return type->energy_color();
}

bool spell::is_target_in_range( const Creature &caster, const tripoint_bub_ms &p ) const
{
    return rl_dist( caster.pos_bub(), p ) <= range( caster );
}

bool spell::is_valid_target( spell_target t ) const
{
    return type->valid_targets[t];
}

bool spell::valid_target_condition( const Creature &caster, const vehicle &veh ) const
{
    if( type->has_target_condition ) {
        const_dialogue d( get_const_talker_for( caster ), talker::create( veh ) );
        return type->target_condition( d );
    } else {
        return true;
    }
}

bool spell::valid_target_condition( const Creature &caster, const Creature &target ) const
{
    if( type->has_target_condition ) {
        const_dialogue d( get_const_talker_for( caster ), get_const_talker_for( target ) );
        return type->target_condition( d );
    } else {
        return true;
    }
}

bool spell::valid_caster_condition( const Creature &caster ) const
{
    if( type->has_caster_condition ) {
        const_dialogue d( get_const_talker_for( caster ), nullptr );
        return type->caster_condition( d );
    } else {
        return true;
    }
}

std::string spell::failed_caster_condition_message() const
{
    return type->caster_condition_fail_message_.translated();
}

std::string spell::failed_target_condition_message() const
{
    return type->target_condition_fail_message_.translated();
}

bool spell::is_valid_target( const Creature &caster, const tripoint_bub_ms &p ) const
{
    bool valid = false;
    Creature *const cr = ( caster.world() != nullptr && caster.world()->creatures() != nullptr ) ?
                         caster.world()->creatures()->creature_at<Creature>( p ) : nullptr;
    if( cr != nullptr ) {
        Creature::Attitude cr_att = cr->attitude_to( caster );
        valid = valid || ( cr_att != Creature::Attitude::FRIENDLY &&
                           is_valid_target( spell_target::hostile ) );
        valid = valid || ( cr_att == Creature::Attitude::FRIENDLY &&
                           is_valid_target( spell_target::ally ) &&
                           p != caster.pos_bub() );
        valid = valid || ( is_valid_target( spell_target::self ) && p == caster.pos_bub() );
        const monster *const mon = dynamic_cast<const monster *>( cr );
        if( !type->targeted_monster_ids.empty() ) {
            valid = valid && mon != nullptr &&
                    type->targeted_monster_ids.find( mon->type->id ) != type->targeted_monster_ids.end();
        }
        if( !type->targeted_species_ids.empty() ) {
            bool species_match = false;
            if( mon != nullptr ) {
                for( const species_id &spid : type->targeted_species_ids ) {
                    if( mon->type->in_species( spid ) ) {
                        species_match = true;
                        break;
                    }
                }
            }
            valid = valid && species_match;
        }
        if( !type->ignored_species_ids.empty() && mon != nullptr ) {
            for( const species_id &spid : type->ignored_species_ids ) {
                if( mon->type->in_species( spid ) ) {
                    valid = false;
                    break;
                }
            }
        }
        valid = valid && valid_target_condition( caster, *cr );
    } else if( caster.world() != nullptr && caster.world()->active_map_context() != nullptr ) {
        const map &here = caster.world()->current_map();
        if( const optional_vpart_position vp = here.veh_at( p );
            is_valid_target( spell_target::vehicle ) && vp.has_value() ) {
            valid = valid_target_condition( caster, vp.value().vehicle() );
        } else {
            valid = is_valid_target( spell_target::ground );
        }
    } else {
        valid = is_valid_target( spell_target::ground );
    }
    return valid;
}

// STEP3-LEGACY-WRAPPER: magic.h target_by_monster_id(p) lacks WorldRuntime*
bool spell::target_by_monster_id( const tripoint_bub_ms &p ) const
{
    if( type->targeted_monster_ids.empty() ) {
        return true;
    }
    bool valid = false;
    if( monster *const target = ( *g->runtime().creatures() ).creature_at<monster>( p ) ) {
        if( type->targeted_monster_ids.find( target->type->id ) != type->targeted_monster_ids.end() ) {
            valid = true;
        }
    }
    return valid;
}

// STEP3-LEGACY-WRAPPER: magic.h target_by_species_id(p) lacks WorldRuntime*
bool spell::target_by_species_id( const tripoint_bub_ms &p ) const
{
    if( type->targeted_species_ids.empty() ) {
        return true;
    }
    bool valid = false;
    if( monster *const target = ( *g->runtime().creatures() ).creature_at<monster>( p ) ) {
        for( const species_id &spid : type->targeted_species_ids ) {
            if( target->type->in_species( spid ) ) {
                valid = true;
            }
        }
    }
    return valid;
}

// STEP3-LEGACY-WRAPPER: magic.h ignore_by_species_id(p) lacks WorldRuntime*
bool spell::ignore_by_species_id( const tripoint_bub_ms &p ) const
{
    if( type->ignored_species_ids.empty() ) {
        return true;
    }
    bool valid = true;
    if( monster *const target = ( *g->runtime().creatures() ).creature_at<monster>( p ) ) {
        for( const species_id &spid : type->ignored_species_ids ) {
            if( target->type->in_species( spid ) ) {
                valid = false;
            }
        }
    }
    return valid;
}

std::string spell::description() const
{
    return type->description.translated();
}

nc_color spell::damage_type_color() const
{
    if( dmg_type().is_null() ) {
        return c_black;
    }
    return dmg_type()->magic_color;
}

std::string spell::damage_type_string() const
{
    if( dmg_type().is_null() ) {
        return std::string();
    }
    return dmg_type()->name.translated();
}

