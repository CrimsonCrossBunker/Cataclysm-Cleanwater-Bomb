#include "domains/systems/magic.h"
#include "domains/systems/systems_internal.h"

#include "domains/systems/coordinates.h"
#include "domains/dialogue/dialogue_helpers.h"
#include "domains/systems/magic_type.h"
#include "domains/systems/translation.h"
#include "domains/systems/type_id.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/systems/calendar.h"
#include "domains/systems/cata_utility.h"
#include "domains/character/character_id.h"
#include "domains/systems/color.h"
#include "domains/creatures/creature.h"
#include "domains/creatures/creature_tracker.h"
#include "domains/combat/damage.h"
#include "domains/systems/debug.h"
#include "domains/dialogue/dialogue.h"
#include "domains/systems/event.h"
#include "domains/systems/event_bus.h"
#include "domains/map/field.h"
#include "sim/world/world_runtime.h"
#include "domains/systems/generic_factory.h"
#include "domains/items/inventory.h"
#include "domains/systems/localized_comparator.h"
#include "sim/scripting/domain_script_port.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/messages.h"
#include "domains/systems/output_text.h"
#include "domains/creatures/mongroup.h"
#include "domains/creatures/monster.h"
#include "domains/creatures/mtype.h"
#include "domains/character/mutation.h"
#include "domains/npc/npc_attack.h"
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
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/character.h"

static const ammo_effect_str_id ammo_effect_MAGIC( "MAGIC" );

namespace
{
bool init_fake_spell_avatar( ccb::sim::WorldRuntime *const world, const tripoint_bub_ms &target,
                             Character &fake_avatar )
{
    if( world == nullptr || world->active_map_context() == nullptr ) {
        return false;
    }
    fake_avatar.bind_world( world );
    fake_avatar.setpos( world->current_map(), target );
    return true;
}
} // namespace

std::optional<int> spell_type::get_max_book_level() const
{
    if( max_book_level.has_value() ) {
        return max_book_level;
    }
    return magic_type.has_value() ? magic_type.value()->max_book_level : std::nullopt;
}

std::optional<int> spell::max_book_level() const
{
    return type->get_max_book_level();
}

magic_energy_type spell_type::get_energy_source() const
{
    if( energy_source.has_value() ) {
        return energy_source.value();
    }
    if( magic_type.has_value() && magic_type.value()->energy_source.has_value() ) {
        return magic_type.value()->energy_source.value();
    }
    return magic_energy_type::none;
}

vitamin_id spell_type::vitamin_energy_source() const
{
    if( vitamin_energy_source_.has_value() ) {
        return vitamin_energy_source_.value();
    }
    if( magic_type.has_value() && magic_type.value()->vitamin_energy_source_.has_value() ) {
        return magic_type.value()->vitamin_energy_source_.value();
    }
    // should happen only at check_consistency()
    return vitamin_id::NULL_ID();
}

nc_color spell_type::energy_color() const
{
    if( energy_color_.has_value() ) {
        return energy_color_.value();
    }
    if( magic_type.has_value() && magic_type.value()->energy_color_.has_value() ) {
        return magic_type.value()->energy_color_.value();
    }
    return c_cyan;
}

std::string spell_type::energy_string() const
{
    switch( get_energy_source() ) {
        case magic_energy_type::hp:
            return _( "health" );
        case magic_energy_type::mana:
            return _( "mana" );
        case magic_energy_type::stamina:
            return _( "stamina" );
        case magic_energy_type::bionic:
            return _( "kJ" );
        case magic_energy_type::vitamin:
            return to_lower_case( vitamin_energy_source()->name() );
        default:
            return "";
    }
}

void spell::consume_spell_cost( Character &caster, bool cast_success ) const
{
    int cost = energy_cost( caster );
    if( !cast_success ) {
        cost *= get_failure_cost_percent( caster );
    }
    switch( energy_source() ) {
        case magic_energy_type::mana:
            caster.progression().magic->mod_mana( caster, -cost );
            break;
        case magic_energy_type::stamina:
            caster.mod_stamina( -cost );
            break;
        case magic_energy_type::vitamin:
            caster.vitamin_mod( vitamin_energy_source().value(), -cost );
            break;
        case magic_energy_type::bionic:
            ccb::domains::character::mod_power_level( caster,
                    -units::from_kilojoule( static_cast<std::int64_t>( cost ) ) );
            break;
        case magic_energy_type::hp:
            ccb::internal::magic_split::blood_magic( &caster, cost );
            break;
        case magic_energy_type::none:
        default:
            break;
    }
}

void spell::invoke_magic_type_failure( Character &caster ) const
{
    if( type->magic_type ) {
        ccb::sim::scripting::domain_script_port( caster.world() ).invoke_magic_type_failure_handler(
            type->magic_type->str(), id().str(), caster );
    }
}

