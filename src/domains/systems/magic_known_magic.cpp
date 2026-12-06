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
#include "sim/world/world_runtime.h"
#include "domains/character/player_control.h"
#include "domains/systems/input_enums.h"
#include "domains/items/inventory.h"
#include "domains/systems/json.h"
#include "domains/systems/localized_comparator.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/map/map_query_ops.h"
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
#include "domains/character/char_mutations_ops.h"
#include "domains/character/char_progression_social_ops.h"
#include "sim/prompts/gameplay_prompt_port.h"

static const efftype_id effect_magic_channeling( "magic_channeling" );
static const json_character_flag json_flag_ALLOW_ADVANCED_SPELLS( "ALLOW_ADVANCED_SPELLS" );
static const trait_id trait_NONE( "NONE" );

known_magic::known_magic()
{
    mana_base = 1000;
    mana = mana_base;
}

void known_magic::store_casting_state( JsonOut &out ) const
{
    out.start_object();
    out.member( "last_spell", last_spell );
    out.member( "spells" );
    out.start_array();
    for( const auto &entry : spellbook ) {
        entry.second.store_casting_state( out );
    }
    out.end_array();
    out.end_object();
}

void known_magic::load_casting_state( const JsonObject &data )
{
    decltype( spellbook ) restored;
    for( const JsonObject entry : data.get_array( "spells" ) ) {
        spell selected = spell::from_casting_state( entry );
        const spell_id id = selected.id();
        if( !restored.emplace( id, std::move( selected ) ).second ) {
            data.throw_error_at( "spells", "Duplicate spell in casting state" );
        }
    }
    spell_id last;
    data.read( "last_spell", last, true );
    spellbook = std::move( restored );
    last_spell = knows_spell( last ) ? last : spell_id::NULL_ID();
    // Favorites and shortcuts belong to this frontend. Remove only references
    // to spells which no longer exist in the authoritative book.
    for( auto it = spells_to_invlets.begin(); it != spells_to_invlets.end(); ) {
        if( !knows_spell( it->first ) ) {
            it = spells_to_invlets.erase( it );
        } else {
            ++it;
        }
    }
    for( auto it = favorites.begin(); it != favorites.end(); ) {
        if( !knows_spell( *it ) ) {
            it = favorites.erase( it );
        } else {
            ++it;
        }
    }
    build_invlets_to_spells();
}

void known_magic::serialize( JsonOut &json ) const
{
    json.start_object();

    json.member( "mana", mana );

    json.member( "spellbook" );
    json.start_array();
    for( const auto &pair : spellbook ) {
        json.start_object();
        json.member( "id", pair.second.id() );
        json.member( "xp", pair.second.xp() );
        json.end_object();
    }
    json.end_array();
    json.member( "invlets", spells_to_invlets );
    json.member( "favorites", favorites );

    json.end_object();
}

void known_magic::deserialize( const JsonObject &data )
{
    data.read( "mana", mana );

    for( JsonObject jo : data.get_array( "spellbook" ) ) {
        std::string id = jo.get_string( "id" );
        spell_id sp = spell_id( id );
        int xp = jo.get_int( "xp" );
        if( !sp.is_valid() ) {
            DebugLog( D_WARNING, D_MAIN ) << "Tried to load bad spell: " << sp.c_str();
            continue;
        }
        if( knows_spell( sp ) ) {
            spellbook[sp].set_exp( xp );
        } else {
            spellbook.emplace( sp, spell( sp, xp ) );
        }
    }
    data.read( "invlets", spells_to_invlets );
    build_invlets_to_spells();
    data.read( "favorites", favorites );
}

bool known_magic::knows_spell( const std::string &sp ) const
{
    return knows_spell( spell_id( sp ) );
}

bool known_magic::knows_spell( const spell_id &sp ) const
{
    return spellbook.count( sp ) == 1;
}

bool known_magic::knows_spell() const
{
    return !spellbook.empty();
}

void known_magic::learn_spell( const std::string &sp, Character &guy, bool force )
{
    learn_spell( spell_id( sp ), guy, force );
}

void known_magic::learn_spell( const spell_id &sp, Character &guy, bool force )
{
    learn_spell( &sp.obj(), guy, force );
}

