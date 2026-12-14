#include "domains/systems/magic.h"

#include <set>
#include <string>
#include <utility>

#include "domains/systems/debug.h"
#include "domains/systems/type_id.h"

namespace
{
bool spell_infinite_loop_check( std::set<spell_id> spell_effects, const spell_id &sp )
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
} // namespace

void spell_type::check_consistency()
{
    for( const spell_type &sp_t : get_all() ) {
        if( sp_t.effect_name == "summon_vehicle" && !sp_t.effect_str.empty() &&
            !vproto_id( sp_t.effect_str ).is_valid() ) {
            debugmsg( "ERROR %s specifies a vehicle to summon, but vehicle %s is not valid",
                      sp_t.id.c_str(), sp_t.effect_str );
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
            debugmsg( R"(ERROR: %s has invalid spell class "%s"!)",
                      sp_t.id.c_str(), sp_t.spell_class.c_str() );
        }
        for( const mtype_id &targeted_monster : sp_t.targeted_monster_ids ) {
            if( !targeted_monster.is_valid() ) {
                debugmsg( R"(ERROR: %s target monster with invalid id "%s"!)",
                          sp_t.id.c_str(), targeted_monster.str() );
            }
        }
        if( sp_t.spell_tags[spell_flag::TOUCH_REQUIRED] && sp_t.spell_tags[spell_flag::NO_HANDS] ) {
            debugmsg( "ERROR: %s has both TOUCH_REQUIRED and NO_HANDS flags!", sp_t.id.c_str() );
        }
        for( const species_id &targeted_species : sp_t.targeted_species_ids ) {
            if( !targeted_species.is_valid() ) {
                debugmsg( R"(ERROR: %s target species with invalid id "%s"!)",
                          sp_t.id.c_str(), targeted_species.str() );
            }
        }
        // ignored_species_ids intentionally accepts optional cross-mod species (e.g. PSI_NULL).
        if( ( sp_t.effect_name == "summon" || sp_t.effect_name == "spawn_item" ||
              sp_t.effect_name == "summon_monster" ) &&
            !sp_t.spell_tags[spell_flag::PERMANENT] &&
            !sp_t.spell_tags[spell_flag::PERMANENT_ALL_LEVELS] &&
            sp_t.max_duration.is_constant() && sp_t.max_duration.constant() == 0 &&
            sp_t.min_duration.is_constant() && sp_t.min_duration.constant() == 0 ) {
            debugmsg( "spell %s uses effect \"%s\" but has zero duration without PERMANENT flag",
                      sp_t.id.c_str(), sp_t.effect_name );
        }
        if( sp_t.level_for_experience_handler.empty() !=
            sp_t.experience_for_level_handler.empty() ) {
            debugmsg( "ERROR: %s must specify both level/experience formula handlers or neither",
                      sp_t.id.c_str() );
        }
    }
}
