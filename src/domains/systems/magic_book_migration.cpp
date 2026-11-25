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

#include "avatar.h"
#include "bodypart.h"
#include "calendar.h"
#include "cata_utility.h"
#include "catacharset.h"
#include "character.h"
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
#include "game_constants.h"
#include "generic_factory.h"
#include "input_context.h"
#include "input_enums.h"
#include "inventory.h"
#include "item.h"
#include "json.h"
#include "localized_comparator.h"
#include "lua_platform_content.h"
#include "lua_platform_runtime.h"
#include "lua_platform_runtime_internal.h"
#include "magic_enchantment.h"
#include "map.h"
#include "map_iterator.h"
#include "math_parser_jmath.h"
#include "messages.h"
#include "mongroup.h"
#include "monster.h"
#include "mtype.h"
#include "mutation.h"
#include "npc.h"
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

static std::map<spell_id, spell_migration> spell_migrations;

static const json_character_flag json_flag_SUBTLE_SPELL( "SUBTLE_SPELL" );

bool spell::casting_time_encumbered( const Character &guy ) const
{
    int encumb = 0;
    if( !has_flag( spell_flag::NO_LEGS ) && temp_somatic_difficulty_multiplyer > 0 ) {
        // the first 20 points of encumbrance combined is ignored
        encumb += std::max( 0, guy.avg_encumb_of_limb_type( bp_type::leg ) - 10 );
    }
    if( has_flag( spell_flag::SOMATIC ) && !guy.has_flag( json_flag_SUBTLE_SPELL ) &&
        temp_somatic_difficulty_multiplyer > 0 ) {
        // the first 20 points of encumbrance combined is ignored
        encumb += std::max( 0, guy.avg_encumb_of_limb_type( bp_type::arm ) - 10 );
    }
    return encumb > 0;
}

bool spell::energy_cost_encumbered( const Character &guy ) const
{

    if( !no_hands() && !guy.has_flag( json_flag_SUBTLE_SPELL ) ) {
        return std::max( 0, guy.avg_encumb_of_limb_type( bp_type:: hand ) - 5 ) >
               0;
    }
    return false;
}

// this prints various things about the spell out in a list
// including flags and things like "goes through walls"
std::string spell::enumerate_spell_data( const Character &guy ) const
{
    std::vector<std::string> spell_data;
    if( has_flag( spell_flag::PSIONIC ) ) {
        spell_data.emplace_back( _( "is a psionic power" ) );
    }
    if( has_flag( spell_flag::EVOCATION_SPELL ) ) {
        spell_data.emplace_back( _( "is an evocation spell" ) );
    }
    if( has_flag( spell_flag::CHANNELING_SPELL ) ) {
        spell_data.emplace_back( _( "is a channeling spell" ) );
    }
    if( has_flag( spell_flag::CONJURATION_SPELL ) ) {
        spell_data.emplace_back( _( "is a conjuration spell" ) );
    }
    if( has_flag( spell_flag::ENHANCEMENT_SPELL ) ) {
        spell_data.emplace_back( _( "is an enhancement spell" ) );
    }
    if( has_flag( spell_flag::ENERVATION_SPELL ) ) {
        spell_data.emplace_back( _( "is an enervation spell" ) );
    }
    if( has_flag( spell_flag::CONVEYANCE_SPELL ) ) {
        spell_data.emplace_back( _( "is a conveyance spell" ) );
    }
    if( has_flag( spell_flag::RESTORATION_SPELL ) ) {
        spell_data.emplace_back( _( "is a restoration spell" ) );
    }
    if( has_flag( spell_flag::TRANSFORMATION_SPELL ) ) {
        spell_data.emplace_back( _( "is a transformation spell" ) );
    }
    if( has_flag( spell_flag::CONCENTRATE ) && !has_flag( spell_flag::PSIONIC ) &&
        temp_concentration_difficulty_multiplyer > 0 ) {
        spell_data.emplace_back( _( "requires concentration" ) );
    }
    if( has_flag( spell_flag::VERBAL ) && temp_sound_multiplyer > 0 ) {
        spell_data.emplace_back( _( "verbal" ) );
    }
    if( has_flag( spell_flag::SOMATIC ) && temp_somatic_difficulty_multiplyer > 0 ) {
        spell_data.emplace_back( _( "somatic" ) );
    }
    if( !no_hands() ) {
        spell_data.emplace_back( _( "impeded by gloves" ) );
    } else if( no_hands() && !has_flag( spell_flag::PSIONIC ) ) {
        spell_data.emplace_back( _( "does not require hands" ) );
    }
    if( has_flag( spell_flag::TOUCH_REQUIRED ) ) {
        spell_data.emplace_back( _( "must touch target" ) );
    }
    if( !has_flag( spell_flag::NO_LEGS ) && temp_somatic_difficulty_multiplyer > 0 ) {
        spell_data.emplace_back( _( "requires mobility" ) );
    }
    if( effect() == "attack" && range( guy ) > 1 && has_flag( spell_flag::NO_PROJECTILE ) &&
        !has_flag( spell_flag::PSIONIC ) ) {
        spell_data.emplace_back( _( "can be cast through walls" ) );
    }
    if( effect() == "attack" && range( guy ) > 1 && has_flag( spell_flag::NO_PROJECTILE ) &&
        has_flag( spell_flag::PSIONIC ) ) {
        spell_data.emplace_back( _( "can be channeled through walls" ) );
    }
    return uppercase_first_letter( enumerate_as_string( spell_data ) );
}