void known_magic::learn_spell( const spell_type *sp, Character &guy, bool force )
{
    if( !sp->is_valid() ) {
        debugmsg( "Tried to learn invalid spell" );
        return;
    }
    if( guy.progression().magic->knows_spell( sp->id ) ) {
        // you already know the spell
        return;
    }
    spell temp_spell( sp->id );
    if( !temp_spell.is_valid() ) {
        debugmsg( "Tried to learn invalid spell" );
        return;
    }
    if( !force && sp->spell_class != trait_NONE ) {
        if( can_learn_spell( guy, sp->id ) && !guy.has_trait( sp->spell_class ) ) {
            std::string trait_cancel;
            for( const trait_id &cancel : sp->spell_class->cancels ) {
                if( cancel == sp->spell_class->cancels.back() &&
                    sp->spell_class->cancels.back() != sp->spell_class->cancels.front() ) {
                    trait_cancel = string_format( _( "%s and %s" ), trait_cancel, cancel->name() );
                } else if( cancel == sp->spell_class->cancels.front() ) {
                    trait_cancel = cancel->name();
                    if( sp->spell_class->cancels.size() == 1 ) {
                        trait_cancel = string_format( "%s: %s", trait_cancel, guy.mutation_desc( cancel ) );
                    }
                } else {
                    trait_cancel = string_format( _( "%s, %s" ), trait_cancel, guy.mutation_desc( cancel ) );
                }
                if( cancel == sp->spell_class->cancels.back() ) {
                    trait_cancel += ".";
                }
            }
            const std::string learn_msg = string_format(
                                              _( "Learning this spell will make you a\n\n%s: %s\n\nand lock you out of\n\n%s\n\nContinue?" ),
                                              sp->spell_class->name(), guy.mutation_desc( sp->spell_class ), trait_cancel );
            if( ( guy.world() == nullptr || &guy != guy.world()->primary_character() ) ||
                ccb::sim::prompts::confirm_gameplay_yn( "magic::learn_spell", learn_msg ) ) {
                guy.set_mutation( sp->spell_class );
                ccb::domains::character::on_mutation_gain( guy,  sp->spell_class );
                guy.add_msg_if_player( guy.mutation_desc( sp->spell_class ) );
            } else {
                return;
            }
        }
    }
    if( force || can_learn_spell( guy, sp->id ) ) {
        spellbook.emplace( sp->id, temp_spell );
        if( guy.world() != nullptr && guy.world()->events() != nullptr ) {
            guy.world()->events()->send<event_type::character_learns_spell>( guy.getID(), sp->id );
        }
        guy.add_msg_player_or_npc( m_good, _( "You learned %s!" ), _( "<npcname> learned %s!" ), sp->name );
    } else {
        guy.add_msg_player_or_npc( m_bad, _( "You can't learn this spell." ),
                                   _( "<npcname> can't learn this spell." ) );
    }
}

void known_magic::forget_spell( const std::string &sp, const ccb::sim::WorldRuntime *const world )
{
    forget_spell( spell_id( sp ), world );
}

void known_magic::forget_spell( const spell_id &sp, const ccb::sim::WorldRuntime *const world )
{
    if( !knows_spell( sp ) ) {
        debugmsg( "Can't forget a spell you don't know!" );
        return;
    }
    ccb::sim::messages::push( world, m_bad, _( "All knowledge of %s leaves you." ), sp->name );
    // TODO: add parameter for owner of known_magic for this function
    if( world != nullptr && world->events() != nullptr && world->primary_character() != nullptr ) {
        world->events()->send<event_type::character_forgets_spell>(
            world->primary_character()->getID(), sp->id );
    }
    spellbook.erase( sp );
}

void known_magic::set_spell_level( const spell_id &sp, int new_level, const Character *guy )
{
    spell temp_spell( sp->id );
    if( !knows_spell( sp ) ) {
        if( new_level >= 0 ) {
            temp_spell.set_level( *guy, new_level );
            spellbook.emplace( sp->id, spell( temp_spell ) );
            if( guy->world() != nullptr && guy->world()->events() != nullptr ) {
                guy->world()->events()->send<event_type::character_learns_spell>( guy->getID(), sp->id );
            }
        }
    } else {
        if( new_level >= 0 ) {
            spell &temp_sp = get_spell( sp );
            temp_sp.set_level( *guy, new_level );
        } else {
            if( guy->world() != nullptr && guy->world()->events() != nullptr ) {
                guy->world()->events()->send<event_type::character_forgets_spell>( guy->getID(), sp->id );
            }
            spellbook.erase( sp );
        }
    }
}