int spell::get_level( const ccb::sim::WorldRuntime *const world ) const
{
    return type->get_level( experience, world );
}

int spell::get_effective_level( const ccb::sim::WorldRuntime *const world ) const
{
    return get_level( world ) + temp_level_adjustment;
}

int spell::get_max_level( const Creature &caster ) const
{
    const_dialogue d( get_const_talker_for( caster ), nullptr );
    return type->max_level.evaluate( d );
}

int spell::get_temp_level_adjustment() const
{
    return temp_level_adjustment;
}

void spell::set_temp_level_adjustment( int adjustment )
{
    temp_level_adjustment = adjustment;
}

void spell::set_temp_adjustment( const std::string &target_property, float adjustment )
{
    if( target_property == "caster_level" ) {
        temp_level_adjustment += adjustment;
    } else if( target_property == "casting_time" ) {
        temp_cast_time_multiplyer += adjustment;
    } else if( target_property == "damage" ) {
        temp_damage_multiplyer += adjustment;
    } else if( target_property == "cost" ) {
        temp_spell_cost_multiplyer += adjustment;
    } else if( target_property == "aoe" ) {
        temp_aoe_multiplyer += adjustment;
    } else if( target_property == "range" ) {
        temp_range_multiplyer += adjustment;
    } else if( target_property == "duration" ) {
        temp_duration_multiplyer += adjustment;
    } else if( target_property == "difficulty" ) {
        temp_difficulty_adjustment += adjustment;
    } else if( target_property == "somatic_difficulty" ) {
        temp_somatic_difficulty_multiplyer += adjustment;
    } else if( target_property == "sound" ) {
        temp_sound_multiplyer += adjustment;
    } else if( target_property == "concentration" ) {
        temp_concentration_difficulty_multiplyer += adjustment;
    } else {
        debugmsg( "ERROR: invalid spellcasting adjustment name: %s", target_property );
    }
}
void spell::clear_temp_adjustments()
{
    temp_level_adjustment = 0;
    temp_damage_multiplyer = 1;
    temp_cast_time_multiplyer = 1;
    temp_spell_cost_multiplyer = 1;
    temp_aoe_multiplyer = 1;
    temp_range_multiplyer = 1;
    temp_duration_multiplyer = 1;
    temp_difficulty_adjustment = 0;
    temp_somatic_difficulty_multiplyer = 1;
    temp_sound_multiplyer = 1;
    temp_concentration_difficulty_multiplyer = 1;
}

// helper function to calculate xp needed to be at a certain level
// pulled out as a helper function to make it easier to either be used in the future
// or easier to tweak the formula
int spell::exp_for_level( int level, const ccb::sim::WorldRuntime *const world ) const
{
    return type->exp_for_level( level, world );
}

std::string spell::enumerate_targets() const
{
    std::vector<std::string> all_valid_targets;
    int last_target = static_cast<int>( spell_target::num_spell_targets );
    for( int i = 0; i < last_target; ++i ) {
        spell_target t = static_cast<spell_target>( i );
        if( is_valid_target( t ) && t != spell_target::none ) {
            all_valid_targets.emplace_back( ccb::internal::magic_split::target_to_string( t ) );
        }
    }
    if( all_valid_targets.size() == 1 ) {
        return all_valid_targets[0];
    }
    std::string ret;
    // TODO: if only we had a function to enumerate strings and concatenate them...
    for( auto iter = all_valid_targets.begin(); iter != all_valid_targets.end(); iter++ ) {
        if( iter + 1 == all_valid_targets.end() ) {
            ret = string_format( _( "%s and %s" ), ret, *iter );
        } else if( iter == all_valid_targets.begin() ) {
            ret = *iter;
        } else {
            ret = string_format( _( "%s, %s" ), ret, *iter );
        }
    }
    return ret;
}

std::string spell::list_targeted_monster_names() const
{
    if( type->targeted_monster_ids.empty() ) {
        return "";
    }
    std::vector<std::string> all_valid_monster_names;
    all_valid_monster_names.reserve( type->targeted_monster_ids.size() );
    for( const mtype_id &mon_id : type->targeted_monster_ids ) {
        all_valid_monster_names.emplace_back( mon_id->nname() );
    }
    //remove repeat names
    all_valid_monster_names.erase( std::unique( all_valid_monster_names.begin(),
                                   all_valid_monster_names.end() ), all_valid_monster_names.end() );
    std::string ret = enumerate_as_string( all_valid_monster_names );
    return ret;
}