bool known_magic::set_invlet( const spell_id &sp, int invlet )
{
    if( invlets_to_spells.count( invlet ) ) {
        return false;
    }
    rem_invlet( sp );
    spells_to_invlets[sp] = invlet;
    invlets_to_spells[invlet] = sp;
    return true;
}

void known_magic::swap_invlet( const spell_id &new_sp, int invlet )
{
    if( !invlets_to_spells.count( invlet ) ) {
        // If invlet is not in use, simply set it.
        if( !set_invlet( new_sp, invlet ) ) {
            debugmsg( "Failed to set '%s' spell to '%c' invlet", new_sp.c_str(), static_cast<char>( invlet ) );
        }
        return;
    }
    spell_id old_sp = invlets_to_spells[invlet];
    int new_sp_old_invlet = get_invlet( new_sp );

    rem_invlet( old_sp );
    rem_invlet( new_sp );
    spells_to_invlets[new_sp] = invlet;
    invlets_to_spells[invlet] = new_sp;
    if( new_sp != old_sp && new_sp_old_invlet != 0 ) {
        spells_to_invlets[old_sp] = new_sp_old_invlet;
        invlets_to_spells[new_sp_old_invlet] = old_sp;
    }
}

void known_magic::rem_invlet( const spell_id &sp )
{
    auto it = spells_to_invlets.find( sp );
    if( it == spells_to_invlets.end() ) {
        return;
    }
    invlets_to_spells.erase( it->second );
    spells_to_invlets.erase( it );
}

void known_magic::build_invlets_to_spells()
{
    invlets_to_spells.clear();
    for( auto const &[spell_id, invlet] : spells_to_invlets ) {
        if( !invlets_to_spells.insert( {invlet, spell_id} ).second ) {
            // Two spells are mapped to the same invlet, this should not have happened.
            debugmsg( "Two spells are assigned invlet '%d': '%s', '%s'", invlet, spell_id.c_str(),
                      invlets_to_spells[invlet].c_str() );
        }
    }
}

void known_magic::toggle_favorite( const spell_id &sp )
{
    if( favorites.count( sp ) > 0 ) {
        favorites.erase( sp );
    } else {
        favorites.emplace( sp );
    }
}

bool known_magic::is_favorite( const spell_id &sp )
{
    return favorites.count( sp ) > 0;
}

static std::string action_bound_to_key( const input_context &ctxt, char key )
{
    return ctxt.input_to_action( input_event( key, input_event_t::keyboard_char ) );
}