void known_magic::set_spell_exp( const spell_id &sp, int new_exp, const Character *guy )
{
    spell temp_spell( sp->id );
    if( !knows_spell( sp ) ) {
        if( new_exp >= 0 ) {
            temp_spell.set_exp( new_exp );
            spellbook.emplace( sp->id, spell( temp_spell ) );
            if( guy->world() != nullptr && guy->world()->events() != nullptr ) {
                guy->world()->events()->send<event_type::character_learns_spell>( guy->getID(), sp->id );
            }
        }
    } else {
        if( new_exp >= 0 ) {
            spell &temp_sp = get_spell( sp );
            int old_level = temp_sp.get_level( guy->world() );
            temp_sp.set_exp( new_exp );
            const bool controlled = guy->world() != nullptr && guy->world()->controls() != nullptr ?
                                    guy->world()->controls()->controlled( *guy ) :
                                    guy->has_native_player_control();
            if( controlled && old_level != temp_sp.get_level( guy->world() ) &&
                guy->world() != nullptr && guy->world()->events() != nullptr ) {
                guy->world()->events()->send<event_type::player_levels_spell>( guy->getID(), sp->id,
                        temp_sp.get_level( guy->world() ),
                        sp->spell_class );
            }
        } else {
            if( guy->world() != nullptr && guy->world()->events() != nullptr ) {
                guy->world()->events()->send<event_type::character_forgets_spell>( guy->getID(), sp->id );
            }
            spellbook.erase( sp );
        }
    }
}

bool known_magic::can_learn_spell( const Character &guy, const spell_id &sp,
                                   bool improved_spell ) const
{
    const spell_type &sp_t = sp.obj();
    if( sp_t.spell_class == trait_NONE ) {
        return true;
    }
    if( sp_t.spell_tags[spell_flag::MUST_HAVE_CLASS_TO_LEARN] ) {
        return guy.has_trait( sp_t.spell_class );
    }
    if( improved_spell ) {
        for( trait_id trait : ccb::domains::character::get_opposite_traits( guy,  sp_t.spell_class ) ) {
            if( trait->flags.count( json_flag_ALLOW_ADVANCED_SPELLS ) == 0 ) {
                return false;
            }
        }
        return true;
    }
    return !ccb::domains::character::has_opposite_trait( guy,  sp_t.spell_class );
}

spell &known_magic::get_spell( const spell_id &sp )
{
    if( !knows_spell( sp ) ) {
        debugmsg( "ERROR: Tried to get unknown spell" );
        static spell null_spell_reference( spell_id::NULL_ID() );
        return null_spell_reference; // Don't make up new spells in our spellbook
    }
    spell &temp_spell = spellbook[ sp ];
    return temp_spell;
}

std::vector<spell *> known_magic::get_spells()
{
    std::vector<spell *> spells;
    spells.reserve( spellbook.size() );
    for( auto &spell_pair : spellbook ) {
        spells.emplace_back( &spell_pair.second );
    }
    return spells;
}

int known_magic::available_mana() const
{
    return mana;
}

void known_magic::set_mana( int new_mana )
{
    mana = new_mana;
}

void known_magic::mod_mana( const Character &guy, int add_mana )
{
    set_mana( clamp( mana + add_mana, 0, max_mana( guy ) ) );
}

int known_magic::max_mana( const Character &guy ) const
{
    const float int_bonus = ( ( 0.2f + guy.get_int() * 0.1f ) - 1.0f ) * mana_base;
    int penalty_calc = std::round( std::max<int64_t>( 0,
        units::to_kilojoule( guy.get_power_level() ) ) );

    const int bionic_penalty = guy.enchantment_cache->modify_value(
                                   enchant_vals::mod::BIONIC_MANA_PENALTY, penalty_calc );

    const float unaugmented_mana = std::max( 0.0f,
        ( mana_base + int_bonus ) - bionic_penalty );
    return guy.calculate_by_enchantment( unaugmented_mana, enchant_vals::mod::MAX_MANA, true );
}

void known_magic::update_mana( const Character &guy, float turns )
{
    // mana should replenish in 8 hours.
    const double full_replenish = to_turns<double>( 8_hours );
    const double ratio = turns / full_replenish;
    mod_mana( guy, std::floor( ratio * std::max( 0.0,
            guy.calculate_by_enchantment( static_cast<double>( max_mana(
                        guy ) ), enchant_vals::mod::REGEN_MANA ) ) ) );
}

