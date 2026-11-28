#include <memory>
#include <string>
#include <vector>

#include "avatar.h"
#include "calendar.h"
#include "coordinates.h"
#include "debug.h"
#include "enums.h"
#include "game.h"
#include "messages.h"
#include "monster.h"
#include "mtype.h"
#include "npc.h"
#include "npctrade.h"
#include "output.h"
#include "talker.h"
#include "talker_avatar.h"
#include "translation.h"
#include "translations.h"
#include "domains/character/char_progression_social_ops.h"

static const efftype_id effect_pacified( "pacified" );
static const efftype_id effect_pet( "pet" );

static const itype_id itype_foodperson_mask( "foodperson_mask" );
static const itype_id itype_foodperson_mask_on( "foodperson_mask_on" );

static const json_character_flag json_flag_PSYCHOPATH( "PSYCHOPATH" );

static const trait_id trait_PROF_FOODP( "PROF_FOODP" );

std::vector<std::string> talker_avatar_const::get_topics( bool ) const
{
    std::vector<std::string> add_topics;
    if( has_trait( trait_PROF_FOODP ) &&
        !( is_wearing( itype_foodperson_mask ) ||
           is_wearing( itype_foodperson_mask_on ) ) ) {
        add_topics.emplace_back( "TALK_NOFACE" );
    }
    return add_topics;
}

int talker_avatar_const::parse_mod( const std::string &attribute, const int factor ) const
{
    int modifier = 0;
    if( attribute == "U_INTIMIDATE" ) {
        modifier = me_chr->intimidation();
    } else if( attribute.find( "u_has_trait" ) != std::string::npos ) {
        // shim/hack, reusing the syntax from EOCs

        // Nasty string handling.
        const std::string after = "u_has_trait: ";
        trait_id checked_trait = trait_id( attribute.substr( after.size() ) );
        modifier = me_chr->has_trait( checked_trait ) ? 1 : 0;
    } else if( attribute == "LOWFUNC_PSYCHOPATH" ) {
        modifier = me_chr-> has_flag( json_flag_PSYCHOPATH ) && me_chr->get_int() <= 8 ? 1 : 0;
    } else if( attribute == "HIGHFUNC_PSYCHOPATH" ) {
        modifier = me_chr-> has_flag( json_flag_PSYCHOPATH ) && me_chr->get_int() >= 16 ? 1 : 0;
    }

    modifier *= factor;
    return modifier;
}

int talker_avatar_const::trial_chance_mod( const std::string &trial_type ) const
{
    int chance = 0;
    const social_modifiers &me_mods = ccb::domains::character::get_mutation_bionic_social_mods( *(me_chr) );
    if( trial_type == "lie" ) {
        chance += ccb::domains::character::lie_skill( *(me_chr) ) + me_mods.lie;
    } else if( trial_type == "persuade" ) {
        chance += ccb::domains::character::persuade_skill( *(me_chr) ) + me_mods.persuade;
    } else if( trial_type == "intimidate" ) {
        chance += me_chr->intimidation() + me_mods.intimidate;
    }
    return chance;
}

int talker_avatar_const::get_daily_calories( int day, std::string const &type ) const
{
    return me_chr->get_daily_calories( day, type );
}

bool talker_avatar::buy_monster( talker &seller, const mtype_id &mtype, int cost,
                                 int count, bool pacified, const translation &name )
{
    return talker_character::buy_monster( seller, mtype, cost, count, pacified, name );
}