int known_magic::get_invlet( const spell_id &sp )
{
    auto found = spells_to_invlets.find( sp );
    if( found != spells_to_invlets.end() ) {
        return found->second;
    }
    // For spells without an invlet, assign first available one.
    // Assignment is "sticky" (permanent), to avoid invlets getting scrambled
    // when spells are added or subtracted.
    // TODO: respect "Auto inventory letters" option?
    input_context ctxt( "SPELL_MENU", keyboard_mode::keychar );
    // Register standard uilist actions that might be bound to keys
    ctxt.register_action( "UILIST.UP" );
    ctxt.register_action( "UILIST.DOWN" );
    ctxt.register_action( "UILIST.LEFT" );
    ctxt.register_action( "UILIST.RIGHT" );
    for( char &ch : inv_chars.get_allowed_chars() ) {
        int invlet = static_cast<int>( static_cast<unsigned char>( ch ) );
        if( invlets_to_spells.count( invlet ) ) {
            continue;
        }
        if( spellcasting_callback::reserved_invlets.count( invlet ) ) {
            continue;
        }
        if( action_bound_to_key( ctxt, ch ) != "ERROR" ) {
            continue;
        }
        if( !set_invlet( sp, invlet ) ) {
            debugmsg( "Attempt to set invlet '%c' for '%s' failed", ch, sp.c_str() );
            continue;
        }
        return invlet;
    }
    return 0;
}

bool fake_spell::is_valid() const
{
    return id.is_valid() && !id.is_empty();
}

void fake_spell::load( const JsonObject &jo )
{
    mandatory( jo, false, "id", id );
    optional( jo, false, "hit_self", self, self_default );

    optional( jo, false, "once_in", trigger_once_in, trigger_once_in_default );
    optional( jo, false, "message", trigger_message );
    optional( jo, false, "npc_message", npc_trigger_message );
    int max_level_int;
    optional( jo, false, "max_level", max_level_int, -1 );
    if( max_level_int == -1 ) {
        max_level = std::nullopt;
    } else {
        max_level = max_level_int;
    }
    optional( jo, false, "min_level", level, level_default );
    if( jo.has_string( "level" ) ) {
        debugmsg( "level member for fake_spell was renamed to min_level.  id: %s", id.c_str() );
    }
}

void fake_spell::serialize( JsonOut &json ) const
{
    json.start_object();
    json.member( "id", id );
    json.member( "hit_self", self, self_default );
    json.member( "once_in", trigger_once_in, trigger_once_in_default );
    json.member( "max_level", max_level, max_level_default );
    json.member( "min_level", level, level_default );
    json.end_object();
}

void fake_spell::deserialize( const JsonObject &data )
{
    load( data );
}

spell fake_spell::get_spell( const Creature &caster, int min_level_override ) const
{
    spell sp( id );
    // the max level this spell will be. can be optionally limited
    int spell_max_level = sp.get_max_level( caster );
    int spell_limiter = max_level ? *max_level : spell_max_level;
    // level is the minimum level the fake_spell will output
    min_level_override = std::max( min_level_override, level );
    if( min_level_override > spell_limiter ) {
        // this override is for min level, and does not override max level
        if( spell_limiter <= 0 ) {
            spell_limiter = min_level_override;
        } else {
            min_level_override = spell_limiter;
        }
    }
    // make sure max level is not lower then min level
    spell_limiter = std::max( min_level_override, spell_limiter );
    // the "level" of the fake spell is the goal, but needs to be clamped to min and max
    int level_of_spell = clamp( level, min_level_override, spell_limiter );
    if( level > spell_limiter ) {
        debugmsg( "ERROR: fake spell %s has higher min_level than max_level", id.c_str() );
        return sp;
    }
    sp.set_exp( sp.exp_for_level( level_of_spell ) );

    return sp;
}

// intended for spells without casters
spell fake_spell::get_spell() const
{
    spell sp( id );
    return sp;
}

