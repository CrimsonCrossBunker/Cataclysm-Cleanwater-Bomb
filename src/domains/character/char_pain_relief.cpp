#include "domains/character/char_thermal_wounds_ops.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "domains/character/bodypart.h"
#include "domains/character/char_bionics_ops.h"
#include "domains/character/char_health_ops.h"
#include "domains/character/character.h"
#include "domains/character/effect.h"
#include "domains/character/wound.h"
#include "domains/creatures/creature_types.h"
#include "domains/systems/magic_enchantment.h"
#include "domains/systems/rng.h"

namespace
{

const efftype_id effect_adrenaline( "adrenaline" );
const efftype_id effect_narcosis( "narcosis" );
const efftype_id effect_pain_ceiling( "pain_ceiling" );
const efftype_id effect_pain_relief( "pain_relief" );
const json_character_flag json_flag_PAIN_IMMUNE( "PAIN_IMMUNE" );
const json_character_flag json_flag_POWERED_THERMAL_PAIN_RELIEF( "POWERED_THERMAL_PAIN_RELIEF" );
const json_character_flag json_flag_THERMAL_PAIN_CEILING( "THERMAL_PAIN_CEILING" );
const json_character_flag json_flag_THERMAL_PAIN_RELIEF( "THERMAL_PAIN_RELIEF" );

} // namespace