std::vector<spell_id> known_magic::spells() const
{
    std::vector<spell_id> spell_ids;
    spell_ids.reserve( spellbook.size() );
    for( const std::pair<const spell_id, spell> &pair : spellbook ) {
        spell_ids.emplace_back( pair.first );
    }
    return spell_ids;
}

bool known_magic::can_cast_any_spell( const Character &guy,
                                      std::map<magic_type_id, bool> &success_tracker )
{
    bool any_success = false;
    for( const spell_id &sp : spells() ) {
        spell &temp_spell = get_spell( sp );
        any_success = temp_spell.can_cast( guy, success_tracker ) || any_success;
    }
    return any_success;
}

void known_magic::channel_magic( Character &guy )
{
    spell_id sp_id = guy.progression().magic->last_spell;
    if( !sp_id.is_valid() ) {
        return;
    }
    if( !guy.has_effect( effect_magic_channeling ) ||  !( sp_id->channelling_turns >= 1 ) ) {
        return;
    }

    if( guy.world() == nullptr || guy.world()->active_map_context() == nullptr ) {
        return;
    }
    const map &here = guy.world()->current_map();
    tripoint_bub_ms target = ccb::domains::maps::get_bub( here, guy.mind().last_magic_target_pos.value() );
    // choose the spell to channel, use channel_end_spell if the effect intensity is equal to max channelling_turns
    spell_id channel_spell_id = guy.get_effect_int( effect_magic_channeling ) < sp_id->channelling_turns
                                ? spell_id( sp_id->channel_spell ) : spell_id( sp_id ->channel_end_spell );

    if( channel_spell_id == sp_id ) {
        debugmsg( "ERROR: Spell %s channels into itself.", sp_id.c_str() );
        return;
    }
    spell channel_spell( channel_spell_id );
    channel_spell.set_level( guy, guy.progression().magic->get_spell( sp_id ).get_effective_level(
                                 guy.world() ) );

    if( sp_id->channel_uses_energy ) {
        if( channel_spell.can_cast( guy ) ) {
            channel_spell.consume_spell_cost( guy );
        } else {
            break_channeling( guy );
            return;
        }
    }
    guy.add_effect( effect_magic_channeling,  calendar::INDEFINITELY_LONG_DURATION );
    channel_spell.cast_all_effects( guy, target );

    if( sp_id->channelling_turns < guy.get_effect_int( effect_magic_channeling ) ) {
        //channeling completed without triggering the interrupt spell
        guy.add_msg_if_player( m_good, _( "You finish channeling %s." ), sp_id->name );
        guy.remove_effect( effect_magic_channeling );
        return;
    }
}

void known_magic::break_channeling( Character &guy )
{
    if( guy.has_effect( effect_magic_channeling ) ) {
        guy.remove_effect( effect_magic_channeling );
        guy.add_msg_if_player( m_bad, _( "Your concentration falters!" ) );
        // cast the interrupt spell if it exists
        spell_id sp_id = guy.progression().magic->last_spell;
        if( sp_id.is_valid() && spell_id( sp_id->channel_interrupt_spell ).is_valid() ) {
            guy.add_msg_if_player( m_bad, _( "The disruption causes %s to go off!" ),
                                   spell_id( sp_id->channel_interrupt_spell )->name );
            spell interrupt_spell( spell_id( sp_id->channel_interrupt_spell ) );
            interrupt_spell.set_level( guy,
                                       guy.progression().magic->get_spell( sp_id ).get_effective_level( guy.world() ) );
            if( guy.world() == nullptr || guy.world()->active_map_context() == nullptr ) {
                return;
            }
            const map &here = guy.world()->current_map();
            tripoint_bub_ms target = ccb::domains::maps::get_bub( here, guy.mind().last_magic_target_pos.value() );
            interrupt_spell.cast_all_effects( guy, target );
        }
    }
}