void spell_events::notify( const cata::event &e )
{
    switch( e.type() ) {
        case event_type::player_levels_spell: {
            spell_id sid = e.get<spell_id>( "spell" );
            int slvl = e.get<int>( "new_level" );
            spell_type spell_cast = spell_factory.obj( sid );
            for( std::map<std::string, int>::iterator it = spell_cast.learn_spells.begin();
                 it != spell_cast.learn_spells.end(); ++it ) {
                int learn_at_level = it->second;
                const std::string learn_spell_id = it->first;
                if( learn_at_level <= slvl && !get_player_character().magic->knows_spell( learn_spell_id ) &&
                    get_player_character().magic->can_learn_spell( get_player_character(), spell_id( learn_spell_id ),
                            true ) ) {
                    get_player_character().magic->learn_spell( learn_spell_id, get_player_character(), true );
                    spell_type spell_learned = spell_factory.obj( spell_id( learn_spell_id ) );
                    add_msg(
                        _( "Your experience and knowledge in creating and manipulating magical energies to cast %s have opened your eyes to new possibilities, you can now cast %s." ),
                        spell_cast.name,
                        spell_learned.name );
                }
            }
            break;
        }
        default:
            break;

    }
}

void spell_migration::load( const JsonObject &jo )
{
    spell_migration migration;
    mandatory( jo, false, "from", migration.id_old );
    optional( jo, false, "to", migration.id_new );
    spell_migrations[ migration.id_old ] = migration;
}

void spell_migration::reset()
{
    spell_migrations.clear();
}

void spell_migration::check()
{
    for( const auto &[from_id, pm] : spell_migrations ) {
        if( pm.id_new.has_value() && !pm.id_new.value().is_valid() ) {
            debugmsg( "spell migration specifies invalid id '%s'", pm.id_new.value().str() );
            continue;
        }
    }
}

const spell_migration *spell_migration::find_migration( const spell_id &original )
{
    const auto migration_it = spell_migrations.find( original );
    if( migration_it == spell_migrations.cend() ) {
        return nullptr;
    }
    return &migration_it->second;
}

void known_magic::migrate_spells()
{
    std::vector<spell_id> removed_spells;
    std::map<spell_id, spell> new_spellbook_spells;

    for( auto &[sp_id, sp] : spellbook ) {
        const spell_migration *m = spell_migration::find_migration( sp_id );
        if( m != nullptr ) {
            if( m->id_new.has_value() ) {
                const spell new_spell( m->id_new.value(), sp.xp(), sp.get_temp_level_adjustment() );
                removed_spells.emplace_back( sp_id );
                new_spellbook_spells.emplace( m->id_new.value(), new_spell );
            } else {
                removed_spells.emplace_back( sp_id );
            }
        }
    }

    for( const spell_id s : removed_spells ) {
        spellbook.erase( s );
    }
    spellbook.merge( new_spellbook_spells );

}