std::string spell::list_targeted_species_names() const
{
    if( type->targeted_species_ids.empty() ) {
        return "";
    }
    std::vector<std::string> all_valid_species_names;
    all_valid_species_names.reserve( type->targeted_species_ids.size() );
    for( const species_id &specie_id : type->targeted_species_ids ) {
        all_valid_species_names.emplace_back( specie_id.str() );
    }
    //remove repeat names
    all_valid_species_names.erase( std::unique( all_valid_species_names.begin(),
                                   all_valid_species_names.end() ), all_valid_species_names.end() );
    std::string ret = enumerate_as_string( all_valid_species_names );
    return ret;
}

std::string spell::list_ignored_species_names() const
{
    if( type->ignored_species_ids.empty() ) {
        return "";
    }
    std::vector<std::string> all_valid_species_names;
    all_valid_species_names.reserve( type->ignored_species_ids.size() );
    for( const species_id &species_id : type->ignored_species_ids ) {
        all_valid_species_names.emplace_back( species_id.str() );
    }
    //remove repeat names
    all_valid_species_names.erase( std::unique( all_valid_species_names.begin(),
                                   all_valid_species_names.end() ), all_valid_species_names.end() );
    std::string ret = enumerate_as_string( all_valid_species_names );
    return ret;
}

const damage_type_id &spell::dmg_type() const
{
    return type->dmg_type;
}

damage_instance spell::get_damage_instance( Creature &caster ) const
{
    damage_instance dmg;
    dmg.add_damage( dmg_type(), damage( caster ) );
    return dmg;
}

dealt_damage_instance spell::get_dealt_damage_instance( Creature &caster ) const
{
    dealt_damage_instance dmg;
    dmg.set_damage( dmg_type(), damage( caster ) );
    return dmg;
}

dealt_projectile_attack spell::get_projectile_attack( const tripoint_bub_ms &target,
        Creature &hit_critter, Creature &caster ) const
{
    projectile bolt;
    bolt.speed = 10000;
    bolt.impact = get_damage_instance( caster );
    bolt.proj_effects.emplace( ammo_effect_MAGIC );

    dealt_projectile_attack atk;
    atk.end_point = target;
    atk.last_hit_critter = &hit_critter;
    atk.proj = bolt;
    atk.missed_by = 0.0;

    return atk;
}

std::string spell::effect_data() const
{
    return type->effect_str;
}

explosion_light_str_id spell::explosion_light_id() const
{
    return type->explosion_light;
}

vproto_id spell::summon_vehicle_id() const
{
    return vproto_id( type->effect_str );
}

int spell::heal( const tripoint_bub_ms &target, Creature &caster ) const
{
    if( caster.world() == nullptr || caster.world()->creatures() == nullptr ) {
        return -1;
    }
    creature_tracker &creatures = *caster.world()->creatures();
    monster *const mon = creatures.creature_at<monster>( target );
    if( mon ) {
        return mon->heal( -damage( caster ) );
    }
    Character *const p = creatures.creature_at<Character>( target );
    if( p ) {
        p->healall( -damage( caster ) );
        return -damage( caster );
    }
    return -1;
}

void spell::cast_spell_effect( ccb::sim::WorldRuntime *const world,
                               const tripoint_bub_ms &target ) const
{
    Character fake_avatar;
    if( !init_fake_spell_avatar( world, target, fake_avatar ) ) {
        return;
    }

    if( world->events() != nullptr ) {
        world->events()->send<event_type::character_casts_spell>( character_id( -1 ),
                this->id(), this->spell_class(),
                0, 0, 0, this->damage( fake_avatar ) );
    }

    type->effect( *this, fake_avatar, target );
}

void Character::emit_spell_cast_event( const spell &sp ) const
{
    if( world() != nullptr && world()->events() != nullptr ) {
        world()->events()->send<event_type::character_casts_spell>( getID(), sp.id(),
                sp.spell_class(),
                sp.get_difficulty( *this ), sp.energy_cost( *this ), sp.casting_time( *this ),
                sp.damage( *this ) );
    }
}

void spell::cast_spell_effect( Creature &source, const tripoint_bub_ms &target ) const
{
    source.emit_spell_cast_event( *this );

    type->effect( *this, source, target );
}