// does the Character have enough energy (of the type of the spell) to cast the spell?
bool known_magic::has_enough_energy( const Character &guy, const spell &sp ) const
{
    int cost = sp.energy_cost( guy );
    switch( sp.energy_source() ) {
        case magic_energy_type::mana:
            return available_mana() >= cost;
        case magic_energy_type::bionic:
            return guy.get_power_level() >= units::from_kilojoule( static_cast<std::int64_t>( cost ) );
        case magic_energy_type::stamina:
            return guy.get_stamina() >= cost;
        case magic_energy_type::vitamin: {
            const int min_vitamin_level = sp.vitamin_energy_source().value().obj().min();
            const int current_vitamin_level = guy.vitamin_get( sp.vitamin_energy_source().value() );
            // in case the vitamin can go into negative, check min also
            return current_vitamin_level >= cost + min_vitamin_level;
        }
        case magic_energy_type::hp:
            for( const std::pair<const bodypart_str_id, bodypart> &elem : guy.get_body() ) {
                if( elem.second.get_hp_cur() > cost ) {
                    return true;
                }
            }
            return false;
        case magic_energy_type::none:
            return true;
        default:
            return false;
    }
}

void known_magic::clear_opens_spellbook_data()
{
    caster_level_adjustment = 0;
    caster_level_adjustment_by_spell.clear();
    caster_level_adjustment_by_school.clear();
    for( spell *sp : get_spells() ) {
        sp->clear_temp_adjustments();
    }
}

void known_magic::evaluate_opens_spellbook_data( const Character &caster )
{
    for( spell *sp : get_spells() ) {
        double raw_level_adjust = caster_level_adjustment + sp->get_temp_level_adjustment();
        std::map<trait_id, double>::iterator school_it =
            caster_level_adjustment_by_school.find( sp->spell_class() );
        if( school_it != caster_level_adjustment_by_school.end() ) {
            raw_level_adjust += school_it->second;
        }
        std::map<spell_id, double>::iterator spell_it =
            caster_level_adjustment_by_spell.find( sp->id() );
        if( spell_it != caster_level_adjustment_by_spell.end() ) {
            raw_level_adjust += spell_it->second;
        }
        int final_level = clamp( sp->get_level( caster.world() ) +
                                 static_cast<int>( raw_level_adjust ), 0,
                                 sp->get_max_level( caster ) );
        sp->set_temp_level_adjustment( final_level - sp->get_level( caster.world() ) );
    }
}

time_duration known_magic::time_to_learn_spell( const Character &guy, const std::string &str ) const
{
    return time_to_learn_spell( guy, spell_id( str ) );
}

time_duration known_magic::time_to_learn_spell( const Character &guy, const spell_id &sp ) const
{
    const_dialogue d( get_const_talker_for( guy ), nullptr );
    const time_duration base_time = 30_minutes;
    const double int_modifier = ( guy.get_int() - 8.0 ) / 8.0;
    const double skill_modifier = guy.get_skill_level( sp->skill ) / 10.0;
    return base_time * ( 1.0 + sp->difficulty.evaluate( d ) / ( 1.0 + int_modifier + skill_modifier ) );
}

int known_magic::get_spellname_max_width()
{
    int width = 0;
    for( const spell *sp : get_spells() ) {
        width = std::max( width, utf8_width( sp->name() ) );
    }
    return width;
}

std::vector<spell> ccb::domains::character::spells_known_of_class( const Character &char_self,  const trait_id &spell_class )
{
    std::vector<spell> ret;

    if( !char_self.has_trait( spell_class ) ) {
        return ret;
    }

    for( const spell_id &sp : char_self.progression().magic->spells() ) {
        if( sp->spell_class == spell_class ) {
            ret.push_back( char_self.progression().magic->get_spell( sp ) );
        }
    }

    return ret;
}

void known_magic::on_mutation_gain( const trait_id &mid, Character &guy )
{
    for( const std::pair<const spell_id, int> &sp : mid->spells_learned ) {
        learn_spell( sp.first, guy, true );
        spell &temp_sp = get_spell( sp.first );
        for( int level = 0; level < sp.second; level++ ) {
            temp_sp.gain_level( guy );
        }
    }
}

void known_magic::on_mutation_loss( const trait_id &mid, Character &guy )
{
    for( const std::pair<const spell_id, int> &sp : mid->spells_learned ) {
        spell &temp_sp = get_spell( sp.first );
        int new_level = temp_sp.get_level( guy.world() ) - sp.second;
        if( new_level > 0 ) {
            temp_sp.set_level( guy, new_level );
        } else {
            forget_spell( sp.first, guy.world() );
        }
    }
}