namespace ccb::internal::magic_split
{
spell_display_summary build_spell_display_summary( const spell &sp, const Character &pc )
{
    spell_display_summary out;
    const bool is_psi = sp.has_flag( spell_flag::PSIONIC );
    std::string aoe_string_temp = is_psi ? _( "Power Radius" ) : _( "Spell Radius" );
    if( sp.effect() == "attack" ) {
        if( sp.aoe( pc ) > 0 ) {
            std::string degree_string;
            if( sp.shape() == spell_shape::cone ) {
                aoe_string_temp = _( "Cone Arc" );
                degree_string = _( "degrees" );
            } else if( sp.shape() == spell_shape::line ) {
                aoe_string_temp = _( "Line Width" );
            }
            out.aoe_line = string_format( "%s: %d %s", aoe_string_temp, sp.aoe( pc ), degree_string );
        }
    } else if( sp.effect() == "short_range_teleport" ) {
        if( sp.aoe( pc ) > 0 ) {
            out.aoe_line = string_format( "%s: %d", _( "Variance" ), sp.aoe( pc ) );
        }
    } else if( sp.effect() == "summon" || sp.effect() == "fertilize_plant" ||
               sp.effect() == "effect_on_condition" ) {
        out.aoe_line = string_format( "%s: %d", aoe_string_temp, sp.aoe( pc ) );
    } else if( sp.effect() == "ter_transform" ) {
        out.aoe_line = string_format( "%s: %s", aoe_string_temp, sp.aoe_string( pc ) );
    } else if( sp.effect() == "banishment" ) {
        if( sp.aoe( pc ) > 0 ) {
            out.aoe_line = string_format( _( "%s: %d" ), aoe_string_temp, sp.aoe( pc ) );
        }
    }
    const int damage = sp.damage( pc );
    if( sp.effect() == "attack" ) {
        if( damage > 0 ) {
            std::string dot_string;
            if( sp.damage_dot( pc ) != 0 ) {
                dot_string = string_format( _( ", %d/sec" ), static_cast<int>( sp.damage_dot( pc ) ) );
            }
            out.effect_color = sp.damage_type_color();
            out.effect_text = string_format( "%s: %s %s%s", _( "Damage" ), sp.damage_string( pc ),
                                             sp.damage_type_string(), dot_string );
        } else if( damage < 0 ) {
            out.effect_prefix = _( "Healing" );
            out.effect_color = c_light_green;
            out.effect_text = sp.damage_string( pc );
        }
    } else if( sp.effect() == "short_range_teleport" ) {
        if( sp.aoe( pc ) > 0 ) {
            out.effect_text = string_format( "%s: %d", _( "Variance" ), sp.aoe( pc ) );
        }
    } else if( sp.effect() == "fertilize_plant" ) {
        if( damage > 0 ) {
            out.effect_prefix = _( "Fertility Increase" );
            out.effect_color = c_light_green;
            out.effect_text = string_format( "%s percent of a season", sp.damage_string( pc ) );
        }
    } else if( sp.effect() == "spawn_item" ) {
        if( sp.has_flag( spell_flag::SPAWN_GROUP ) ) {
            out.effect_text = string_format( _( "Spawn item group %1$s %2$d times" ), sp.effect_data(),
                                             sp.damage( pc ) );
        } else {
            out.effect_text = string_format( "%s %d %s", _( "Spawn" ), sp.damage( pc ),
                                             item::nname( itype_id( sp.effect_data() ), sp.damage( pc ) ) );
        }
    } else if( sp.effect() == "summon" ) {
        std::string monster_name = "FIXME";
        if( sp.has_flag( spell_flag::SPAWN_GROUP ) ) {
            if( MonsterGroupManager::isValidMonsterGroup( mongroup_id( sp.effect_data() ) ) ) {
                monster_name = "from " + sp.effect_data();
            } else {
                debugmsg( "Unknown monster group: %s", sp.effect_data() );
            }
        } else {
            monster_name = monster( mtype_id( sp.effect_data() ) ).get_name();
        }
        out.effect_text = string_format( "%s %d %s", _( "Summon" ), sp.damage( pc ), monster_name );
    } else if( sp.effect() == "targeted_polymorph" ) {
        std::string monster_name = sp.effect_data();
        if( sp.has_flag( spell_flag::POLYMORPH_GROUP ) ) {
            if( MonsterGroupManager::isValidMonsterGroup( mongroup_id( sp.effect_data() ) ) ) {
                monster_name = _( "random creature" );
            } else {
                debugmsg( "Unknown monster group: %s", sp.effect_data() );
            }
        } else if( monster_name.empty() ) {
            monster_name = _( "random creature" );
        } else {
            monster_name = mtype_id( sp.effect_data() )->nname();
        }
        out.effect_text = string_format( _( "Targets under: %dhp become a %s" ), sp.damage( pc ),
                                         monster_name );
    } else if( sp.effect() == "banishment" ) {
        out.effect_text = string_format( "%s: %s %s", _( "Damage" ), sp.damage_string( pc ),
                                         sp.damage_type_string() );
    }
    return out;
}

spellbook_effect_labels build_spellbook_effect_labels( const spell_type &sp,
        const spell &fake_sp, const dialogue &d )
{
    spellbook_effect_labels labels;
    const std::string fx = sp.effect_name;
    if( fx == "attack" ) {
        labels.damage_string = _( "Damage" );
        labels.aoe_string = _( "AoE" );
        labels.has_damage_type = sp.min_damage.evaluate( d ) > 0 && sp.max_damage.evaluate( d ) > 0;
    } else if( fx == "spawn_item" || fx == "summon_monster" ) {
        labels.damage_string = _( "Spawned" );
    } else if( fx == "fertilize_plant" ) {
        labels.damage_string = _( "Fertility Increase" );
        labels.aoe_string = _( "AoE" );
    } else if( fx == "targeted_polymorph" ) {
        labels.damage_string = _( "Threshold" );
    } else if( fx == "recover_energy" ) {
        labels.damage_string = _( "Recover" );
    } else if( fx == "short_range_teleport" ) {
        labels.aoe_string = _( "Variance" );
    } else if( fx == "area_pull" || fx == "area_push" || fx == "ter_transform" ) {
        labels.aoe_string = _( "AoE" );
    }
    static_cast<void>( fake_sp );
    return labels;
}
} // namespace ccb::internal::magic_split


