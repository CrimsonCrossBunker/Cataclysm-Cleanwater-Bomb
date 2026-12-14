#include "domains/character/martialarts.h"

#include <cstdlib>
#include <string>

#include "domains/character/character.h"
#include "domains/character/char_combat_ops.h"
#include "domains/character/effect.h"
#include "domains/combat/bonuses.h"
#include "domains/systems/string_formatter.h"
#include "domains/systems/translations.h"

ma_buff::ma_buff()
    : buff_duration( 1_turns )
{
    max_stacks = 1;
    dodges_bonus = 0;
    free_dodges = 0;
    blocks_bonus = 0;
}

efftype_id ma_buff::get_effect_id() const
{
    return efftype_id( std::string( "mabuff:" ) + id.str() );
}

const ma_buff *ma_buff::from_effect( const effect &eff )
{
    const std::string &id = eff.get_effect_type()->id.str();
    if( id.compare( 0, 7, "mabuff:" ) != 0 ) {
        return nullptr;
    }
    return &mabuff_id( id.substr( 7 ) ).obj();
}

void ma_buff::apply_buff( Character &u ) const
{
    u.add_effect( get_effect_id(), time_duration::from_turns( buff_duration ) );
}

bool ma_buff::is_valid_character( const Character &u ) const
{
    return reqs.is_valid_character( u );
}

void ma_buff::apply_character( Character &u ) const
{
    u.mod_num_dodges_bonus( dodges_bonus );
    u.set_num_blocks_bonus( u.get_num_blocks_bonus() + blocks_bonus );
    u.mod_free_dodges( free_dodges );
}

int ma_buff::hit_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::HIT );
}
int ma_buff::critical_hit_chance_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::CRITICAL_HIT_CHANCE );
}
int ma_buff::dodge_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::DODGE );
}
int ma_buff::block_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::BLOCK );
}
int ma_buff::arpen_bonus( const Character &u, const damage_type_id &dt ) const
{
    return bonuses.get_flat( u, affected_stat::ARMOR_PENETRATION, dt );
}
int ma_buff::block_effectiveness_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::BLOCK_EFFECTIVENESS );
}
int ma_buff::speed_bonus( const Character &u ) const
{
    return bonuses.get_flat( u, affected_stat::SPEED );
}
int ma_buff::armor_bonus( const Character &guy, const damage_type_id &dt ) const
{
    return bonuses.get_flat( guy, affected_stat::ARMOR, dt );
}
float ma_buff::damage_bonus( const Character &u, const damage_type_id &dt ) const
{
    return bonuses.get_flat( u, affected_stat::DAMAGE, dt );
}
float ma_buff::damage_mult( const Character &u, const damage_type_id &dt ) const
{
    return bonuses.get_mult( u, affected_stat::DAMAGE, dt );
}
bool ma_buff::is_melee_bash_damage_cap_bonus() const
{
    return melee_bash_damage_cap_bonus;
}
bool ma_buff::is_quiet() const
{
    return quiet;
}
bool ma_buff::is_stealthy() const
{
    return stealthy;
}

bool ma_buff::has_flag( const json_character_flag &flag ) const
{
    for( const json_character_flag &q : flags ) {
        if( q == flag ) {
            return true;
        }
    }
    return false;
}

bool ma_buff::can_melee() const
{
    return melee_allowed;
}

std::string ma_buff::get_description( const Character *const u, bool passive ) const
{
    std::string dump;
    dump += string_format( _( "<bold>Buff technique:</bold> %s" ), name ) + "\n";

    std::string temp = bonuses.get_description();
    if( !temp.empty() ) {
        dump += std::string( npgettext( "martial arts buff desc", "<bold>Bonus:</bold> ",
                                        "<bold>Bonus/stack:</bold> ", max_stacks ) ) + "\n" + temp;
    }

    dump += reqs.get_description( u, true );

    if( max_stacks > 1 ) {
        dump += string_format( _( "* Will <info>stack</info> up to <stat>%d</stat> times" ),
                               max_stacks ) + "\n";
    }

    const int turns = to_turns<int>( buff_duration );
    if( !passive && turns ) {
        dump += string_format( n_gettext( "* Will <info>last</info> for <stat>%d turn</stat>",
                                          "* Will <info>last</info> for <stat>%d turns</stat>",
                                          turns ),
                               turns ) + "\n";
    }

    if( dodges_bonus > 0 ) {
        dump += string_format( _( "* Can dodge <good>%d</good> extra times per turn" ),
                               dodges_bonus ) + "\n";
    } else if( dodges_bonus < 0 ) {
        dump += string_format( _( "* Can dodge <bad>%d</bad> fewer times per turn" ),
                               std::abs( dodges_bonus ) ) + "\n";
    }

    if( free_dodges > 0 ) {
        dump += string_format( _( "* <good>%d</good> dodges each turn will not consume stamina" ),
                               free_dodges ) + "\n";
    }

    if( blocks_bonus > 0 ) {
        dump += string_format( _( "* Can block <good>%d</good> extra times per turn" ),
                               blocks_bonus ) + "\n";
    } else if( blocks_bonus < 0 ) {
        dump += string_format( _( "* Can block <bad>%d</bad> fewer times per turn" ),
                               std::abs( blocks_bonus ) ) + "\n";
    }

    if( quiet ) {
        dump += _( "* Attacks will be completely <info>silent</info>" ) + std::string( "\n" );
    }

    if( stealthy ) {
        dump += _( "* Movement will make <info>less noise</info>" ) + std::string( "\n" );
    }

    return dump;
}