namespace ccb::domains::character
{

std::pair<int, int> pain_components( const Character &who )
{
    int other_pain = 0;
    int thermal_pain = 0;
    for( const std::pair<const bodypart_str_id, bodypart> &bp : who.get_body() ) {
        for( const wound &wd : bp.second.get_wounds() ) {
            if( bodypart::is_thermal_wound( wd.type ) ) {
                thermal_pain += wd.get_pain();
            } else {
                other_pain += wd.get_pain();
            }
        }
    }
    if( thermal_pain != 0 && who.has_flag( json_flag_PAIN_IMMUNE ) ) {
        thermal_pain = 0;
    }
    return { other_pain + who.Creature::get_pain(), thermal_pain };
}

int adjusted_pain_delta( const Character &who, int npain, const bodypart_id &bp )
{
    if( npain > 0 ) {
        const double mult = who.enchantment_cache->get_value_multiply( enchant_vals::mod::PAIN );
        if( who.has_flag( json_flag_PAIN_IMMUNE ) || who.has_effect( effect_narcosis ) ) {
            return 0;
        }
        if( mult > 0 ) {
            npain += std::max( 1, roll_remainder( who.world(), npain * mult ) );
        }
        if( mult < 0 ) {
            npain = roll_remainder( who.world(), npain * ( 1 + mult ) );
        }
        npain += who.enchantment_cache->get_value_add( enchant_vals::mod::PAIN );
        npain *= bp->pain_mod;
        // Sensitivity scales the pain actually gained.
        npain = roll_remainder( who.world(), npain * sensitive_pain_multiplier( who ) );
        npain = std::max( 0, npain );
    }
    return npain;
}

void update_perceived_pain( Character &who, int previous_pain )
{
    if( pain_reaction_scope::is_active( who ) ) {
        return;
    }
    const int cur_pain = who.get_perceived_pain();
    if( cur_pain != previous_pain ) {
        const character_action_guard self( who, true );
        who.on_stat_change( "perceived_pain", cur_pain );
        if( self ) {
            react_to_felt_pain( who, cur_pain - previous_pain );
        }
    }
}

void relieve_pain( Character &who, int amount, const efftype_id &thermal_relief,
                   time_duration duration )
{
    if( amount <= 0 || duration <= 0_turns || !thermal_relief.is_valid() ) {
        return;
    }
    if( thermal_relief->has_flag( json_flag_POWERED_THERMAL_PAIN_RELIEF ) ) {
        if( count_bionic_with_flag( who, json_flag_POWERED_THERMAL_PAIN_RELIEF ) == 0 ) {
            return;
        }
    } else if( !thermal_relief->has_flag( json_flag_THERMAL_PAIN_RELIEF ) ) {
        return;
    }

    const int base_pain = who.Creature::get_pain();
    const int spent = std::min( amount, base_pain );
    const int remaining = amount - spent;
    if( spent > 0 ) {
        who.set_pain( base_pain - spent );
    }
    if( remaining > 0 ) {
        const effect &existing = who.get_effect( thermal_relief );
        const int intensity = existing.get_duration() > 0_turns ? existing.get_intensity() : 0;
        who.add_effect( thermal_relief, duration, bodypart_id(), false,
                        intensity + std::min( remaining, std::numeric_limits<int>::max() - intensity ) );
    }
}

bool pain_reaction_scope::is_active( const Character &target )
{
    const creature_effect_scope_heads *const h = target.effect_scope_heads();
    if( h == nullptr ) {
        return false;
    }
    for( const pain_reaction_scope *scope =
             static_cast<const pain_reaction_scope *>( h->pain_reaction );
         scope != nullptr; scope = scope->parent ) {
        if( scope->character.get() == &target ) {
            return true;
        }
    }
    return false;
}

pain_reaction_scope::pain_reaction_scope( Character &target ) :
    heads( target.ensure_effect_scope_heads() ),
    character( target, true )
{
    if( !is_active( target ) ) {
        parent = static_cast<const pain_reaction_scope *>( heads->pain_reaction );
        previous_pain = target.get_perceived_pain();
        heads->pain_reaction = this;
        active_link = true;
    }
}

pain_reaction_scope::~pain_reaction_scope()
{
    finish();
}

void pain_reaction_scope::finish()
{
    if( active_link && heads->pain_reaction == this ) {
        active_link = false;
        heads->pain_reaction = parent;
        if( Character *live = character.get() ) {
            update_perceived_pain( *live, previous_pain );
        }
    }
}

bool is_pain_effect( const efftype_id &id, const bodypart_id &bp )
{
    return id->has_flag( json_flag_PAIN_IMMUNE ) || is_pain_relief_effect( id, bp );
}

bool is_pain_relief_effect( const efftype_id &id, const bodypart_id &bp )
{
    return bp == bodypart_id() &&
           ( id == effect_pain_relief || id == effect_pain_ceiling ||
             id->has_flag( json_flag_THERMAL_PAIN_CEILING ) ||
             id->has_flag( json_flag_THERMAL_PAIN_RELIEF ) ||
             id->has_flag( json_flag_POWERED_THERMAL_PAIN_RELIEF ) );
}

void remove_effect_with_pain_delta( Character &who, const efftype_id &id,
                                    const std::string &target, int delta, bool exact_base )
{
    const pain_reaction_scope pain_reaction( who );
    const character_action_guard &self = pain_reaction.lifetime();
    bool removed = false;
    if( target == "ALL" ) {
        std::map<bodypart_id, std::uint64_t> original;
        const effects_map &effs = who.get_effects_map();
        if( const auto found = effs.find( id ); found != effs.end() ) {
            for( const auto &[part, entry] : found->second ) {
                original.emplace( part, entry.identity_generation() );
            }
        }
        if( original.empty() ) {
            return;
        }
        const std::vector<bodypart_id> parts = who.get_all_body_parts( get_body_part_flags::none );
        for( const bodypart_id &bp : parts ) {
            removed |= who.remove_effect_impl( id, bp, &self, &original );
            if( !self ) {
                return;
            }
        }
        removed |= who.remove_effect_impl( id, bodypart_id(), &self, &original );
    } else {
        const bodypart_id bp = target == "RANDOM" ?
                               who.random_body_part( true ) : bodypart_id( target );
        removed = who.remove_effect_impl( id, bp, &self );
    }
    if( !removed || !self ) {
        return;
    }
    const int pain_delta = exact_base ? delta : adjusted_pain_delta( who, delta, bodypart_id() );
    const int base_pain = who.Creature::get_pain();
    who.Creature::set_pain( base_pain +
                            std::min( pain_delta, std::numeric_limits<int>::max() - base_pain ) );
}

int compute_perceived_pain( const Character &who )
{
    if( who.get_effect_int( effect_adrenaline ) > 1 ) {
        return 0;
    }
    const auto [other_pain, thermal_pain] = pain_components( who );
    int unrelieved_thermal = thermal_pain;
    int thermal_ceiling = std::numeric_limits<int>::max();
    for( const auto &[id, parts] : who.get_effects_map() ) {
        if( unrelieved_thermal <= 0 ) {
            break;
        }
        const bool caps_thermal = id->has_flag( json_flag_THERMAL_PAIN_CEILING );
        const bool powered_relief = id->has_flag( json_flag_POWERED_THERMAL_PAIN_RELIEF );
        const bool relieves_thermal = powered_relief || id->has_flag( json_flag_THERMAL_PAIN_RELIEF );
        if( !caps_thermal && !relieves_thermal ) {
            continue;
        }
        const auto whole_body = parts.find( bodypart_id() );
        if( whole_body == parts.end() || whole_body->second.get_duration() <= 0_turns ) {
            continue;
        }
        const int intensity = whole_body->second.get_intensity();
        if( caps_thermal ) {
            thermal_ceiling = std::min( thermal_ceiling, intensity );
        }
        if( relieves_thermal &&
            ( !powered_relief ||
              count_bionic_with_flag( who, json_flag_POWERED_THERMAL_PAIN_RELIEF ) != 0 ) ) {
            unrelieved_thermal -= std::min( unrelieved_thermal, intensity );
        }
    }
    const int pkill = who.get_painkiller();
    const int felt = std::max( other_pain + unrelieved_thermal - pkill, 0 );
    if( felt == 0 ) {
        return 0;
    }
    const int ceiling = who.get_effect_int( effect_pain_ceiling );
    const int thermal_capped = std::min( felt, std::max( thermal_ceiling, other_pain - pkill ) );
    const int capped = ceiling > 0 ? std::min( thermal_capped, ceiling ) : thermal_capped;
    return std::max( capped - who.get_effect_int( effect_pain_relief ), 0 );
}

} // namespace ccb::domains::character