void spellbook_callback::add_spell( const spell_id &sp )
{
    spells.emplace_back( sp.obj() );
}

static std::string color_number( const int num )
{
    if( num > 0 ) {
        return colorize( std::to_string( num ), c_light_green );
    } else if( num < 0 ) {
        return colorize( std::to_string( num ), c_light_red );
    } else {
        return colorize( std::to_string( num ), c_white );
    }
}

static std::string color_string_from_number( const int num, const std::string &text,
        bool add_plus_sign = false )
{
    if( num > 0 ) {
        return colorize( add_plus_sign ? "+" : "" + text, c_light_green );
    } else if( num < 0 ) {
        return colorize( text, c_light_red );
    } else {
        return colorize( text, c_white );
    }
}

static std::string color_number( const float num )
{
    if( num > 10 ) {
        return colorize( string_format( "+%.0f", num ), c_light_green );
    } else if( num < -10 ) {
        return colorize( string_format( "%.0f", num ), c_light_red );
    } else if( num > 0 ) {
        return colorize( string_format( "+%.2f", num ), c_light_green );
    } else if( num < 0 ) {
        return colorize( string_format( "%.2f", num ), c_light_red );
    } else {
        return colorize( "0", c_white );
    }
}

namespace ccb::internal::magic_split
{
minmax_row_strings build_minmax_row_strings( const dialogue &d, const dbl_or_var &min_d,
        const dbl_or_var &inc_d, const dbl_or_var &max_d, minmax_row_type type,
        bool check_minmax, bool absolute, const spell_type *sp )
{
    minmax_row_strings res;
    const int min = absolute ? std::abs( static_cast<int>( min_d.evaluate( d ) ) ) : static_cast<int>
                    ( min_d.evaluate( d ) );
    const float inc = absolute ? std::abs( static_cast<float>( inc_d.evaluate(
            d ) ) ) : static_cast<float>( inc_d.evaluate( d ) );
    const int max = absolute ? std::abs( static_cast<int>( max_d.evaluate( d ) ) ) : static_cast<int>
                    ( max_d.evaluate( d ) );
    if( check_minmax && ( min == 0 || max == 0 ) ) {
        res.skip = true;
        return res;
    }
    res.draw_inc = inc != 0;
    switch( type ) {
        case minmax_row_type::DURATION:
            if( min < 100 ) {
                res.min_str = color_string_from_number( min, string_format( _( "%.2f seconds" ), min / 100.f ) );
            } else {
                res.min_str = color_string_from_number( min, to_string( time_duration::from_moves( min ), true ) );
            }
            if( inc < 100 ) {
                res.inc_str = color_string_from_number( inc, string_format( _( "%.2f seconds" ), inc / 100.f ),
                                                        true );
            } else {
                res.inc_str = color_string_from_number( inc, to_string( time_duration::from_moves( inc ), true ) );
            }
            if( max < 100 ) {
                res.max_str = color_string_from_number( max, string_format( _( "%.2f seconds" ), max / 100.f ) );
            } else {
                res.max_str = color_string_from_number( max, to_string( time_duration::from_moves( max ), true ) );
            }
            break;
        case minmax_row_type::ENERGY:
            res.min_str = color_string_from_number( min, string_format( "%d %s", min, sp->energy_string() ) );
            res.inc_str = color_number( inc );
            res.max_str = color_number( max );
            break;
        default:
            res.min_str = color_number( min );
            res.inc_str = color_number( inc );
            res.max_str = color_number( max );
            break;
    }
    return res;
}
} // namespace ccb::internal::magic_split