void spell::cast_all_effects( ccb::sim::WorldRuntime *const world,
                              const tripoint_bub_ms &target ) const
{
    Character fake_avatar;
    if( !init_fake_spell_avatar( world, target, fake_avatar ) ) {
        return;
    }

    if( has_flag( spell_flag::WONDER ) ) {
        const auto iter = type->additional_spells.begin();
        for( int num_spells = std::abs( damage( fake_avatar ) ); num_spells > 0; num_spells-- ) {
            if( type->additional_spells.empty() ) {
                debugmsg( "ERROR: %s has WONDER flag but no spells to choose from!", type->id.c_str() );
                return;
            }
            const int rand_spell = ccb::sim::random::range( world, 0,
                                   type->additional_spells.size() - 1 );
            spell sp = ( iter + rand_spell )->get_spell( fake_avatar, get_effective_level( world ) );

            // This spell flag makes it so the message of the spell that's cast using this spell will be sent.
            // if a message is added to the casting spell, it will be sent as well.
            ccb::sim::messages::push( world, sp.message() );

            sp.cast_all_effects( world, target );
        }
    } else {
        if( has_flag( spell_flag::EXTRA_EFFECTS_FIRST ) ) {
            cast_extra_spell_effects( world, target );
            cast_spell_effect( world, target );
        } else {
            cast_spell_effect( world, target );
            cast_extra_spell_effects( world, target );
        }
    }
}

void spell::cast_all_effects( Creature &source, const tripoint_bub_ms &target ) const
{
    if( has_flag( spell_flag::WONDER ) ) {
        const auto iter = type->additional_spells.begin();
        for( int num_spells = std::abs( damage( source ) ); num_spells > 0; num_spells-- ) {
            if( type->additional_spells.empty() ) {
                debugmsg( "ERROR: %s has WONDER flag but no spells to choose from!", type->id.c_str() );
                return;
            }
            const int rand_spell = ccb::sim::random::range( source.world(),  0,
                                   type->additional_spells.size() - 1 );
            spell sp = ( iter + rand_spell )->get_spell( source, get_effective_level( source.world() ) );
            const bool _self = ( iter + rand_spell )->self;

            // This spell flag makes it so the message of the spell that's cast using this spell will be sent.
            // if a message is added to the casting spell, it will be sent as well.
            source.add_msg_if_player( sp.message() );

            if( sp.has_flag( spell_flag::RANDOM_TARGET ) ) {
                if( const std::optional<tripoint_bub_ms> new_target = sp.random_valid_target( source,
                        _self ? source.pos_bub() : target ) ) {
                    sp.cast_all_effects( source, *new_target );
                }
            } else {
                if( _self ) {
                    sp.cast_all_effects( source, source.pos_bub() );
                } else {
                    sp.cast_all_effects( source, target );
                }
            }
        }
    } else {
        if( has_flag( spell_flag::EXTRA_EFFECTS_FIRST ) ) {
            cast_extra_spell_effects( source, target );
            cast_spell_effect( source, target );
        } else {
            cast_spell_effect( source, target );
            cast_extra_spell_effects( source, target );
        }
    }
}

void spell::cast_extra_spell_effects( ccb::sim::WorldRuntime *const world,
                                      const tripoint_bub_ms &target ) const
{
    Character fake_avatar;
    if( !init_fake_spell_avatar( world, target, fake_avatar ) ) {
        return;
    }
    for( const fake_spell &extra_spell : type->additional_spells ) {
        spell sp = extra_spell.get_spell( fake_avatar, get_effective_level( world ) );
        sp.cast_all_effects( world, target );
    }
}

void spell::cast_extra_spell_effects( Creature &source, const tripoint_bub_ms &target ) const
{
    for( const fake_spell &extra_spell : type->additional_spells ) {
        spell sp = extra_spell.get_spell( source, get_effective_level( source.world() ) );
        if( sp.has_flag( spell_flag::RANDOM_TARGET ) ) {
            if( const std::optional<tripoint_bub_ms> new_target = sp.random_valid_target( source,
                    extra_spell.self ? source.pos_bub() : target ) ) {
                sp.cast_all_effects( source, *new_target );
            }
        } else {
            sp.cast_all_effects( source, extra_spell.self ? source.pos_bub() : target );
        }
    }
}

std::optional<tripoint_bub_ms> spell::random_valid_target( const Creature &caster,
        const tripoint_bub_ms &caster_pos ) const
{
    const bool ignore_ground = has_flag( spell_flag::RANDOM_CRITTER );
    std::set<tripoint_bub_ms> valid_area;
    spell_effect::override_parameters blast_params( *this, caster );
    // we want to pick a random target within range, not aoe
    blast_params.aoe_radius = range( caster );
    if( caster.world() == nullptr || caster.world()->creatures() == nullptr ||
        caster.world()->active_map_context() == nullptr ) {
        return std::nullopt;
    }
    creature_tracker &creatures = *caster.world()->creatures();
    for( const tripoint_bub_ms &target : spell_effect::spell_effect_blast(
             caster.world()->current_map(), blast_params, caster_pos, caster_pos ) ) {
        if( target != caster_pos && is_valid_target( caster, target ) &&
            ( !ignore_ground || creatures.creature_at<Creature>( target ) ) ) {
            valid_area.emplace( target );
        }
    }
    if( valid_area.empty() ) {
        return std::nullopt;
    }
    return random_entry( caster.world(),  valid_area );
}

